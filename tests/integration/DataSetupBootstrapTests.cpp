#include "domain/ColumnCatalog.h"
#include "infra/import/DataSetupPort.h"
#include "infra/sqlite/SqliteConnection.h"
#include "infra/sqlite/SqliteSsaImportWriter.h"
#include "platform/AppPaths.h"
#include "platform/ExclusiveFilePublisher.h"
#include "qt/FilesystemPath.h"

#include <catch2/catch_test_macros.hpp>

#include <QTemporaryDir>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <vector>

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

TEST_CASE("DataSetupBootstrap: AppPaths creates data and input folders idempotently") {
    const TemporaryDirectory temporary;
    const auto projectRoot = temporary.path() / "project";
    const ssa::platform::AppPaths paths(QString::fromStdString(projectRoot.string()),
                                        QString::fromStdString((projectRoot / "config").string()));

    REQUIRE_FALSE(std::filesystem::exists(projectRoot / "data"));
    REQUIRE_FALSE(std::filesystem::exists(paths.redundantFolderPath()));

    paths.ensureDataDirectory();
    paths.ensureInputFolders();
    paths.ensureDataDirectory();
    paths.ensureInputFolders();

    REQUIRE(std::filesystem::is_directory(projectRoot / "data"));
    REQUIRE(std::filesystem::is_directory(paths.inputFolderPath()));
    REQUIRE(std::filesystem::is_directory(paths.processedFolderPath()));
    REQUIRE(std::filesystem::is_directory(paths.redundantFolderPath()));
}

TEST_CASE("DataSetupBootstrap: exclusive publisher moves complete bytes to an absent destination") {
    const TemporaryDirectory temporary;
    const auto source = temporary.path() / "staged.db";
    const auto destination = temporary.path() / "published.db";
    {
        std::ofstream output(source, std::ios::binary);
        output << "staged-database-bytes";
        REQUIRE(output.good());
    }

    const auto result = ssa::platform::publishFileExclusively(source, destination);

    REQUIRE(result.status == ssa::ports::ExclusiveFilePublishStatus::Succeeded);
    REQUIRE(result.diagnostic.empty());
    REQUIRE_FALSE(std::filesystem::exists(source));
    REQUIRE(readBytes(destination) == "staged-database-bytes");
}

TEST_CASE("DataSetupBootstrap: exclusive publisher preserves an existing destination and source") {
    const TemporaryDirectory temporary;
    const auto source = temporary.path() / "staged.db";
    const auto destination = temporary.path() / "published.db";
    {
        std::ofstream output(source, std::ios::binary);
        output << "new-staged-bytes";
        REQUIRE(output.good());
    }
    {
        std::ofstream output(destination, std::ios::binary);
        output << "existing-published-bytes";
        REQUIRE(output.good());
    }

    const auto result = ssa::platform::publishFileExclusively(source, destination);

    REQUIRE(result.status == ssa::ports::ExclusiveFilePublishStatus::DestinationExists);
    REQUIRE(readBytes(source) == "new-staged-bytes");
    REQUIRE(readBytes(destination) == "existing-published-bytes");
}

TEST_CASE("DataSetupBootstrap: exclusive publisher reports a missing source as failure") {
    const TemporaryDirectory temporary;
    const auto source = temporary.path() / "missing.db";
    const auto destination = temporary.path() / "published.db";

    const auto result = ssa::platform::publishFileExclusively(source, destination);

    REQUIRE(result.status == ssa::ports::ExclusiveFilePublishStatus::Failed);
    REQUIRE_FALSE(result.diagnostic.empty());
    REQUIRE_FALSE(std::filesystem::exists(destination));
}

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
    REQUIRE(result.message == "O banco de destino ja existe");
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

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.ok);
    std::vector<std::filesystem::path> kept;
    for (const auto& entry : std::filesystem::directory_iterator(dataDirectory)) {
        if (entry.path().filename().string().starts_with("ssas.db.corrompido-")) {
            kept.push_back(entry.path());
        }
    }
    REQUIRE(kept.size() == 1);
    REQUIRE(readBytes(kept.front()) == damaged);
    REQUIRE(result.diagnostic.find(kept.front().filename().string()) != std::string::npos);
    ssa::infra::sqlite::SqliteConnection database(databasePath,
                                                  ssa::infra::sqlite::SqliteOpenMode::ReadOnly);
    REQUIRE(scalarText(database.handle(), "PRAGMA integrity_check") == "ok");
    REQUIRE(scalarText(database.handle(), "SELECT COUNT(*) FROM ssa_table") == "0");
}

