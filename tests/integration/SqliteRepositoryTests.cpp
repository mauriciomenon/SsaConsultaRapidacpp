// Catch2 tests of the SQLite repository and maintenance: unicode paths, backup, reset, vacuum.
#include "domain/ColumnCatalog.h"
#include "domain/PendingAction.h"
#include "domain/TextFilterToken.h"
#include "infra/import/LegacySpreadsheetConverter.h"
#include "infra/sqlite/SqliteActivityAnalyticsProjection.h"
#include "infra/sqlite/SqliteConnection.h"
#include "infra/sqlite/SqliteDatabaseBackup.h"
#include "infra/sqlite/SqliteDatabaseWriteLock.h"
#include "infra/sqlite/SqliteDerivadasPort.h"
#include "infra/sqlite/SqliteImportRegistry.h"
#include "infra/sqlite/SqliteMaintenancePort.h"
#include "infra/sqlite/SqliteProgressHandler.h"
#include "infra/sqlite/SqliteSsaRepository.h"
#include "ports/OperationError.h"
#include "ports/WorkflowCodes.h"
#include "qt/FilesystemPath.h"
#include "query/SqlQueryBuilder.h"

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QLockFile>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTemporaryFile>

#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <fstream>
#include <future>
#include <iostream>
#include <latch>
#include <mutex>
#include <semaphore>
#include <sqlite3.h>
#include <sstream>
#include <stop_token>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <vector>

namespace {

    std::shared_ptr<ssa::infra::importing::LegacySpreadsheetConverter>
    unavailableLegacyConverter() {
        return std::make_shared<ssa::infra::importing::LegacySpreadsheetConverter>(
            std::filesystem::path{}, nullptr);
    }

    std::filesystem::path createFixture() {
        QTemporaryFile dbFile(QDir::tempPath() + QStringLiteral("/ssa_cpp_fixture_XXXXXX.sqlite"));
        dbFile.setAutoRemove(true);
        REQUIRE(dbFile.open());
        const auto path = std::filesystem::path(dbFile.fileName().toStdString());
        dbFile.close();

        sqlite3* db = nullptr;
        REQUIRE(sqlite3_open(path.string().c_str(), &db) == SQLITE_OK);
        const char* sql = R"SQL(
        CREATE TABLE ssa_table (
            numero_ssa TEXT,
            situacao TEXT,
            derivada_de TEXT,
            localizacao_codigo TEXT,
            descricao_localizacao TEXT,
            equipamento TEXT,
            semana_cadastro INTEGER,
            data_cadastro TEXT,
            descricao_ssa TEXT,
            descricao_execucao TEXT,
            setor_emissor TEXT,
            setor_executor TEXT,
            solicitante TEXT,
            responsavel_programacao TEXT,
            responsavel_execucao TEXT,
            servico_origem TEXT,
            sistema_origem TEXT,
            arquivo_origem TEXT,
            data_planilha TEXT,
            grau_prioridade_emissao TEXT,
            grau_prioridade_planejamento TEXT,
            semana_programada INTEGER,
            semana_executada INTEGER,
            num_reprogramacoes INTEGER,
            total_de_reprogramacoes INTEGER,
            numero_ssa_relacionada_1 TEXT,
            numero_ssa_relacionada_2 TEXT,
            numero_ssa_relacionada_3 TEXT
        );
        INSERT INTO ssa_table VALUES
            ('202500003','APV','202400001','LOC-1','Casa de forca','EQ-A',202501,'2025-01-01','Trocar filtro','Executar troca','SEM','SMM','Ana','Bruno','Caio','SAM','SYS','a.xlsx','2025-01-01','A','B',202502,202503,1,1,NULL,NULL,NULL),
            ('202500002','STE','','LOC-2','Vertedouro','EQ-B',202501,'2025-01-02','Inspecionar bomba','Inspecao','SEM','STE','Bia','Davi','Eva','SAM','SYS','b.xlsx','2025-01-02','C','D',202502,202503,0,0,NULL,NULL,NULL),
            ('202500001','SES','','LOC-3','Patio','EQ-C',202501,'2025-01-03','Limpar painel','Limpeza','OPR','SMM','Ivo','Leo','Mia','SAM','SYS','c.xlsx','2025-01-03','E','F',202502,202503,0,0,NULL,NULL,NULL),
            ('202500000','SCA','','LOC-4','Galeria','EQ-D',202501,'2025-01-04','Cancelar atividade','Cancelada','OPR','SMM','Noa','Lia','Rui','SAM','SYS','d.xlsx','2025-01-04','G','H',202502,202503,0,0,NULL,NULL,NULL);
        UPDATE ssa_table SET numero_ssa_relacionada_1 = '202500001' WHERE numero_ssa = '202500003';
    )SQL";
        char* error = nullptr;
        const int rc = sqlite3_exec(db, sql, nullptr, nullptr, &error);
        if (error != nullptr) {
            sqlite3_free(error);
        }
        REQUIRE(rc == SQLITE_OK);
        sqlite3_close(db);
        dbFile.setAutoRemove(false);
        return path;
    }

    void executeSql(const std::filesystem::path& path, const char* sql) {
        sqlite3* db = nullptr;
        REQUIRE(sqlite3_open(path.string().c_str(), &db) == SQLITE_OK);
        char* error = nullptr;
        const int rc = sqlite3_exec(db, sql, nullptr, nullptr, &error);
        if (error != nullptr) {
            sqlite3_free(error);
        }
        sqlite3_close(db);
        REQUIRE(rc == SQLITE_OK);
    }

    struct SqliteFixture {
        std::filesystem::path path = createFixture();

        SqliteFixture() = default;

        ~SqliteFixture() {
            std::filesystem::remove(path);
        }

        SqliteFixture(const SqliteFixture&) = delete;
        SqliteFixture& operator=(const SqliteFixture&) = delete;
        SqliteFixture(SqliteFixture&&) = delete;
        SqliteFixture& operator=(SqliteFixture&&) = delete;
    };

    struct SqliteRepositoryFixture : SqliteFixture {
        SqliteRepositoryFixture() : repository(path) {}

        ssa::infra::sqlite::SqliteSsaRepository repository;
    };

} // namespace

TEST_CASE("sqlite connection preserves unicode database paths") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());

    const auto databasePath = ssa::qt::toFileSystemPath(
        directory.filePath(QString::fromUtf8("dados-unicode-\xE6\xBC\xA2/ssas.db")));
    std::filesystem::create_directories(databasePath.parent_path());
    {
        ssa::infra::sqlite::SqliteConnection connection(
            databasePath, ssa::infra::sqlite::SqliteOpenMode::ReadWriteCreate);
        REQUIRE(sqlite3_exec(connection.handle(),
                             "CREATE TABLE unicode_probe(value TEXT);"
                             "INSERT INTO unicode_probe VALUES('ok');",
                             nullptr, nullptr, nullptr) == SQLITE_OK);
    }

    ssa::infra::sqlite::SqliteConnection reopened(databasePath);
    ssa::infra::sqlite::SqliteStatement statement(reopened.handle(),
                                                  "SELECT value FROM unicode_probe");
    REQUIRE(statement.step());
    REQUIRE(statement.columnText(0) == "ok");
}

TEST_CASE_METHOD(SqliteRepositoryFixture,
                 "sqlite repository keeps rows with null fields in negated searches") {
    executeSql(path,
               "UPDATE ssa_table SET responsavel_execucao = NULL WHERE numero_ssa = '202500002'");
    ssa::domain::SsaPageRequest request;
    request.pageSize = 10;
    request.excludeScaSesSte = false;

    request.searchText = "!filtro";
    const auto general = repository.page(request);
    REQUIRE(general.totalRows == 3);
    REQUIRE(std::ranges::any_of(
        general.rows, [](const auto& row) { return row.valueOf("numero_ssa") == "202500002"; }));

    request.searchText.clear();
    request.advancedFilters.textFilters = {{"responsavel_execucao", "!Mia"}};
    const auto column = repository.page(request);
    REQUIRE(column.totalRows == 3);
    REQUIRE(std::ranges::any_of(
        column.rows, [](const auto& row) { return row.valueOf("numero_ssa") == "202500002"; }));
}

TEST_CASE_METHOD(SqliteRepositoryFixture, "sqlite repository excludes SCA SES STE when requested") {
    ssa::domain::SsaPageRequest request;
    request.pageSize = 10;
    request.excludeScaSesSte = true;

    const auto page = repository.page(request);

    REQUIRE(page.totalRows == 1);
    REQUIRE(page.rows.size() == 1);
    REQUIRE(page.rows[0].valueOf("numero_ssa") == "202500003");
    REQUIRE(page.rows[0].valueOf("situacao") == "APV");
}

TEST_CASE_METHOD(SqliteRepositoryFixture, "sqlite repository executes every typed text operator") {
    struct OperatorCase final {
        std::string expression;
        std::size_t expectedRows;
    };
    const std::array cases{
        OperatorCase{"filtro", 1},          OperatorCase{"!filtro", 3},
        OperatorCase{"-filtro", 3},         OperatorCase{"^Tro", 1},
        OperatorCase{"!^Tro", 3},           OperatorCase{"$bomba", 1},
        OperatorCase{"!$bomba", 3},         OperatorCase{"=Trocar filtro", 1},
        OperatorCase{"!=filtro", 4},        OperatorCase{"~Tro.ar filtro", 1},
        OperatorCase{"!~Tro.ar filtro", 3},
    };

    for (const auto& operatorCase : cases) {
        ssa::domain::SsaPageRequest request;
        request.pageSize = 10;
        request.columnFilters = {{"descricao_ssa", operatorCase.expression}};

        const auto page = repository.page(request);

        CAPTURE(operatorCase.expression);
        REQUIRE(page.totalRows == operatorCase.expectedRows);
        REQUIRE(page.rows.size() == operatorCase.expectedRows);
    }
}

