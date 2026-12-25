// Catch2 tests of the data setup port: canonical tree, empty database, files already there.
#include "domain/ColumnCatalog.h"
#include "infra/import/DataSetupPort.h"
#include "infra/sqlite/SqliteConnection.h"
#include "infra/sqlite/SqliteDatabaseWriteLock.h"
#include "infra/sqlite/SqliteSsaImportWriter.h"
#include "platform/AppPaths.h"
#include "platform/ExclusiveFilePublisher.h"
#include "qt/FilesystemPath.h"
#include "query/SqlQueryText.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <QFile>
#include <QScopeGuard>
#include <QTemporaryDir>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

namespace {

    class TemporaryDirectory final {
      public:
        TemporaryDirectory() {
            REQUIRE(directory_.isValid());
        }

        [[nodiscard]] std::filesystem::path path() const {
            return ssa::qt::toFileSystemPath(directory_.path());
        }

      private:
        QTemporaryDir directory_;
    };

    std::string scalarText(sqlite3* database, const std::string_view sql) {
        ssa::infra::sqlite::SqliteStatement statement(database, std::string{sql});
        REQUIRE(statement.step());
        return statement.columnText(0);
    }

    bool hasIndex(sqlite3* database, const std::string_view name) {
        ssa::infra::sqlite::SqliteStatement statement(
            database, "SELECT 1 FROM sqlite_master WHERE type='index' AND name=?");
        statement.bindTextOneBased(1, std::string{name});
        return statement.step();
    }