TEST_CASE("hasSqliteHeader is true only for a file that starts with the SQLite header") {
    const TemporaryDirectory temporary;
    const auto sqlite = temporary.path() / "real.db";
    const auto empty = temporary.path() / "empty.db";
    const auto other = temporary.path() / "other.db";
    std::ofstream{sqlite, std::ios::binary} << std::string_view{"SQLite format 3\0", 16} << "x";
    std::ofstream{empty, std::ios::binary}.close();
    std::ofstream{other, std::ios::binary} << "not a database at all";

    REQUIRE(ssa::infra::importing::hasSqliteHeader(sqlite));
    REQUIRE_FALSE(ssa::infra::importing::hasSqliteHeader(empty));
    REQUIRE_FALSE(ssa::infra::importing::hasSqliteHeader(other));
    REQUIRE_FALSE(ssa::infra::importing::hasSqliteHeader(temporary.path() / "missing.db"));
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

TEST_CASE("isEmptyRegularFile is true only for an existing regular file of 0 bytes") {
    const TemporaryDirectory temporary;
    const auto empty = temporary.path() / "empty.db";
    const auto filled = temporary.path() / "filled.db";
    const auto folder = temporary.path() / "ssas.db";
    std::ofstream{empty, std::ios::binary}.close();
    std::ofstream{filled, std::ios::binary} << "x";
    std::filesystem::create_directories(folder);

    REQUIRE(ssa::infra::importing::isEmptyRegularFile(empty));
    REQUIRE_FALSE(ssa::infra::importing::isEmptyRegularFile(filled));
    REQUIRE_FALSE(ssa::infra::importing::isEmptyRegularFile(temporary.path() / "missing.db"));
    REQUIRE_FALSE(ssa::infra::importing::isEmptyRegularFile(folder));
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
    REQUIRE(result.message == "O banco de destino ja existe");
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
    REQUIRE(result.message == "O arquivo selecionado nao e um banco SQLite valido");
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

TEST_CASE("DataSetupPort reports missing required inputs without leaving a database") {
    const TemporaryDirectory temporary;
    ssa::infra::importing::DataSetupPort port(ssa::platform::publishFileExclusively);

    const auto missingDatabaseRoot = temporary.path() / "missing-database";
    const auto missingDatabase =
        port.execute({.action = ssa::ports::DataSetupAction::ImportDatabase,
                      .projectRoot = missingDatabaseRoot});
    REQUIRE_FALSE(missingDatabase.ok);
    REQUIRE_FALSE(missingDatabase.message.empty());
    REQUIRE_FALSE(std::filesystem::exists(missingDatabaseRoot / "data" / "ssas.db"));

    const auto missingXlsxRoot = temporary.path() / "missing-xlsx";
    const auto missingXlsx = port.execute(
        {.action = ssa::ports::DataSetupAction::ImportXlsx, .projectRoot = missingXlsxRoot});
    REQUIRE_FALSE(missingXlsx.ok);
    REQUIRE_FALSE(missingXlsx.message.empty());
    REQUIRE_FALSE(std::filesystem::exists(missingXlsxRoot / "data" / "ssas.db"));
}

TEST_CASE("DataSetupPort rejects an invalid action without creating a database") {
    const TemporaryDirectory temporary;
    const auto projectRoot = temporary.path() / "invalid-action";
    ssa::infra::importing::DataSetupPort port(ssa::platform::publishFileExclusively);

    const auto result = port.execute(
        {.action = static_cast<ssa::ports::DataSetupAction>(99), .projectRoot = projectRoot});

    REQUIRE_FALSE(result.ok);
    REQUIRE_FALSE(result.message.empty());
    REQUIRE_FALSE(std::filesystem::exists(projectRoot / "data" / "ssas.db"));
}

TEST_CASE("DataSetupPort removes only its copied destination after validation failure") {
    const TemporaryDirectory temporary;
    const auto source = temporary.path() / "invalid.db";
    {
        std::ofstream output(source, std::ios::binary);
        output << "not-a-sqlite-database";
    }
    const auto sourceBytes = readBytes(source);
    const auto projectRoot = temporary.path() / "selected-root";
    ssa::infra::importing::DataSetupPort port(ssa::platform::publishFileExclusively);

    const auto result = port.execute({.action = ssa::ports::DataSetupAction::ImportDatabase,
                                      .projectRoot = projectRoot,
                                      .sourceDatabase = source});

    REQUIRE_FALSE(result.ok);
    REQUIRE_FALSE(result.diagnostic.empty());
    REQUIRE_FALSE(std::filesystem::exists(projectRoot / "data" / "ssas.db"));
    REQUIRE(readBytes(source) == sourceBytes);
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