TEST_CASE_METHOD(SqliteRepositoryFixture,
                 "sqlite repository matches a cell value token on text integer and date columns") {
    // Control list item 17: the table cell menu filters the column by the value it shows.
    executeSql(path, "UPDATE ssa_table SET semana_cadastro = 202510, "
                     "descricao_ssa = 'Bomba, motor \\ \"B\"' WHERE numero_ssa = '202500002'");
    struct CellCase final {
        std::string key;
        std::string shownValue;
    };
    const std::array cases{
        CellCase{"semana_cadastro", "202510"},
        CellCase{"data_cadastro", "02/01/2025"},
        CellCase{"descricao_ssa", R"(Bomba, motor \ "B")"},
    };

    for (const auto& cellCase : cases) {
        CAPTURE(cellCase.key);
        ssa::domain::SsaPageRequest request;
        request.pageSize = 10;
        request.columnFilters = {
            {cellCase.key, ssa::domain::makeTextFilterToken(
                               cellCase.shownValue, ssa::domain::TextFilterOperator::Equals)}};
        const auto equal = repository.page(request);
        REQUIRE(equal.rows.size() == 1);
        CHECK(equal.rows[0].valueOf("numero_ssa") == "202500002");

        request.columnFilters = {
            {cellCase.key, ssa::domain::makeTextFilterToken(
                               cellCase.shownValue, ssa::domain::TextFilterOperator::Different)}};
        const auto different = repository.page(request);
        REQUIRE(different.rows.size() == 3);
        CHECK(std::ranges::none_of(different.rows, [](const auto& row) {
            return row.valueOf("numero_ssa") == "202500002";
        }));
    }
}

TEST_CASE("sqlite backup waits for a source writer within the busy wait") {
    const SqliteFixture fixture;
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto destination = ssa::qt::toFileSystemPath(directory.filePath("snapshot.sqlite"));
    sqlite3* writer = nullptr;
    REQUIRE(sqlite3_open(fixture.path.string().c_str(), &writer) == SQLITE_OK);
    // Another process (the Python app, the sqlite3 CLI) is committing when the copy starts.
    REQUIRE(sqlite3_exec(writer, "BEGIN EXCLUSIVE", nullptr, nullptr, nullptr) == SQLITE_OK);
    std::jthread commitLater([writer] {
        std::this_thread::sleep_for(std::chrono::milliseconds{150});
        sqlite3_exec(writer, "COMMIT", nullptr, nullptr, nullptr);
    });

    const ssa::infra::sqlite::SqliteBackupMessages messages{"copy failed", "backup", "init"};
    REQUIRE_NOTHROW(ssa::infra::sqlite::backupSqliteDatabase(
        fixture.path, destination, {}, std::chrono::milliseconds{3000}, messages));

    commitLater.join();
    sqlite3_close(writer);
    ssa::infra::sqlite::SqliteSsaRepository copy(destination);
    REQUIRE(copy.recordBySsaNumber(ssa::domain::SsaNumber{"202500003"}).has_value());
}

TEST_CASE_METHOD(SqliteRepositoryFixture,
                 "sqlite repository pages carry the relation columns even when hidden") {
    // The details panel builds Origem and Relacionada from the selected grid row.
    ssa::domain::SsaPageRequest request;
    request.pageSize = 10;
    request.visibleColumns = {"numero_ssa", "situacao"};
    request.columnFilters = {{"numero_ssa", "=202500003"}};

    const auto page = repository.page(request);

    REQUIRE(page.rows.size() == 1);
    REQUIRE(page.rows[0].valueOf("derivada_de") == "202400001");
    REQUIRE(page.rows[0].valueOf("numero_ssa_relacionada_1") == "202500001");
}

TEST_CASE_METHOD(SqliteRepositoryFixture,
                 "sqlite repository pages carry the record the details window reads") {
    // Owner 2026-12-28: the details panel shows the whole record of the selected row, whatever
    // columns the table shows.
    executeSql(path,
               "UPDATE ssa_table SET derivada_de = '202500003' WHERE numero_ssa = '202500001';"
               "UPDATE ssa_table SET derivada_de = ' 202500003' WHERE numero_ssa = '202500002'");
    // Before any page the counts of the derived SSAs have no summary table yet.
    const auto early = repository.recordBySsaNumber(ssa::domain::SsaNumber{"202500003"});
    REQUIRE(early.has_value());
    CHECK(early->valueOf("qtd_derivadas") == "2");
    ssa::domain::SsaPageRequest request;
    request.pageSize = 2;
    request.visibleColumns = {"numero_ssa", "situacao"};
    request.excludeScaSesSte = false;
    const auto number = [](const auto& row) { return std::string{row.valueOf("numero_ssa")}; };

    for (const std::string sortKey : {"numero_ssa", "descricao_ssa", "qtd_derivadas"}) {
        CAPTURE(sortKey);
        request.sort = {.columnKey = sortKey, .ascending = false, .statusLast = false};
        std::vector<std::string> numbers;
        for (request.pageIndex = 0; request.pageIndex < 2; ++request.pageIndex) {
            const auto page = repository.page(request);
            REQUIRE(page.rows.size() == 2);
            for (const auto& row : page.rows) {
                numbers.push_back(number(row));
                const auto record =
                    repository.recordBySsaNumber(ssa::domain::SsaNumber{numbers.back()});
                REQUIRE(record.has_value());
                REQUIRE(row.fields().size() == record->fields().size());
                for (const auto& [key, value] : record->fields()) {
                    CAPTURE(key);
                    CHECK(row.valueOf(key) == value);
                }
                CHECK(row.valueOf("qtd_derivadas") == (number(row) == "202500003" ? "2" : "0"));
            }
        }
        const std::vector<std::string> byText{"202500003", "202500001", "202500002", "202500000"};
        const std::vector<std::string> byNumber{"202500003", "202500002", "202500001", "202500000"};
        CHECK(numbers == (sortKey == "descricao_ssa" ? byText : byNumber));
    }
}

TEST_CASE_METHOD(SqliteRepositoryFixture,
                 "sqlite repository matches date column filters against the displayed date") {
    struct DateCase final {
        std::string expression;
        std::size_t expectedRows;
    };
    // The grid shows data_cadastro as dd/mm/yyyy; the stored value stays ISO.
    const std::array cases{
        DateCase{"02/01/2025", 1},  DateCase{"01/2025", 4},    DateCase{"!02/01/2025", 3},
        DateCase{"=02/01/2025", 1}, DateCase{"2025-01-02", 1}, DateCase{"03/01/2025,04/01/2025", 2},
    };

    for (const auto& dateCase : cases) {
        ssa::domain::SsaPageRequest request;
        request.pageSize = 10;
        request.columnFilters = {{"data_cadastro", dateCase.expression}};

        const auto page = repository.page(request);

        CAPTURE(dateCase.expression);
        REQUIRE(page.totalRows == dateCase.expectedRows);
    }
}