    void insertSsa(const std::filesystem::path& databasePath, const std::string_view number) {
        ssa::infra::sqlite::SqliteConnection database(
            databasePath, ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
        ssa::infra::sqlite::SqliteStatement statement(
            database.handle(), "INSERT INTO ssa_table (numero_ssa) VALUES (?)");
        statement.bindTextOneBased(1, std::string{number});
        REQUIRE_FALSE(statement.step());
    }

    std::string readBytes(const std::filesystem::path& path) {
        std::ifstream input(path, std::ios::binary);
        return {std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{}};
    }

    std::vector<std::filesystem::path> regularFilesBelow(const std::filesystem::path& directory) {
        std::vector<std::filesystem::path> files;
        std::error_code error;
        for (std::filesystem::recursive_directory_iterator iterator(directory, error), end;
             !error && iterator != end; iterator.increment(error)) {
            if (iterator->is_regular_file(error)) {
                files.push_back(iterator->path());
            }
            error.clear();
        }
        REQUIRE_FALSE(error);
        return files;
    }

} // namespace

TEST_CASE("DataSetupBootstrap: SqliteSsaImportWriter creates an idempotent empty schema database") {
    const TemporaryDirectory temporary;
    const auto databasePath = temporary.path() / "nested" / "ssas.db";
    const auto columns = ssa::domain::ColumnCatalog::schemaColumns();

    ssa::infra::sqlite::SqliteSsaImportWriter::createEmpty(databasePath, columns);
    ssa::infra::sqlite::SqliteSsaImportWriter::createEmpty(databasePath, columns, "ssa_table",
                                                           std::chrono::milliseconds{50});

    ssa::infra::sqlite::SqliteConnection database(databasePath,
                                                  ssa::infra::sqlite::SqliteOpenMode::ReadOnly);
    REQUIRE(scalarText(database.handle(), "PRAGMA integrity_check") == "ok");
    REQUIRE(scalarText(database.handle(), "PRAGMA user_version") == "0");
    REQUIRE(scalarText(database.handle(),
                       "SELECT name FROM sqlite_master WHERE type='table' AND name='ssa_table'") ==
            "ssa_table");
    REQUIRE(scalarText(database.handle(), "SELECT COUNT(*) FROM ssa_table") == "0");

    for (const auto name :
         {"ux_ssa_table_numero_ssa", "idx_ssa_table_import_dirty_canonical",
          "idx_ssa_table_status_last_numero_ssa_desc", "idx_situacao", "idx_setor_executor",
          "idx_derivada_de_not_null", "idx_semana_programada", "idx_semana_executada",
          "idx_ssa_event_records_lookup"}) {
        INFO(name);
        REQUIRE(hasIndex(database.handle(), name));
    }
    // The shared schema replaced the indexes older C++ builds created on the same columns.
    for (const auto name :
         {"idx_ssa_table_situacao", "idx_ssa_table_setor_executor", "idx_ssa_table_derivada_de",
          "idx_ssa_table_semana_programada", "idx_ssa_table_semana_executada"}) {
        INFO(name);
        REQUIRE_FALSE(hasIndex(database.handle(), name));
    }
    REQUIRE(scalarText(database.handle(),
                       "SELECT COUNT(*) FROM sqlite_master WHERE type='view' AND "
                       "name IN ('ssas', 'ssa_chamados')") == "2");
    // Python's schema.sql text, then its ALTER statement: the stored DDL is identical.
    // valores_originais is added on the first real write, in both apps.
    const auto ddl =
        scalarText(database.handle(), "SELECT sql FROM sqlite_master WHERE name='ssa_table'");
    REQUIRE(ddl.starts_with("CREATE TABLE ssa_table (\n    -- Chave"));
    REQUIRE(ddl.find("id INTEGER PRIMARY KEY AUTOINCREMENT,") != std::string::npos);
    REQUIRE(ddl.ends_with(", \"data_arquivo_origem\" TEXT)"));
    REQUIRE(ddl.find('\r') == std::string::npos);
}

TEST_CASE("DataSetupBootstrap: the shared schema text builds the index the list order uses") {
    // If they differ, every new database drops and rebuilds the index and its stored DDL
    // stops matching the Python app's.
    QFile schema(QStringLiteral(":/sql/schema.sql"));
    REQUIRE(schema.open(QIODevice::ReadOnly));
    const auto text = schema.readAll().toStdString();
    const auto columns =
        "(" + ssa::query::statusLastSortExpression() + " ASC, \"numero_ssa\" DESC);";
    REQUIRE(text.find(columns) != std::string::npos);
}

TEST_CASE("DataSetupPort creates the canonical tree and a valid empty database") {
    const TemporaryDirectory temporary;
    const auto projectRoot = temporary.path() / "selected-root";
    const auto databasePath = projectRoot / "data" / "ssas.db";
    ssa::infra::importing::DataSetupPort port(ssa::platform::publishFileExclusively);

    const auto result = port.execute(
        {.action = ssa::ports::DataSetupAction::CreateEmpty, .projectRoot = projectRoot});

    REQUIRE(result.ok);
    REQUIRE(result.databasePath == databasePath);
    for (const auto& directory :
         {projectRoot / "data", projectRoot / "config", projectRoot / "docs_entrada",
          projectRoot / "docs_entrada" / "processadas",
          projectRoot / "docs_entrada" / "processadas" / "nosurvivor"}) {
        INFO(directory.string());
        REQUIRE(std::filesystem::is_directory(directory));
    }
    ssa::infra::sqlite::SqliteConnection database(databasePath,
                                                  ssa::infra::sqlite::SqliteOpenMode::ReadOnly);
    REQUIRE(scalarText(database.handle(), "PRAGMA integrity_check") == "ok");
    REQUIRE(scalarText(database.handle(), "SELECT COUNT(*) FROM ssa_table") == "0");
}

TEST_CASE("DataSetupPort clears the private areas an interrupted setup left") {
    const TemporaryDirectory temporary;
    const auto projectRoot = temporary.path() / "project";
    const auto oldDatabaseArea = projectRoot / "data" / ".ssa-data-setup-AbC123";
    const auto oldInputArea = projectRoot / "docs_entrada" / ".ssa-data-setup-XyZ789";
    std::filesystem::create_directories(oldDatabaseArea);
    std::filesystem::create_directories(oldInputArea / "processadas");
    std::ofstream{oldDatabaseArea / "ssas.db"} << "half";
    std::ofstream{oldInputArea / "processadas" / "copy.xlsx"} << "copy";
    std::filesystem::create_directories(projectRoot / "docs_entrada" / "kept-folder");
    ssa::infra::importing::DataSetupPort port(ssa::platform::publishFileExclusively);

    const auto result = port.execute(
        {.action = ssa::ports::DataSetupAction::CreateEmpty, .projectRoot = projectRoot});

    REQUIRE(result.ok);
    REQUIRE_FALSE(std::filesystem::exists(oldDatabaseArea));
    REQUIRE_FALSE(std::filesystem::exists(oldInputArea));
    REQUIRE(std::filesystem::exists(projectRoot / "docs_entrada" / "kept-folder"));
}

TEST_CASE("DataSetupPort rejects an existing destination without changing its bytes") {
    const TemporaryDirectory temporary;
    const auto projectRoot = temporary.path() / "selected-root";
    const auto databasePath = projectRoot / "data" / "ssas.db";
    std::filesystem::create_directories(databasePath.parent_path());
    {
        // The SQLite header makes it a database the setup must not touch; a file without it
        // is kept aside instead (P96 item 3, test below).
        std::ofstream output(databasePath, std::ios::binary);
        output << std::string_view{"SQLite format 3\0", 16} << "existing-database-sentinel";
    }
    const auto original = readBytes(databasePath);
    ssa::infra::importing::DataSetupPort port(ssa::platform::publishFileExclusively);

    const auto result = port.execute(
        {.action = ssa::ports::DataSetupAction::CreateEmpty, .projectRoot = projectRoot});

    REQUIRE_FALSE(result.ok);
    REQUIRE(result.message == "O banco de destino j\xC3\xA1 existe");
    REQUIRE(readBytes(databasePath) == original);
}

// Review 2026-12-24: a database the setup could not read was taken for a file that is not SQLite,
// renamed aside and replaced by an empty one.
TEST_CASE("DataSetupPort leaves a destination it cannot read in its place") {
    const TemporaryDirectory temporary;
    const auto projectRoot = temporary.path() / "selected-root";
    const auto databasePath = projectRoot / "data" / "ssas.db";
    std::filesystem::create_directories(databasePath.parent_path());
    {
        std::ofstream output(databasePath, std::ios::binary);
        output << std::string_view{"SQLite format 3\0", 16} << "existing-database-sentinel";
    }
    const auto original = readBytes(databasePath);
    ssa::infra::importing::DataSetupPort port(ssa::platform::publishFileExclusively);
    ssa::ports::DataSetupResult result;
    {
#ifdef _WIN32
        // Another program holds the file: it can be renamed, not read.
        const HANDLE held = CreateFileW(databasePath.c_str(), GENERIC_READ, FILE_SHARE_DELETE,
                                        nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        REQUIRE(held != INVALID_HANDLE_VALUE);
        const auto released = qScopeGuard([held] { CloseHandle(held); });
#else
        std::filesystem::permissions(databasePath, std::filesystem::perms::none);
        const auto readable = qScopeGuard([&databasePath] {
            std::filesystem::permissions(databasePath, std::filesystem::perms::owner_all);
        });
        if (std::ifstream{databasePath}) {
            SKIP("this user reads a file without a read permission");
        }
#endif
        result = port.execute(
            {.action = ssa::ports::DataSetupAction::CreateEmpty, .projectRoot = projectRoot});
    }

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE_FALSE(result.ok);
    REQUIRE(result.message == "Sem permiss\xC3\xA3o para ler o banco de destino");
    REQUIRE(readBytes(databasePath) == original);
}

TEST_CASE("P96 DataSetupPort keeps a destination that is not SQLite under another name") {
    const TemporaryDirectory temporary;
    const auto projectRoot = temporary.path() / "selected-root";
    const auto dataDirectory = projectRoot / "data";
    const auto databasePath = dataDirectory / "ssas.db";
    std::filesystem::create_directories(dataDirectory);
    std::ofstream{databasePath, std::ios::binary} << "damaged-database-content";
    const auto damaged = readBytes(databasePath);
    ssa::infra::importing::DataSetupPort port(ssa::platform::publishFileExclusively);

    const auto result = port.execute(
        {.action = ssa::ports::DataSetupAction::CreateEmpty, .projectRoot = projectRoot});

    INFO(result.diagnostic);
    REQUIRE(result.ok);
    const auto prefix = std::string{"previous file is not SQLite, kept as "};
    const auto kept = result.diagnostic.find(prefix);
    REQUIRE(kept != std::string::npos);
    REQUIRE(readBytes(ssa::qt::toFileSystemPath(QString::fromStdString(
                result.diagnostic.substr(kept + prefix.size())))) == damaged);
    REQUIRE(ssa::infra::importing::hasSqliteHeader(databasePath));
}

namespace {

    // Refuses only the new database (its source is not the kept-aside file).
    ssa::ports::ExclusiveFilePublishResult
    publishAllButTheNewDatabase(const std::filesystem::path& source,
                                const std::filesystem::path& destination) {
        if (destination.filename() == "ssas.db" &&
            source.filename().string().find(".corrompido-") == std::string::npos) {
            return {ssa::ports::ExclusiveFilePublishStatus::Failed, "test: database not published"};
        }
        return ssa::platform::publishFileExclusively(source, destination);
    }

} // namespace

TEST_CASE("DataSetupPort renames a non-SQLite destination back when the new database fails") {
    // Review 2026-11-30: the file kept as ssas.db.corrompido-* takes its name back with the rest.
    const TemporaryDirectory temporary;
    const auto projectRoot = temporary.path() / "selected-root";
    const auto dataDirectory = projectRoot / "data";
    const auto databasePath = dataDirectory / "ssas.db";
    std::filesystem::create_directories(dataDirectory);
    std::ofstream{databasePath, std::ios::binary} << "damaged-database-content";
    const auto damaged = readBytes(databasePath);
    ssa::infra::importing::DataSetupPort port(publishAllButTheNewDatabase);

    const auto result = port.execute(
        {.action = ssa::ports::DataSetupAction::CreateEmpty, .projectRoot = projectRoot});

    INFO(result.diagnostic);
    REQUIRE_FALSE(result.ok);
    REQUIRE(readBytes(databasePath) == damaged);
    for (const auto& entry : std::filesystem::directory_iterator(dataDirectory)) {
        CHECK(entry.path().filename().string().find(".corrompido-") == std::string::npos);
    }
}

TEST_CASE("DataSetupPort replaces an empty destination file left by a failed first write") {
    const TemporaryDirectory temporary;
    const auto projectRoot = temporary.path() / "selected-root";
    const auto databasePath = projectRoot / "data" / "ssas.db";
    std::filesystem::create_directories(databasePath.parent_path());
    // SQLite creates the file when it opens it, so a first write that fails leaves 0 bytes:
    // nothing to lose, and without this the setup refuses and the user is stuck.
    std::ofstream{databasePath, std::ios::binary}.close();
    REQUIRE(std::filesystem::file_size(databasePath) == 0);
    ssa::infra::importing::DataSetupPort port(ssa::platform::publishFileExclusively);

    const auto result = port.execute(
        {.action = ssa::ports::DataSetupAction::CreateEmpty, .projectRoot = projectRoot});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.ok);
    ssa::infra::sqlite::SqliteConnection database(databasePath,
                                                  ssa::infra::sqlite::SqliteOpenMode::ReadOnly);
    REQUIRE(scalarText(database.handle(), "PRAGMA integrity_check") == "ok");
    REQUIRE(scalarText(database.handle(), "SELECT COUNT(*) FROM ssa_table") == "0");
}

TEST_CASE("P108 DataSetupPort leaves an empty database alone while an import holds its lock") {
    const TemporaryDirectory temporary;
    const auto projectRoot = temporary.path() / "selected-root";
    const auto databasePath = projectRoot / "data" / "ssas.db";
    std::filesystem::create_directories(databasePath.parent_path());
    std::ofstream{databasePath, std::ios::binary}.close();
    // A CLI import that just created the file holds the database write lock.
    const ssa::infra::sqlite::SqliteDatabaseWriteLock importLock(databasePath);
    REQUIRE(importLock.acquired());
    ssa::infra::importing::DataSetupPort port(ssa::platform::publishFileExclusively);

    const auto result = port.execute(
        {.action = ssa::ports::DataSetupAction::CreateEmpty, .projectRoot = projectRoot});

    INFO(result.diagnostic);
    REQUIRE_FALSE(result.ok);
    REQUIRE(result.message == "O banco est\xC3\xA1 em uso por outro programa");
    REQUIRE(std::filesystem::exists(databasePath));
    REQUIRE(std::filesystem::file_size(databasePath) == 0);
}

TEST_CASE("P96 DataSetupPort keeps an analytics file already in the folder and says where") {
    const TemporaryDirectory temporary;
    const auto projectRoot = temporary.path() / "selected-root";
    const auto sidecar = projectRoot / "data" / "ssas.analytics.db";
    std::filesystem::create_directories(sidecar.parent_path());
    {
        ssa::infra::sqlite::SqliteConnection history(
            sidecar, ssa::infra::sqlite::SqliteOpenMode::ReadWriteCreate);
        ssa::infra::sqlite::SqliteStatement create(history.handle(),
                                                   "CREATE TABLE weekly (week TEXT)");
        REQUIRE_FALSE(create.step());
    }
    ssa::infra::importing::DataSetupPort port(ssa::platform::publishFileExclusively);

    const auto result = port.execute(
        {.action = ssa::ports::DataSetupAction::CreateEmpty, .projectRoot = projectRoot});

    INFO(result.diagnostic);
    REQUIRE(result.ok);
    std::vector<std::filesystem::path> kept;
    for (const auto& entry : std::filesystem::directory_iterator(projectRoot / "data")) {
        if (entry.path().filename().string().starts_with("ssas.analytics.db.anterior-")) {
            kept.push_back(entry.path());
        }
    }
    REQUIRE(kept.size() == 1);
    REQUIRE(result.notice.find(kept.front().filename().string()) != std::string::npos);
    ssa::infra::sqlite::SqliteConnection history(kept.front(),
                                                 ssa::infra::sqlite::SqliteOpenMode::ReadOnly);
    REQUIRE(scalarText(history.handle(),
                       "SELECT COUNT(*) FROM sqlite_master WHERE name='weekly'") == "1");
}

// P103 step 3: the import database holds the source values, so a leftover one is kept aside
// like the analytics file, never overwritten.
TEST_CASE("P103 DataSetupPort keeps an import database already in the folder and says where") {
    const TemporaryDirectory temporary;
    const auto projectRoot = temporary.path() / "selected-root";
    const auto leftover = projectRoot / "data" / "ssas.import.db";
    std::filesystem::create_directories(leftover.parent_path());
    {
        ssa::infra::sqlite::SqliteConnection values(
            leftover, ssa::infra::sqlite::SqliteOpenMode::ReadWriteCreate);
        ssa::infra::sqlite::executeSqlScript(values.handle(), "CREATE TABLE source_values (v)");
    }
    ssa::infra::importing::DataSetupPort port(ssa::platform::publishFileExclusively);

    const auto result = port.execute(
        {.action = ssa::ports::DataSetupAction::CreateEmpty, .projectRoot = projectRoot});

    INFO(result.diagnostic);
    REQUIRE(result.ok);
    std::vector<std::filesystem::path> kept;
    for (const auto& entry : std::filesystem::directory_iterator(projectRoot / "data")) {
        if (entry.path().filename().string().starts_with("ssas.import.db.anterior-")) {
            kept.push_back(entry.path());
        }
    }
    REQUIRE(kept.size() == 1);
    REQUIRE(result.notice.find("O banco de importa\xC3\xA7\xC3\xA3o que j\xC3\xA1 estava na pasta "
                               "foi guardado como") != std::string::npos);
    REQUIRE(result.notice.find(kept.front().filename().string()) != std::string::npos);
    ssa::infra::sqlite::SqliteConnection values(kept.front(),
                                                ssa::infra::sqlite::SqliteOpenMode::ReadOnly);
    REQUIRE(scalarText(values.handle(),
                       "SELECT COUNT(*) FROM sqlite_master WHERE name='source_values'") == "1");
}

// A journal left next to a leftover sidecar would be applied to the file published under the
// same name: the setup stops before touching anything.
TEST_CASE("P103 DataSetupPort stops when a leftover sidecar has a pending journal") {
    const TemporaryDirectory temporary;
    const auto projectRoot = temporary.path() / "selected-root";
    const auto leftover = projectRoot / "data" / "ssas.import.db";
    std::filesystem::create_directories(leftover.parent_path());
    {
        ssa::infra::sqlite::SqliteConnection values(
            leftover, ssa::infra::sqlite::SqliteOpenMode::ReadWriteCreate);
        ssa::infra::sqlite::executeSqlScript(values.handle(), "CREATE TABLE source_values (v)");
    }
    auto journal = leftover;
    journal += "-journal";
    std::ofstream(journal) << "pending";
    ssa::infra::importing::DataSetupPort port(ssa::platform::publishFileExclusively);

    const auto result = port.execute(
        {.action = ssa::ports::DataSetupAction::CreateEmpty, .projectRoot = projectRoot});

    REQUIRE_FALSE(result.ok);
    REQUIRE(result.message == "A pasta de dados tem um journal pendente de um arquivo anterior");
    REQUIRE(std::filesystem::exists(leftover));
    REQUIRE(std::filesystem::exists(journal));
    REQUIRE_FALSE(std::filesystem::exists(projectRoot / "data" / "ssas.db"));
    for (const auto& entry : std::filesystem::directory_iterator(projectRoot / "data")) {
        REQUIRE(entry.path().filename().string().find(".anterior-") == std::string::npos);
    }
}

// A program killed while writing leaves its journal; with only the database removed, emptied or
// replaced, SQLite rolls that journal into the new database of the same name on its first opening
// (2026-12-24).
TEST_CASE("DataSetupPort stops when a removed database left its pending journal") {
    const auto suffix = GENERATE(as<std::string>{}, "-journal", "-wal");
    const auto left = GENERATE(as<std::string>{}, "no file", "empty file", "another file");
    const TemporaryDirectory temporary;
    const auto projectRoot = temporary.path() / "selected-root";
    const auto databasePath = projectRoot / "data" / "ssas.db";
    std::filesystem::create_directories(databasePath.parent_path());
    if (left != "no file") {
        std::ofstream(databasePath) << (left == "empty file" ? "" : "not a database");
    }
    auto journal = databasePath;
    journal += suffix;
    std::ofstream(journal) << "pending";
    ssa::infra::importing::DataSetupPort port(ssa::platform::publishFileExclusively);

    const auto result = port.execute(
        {.action = ssa::ports::DataSetupAction::CreateEmpty, .projectRoot = projectRoot});

    INFO(suffix << ", " << left);
    REQUIRE_FALSE(result.ok);
    REQUIRE(result.message == "A pasta de dados tem um journal pendente de um arquivo anterior");
    REQUIRE(std::filesystem::exists(journal));
    // No new database, and a file of another kind keeps its name and place.
    REQUIRE_FALSE(ssa::infra::importing::hasSqliteHeader(databasePath));
    REQUIRE(std::filesystem::exists(databasePath) == (left == "another file"));
}

// The import can take minutes: a journal in the way is said before it starts, not after.
TEST_CASE("DataSetupPort refuses a pending journal before it reads the workbooks") {
    const TemporaryDirectory temporary;
    const auto source = temporary.path() / "invalid.xlsx";
    std::ofstream(source) << "not-an-xlsx-package";
    const auto projectRoot = temporary.path() / "selected-root";
    const auto journal = projectRoot / "data" / "ssas.db-journal";
    std::filesystem::create_directories(journal.parent_path());
    std::ofstream(journal) << "pending";
    ssa::infra::importing::DataSetupPort port(ssa::platform::publishFileExclusively);

    const auto result = port.execute({.action = ssa::ports::DataSetupAction::ImportXlsx,
                                      .projectRoot = projectRoot,
                                      .xlsxFiles = {source}});

    REQUIRE_FALSE(result.ok);
    REQUIRE(result.message == "A pasta de dados tem um journal pendente de um arquivo anterior");
}

TEST_CASE("DataSetupPort does not remove a destination folder named like the database") {
    const TemporaryDirectory temporary;
    const auto projectRoot = temporary.path() / "selected-root";
    const auto folder = projectRoot / "data" / "ssas.db";
    std::filesystem::create_directories(folder);
    ssa::infra::importing::DataSetupPort port(ssa::platform::publishFileExclusively);

    const auto result = port.execute(
        {.action = ssa::ports::DataSetupAction::CreateEmpty, .projectRoot = projectRoot});

    REQUIRE_FALSE(result.ok);
    REQUIRE(result.message == "O banco de destino j\xC3\xA1 existe");
    REQUIRE(std::filesystem::is_directory(folder));
}

TEST_CASE("DataSetupPort rejects a source that is not a SQLite file before copying it") {
    const TemporaryDirectory temporary;
    const auto source = temporary.path() / "planilha.xlsx";
    {
        std::ofstream output(source, std::ios::binary);
        output << "PK-not-a-sqlite-database";
    }
    const auto projectRoot = temporary.path() / "selected-root";
    ssa::infra::importing::DataSetupPort port(ssa::platform::publishFileExclusively);

    const auto result = port.execute({.action = ssa::ports::DataSetupAction::ImportDatabase,
                                      .projectRoot = projectRoot,
                                      .sourceDatabase = source});

    INFO(result.diagnostic);
    REQUIRE_FALSE(result.ok);
    REQUIRE(result.message ==
            "O arquivo selecionado n\xC3\xA3o \xC3\xA9 um banco SQLite v\xC3\xA1lido");
    // Refused before the setup touched the disk: not even the project folder exists.
    REQUIRE_FALSE(std::filesystem::exists(projectRoot));
}

TEST_CASE("DataSetupPort copies and validates a populated database") {
    const TemporaryDirectory temporary;
    const auto source = temporary.path() / "source.db";
    const auto projectRoot = temporary.path() / "selected-root";
    const auto destination = projectRoot / "data" / "ssas.db";
    ssa::infra::sqlite::SqliteSsaImportWriter::createEmpty(
        source, ssa::domain::ColumnCatalog::schemaColumns());
    insertSsa(source, "202600001");
    ssa::infra::importing::DataSetupPort port(ssa::platform::publishFileExclusively);

    const auto result = port.execute({.action = ssa::ports::DataSetupAction::ImportDatabase,
                                      .projectRoot = projectRoot,
                                      .sourceDatabase = source});

    REQUIRE(result.ok);
    REQUIRE(result.databasePath == destination);
    REQUIRE(std::filesystem::is_regular_file(source));
    ssa::infra::sqlite::SqliteConnection database(destination,
                                                  ssa::infra::sqlite::SqliteOpenMode::ReadOnly);
    REQUIRE(scalarText(database.handle(), "SELECT COUNT(*) FROM ssa_table") == "1");
    REQUIRE(scalarText(database.handle(), "SELECT numero_ssa FROM ssa_table") == "202600001");
}

TEST_CASE("DataSetupPort carries the source analytics sidecar with the database") {
    const TemporaryDirectory temporary;
    const auto source = temporary.path() / "source.db";
    const auto projectRoot = temporary.path() / "selected-root";
    const auto destination = projectRoot / "data" / "ssas.db";
    ssa::infra::sqlite::SqliteSsaImportWriter::createEmpty(
        source, ssa::domain::ColumnCatalog::schemaColumns());
    insertSsa(source, "202600001");
    {
        ssa::infra::sqlite::SqliteConnection sidecar(
            temporary.path() / "source.analytics.db",
            ssa::infra::sqlite::SqliteOpenMode::ReadWriteCreate);
        ssa::infra::sqlite::executeSqlScript(
            sidecar.handle(), "CREATE TABLE history (week TEXT); INSERT INTO history VALUES "
                              "('2026-W40');");
    }
    ssa::infra::importing::DataSetupPort port(ssa::platform::publishFileExclusively);

    const auto result = port.execute({.action = ssa::ports::DataSetupAction::ImportDatabase,
                                      .projectRoot = projectRoot,
                                      .sourceDatabase = source});

    INFO(result.message << " | " << result.diagnostic);
    REQUIRE(result.ok);
    ssa::infra::sqlite::SqliteConnection carried(projectRoot / "data" / "ssas.analytics.db",
                                                 ssa::infra::sqlite::SqliteOpenMode::ReadOnly);
    REQUIRE(scalarText(carried.handle(), "SELECT week FROM history") == "2026-W40");
    REQUIRE(std::filesystem::is_regular_file(destination));
}

TEST_CASE("P103 DataSetupPort carries the import registry and replaces a leftover one") {
    const TemporaryDirectory temporary;
    const auto source = temporary.path() / "source.db";
    const auto projectRoot = temporary.path() / "selected-root";
    ssa::infra::sqlite::SqliteSsaImportWriter::createEmpty(
        source, ssa::domain::ColumnCatalog::schemaColumns());
    insertSsa(source, "202600001");
    const auto writeRegistry = [](const std::filesystem::path& path, const std::string_view tag) {
        ssa::infra::sqlite::SqliteConnection registry(
            path, ssa::infra::sqlite::SqliteOpenMode::ReadWriteCreate);
        ssa::infra::sqlite::executeSqlScript(registry.handle(),
                                             "CREATE TABLE import_meta (generation TEXT); "
                                             "INSERT INTO import_meta VALUES ('" +
                                                 std::string{tag} + "');");
    };
    writeRegistry(temporary.path() / "source.import.db", "source");
    std::filesystem::create_directories(projectRoot / "data");
    writeRegistry(projectRoot / "data" / "ssas.import.db", "leftover");
    ssa::infra::importing::DataSetupPort port(ssa::platform::publishFileExclusively);

    const auto result = port.execute({.action = ssa::ports::DataSetupAction::ImportDatabase,
                                      .projectRoot = projectRoot,
                                      .sourceDatabase = source});

    INFO(result.message << " | " << result.diagnostic);
    REQUIRE(result.ok);
    ssa::infra::sqlite::SqliteConnection carried(projectRoot / "data" / "ssas.import.db",
                                                 ssa::infra::sqlite::SqliteOpenMode::ReadOnly);
    REQUIRE(scalarText(carried.handle(), "SELECT generation FROM import_meta") == "source");
    REQUIRE(std::filesystem::is_regular_file(projectRoot / "data" / "ssas.db"));
}

TEST_CASE("DataSetupPort copies committed rows still in the source WAL") {
    const TemporaryDirectory temporary;
    const auto source = temporary.path() / "source.db";
    const auto projectRoot = temporary.path() / "selected-root";
    const auto destination = projectRoot / "data" / "ssas.db";
    ssa::infra::sqlite::SqliteSsaImportWriter::createEmpty(
        source, ssa::domain::ColumnCatalog::schemaColumns());
    // Keep a writer open in WAL mode without checkpoint, like a running Python or C++ app.
    ssa::infra::sqlite::SqliteConnection writer(source,
                                                ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
    REQUIRE(sqlite3_exec(writer.handle(),
                         "PRAGMA journal_mode=WAL; PRAGMA wal_autocheckpoint=0; "
                         "INSERT INTO ssa_table (numero_ssa) VALUES ('202600002');",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(std::filesystem::exists(source.string() + "-wal"));
    ssa::infra::importing::DataSetupPort port(ssa::platform::publishFileExclusively);

    const auto result = port.execute({.action = ssa::ports::DataSetupAction::ImportDatabase,
                                      .projectRoot = projectRoot,
                                      .sourceDatabase = source});

    INFO(result.message << " " << result.diagnostic);
    REQUIRE(result.ok);
    ssa::infra::sqlite::SqliteConnection database(destination,
                                                  ssa::infra::sqlite::SqliteOpenMode::ReadOnly);
    REQUIRE(scalarText(database.handle(), "SELECT COUNT(*) FROM ssa_table") == "1");
    REQUIRE(scalarText(database.handle(), "SELECT numero_ssa FROM ssa_table") == "202600002");
}

TEST_CASE("DataSetupPort leaves no private files after an XLSX setup attempt fails") {
    const TemporaryDirectory temporary;
    const auto source = temporary.path() / "invalid.xlsx";
    {
        std::ofstream output(source, std::ios::binary);
        output << "not-an-xlsx-package";
    }
    const auto sourceBytes = readBytes(source);
    const auto projectRoot = temporary.path() / "selected-root";
    ssa::infra::importing::DataSetupPort port(ssa::platform::publishFileExclusively);

    const auto result = port.execute({.action = ssa::ports::DataSetupAction::ImportXlsx,
                                      .projectRoot = projectRoot,
                                      .xlsxFiles = {source}});

    REQUIRE_FALSE(result.ok);
    REQUIRE(std::filesystem::is_directory(projectRoot / "data"));
    REQUIRE(regularFilesBelow(projectRoot).empty());
    REQUIRE(readBytes(source) == sourceBytes);
}