TEST_CASE_METHOD(
    SqliteRepositoryFixture,
    "derived count initialization keeps concurrent reads and cancellation responsive") {
    executeSql(path, R"SQL(
        INSERT INTO ssa_table VALUES
            ('202500004','APV','202500002','LOC-5','Tomada dagua','EQ-E',202501,'2025-01-05','Ajustar valvula','Ajuste','SEM','SMM','Ari','Beto','Clio','SAM','SYS','e.xlsx','2025-01-05','I','J',202502,202503,0,0,NULL,NULL,NULL);
    )SQL");

    ssa::domain::SsaPageRequest request;
    request.pageSize = 10;
    request.excludeScaSesSte = false;
    request.columnFilters = {{"numero_ssa", "=202500002"}};
    request.visibleColumns = {"numero_ssa", "qtd_derivadas"};

    ssa::infra::sqlite::SqliteConnection blocker(path,
                                                 ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
    REQUIRE(sqlite3_exec(blocker.handle(), "BEGIN IMMEDIATE", nullptr, nullptr, nullptr) ==
            SQLITE_OK);

    auto writeLockAcquired =
        std::make_shared<ssa::infra::sqlite::SqliteSsaRepository::SynchronizationSemaphore>(0);
    const ssa::infra::sqlite::SqliteSsaRepository::SynchronizationSignals synchronization{
        .derivedCountWriteLockAcquired = writeLockAcquired};
    const ssa::infra::sqlite::SqliteSsaRepository signaledRepository(
        path, ssa::query::SqlQueryBuilder{}, [] { return std::chrono::steady_clock::now(); },
        synchronization);

    auto initializer =
        std::async(std::launch::async, [&] { return signaledRepository.page(request); });
    REQUIRE(writeLockAcquired->try_acquire_for(std::chrono::seconds{1}));

    auto fallback =
        std::async(std::launch::async, [&] { return signaledRepository.page(request); });
    const bool fallbackReady =
        fallback.wait_for(std::chrono::milliseconds{500}) == std::future_status::ready;

    std::stop_source stopSource;
    std::binary_semaphore canceledStarted(0);
    std::binary_semaphore canceledProceed(0);
    auto canceled = std::async(std::launch::async, [&] {
        canceledStarted.release();
        canceledProceed.acquire();
        try {
            static_cast<void>(signaledRepository.page(request, stopSource.get_token()));
            return std::error_code{};
        } catch (const std::system_error& error) {
            return error.code();
        }
    });
    canceledStarted.acquire();
    stopSource.request_stop();
    canceledProceed.release();
    const bool canceledReady =
        canceled.wait_for(std::chrono::milliseconds{500}) == std::future_status::ready;

    const int rollbackResult =
        sqlite3_exec(blocker.handle(), "ROLLBACK", nullptr, nullptr, nullptr);
    const auto initializerPage = initializer.get();
    const auto fallbackPage = fallback.get();
    const auto cancellationError = canceled.get();

    const auto derivedCountForParent = [](const ssa::domain::SsaPageResult& page) {
        const auto parent = std::ranges::find_if(
            page.rows, [](const auto& row) { return row.valueOf("numero_ssa") == "202500002"; });
        REQUIRE(parent != page.rows.end());
        return parent->valueOf("qtd_derivadas");
    };
    REQUIRE(fallbackReady);
    REQUIRE(canceledReady);
    REQUIRE(rollbackResult == SQLITE_OK);
    REQUIRE(derivedCountForParent(initializerPage) == "1");
    REQUIRE(derivedCountForParent(fallbackPage) == "1");
    REQUIRE(cancellationError == std::make_error_code(std::errc::operation_canceled));

    ssa::infra::sqlite::SqliteConnection connection(path);
    ssa::infra::sqlite::SqliteStatement initialized(
        connection.handle(), "SELECT initialized FROM ssa_table_derived_counts_meta");
    REQUIRE(initialized.step());
    REQUIRE(initialized.columnInt64(0) == 1);
}

TEST_CASE_METHOD(SqliteRepositoryFixture,
                 "a ready derived count summary needs no write while another connection reads") {
    // Owner, 2026-11-23: opening the app failed with "database is locked". Each start ran a
    // write transaction of no-op CREATE ... IF NOT EXISTS whose COMMIT waits for every reader.
    executeSql(path, R"SQL(
        INSERT INTO ssa_table VALUES
            ('202500004','APV','202500002','LOC-5','Tomada dagua','EQ-E',202501,'2025-01-05','Ajustar valvula','Ajuste','SEM','SMM','Ari','Beto','Clio','SAM','SYS','e.xlsx','2025-01-05','I','J',202502,202503,0,0,NULL,NULL,NULL);
    )SQL");
    ssa::domain::SsaPageRequest request;
    request.pageSize = 10;
    request.excludeScaSesSte = false;
    request.columnFilters = {{"numero_ssa", "=202500002"}};
    request.visibleColumns = {"numero_ssa", "qtd_derivadas"};
    static_cast<void>(repository.page(request)); // first start creates the summary

    ssa::infra::sqlite::SqliteConnection reader(path, ssa::infra::sqlite::SqliteOpenMode::ReadOnly);
    REQUIRE(sqlite3_exec(reader.handle(), "BEGIN", nullptr, nullptr, nullptr) == SQLITE_OK);
    ssa::infra::sqlite::SqliteStatement held(reader.handle(), "SELECT COUNT(*) FROM ssa_table");
    REQUIRE(held.step()); // the reader now holds its shared lock

    const ssa::infra::sqlite::SqliteSsaRepository nextStart(path);
    const auto page = nextStart.page(request);

    REQUIRE(page.rows.size() == 1);
    REQUIRE(page.rows.front().valueOf("qtd_derivadas") == "1");
    REQUIRE(sqlite3_exec(reader.handle(), "ROLLBACK", nullptr, nullptr, nullptr) == SQLITE_OK);
}

// Lock audit 2026-12-10 (R3): the first page of the first start creates the summary, and a reader
// of the database refused its commit, so the page failed. As in a read-only database, the page
// uses the computed count and a page after the retry delay creates the summary.
TEST_CASE_METHOD(SqliteRepositoryFixture,
                 "the first page uses the computed count while a reader refuses the summary") {
    executeSql(path, R"SQL(
        INSERT INTO ssa_table VALUES
            ('202500004','APV','202500002','LOC-5','Tomada dagua','EQ-E',202501,'2025-01-05','Ajustar valvula','Ajuste','SEM','SMM','Ari','Beto','Clio','SAM','SYS','e.xlsx','2025-01-05','I','J',202502,202503,0,0,NULL,NULL,NULL);
    )SQL");
    ssa::domain::SsaPageRequest request;
    request.pageSize = 10;
    request.excludeScaSesSte = false;
    request.columnFilters = {{"numero_ssa", "=202500002"}};
    request.visibleColumns = {"numero_ssa", "qtd_derivadas"};
    auto now = std::chrono::steady_clock::time_point{};
    const ssa::infra::sqlite::SqliteSsaRepository firstStart(path, ssa::query::SqlQueryBuilder{},
                                                             [&now] { return now; });
    const auto summaryExists = [this] {
        ssa::infra::sqlite::SqliteConnection connection(path);
        ssa::infra::sqlite::SqliteStatement summary(
            connection.handle(), "SELECT COUNT(*) FROM sqlite_schema WHERE type = 'table' "
                                 "AND name = 'ssa_table_derived_counts'");
        REQUIRE(summary.step());
        return summary.columnInt64(0) == 1;
    };
    ssa::infra::sqlite::SqliteConnection reader(path, ssa::infra::sqlite::SqliteOpenMode::ReadOnly);
    REQUIRE(sqlite3_exec(reader.handle(), "BEGIN; SELECT COUNT(*) FROM ssa_table", nullptr, nullptr,
                         nullptr) == SQLITE_OK);

    ssa::domain::SsaPageResult page;
    REQUIRE_NOTHROW(page = firstStart.page(request));
    REQUIRE(sqlite3_exec(reader.handle(), "ROLLBACK", nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(page.rows.size() == 1);
    REQUIRE(page.rows.front().valueOf("qtd_derivadas") == "1");
    REQUIRE_FALSE(summaryExists());

    now += std::chrono::seconds{1};
    const auto later = firstStart.page(request);
    REQUIRE(later.rows.size() == 1);
    REQUIRE(later.rows.front().valueOf("qtd_derivadas") == "1");
    REQUIRE(summaryExists());
}

// Review 2026-12-24: a write protected database was known by the word "readonly" in the text of
// the error, which also carries the path of the file; now by SQLite's result code.
TEST_CASE_METHOD(SqliteRepositoryFixture,
                 "the first page uses the computed count of a write protected database") {
    std::filesystem::permissions(path, std::filesystem::perms::owner_read,
                                 std::filesystem::perm_options::replace);
    const auto writable = qScopeGuard([this] {
        std::filesystem::permissions(path, std::filesystem::perms::owner_all,
                                     std::filesystem::perm_options::replace);
    });
    if (std::ofstream{path, std::ios::app}) {
        SKIP("this user writes to a write protected file");
    }
    ssa::domain::SsaPageRequest request;
    request.pageSize = 10;
    request.excludeScaSesSte = false;
    request.visibleColumns = {"numero_ssa", "qtd_derivadas"};

    ssa::domain::SsaPageResult page;
    REQUIRE_NOTHROW(page = repository.page(request));
    REQUIRE(page.rows.size() == 4);
}

TEST_CASE_METHOD(SqliteRepositoryFixture,
                 "sqlite repository keeps derived count reads readonly while write lock is held") {
    executeSql(path, R"SQL(
        INSERT INTO ssa_table VALUES
            ('202500004','APV','202500002','LOC-5','Tomada dagua','EQ-E',202501,'2025-01-05','Ajustar valvula','Ajuste','SEM','SMM','Ari','Beto','Clio','SAM','SYS','e.xlsx','2025-01-05','I','J',202502,202503,0,0,NULL,NULL,NULL);
    )SQL");
    ssa::domain::SsaPageRequest request;
    request.pageSize = 10;
    request.visibleColumns = {"numero_ssa", "qtd_derivadas"};
    auto now = std::chrono::steady_clock::time_point{};
    ssa::infra::sqlite::SqliteSsaRepository cooldownRepository(path, ssa::query::SqlQueryBuilder{},
                                                               [&now] { return now; });
    const auto derivedCountForParent = [](const ssa::domain::SsaPageResult& page) {
        const auto parent = std::ranges::find_if(
            page.rows, [](const auto& row) { return row.valueOf("numero_ssa") == "202500002"; });
        REQUIRE(parent != page.rows.end());
        return parent->valueOf("qtd_derivadas");
    };
    const auto summaryExists = [this] {
        ssa::infra::sqlite::SqliteConnection connection(path);
        ssa::infra::sqlite::SqliteStatement summary(
            connection.handle(), "SELECT COUNT(*) FROM sqlite_schema WHERE type = 'table' "
                                 "AND name = 'ssa_table_derived_counts'");
        REQUIRE(summary.step());
        return summary.columnInt64(0) == 1;
    };

    {
        const ssa::infra::sqlite::SqliteDatabaseWriteLock heldLock(path);
        REQUIRE(heldLock.acquired());
        const auto page = cooldownRepository.page(request);
        REQUIRE(derivedCountForParent(page) == "1");
        REQUIRE_FALSE(summaryExists());
    }

    const auto sameTimePage = cooldownRepository.page(request);
    REQUIRE(derivedCountForParent(sameTimePage) == "1");
    REQUIRE_FALSE(summaryExists());

    now += std::chrono::milliseconds{999};
    const auto beforeDeadlinePage = cooldownRepository.page(request);
    REQUIRE(derivedCountForParent(beforeDeadlinePage) == "1");
    REQUIRE_FALSE(summaryExists());

    now += std::chrono::milliseconds{1};
    const auto deadlinePage = cooldownRepository.page(request);
    REQUIRE(derivedCountForParent(deadlinePage) == "1");
    REQUIRE(summaryExists());
}

TEST_CASE_METHOD(SqliteRepositoryFixture,
                 "sqlite repository executes the grouped executadas report") {
    executeSql(path, R"SQL(
        INSERT INTO ssa_table VALUES
            ('202500003','STE','','LOC-6','Casa de forca','EQ-F',202501,'2025-01-06','A','A','SEM','SMM','Ana','Bruno','Caio','SAM','SYS','f.xlsx','2025-01-06','A','B',202502,202503,0,0,NULL,NULL,NULL),
            ('202500005','STE','','LOC-7','Casa de forca','EQ-G',202501,'2025-01-07','A','A','SEM','SMM2','Ana','Bruno','Caio','SAM','SYS','g.xlsx','2025-01-07','A','B',202502,202503,0,0,NULL,NULL,NULL),
            ('202500005','STE','','LOC-7','Casa de forca','EQ-G',202503,'2025-01-07','A','A','SEM','SMM2','Ana','Bruno','Caio','SAM','SYS','g-copy.xlsx','2025-01-07','A','B',202502,202503,0,0,NULL,NULL,NULL),
            ('202500006','STE','','LOC-8','Casa de forca','EQ-H',202501,'2025-01-08','A','A','SEM','SMM2','Ana','Bruno','','SAM','SYS','h.xlsx','2025-01-08','A','B',202502,202503,0,0,NULL,NULL,NULL);
    )SQL");

    ssa::domain::SsaPageRequest request;
    request.advancedFilters.executionWeekStart = 202503;
    request.advancedFilters.executionWeekEnd = 202503;

    const auto bySector = repository.executadasReport(request, false);
    const auto sector = std::ranges::find_if(bySector, [](const auto& row) {
        return row.group == "SMM" && row.week == "202503" && row.person == "Caio";
    });
    REQUIRE(sector != bySector.end());
    REQUIRE(sector->count == 1);

    const auto byDivision = repository.executadasReport(request, true);
    const auto division = std::ranges::find_if(byDivision, [](const auto& row) {
        return row.group == "SMM" && row.week == "202503" && row.person == "Caio";
    });
    REQUIRE(division != byDivision.end());
    REQUIRE(division->count == 2);

    const auto emptyPerson = std::ranges::find_if(byDivision, [](const auto& row) {
        return row.group == "SMM" && row.week == "202503" && row.person == "-";
    });
    REQUIRE(emptyPerson != byDivision.end());
    REQUIRE(emptyPerson->count == 1);

    request.quickSector = "SMM2";
    request.columnFilters["responsavel_execucao"] = "=Caio";
    request.advancedFilters.textFilters["descricao_ssa"] = "=A";
    const auto filtered = repository.executadasReport(request, true);
    REQUIRE(filtered.size() == 1);
    CHECK(filtered.front().group == "SMM");
    CHECK(filtered.front().week == "202503");
    CHECK(filtered.front().person == "Caio");
    CHECK(filtered.front().count == 1);

    // The report defines executed as STE/SES itself: the grid's status filters ("Baixar",
    // "Excluir SCA, SES, STE", a situacao column filter) would only empty it.
    request.excludeScaSesSte = true;
    request.columnFilters["situacao"] = "=APV";
    request.advancedFilters.textFilters["situacao"] = "!SAD,!SCA,!SES,!STE";
    // A saved execution year (no UI control left) must not filter raw semana_executada.
    request.advancedFilters.executionYear = 2024;
    const auto withStatusFilters = repository.executadasReport(request, true);
    REQUIRE(withStatusFilters.size() == 1);
    CHECK(withStatusFilters.front().group == "SMM");
    CHECK(withStatusFilters.front().person == "Caio");
    CHECK(withStatusFilters.front().count == 1);
}

TEST_CASE_METHOD(SqliteRepositoryFixture,
                 "sqlite repository executadas report ignores the closed derived half of Baixar") {
    executeSql(path, R"SQL(
        INSERT INTO ssa_table VALUES
            ('202500003','STE','','LOC-6','Casa de forca','EQ-F',202501,'2025-01-06','A','A','SEM','SMM','Ana','Bruno','Caio','SAM','SYS','f.xlsx','2025-01-06','A','B',202502,202503,0,0,NULL,NULL,NULL);
    )SQL");
    ssa::domain::SsaPageRequest request;
    request.advancedFilters.executionWeekStart = 202503;
    request.advancedFilters.executionWeekEnd = 202503;
    // What the "Baixar" macro writes: status filter plus "derivadas encerradas".
    request.advancedFilters.textFilters["situacao"] = "!SCA,!SCC,!SES,!STE";
    request.advancedFilters.derivationMode = ssa::domain::DerivationFilterMode::ClosedDerived;

    const auto caioInSmm = [](const auto& rows) {
        return std::ranges::find_if(rows, [](const auto& row) {
            return row.group == "SMM" && row.week == "202503" && row.person == "Caio";
        });
    };
    const auto rows = repository.executadasReport(request, false);
    const auto found = caioInSmm(rows);
    REQUIRE(found != rows.end());
    CHECK(found->count == 1);

    // Other derivation choices still narrow the report: 202500003 is not a derived SSA.
    request.advancedFilters.derivationMode = ssa::domain::DerivationFilterMode::DerivedOnly;
    const auto derivedOnly = repository.executadasReport(request, false);
    CHECK(caioInSmm(derivedOnly) == derivedOnly.end());
}

TEST_CASE_METHOD(SqliteRepositoryFixture,
                 "sqlite repository filters parents with derived and with closed derived ssas") {
    // 202500000 is the parent of 202500002 (STE) and 202500001 (lowercase scc): all closed.
    // 202500002 is the parent of 202500003 (APV): not all closed.
    executeSql(path,
               "UPDATE ssa_table SET derivada_de = ' 202500000' "
               "WHERE numero_ssa IN ('202500002', '202500001');"
               "UPDATE ssa_table SET situacao = 'scc' WHERE numero_ssa = '202500001';"
               "UPDATE ssa_table SET derivada_de = '202500002' WHERE numero_ssa = '202500003';");
    ssa::domain::SsaPageRequest request;
    request.pageSize = 10;
    request.excludeScaSesSte = false;
    request.sort = {.columnKey = "numero_ssa", .ascending = true, .statusLast = false};

    request.advancedFilters.derivationMode = ssa::domain::DerivationFilterMode::HasDerived;
    const auto has = repository.page(request);
    REQUIRE(has.totalRows == 2);
    REQUIRE(has.rows[0].valueOf("numero_ssa") == "202500000");
    REQUIRE(has.rows[1].valueOf("numero_ssa") == "202500002");

    request.advancedFilters.derivationMode = ssa::domain::DerivationFilterMode::ClosedDerived;
    const auto closed = repository.page(request);
    REQUIRE(closed.totalRows == 1);
    REQUIRE(closed.rows[0].valueOf("numero_ssa") == "202500000");
    REQUIRE(repository.count(request) == 1);
}

TEST_CASE_METHOD(SqliteRepositoryFixture,
                 "sqlite repository sorts filters and lists values the way the grid shows them") {
    // 202500001 and 202500000 derive from 202500002; 202500001 was reprogrammed three times,
    // planned for week 10 and executed in week 30. Every other row keeps weeks 02 and 03.
    executeSql(path, "UPDATE ssa_table SET derivada_de = '202500002' "
                     "WHERE numero_ssa IN ('202500001', '202500000');"
                     "UPDATE ssa_table SET num_reprogramacoes = 3, semana_programada = 202510, "
                     "semana_executada = 202530 WHERE numero_ssa = '202500001';");
    using Values = std::vector<std::string>;
    const auto numbers = [this](const ssa::domain::SsaPageRequest& pageRequest) {
        Values result;
        for (const auto& row : repository.page(pageRequest).rows) {
            result.emplace_back(row.valueOf("numero_ssa"));
        }
        return result;
    };
    ssa::domain::SsaPageRequest request;
    request.pageSize = 10;

    // Owner 2026-11-24: the closed SSAs (STE, SES, SCA, SCC) go last, as in the Python GUI.
    SECTION("sorting puts the closed SSAs last only behind the SSA number") {
        REQUIRE(numbers(request) == Values{"202500003", "202500002", "202500001", "202500000"});
        request.sort = {.columnKey = "numero_ssa", .ascending = true, .statusLast = true};
        REQUIRE(numbers(request) == Values{"202500003", "202500000", "202500001", "202500002"});
        request.sort = {.columnKey = "situacao", .ascending = true, .statusLast = false};
        REQUIRE(numbers(request) == Values{"202500003", "202500000", "202500001", "202500002"});
        request.sort.ascending = false;
        REQUIRE(numbers(request) == Values{"202500002", "202500001", "202500000", "202500003"});
        request.sort = {.columnKey = "qtd_derivadas", .ascending = false, .statusLast = false};
        request.visibleColumns = {"numero_ssa", "qtd_derivadas"};
        const auto page = repository.page(request);
        REQUIRE(page.rows[0].valueOf("numero_ssa") == "202500002");
        REQUIRE(page.rows[0].valueOf("qtd_derivadas") == "2");
        const auto children = repository.derivadasDiretas(ssa::domain::SsaNumber{"202500002"});
        REQUIRE(children.size() == 2);
        REQUIRE(children[0].number == "202500000");
        REQUIRE(children[0].situacao == "SCA");
        REQUIRE(children[1].number == "202500001");
    }
    SECTION("week, derivation and reprogramming filters narrow the rows together") {
        request.advancedFilters.weekColumnKey = "semana_programada";
        request.advancedFilters.year = 2025;
        request.advancedFilters.week = 2;
        REQUIRE(repository.count(request) == 3);
        request.advancedFilters.derivationMode = ssa::domain::DerivationFilterMode::DerivedOnly;
        REQUIRE(numbers(request) == Values{"202500003", "202500000"});
        request.advancedFilters.onlyReprogrammed = true;
        REQUIRE(numbers(request) == Values{"202500003"});
    }
    SECTION("ranges, reprogramming counts and two filters on one column") {
        request.advancedFilters.executionWeekStart = 202504;
        request.advancedFilters.executionWeekEnd = 202530;
        REQUIRE(numbers(request) == Values{"202500001"});
        request.advancedFilters = {};
        request.advancedFilters.reprogrammingValues = {1, 3};
        request.advancedFilters.reprogrammingComparison =
            ssa::domain::NumericComparisonMode::Equals;
        REQUIRE(numbers(request) == Values{"202500003", "202500001"});
        request.advancedFilters.reprogrammingValues = {2};
        request.advancedFilters.reprogrammingComparison =
            ssa::domain::NumericComparisonMode::GreaterOrEqual;
        REQUIRE(numbers(request) == Values{"202500001"});
        request.advancedFilters = {};
        request.columnFilters = {{"situacao", "!SCA"}};
        request.advancedFilters.textFilters = {{"situacao", "!STE"}};
        REQUIRE(numbers(request) == Values{"202500003", "202500001"});
    }
    SECTION("value lists put the priority sectors first and numbers in numeric order") {
        executeSql(path, "UPDATE ssa_table SET responsavel_execucao = '  IEE1 - Caio ' "
                         "WHERE numero_ssa = '202500003';"
                         "UPDATE ssa_table SET responsavel_execucao = 'IEE3 - Eva' "
                         "WHERE numero_ssa = '202500002';"
                         "UPDATE ssa_table SET responsavel_execucao = 'Abel', "
                         "num_reprogramacoes = 10 WHERE numero_ssa = '202500000';");
        ssa::domain::DistinctValuesRequest people;
        people.columnKey = "responsavel_execucao";
        REQUIRE(repository.distinctValues(people) ==
                Values{"IEE3 - Eva", "IEE1 - Caio", "Abel", "Mia"});
        people.limit = 2;
        REQUIRE(repository.distinctValues(people) == Values{"IEE3 - Eva", "IEE1 - Caio"});
        REQUIRE(repository.maxValueLength("responsavel_execucao") == 11);
        ssa::domain::DistinctValuesRequest counts;
        counts.columnKey = "num_reprogramacoes";
        REQUIRE(repository.distinctValues(counts) == Values{"0", "1", "3", "10"});
        ssa::domain::DistinctValuesRequest statuses;
        statuses.columnKey = "situacao";
        statuses.columnFilters = {{"setor_executor", "!^STE"}};
        REQUIRE(repository.distinctValues(statuses) == Values{"APV", "SCA", "SES"});
        statuses.filter.advanced.textFilters = {{"responsavel_execucao", "=Mia"}};
        REQUIRE(repository.distinctValues(statuses) == Values{"SES"});
    }
}

TEST_CASE_METHOD(SqliteRepositoryFixture,
                 "sqlite repository sorts empty values last, numbers kept as text by value and "
                 "equal values by SSA number") {
    // Owner 2026-12-17: ascending "Reprogramacoes" showed the empty rows first and "Horas
    // Programadas" (kept as the SAM text) put 99.5 before 160.
    executeSql(path, "ALTER TABLE ssa_table ADD COLUMN total_horas_programadas TEXT;"
                     "UPDATE ssa_table SET num_reprogramacoes = NULL;"
                     "UPDATE ssa_table SET num_reprogramacoes = 2, total_horas_programadas = '160' "
                     "WHERE numero_ssa = '202500001';"
                     "UPDATE ssa_table SET num_reprogramacoes = 2, "
                     "total_horas_programadas = '99.5' WHERE numero_ssa = '202500003';"
                     "UPDATE ssa_table SET num_reprogramacoes = 1, total_horas_programadas = '8' "
                     "WHERE numero_ssa = '202500002';");
    using Values = std::vector<std::string>;
    ssa::domain::SsaPageRequest request;
    request.pageSize = 10;
    const auto numbers = [&] {
        Values result;
        for (const auto& row : repository.page(request).rows) {
            result.emplace_back(row.valueOf("numero_ssa"));
        }
        return result;
    };
    request.sort = {.columnKey = "num_reprogramacoes", .ascending = true, .statusLast = false};
    CHECK(numbers() == Values{"202500002", "202500001", "202500003", "202500000"});
    request.sort.ascending = false;
    CHECK(numbers() == Values{"202500003", "202500001", "202500002", "202500000"});
    request.sort = {
        .columnKey = "total_horas_programadas", .ascending = false, .statusLast = false};
    CHECK(numbers() == Values{"202500001", "202500003", "202500002", "202500000"});
    request.sort.ascending = true;
    CHECK(numbers() == Values{"202500002", "202500003", "202500001", "202500000"});
    ssa::domain::DistinctValuesRequest hours;
    hours.columnKey = "total_horas_programadas";
    CHECK(repository.distinctValues(hours) == Values{"8", "99.5", "160"});

    // P197: durations kept as the SAM text sort by their minutes, in both formats; a text that
    // is not a duration ("Fora de Prazo") goes with the empty ones.
    executeSql(path, "ALTER TABLE ssa_table ADD COLUMN tempo_excedido TEXT;"
                     "UPDATE ssa_table SET tempo_excedido = 'P1M' WHERE numero_ssa = '202500001';"
                     "UPDATE ssa_table SET tempo_excedido = '6d 2h : 5mi' "
                     "WHERE numero_ssa = '202500003';"
                     "UPDATE ssa_table SET tempo_excedido = 'P25DT1H9M' "
                     "WHERE numero_ssa = '202500002';"
                     "UPDATE ssa_table SET tempo_excedido = 'Fora de Prazo' "
                     "WHERE numero_ssa = '202500000';");
    request.sort = {.columnKey = "tempo_excedido", .ascending = true, .statusLast = false};
    CHECK(numbers() == Values{"202500003", "202500002", "202500001", "202500000"});
    request.sort.ascending = false;
    CHECK(numbers() == Values{"202500001", "202500002", "202500003", "202500000"});
    // Review 2026-12-28: the value list of the filters kept the order of the texts.
    ssa::domain::DistinctValuesRequest durations;
    durations.columnKey = "tempo_excedido";
    CHECK(repository.distinctValues(durations) ==
          Values{"6d 2h : 5mi", "P25DT1H9M", "P1M", "Fora de Prazo"});
}

// Owner 2026-12-17 (P195, "1. b"): the pending action of each SSA, read from the row (contract
// sam-ssa-analytics.md 4.2, 7, 9.7 and P196), shown, filtered, sorted and listed like a column.
TEST_CASE_METHOD(SqliteRepositoryFixture,
                 "sqlite repository reads the pending action of each SSA from its row") {
    executeSql(path, "ALTER TABLE ssa_table ADD COLUMN situacao_de_desvio TEXT;"
                     "ALTER TABLE ssa_table ADD COLUMN situacao_da_parcial TEXT;"
                     "ALTER TABLE ssa_table ADD COLUMN status_execucao_prazo TEXT;"
                     "ALTER TABLE ssa_table ADD COLUMN data_limite TEXT;"
                     "INSERT INTO ssa_table(numero_ssa, situacao, situacao_de_desvio, "
                     "situacao_da_parcial, status_execucao_prazo, data_limite) VALUES "
                     "('202600001', 'ADI', NULL, NULL, NULL, NULL),"
                     "('202600002', ' apl ', NULL, NULL, NULL, NULL),"
                     "('202600003', 'APG', NULL, NULL, NULL, NULL),"
                     "('202600004', 'AMP', '(AMP)', 'AMP', NULL, NULL),"
                     "('202600005', 'AAT', NULL, 'AAT', NULL, NULL),"
                     "('202600006', 'AAT', NULL, NULL, NULL, NULL),"
                     "('202600007', 'SRP', NULL, NULL, NULL, NULL),"
                     "('202600008', 'SPG', NULL, NULL, 'Dentro do Prazo', '2020-01-01 10:00:00'),"
                     "('202600009', 'SPG', NULL, NULL, 'Fora de Prazo', '2099-01-01 10:00:00'),"
                     "('202600010', 'SPG', NULL, NULL, 'Dentro do Prazo', '2099-01-01 10:00:00'),"
                     "('202600011', 'SPG', NULL, NULL, 'N\xC3\xA3o Aplica', '2020-01-01 10:00:00'),"
                     "('202600012', 'SAD', NULL, NULL, NULL, NULL),"
                     "('202600013', 'SCS', NULL, NULL, NULL, NULL),"
                     "('202600014', 'STE', NULL, NULL, NULL, NULL);");
    using Values = std::vector<std::string>;
    ssa::domain::SsaPageRequest request;
    request.pageSize = 30;
    request.visibleColumns = {"numero_ssa", "acao_pendente"};
    request.columnFilters = {{"numero_ssa", "^2026"}};
    request.sort = {.columnKey = "numero_ssa", .ascending = true, .statusLast = false};
    const auto actions = [&] {
        Values result;
        for (const auto& row : repository.page(request).rows) {
            result.emplace_back(row.valueOf("acao_pendente"));
        }
        return result;
    };
    // 004 has both marks: deviation wins. 006 has neither. 010 is on time; 011 does not apply.
    CHECK(actions() == Values{"Aprova\xC3\xA7\xC3\xA3o da emiss\xC3\xA3o", "Planejamento",
                              "Programa\xC3\xA7\xC3\xA3o", "Desvio de programa\xC3\xA7\xC3\xA3o",
                              "Execu\xC3\xA7\xC3\xA3o parcial", "", "Reprograma\xC3\xA7\xC3\xA3o",
                              "Execu\xC3\xA7\xC3\xA3o atrasada", "Execu\xC3\xA7\xC3\xA3o atrasada",
                              "", "", "Aprova\xC3\xA7\xC3\xA3o da execu\xC3\xA7\xC3\xA3o",
                              "Cancelamento", ""});

    request.columnFilters["acao_pendente"] = "=Execu\xC3\xA7\xC3\xA3o atrasada";
    CHECK(repository.count(request) == 2);
    request.columnFilters.erase("acao_pendente");

    // Sorted by it: the empty ones last, also in ascending order.
    request.sort = {.columnKey = "acao_pendente", .ascending = true, .statusLast = false};
    const auto sorted = actions();
    REQUIRE(sorted.size() == 14);
    CHECK(sorted.front() == "Aprova\xC3\xA7\xC3\xA3o da emiss\xC3\xA3o");
    CHECK(sorted[9].empty() == false);
    CHECK(sorted[10].empty());

    ssa::domain::DistinctValuesRequest values;
    values.columnKey = "acao_pendente";
    CHECK(repository.distinctValues(values).size() == ssa::domain::kPendingActionCategories.size());
}

TEST_CASE_METHOD(SqliteRepositoryFixture,
                 "sqlite repository ignores the case of accented letters as Python casefold") {
    executeSql(path, "UPDATE ssa_table SET descricao_ssa = 'manuten\xC3\xA7\xC3\xA3o preventiva' "
                     "WHERE numero_ssa = '202500003';");
    ssa::domain::SsaPageRequest request;
    request.pageSize = 10;
    request.excludeScaSesSte = false;

    SECTION("general search") {
        request.searchText = "MANUTEN\xC3\x87\xC3\x83O";
        REQUIRE(repository.page(request).totalRows == 1);
    }
    SECTION("column contains and exact filters") {
        request.columnFilters = {{"descricao_ssa", "MANUTEN\xC3\x87\xC3\x83O"}};
        REQUIRE(repository.page(request).totalRows == 1);
        request.columnFilters = {{"descricao_ssa", "=MANUTEN\xC3\x87\xC3\x83O PREVENTIVA"}};
        REQUIRE(repository.page(request).totalRows == 1);
    }
    SECTION("negation keeps the other rows") {
        request.searchText = "!MANUTEN\xC3\x87\xC3\x83O";
        REQUIRE(repository.page(request).totalRows == 3);
    }
}

// A term letter whose case folding is ASCII (U+017F, the long s, folds to "s"): ssa_fold returns
// an ASCII value of the column as it is, so the exact filter itself ignores its ASCII case.
TEST_CASE_METHOD(SqliteRepositoryFixture,
                 "sqlite repository exact filter ignores ASCII case when the term folds to ASCII") {
    executeSql(path,
               "UPDATE ssa_table SET descricao_ssa = 'MASSA' WHERE numero_ssa = '202500003';"
               "UPDATE ssa_table SET descricao_ssa = 'massa' WHERE numero_ssa = '202500002';");
    ssa::domain::SsaPageRequest request;
    request.pageSize = 10;
    request.excludeScaSesSte = false;
    request.columnFilters = {{"descricao_ssa", "=ma\xC5\xBF"
                                               "sa"}};
    REQUIRE(repository.page(request).totalRows == 2);
}

TEST_CASE_METHOD(SqliteRepositoryFixture,
                 "sqlite repository interrupts a running query after stop") {
    executeSql(path, R"SQL(
        CREATE TABLE slow_query_control (max_value INTEGER NOT NULL);
        INSERT INTO slow_query_control VALUES (100000000);
        CREATE VIEW slow_ssa_table AS
        WITH RECURSIVE counter(value) AS (
            VALUES(1)
            UNION ALL
            SELECT value + 1 FROM counter
            WHERE value < (SELECT max_value FROM slow_query_control)
        )
        SELECT value AS numero_ssa FROM counter;
    )SQL");
    auto progressEntered =
        std::make_shared<ssa::infra::sqlite::SqliteSsaRepository::SynchronizationSemaphore>(0);
    const ssa::infra::sqlite::SqliteSsaRepository::SynchronizationSignals synchronization{
        .progressEntered = progressEntered};
    const ssa::infra::sqlite::SqliteSsaRepository slowRepository(
        path, ssa::query::SqlQueryBuilder{"slow_ssa_table"},
        [] { return std::chrono::steady_clock::now(); }, synchronization);
    ssa::domain::SsaPageRequest request;
    request.excludeScaSesSte = false;
    std::stop_source stopSource;

    auto query = std::async(std::launch::async, [&] {
        try {
            static_cast<void>(slowRepository.page(request, stopSource.get_token()));
            return std::error_code{};
        } catch (const std::system_error& error) {
            return error.code();
        }
    });
    REQUIRE(progressEntered->try_acquire_for(std::chrono::seconds{1}));

    stopSource.request_stop();

    REQUIRE(query.wait_for(std::chrono::seconds{2}) == std::future_status::ready);
    REQUIRE(query.get() == std::make_error_code(std::errc::operation_canceled));

    executeSql(path, "UPDATE slow_query_control SET max_value = 1;");
    REQUIRE(slowRepository.count(request) == 1);

    executeSql(path, "UPDATE slow_query_control SET max_value = 100000000;");
    std::stop_source readStopSource;
    auto read = std::async(std::launch::async, [&] {
        try {
            static_cast<void>(slowRepository.readAll(
                request, [](const ssa::domain::SsaRecord&) { return std::nullopt; },
                readStopSource.get_token()));
            return std::error_code{};
        } catch (const std::system_error& error) {
            return error.code();
        }
    });
    REQUIRE(progressEntered->try_acquire_for(std::chrono::seconds{1}));

    readStopSource.request_stop();

    REQUIRE(read.wait_for(std::chrono::seconds{2}) == std::future_status::ready);
    REQUIRE(read.get() == std::make_error_code(std::errc::operation_canceled));

    executeSql(path, "UPDATE slow_query_control SET max_value = 1;");
    REQUIRE(slowRepository.count(request) == 1);
}

TEST_CASE_METHOD(SqliteRepositoryFixture,
                 "sqlite busy wait restarts for each lock instead of expiring with the session") {
    ssa::infra::sqlite::SqliteConnection waiting(path,
                                                 ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
    // 1 s budget, 100 ms lock: the 900 ms margin absorbs slow macOS runner scheduling (a 300 ms
    // budget failed there twice).
    ssa::infra::sqlite::SqliteBusyHandler busy(waiting.handle(), std::stop_token{},
                                               std::chrono::milliseconds{1000});
    // A long import: the session outlives its busy budget before it meets the first lock.
    std::this_thread::sleep_for(std::chrono::milliseconds{1200});
    ssa::infra::sqlite::SqliteConnection blocker(path,
                                                 ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
    REQUIRE(sqlite3_exec(blocker.handle(), "BEGIN EXCLUSIVE", nullptr, nullptr, nullptr) ==
            SQLITE_OK);
    auto release = std::async(std::launch::async, [&blocker] {
        std::this_thread::sleep_for(std::chrono::milliseconds{100});
        return sqlite3_exec(blocker.handle(), "ROLLBACK", nullptr, nullptr, nullptr);
    });

    // The lock goes away within this wait's own 1 s, so the statement must succeed.
    const auto rc =
        sqlite3_exec(waiting.handle(), "SELECT COUNT(*) FROM ssa_table", nullptr, nullptr, nullptr);

    REQUIRE(release.get() == SQLITE_OK);
    REQUIRE(rc == SQLITE_OK);
}

// Owner 2026-12-16 (P180 (b)): while an import writes the database, a page of the main window
// waits for the write to end instead of failing after the default busy wait (it failed after 3 s
// with "Falha ao acessar o banco de dados" during the 69 s write of a 37-file import).
TEST_CASE_METHOD(SqliteRepositoryFixture,
                 "a page waits past the default busy wait while a writer holds the database") {
    ssa::infra::sqlite::SqliteConnection writer(path,
                                                ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
    REQUIRE(sqlite3_exec(writer.handle(), "BEGIN EXCLUSIVE", nullptr, nullptr, nullptr) ==
            SQLITE_OK);
    auto release = std::async(std::launch::async, [&writer] {
        std::this_thread::sleep_for(ssa::infra::sqlite::kDefaultBusyWait +
                                    std::chrono::milliseconds{500});
        return sqlite3_exec(writer.handle(), "ROLLBACK", nullptr, nullptr, nullptr);
    });
    ssa::domain::SsaPageRequest request;
    request.pageSize = 10;
    request.columnFilters = {{"numero_ssa", "=202500003"}};

    const auto page = repository.page(request);

    REQUIRE(release.get() == SQLITE_OK);
    REQUIRE(page.rows.size() == 1);
}

TEST_CASE("sqlite maintenance stops promptly while locked and remains reusable") {
    const SqliteFixture fixture;
    ssa::infra::sqlite::SqliteConnection blocker(fixture.path,
                                                 ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
    REQUIRE(sqlite3_exec(blocker.handle(), "BEGIN EXCLUSIVE", nullptr, nullptr, nullptr) ==
            SQLITE_OK);
    ssa::infra::sqlite::SqliteMaintenancePort maintenance(fixture.path);
    std::stop_source stopSource;
    auto operation = std::async(std::launch::async,
                                [&] { return maintenance.resetDatabase(stopSource.get_token()); });

    REQUIRE(operation.wait_for(std::chrono::milliseconds{50}) == std::future_status::timeout);
    stopSource.request_stop();
    REQUIRE(operation.wait_for(std::chrono::milliseconds{500}) == std::future_status::ready);
    REQUIRE(operation.get().status == ssa::ports::WorkflowStatus::Canceled);
    REQUIRE(sqlite3_exec(blocker.handle(), "ROLLBACK", nullptr, nullptr, nullptr) == SQLITE_OK);

    const ssa::infra::sqlite::SqliteSsaRepository repository(fixture.path);
    REQUIRE(repository.count({}) == 4);
    REQUIRE(maintenance.resetDatabase().status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(repository.count({}) == 0);
}

// Lock review 2026-12-17 (P2-1): a writer the user started waits for another writer of the
// program (the analytics preparation at start) instead of failing at once.
TEST_CASE("sqlite maintenance waits for a database write lock released in a moment") {
    const SqliteFixture fixture;
    auto heldLock = std::make_unique<ssa::infra::sqlite::SqliteDatabaseWriteLock>(fixture.path);
    REQUIRE(heldLock->acquired());
    std::thread holder([&heldLock] {
        std::this_thread::sleep_for(std::chrono::milliseconds{300});
        heldLock.reset();
    });
    ssa::infra::sqlite::SqliteMaintenancePort maintenance(fixture.path);

    const auto result = maintenance.resetDatabase();
    holder.join();

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(ssa::infra::sqlite::SqliteSsaRepository(fixture.path).count({}) == 0);
}

TEST_CASE("sqlite maintenance cancel ends the wait for a held database write lock") {
    const SqliteFixture fixture;
    const ssa::infra::sqlite::SqliteDatabaseWriteLock heldLock(fixture.path);
    REQUIRE(heldLock.acquired());
    ssa::infra::sqlite::SqliteMaintenancePort maintenance(fixture.path);
    std::stop_source stopSource;
    auto operation = std::async(std::launch::async,
                                [&] { return maintenance.resetDatabase(stopSource.get_token()); });

    REQUIRE(operation.wait_for(std::chrono::milliseconds{50}) == std::future_status::timeout);
    stopSource.request_stop();
    REQUIRE(operation.wait_for(std::chrono::milliseconds{500}) == std::future_status::ready);
    REQUIRE(operation.get().status == ssa::ports::WorkflowStatus::Canceled);
    REQUIRE(ssa::infra::sqlite::SqliteSsaRepository(fixture.path).count({}) == 4);
}

// Review 2026-12-24: SQLite rolls back by itself a DELETE that the cancel interrupted; the rollback
// after it failed, and the canceled reset was reported as a failed one.
TEST_CASE("sqlite maintenance canceled in the middle of its write is canceled, not failed") {
    const SqliteFixture fixture;
    // Each deleted row writes a mark and counts to a billion: only the cancel ends this DELETE.
    executeSql(fixture.path, R"SQL(
        CREATE TABLE counted(total INTEGER);
        CREATE TRIGGER slow_delete BEFORE DELETE ON ssa_table BEGIN
            INSERT INTO counted VALUES (0);
            INSERT INTO counted
            WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i + 1 FROM n WHERE i < 1000000000)
            SELECT COUNT(*) FROM n;
        END;
    )SQL");
    ssa::infra::sqlite::SqliteMaintenancePort maintenance(fixture.path);
    std::stop_source stopSource;
    auto operation = std::async(std::launch::async,
                                [&] { return maintenance.resetDatabase(stopSource.get_token()); });

    // The first row written creates the rollback journal: the DELETE runs, on a slow computer too.
    const std::filesystem::path journal{fixture.path.string() + "-journal"};
    while (!std::filesystem::exists(journal) &&
           operation.wait_for(std::chrono::milliseconds{1}) == std::future_status::timeout) {
    }
    stopSource.request_stop();
    const auto result = operation.get();

    INFO(result.diagnostic);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Canceled);
    REQUIRE(ssa::infra::sqlite::SqliteSsaRepository(fixture.path).count({}) == 4);
}

// Review of PR #22: with another writer holding the lock, the wait ends at its deadline
// instead of running on.
TEST_CASE("database write lock gives up at the end of its wait while another writer holds it") {
    constexpr std::chrono::milliseconds kShortWait{200};
    const SqliteFixture fixture;
    const ssa::infra::sqlite::SqliteDatabaseWriteLock heldLock(fixture.path);
    REQUIRE(heldLock.acquired());
    const auto started = std::chrono::steady_clock::now();

    const ssa::infra::sqlite::SqliteDatabaseWriteLock lock(fixture.path, kShortWait);
    const auto waited = std::chrono::steady_clock::now() - started;

    REQUIRE_FALSE(lock.acquired());
    REQUIRE(lock.error() == QLockFile::LockFailedError);
    REQUIRE(waited >= kShortWait);
    REQUIRE(waited < ssa::infra::sqlite::kWriterLockWait);
}

// Review of PR #22: the maintenance that waited the whole kWriterLockWait fails, says why
// and leaves the database as it was.
TEST_CASE("sqlite maintenance fails and keeps the database when the write lock stays held") {
    const SqliteFixture fixture;
    const ssa::infra::sqlite::SqliteDatabaseWriteLock heldLock(fixture.path);
    REQUIRE(heldLock.acquired());
    ssa::infra::sqlite::SqliteMaintenancePort maintenance(fixture.path);
    const auto started = std::chrono::steady_clock::now();

    const auto result = maintenance.resetDatabase();

    REQUIRE(std::chrono::steady_clock::now() - started >= ssa::infra::sqlite::kWriterLockWait);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(result.diagnostic == "sqlite database write lock is held by another process");
    REQUIRE(ssa::infra::sqlite::SqliteSsaRepository(fixture.path).count({}) == 4);
    // Review 2026-12-24: the code and the owner process, which the screen turns into its text.
    REQUIRE(result.message ==
            ssa::ports::lock_failure::message(ssa::ports::lock_failure::kDatabaseWriteLock,
                                              QCoreApplication::applicationPid()));
}

// Lock review 2026-12-17 (P3-1): a crash leaves the lock file behind; the next writer takes it
// over because its owner process is gone (stale lock time 0: Qt checks the process id).
TEST_CASE("database write lock takes over the lock of a process that died") {
    const SqliteFixture fixture;
    const auto lockPath = ssa::qt::toQString(
        ssa::infra::sqlite::SqliteDatabaseWriteLock::pathForDatabase(fixture.path));
    QByteArray content;
    {
        QLockFile genuine(lockPath);
        REQUIRE(genuine.tryLock());
        QFile written(lockPath);
        REQUIRE(written.open(QIODevice::ReadOnly));
        content = written.readAll();
    }
    // A genuine record of this host and boot whose owner process id does not exist.
    content.replace(0, content.indexOf('\n'), "2147483644");
    {
        QFile crashed(lockPath);
        REQUIRE(crashed.open(QIODevice::WriteOnly));
        REQUIRE(crashed.write(content) == content.size());
    }

    const ssa::infra::sqlite::SqliteDatabaseWriteLock lock(fixture.path);

    REQUIRE(lock.acquired());
}

TEST_CASE("sqlite reset clears every SSA table and keeps the history only when asked") {
    // Owner 2026-11-11: the reset is total by default (supersedes P105, which kept derivadas);
    // --keep-history keeps the previous reset that empties only ssa_table and analytics.
    const SqliteFixture fixture;
    executeSql(fixture.path, R"SQL(
        CREATE TABLE ssa_event_records(numero_ssa TEXT);
        INSERT INTO ssa_event_records VALUES('202600001');
        CREATE TABLE ssa_derivada_source(numero_ssa TEXT);
        INSERT INTO ssa_derivada_source VALUES('202600001');
        CREATE TABLE ssa_import_link(id INTEGER PRIMARY KEY, generation TEXT NOT NULL);
        INSERT INTO ssa_import_link VALUES(1, 'g1');
        CREATE TABLE unrelated_table(value TEXT);
        INSERT INTO unrelated_table VALUES('kept');
    )SQL");
    const auto rows = [&fixture](const char* table) {
        ssa::infra::sqlite::SqliteConnection connection(fixture.path);
        ssa::infra::sqlite::SqliteStatement count(connection.handle(),
                                                  std::string{"SELECT COUNT(*) FROM "} + table);
        REQUIRE(count.step());
        return count.columnInt64(0);
    };
    ssa::infra::sqlite::SqliteMaintenancePort maintenance(fixture.path);

    const auto kept = maintenance.resetDatabaseKeepingHistory();
    REQUIRE(kept.status == ssa::ports::WorkflowStatus::Succeeded);
    CHECK(rows("ssa_table") == 0);
    CHECK(rows("ssa_event_records") == 1);
    CHECK(rows("ssa_derivada_source") == 1);
    CHECK(rows("ssa_import_link") == 1);

    const auto total = maintenance.resetDatabase();
    REQUIRE(total.status == ssa::ports::WorkflowStatus::Succeeded);
    CHECK(rows("ssa_event_records") == 0);
    CHECK(rows("ssa_derivada_source") == 0);
    CHECK(rows("ssa_import_link") == 0);
    CHECK(rows("unrelated_table") == 1);
}

// P103 step 3: the source values left main for ssas.import.db; the total reset still empties
// them (CHANGELOG 0.9.99), --keep-history keeps them.
TEST_CASE("sqlite total reset empties the source values of the import database") {
    const SqliteFixture fixture;
    const auto importDb = ssa::infra::sqlite::SqliteImportRegistry::sidecarPath(fixture.path);
    executeSql(importDb, R"SQL(
        CREATE TABLE source_values(numero_ssa TEXT);
        INSERT INTO source_values VALUES('202600001');
        CREATE TABLE source_files(file_sha256 TEXT);
        INSERT INTO source_files VALUES('aa');
        CREATE TABLE import_meta(generation TEXT);
        INSERT INTO import_meta VALUES('g1');
    )SQL");
    const auto rows = [&importDb](const char* table) {
        ssa::infra::sqlite::SqliteConnection connection(importDb);
        ssa::infra::sqlite::SqliteStatement count(connection.handle(),
                                                  std::string{"SELECT COUNT(*) FROM "} + table);
        REQUIRE(count.step());
        return count.columnInt64(0);
    };
    ssa::infra::sqlite::SqliteMaintenancePort maintenance(fixture.path);

    REQUIRE(maintenance.resetDatabaseKeepingHistory().status ==
            ssa::ports::WorkflowStatus::Succeeded);
    CHECK(rows("source_values") == 1);

    REQUIRE(maintenance.resetDatabase().status == ssa::ports::WorkflowStatus::Succeeded);
    CHECK(rows("source_values") == 0);
    CHECK(rows("source_files") == 0);
    CHECK(rows("import_meta") == 1); // the registry restarts by generation, not here
}

// A bare VACUUM compacts main only: the import database (hundreds of MB of source values in
// real use) must shrink too after the reset empties it.
TEST_CASE("sqlite total reset compacts the import database it empties") {
    const SqliteFixture fixture;
    const auto importDb = ssa::infra::sqlite::SqliteImportRegistry::sidecarPath(fixture.path);
    executeSql(importDb, R"SQL(
        CREATE TABLE source_values(numero_ssa TEXT, payload BLOB);
        WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i + 1 FROM n WHERE i < 3000)
        INSERT INTO source_values SELECT 'x', randomblob(1000) FROM n;
    )SQL");
    ssa::infra::sqlite::SqliteMaintenancePort maintenance(fixture.path);

    const auto result = maintenance.resetDatabase();

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE_FALSE(result.warning);
    {
        ssa::infra::sqlite::SqliteConnection connection(importDb);
        ssa::infra::sqlite::SqliteStatement freePages(connection.handle(), "PRAGMA freelist_count");
        REQUIRE(freePages.step());
        REQUIRE(freePages.columnInt64(0) == 0);
    }
    std::filesystem::remove(importDb);
}

TEST_CASE("sqlite maintenance keeps committed mutation when optional vacuum is canceled") {
    const SqliteFixture fixture;
    executeSql(fixture.path, "INSERT INTO ssa_table(numero_ssa) VALUES('')");
    std::stop_source stopSource;
    int hookCalls = 0;
    ssa::infra::sqlite::SqliteMaintenancePort maintenance(fixture.path,
                                                          [&hookCalls, &stopSource]() noexcept {
                                                              ++hookCalls;
                                                              stopSource.request_stop();
                                                          });

    const auto result = maintenance.cleanData(stopSource.get_token());
    REQUIRE(hookCalls == 1);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(result.warning);
    REQUIRE(result.message == "data cleanup completed; optimization canceled");
    ssa::infra::sqlite::SqliteConnection verification(fixture.path);
    ssa::infra::sqlite::SqliteStatement blankRows(
        verification.handle(), "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa = ''");
    REQUIRE(blankRows.step());
    REQUIRE(blankRows.columnInt64(0) == 0);
    ssa::infra::sqlite::SqliteStatement integrity(verification.handle(), "PRAGMA integrity_check");
    REQUIRE(integrity.step());
    REQUIRE(integrity.columnText(0) == "ok");
}

// Review 2026-12-24: the compaction writes nothing before its VACUUM, so a cancel there is the
// answer of the whole operation. It answered "completed; optimization canceled", with sizes.
TEST_CASE("sqlite compaction canceled before its end is canceled, not completed") {
    const SqliteFixture fixture;
    std::stop_source stopSource;
    ssa::infra::sqlite::SqliteMaintenancePort maintenance(
        fixture.path, [&stopSource]() noexcept { stopSource.request_stop(); });

    const auto result = maintenance.vacuumAnalyze(stopSource.get_token());

    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Canceled);
    REQUIRE_FALSE(result.compaction.has_value());
}

// Lock audit 2026-12-10 (R5): the data cleanup writes the main database only. Begun IMMEDIATE it
// reserved the attached analytics sidecar too, and its COMMIT then waited for every reader of it.
TEST_CASE("sqlite data cleanup commits while a reader holds the analytics sidecar") {
    const SqliteFixture fixture;
    executeSql(fixture.path, "INSERT INTO ssa_table(numero_ssa) VALUES('')");
    const auto sidecar =
        ssa::infra::sqlite::SqliteActivityAnalyticsProjection::sidecarPath(fixture.path);
    executeSql(sidecar, "CREATE TABLE IF NOT EXISTS probe(value INTEGER)");
    ssa::infra::sqlite::SqliteMaintenancePort maintenance(fixture.path);
    const auto result = [&] {
        ssa::infra::sqlite::SqliteConnection reader(sidecar,
                                                    ssa::infra::sqlite::SqliteOpenMode::ReadOnly);
        REQUIRE(sqlite3_exec(reader.handle(), "BEGIN; SELECT COUNT(*) FROM probe", nullptr, nullptr,
                             nullptr) == SQLITE_OK);
        auto cleaned = maintenance.cleanData();
        REQUIRE(sqlite3_exec(reader.handle(), "ROLLBACK", nullptr, nullptr, nullptr) == SQLITE_OK);
        return cleaned;
    }();

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    {
        ssa::infra::sqlite::SqliteConnection verification(fixture.path);
        ssa::infra::sqlite::SqliteStatement blankRows(
            verification.handle(), "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa = ''");
        REQUIRE(blankRows.step());
        REQUIRE(blankRows.columnInt64(0) == 0);
    }
    std::filesystem::remove(sidecar);
}

TEST_CASE("sqlite derivadas port counts orphan derivadas and keeps the SAM column") {
    // Owner decision 2026-11-11 (A1): replaces "clears orphan derivadas"; derivada_de is never
    // rewritten.
    const SqliteFixture fixture;
    ssa::infra::sqlite::SqliteDerivadasPort derivadasPort(fixture.path,
                                                          unavailableLegacyConverter());
    ssa::infra::sqlite::SqliteSsaRepository repository(fixture.path);

    const auto result = derivadasPort.cleanOrphanDerivations();

    REQUIRE(result.status == ssa::ports::WorkflowStatus::NoChanges);
    REQUIRE(result.message == "orphan derivation check completed; 1 records reference an SSA "
                              "outside the database; database unchanged");
    const auto after = repository.recordBySsaNumber(ssa::domain::SsaNumber{"202500003"});
    REQUIRE(after.has_value());
    REQUIRE(after->valueOf("derivada_de") == "202400001");
}

// Owner 2026-12-17 (P189 c): the count reaches the status bar as a number, not only in the text.
TEST_CASE("sqlite orphan check gives the count of orphan references as a number") {
    const SqliteFixture fixture;
    ssa::infra::sqlite::SqliteDerivadasPort derivadasPort(fixture.path,
                                                          unavailableLegacyConverter());

    const auto result = derivadasPort.cleanOrphanDerivations();

    REQUIRE(result.orphanReferences == std::optional<std::int64_t>{1});
    REQUIRE_FALSE(result.compaction.has_value());
}

// Owner 2026-12-17 (P189 e): "Compactar banco" shows the size of the database files before and
// after; a database with free pages gets smaller.
TEST_CASE("sqlite vacuum reports the database bytes before and after") {
    const SqliteFixture fixture;
    executeSql(fixture.path, R"SQL(
        CREATE TABLE filler(payload BLOB);
        WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i + 1 FROM n WHERE i < 2000)
        INSERT INTO filler SELECT randomblob(1000) FROM n;
        DROP TABLE filler;
    )SQL");
    ssa::infra::sqlite::SqliteMaintenancePort maintenance(fixture.path);

    const auto result = maintenance.vacuumAnalyze();

    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(result.compaction.has_value());
    CAPTURE(result.compaction->before, result.compaction->after);
    REQUIRE(result.compaction->before > result.compaction->after);
    REQUIRE(result.compaction->after > 0);
    REQUIRE_FALSE(result.orphanReferences.has_value());
}

// Owner 2026-12-17 ("de banco travado etc tambem ali"): the write lock check tells a free
// database, the program's write lock with the process that holds it, and a SQLite write lock of
// another connection; the lock is free again after each check.
TEST_CASE("sqlite write lock check tells free, the lock holder and a sqlite writer") {
    const SqliteFixture fixture;
    ssa::infra::sqlite::SqliteMaintenancePort maintenance(fixture.path);
    const auto idle = maintenance.checkWriteLock();
    REQUIRE(idle.status == ssa::ports::WorkflowStatus::NoChanges);
    REQUIRE(idle.message == "database write lock free");

    {
        const ssa::infra::sqlite::SqliteDatabaseWriteLock heldLock(fixture.path);
        REQUIRE(heldLock.acquired());
        const auto held = maintenance.checkWriteLock();
        REQUIRE(held.status == ssa::ports::WorkflowStatus::Failed);
        REQUIRE(held.message == "database_write_lock_failed holder_pid=" +
                                    std::to_string(QCoreApplication::applicationPid()));
    }
    {
        ssa::infra::sqlite::SqliteConnection writer(fixture.path,
                                                    ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
        REQUIRE(sqlite3_exec(writer.handle(), "BEGIN IMMEDIATE", nullptr, nullptr, nullptr) ==
                SQLITE_OK);
        const auto busy = maintenance.checkWriteLock();
        REQUIRE(busy.status == ssa::ports::WorkflowStatus::Failed);
        REQUIRE(busy.message == "database_sqlite_busy");
        REQUIRE(sqlite3_exec(writer.handle(), "ROLLBACK", nullptr, nullptr, nullptr) == SQLITE_OK);
    }
    REQUIRE(maintenance.checkWriteLock().status == ssa::ports::WorkflowStatus::NoChanges);
    REQUIRE(ssa::infra::sqlite::SqliteDatabaseWriteLock(fixture.path).acquired());
}

// Review 2026-12-24: a lock file that could not be created (permission or disk) was reported as a
// database in use, which sent the user to wait for a writer that does not exist.
TEST_CASE("sqlite maintenance tells a lock it cannot create from a database in use") {
#ifdef _WIN32
    constexpr const char* kTemporaryFolder = "TMP";
#else
    constexpr const char* kTemporaryFolder = "TMPDIR";
#endif
    const SqliteFixture fixture;
    const auto original = qgetenv(kTemporaryFolder);
    const auto restore = qScopeGuard([&original] {
        original.isNull() ? qunsetenv(kTemporaryFolder) : qputenv(kTemporaryFolder, original);
    });
    // The lock file goes to the temporary folder; here a file takes the place of that folder.
    REQUIRE(qputenv(kTemporaryFolder, QByteArray::fromStdString(fixture.path.string())));
    ssa::infra::sqlite::SqliteMaintenancePort maintenance(fixture.path);

    for (const auto& result : {maintenance.checkWriteLock(), maintenance.cleanData()}) {
        INFO(result.diagnostic);
        CHECK(result.status == ssa::ports::WorkflowStatus::Failed);
        CHECK(result.message == ssa::ports::lock_failure::kDatabaseLockUnavailable);
    }
}

TEST_CASE("sqlite database without derivada_de lists SSAs and fails the derivation reads cleanly") {
    // P72-F3, owner 2026-11-29: no real database lacks the column; it only must not crash. The
    // GUI callers catch these errors (DetailsViewModel relation query, import derivadas sync).
    // SQLite reads the unknown "derivada_de" as a string when double-quoted strings are on (the
    // default build), so the direct children come back empty; a build without them fails the
    // prepare with an OperationError. Either way, no crash.
    const auto childrenOrError = [](const ssa::infra::sqlite::SqliteSsaRepository& source) {
        try {
            return source.derivadasDiretas(ssa::domain::SsaNumber{"202500002"}).size();
        } catch (const ssa::ports::OperationError&) {
            return std::size_t{0};
        }
    };
    const SqliteFixture fixture;
    executeSql(fixture.path, "ALTER TABLE ssa_table DROP COLUMN derivada_de");
    ssa::infra::sqlite::SqliteSsaRepository repository(fixture.path);
    ssa::infra::sqlite::SqliteDerivadasPort derivadasPort(fixture.path,
                                                          unavailableLegacyConverter());
    ssa::domain::SsaPageRequest request;
    request.pageSize = 10;
    request.visibleColumns = {"numero_ssa", "qtd_derivadas"};

    const auto page = repository.page(request);

    REQUIRE(page.rows.size() == 4);
    REQUIRE(page.rows[0].valueOf("qtd_derivadas") == "0");
    REQUIRE(childrenOrError(repository) == 0);
    REQUIRE(derivadasPort.cleanOrphanDerivations().status == ssa::ports::WorkflowStatus::Failed);
}
