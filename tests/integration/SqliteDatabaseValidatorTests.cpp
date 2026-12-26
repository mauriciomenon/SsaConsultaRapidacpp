// Catch2 tests of the SQLite database validator: invalid, future, damaged, locked and unreadable
// databases.
#include "domain/ColumnCatalog.h"
#include "infra/sqlite/SqliteDatabaseValidator.h"
#include "qt/FilesystemPath.h"

#include <catch2/catch_test_macros.hpp>

#include <QTemporaryDir>

#include <sqlite3.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stop_token>
#include <string>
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

    void executeSql(const std::filesystem::path& path, const std::string& sql) {
        sqlite3* database = nullptr;
        const auto sqlitePath = ssa::qt::toUtf8(path);
        REQUIRE(sqlite3_open(sqlitePath.c_str(), &database) == SQLITE_OK);
        char* error = nullptr;
        const int result = sqlite3_exec(database, sql.c_str(), nullptr, nullptr, &error);
        if (error != nullptr) {
            sqlite3_free(error);
        }
        REQUIRE(result == SQLITE_OK);
        REQUIRE(sqlite3_close(database) == SQLITE_OK);
    }

    std::string compatibleSchema(const bool useAffinityVariants = false,
                                 const std::string& wrongAffinityColumn = {}) {
        std::ostringstream sql;
        sql << "CREATE TABLE ssa_table (";
        auto columns = ssa::domain::ColumnCatalog::storageColumns();
        if (useAffinityVariants) {
            std::ranges::reverse(columns);
        }
        for (std::size_t index = 0; index < columns.size(); ++index) {
            if (index > 0) {
                sql << ", ";
            }
            const auto& column = columns[index];
            sql << '"' << column.key << "\" ";
            if (column.key == wrongAffinityColumn) {
                sql << (column.type == ssa::domain::ColumnType::Integer ? "TEXT" : "INTEGER");
            } else {
                sql << (column.type == ssa::domain::ColumnType::Integer
                            ? (useAffinityVariants ? "BIGINT" : "INTEGER")
                            : (useAffinityVariants ? "VARCHAR(255)" : "TEXT"));
            }
            if (column.key == "id") {
                sql << " PRIMARY KEY";
            }
        }
        if (useAffinityVariants) {
            sql << ", extra_metadata BLOB";
        }
        sql << ')';
        return sql.str();
    }

    // While it lives it is the default VFS, and the main database file it opens fails every read
    // longer than the 100-byte file header with readError. sqlite3_open_v2 reads only that
    // header, so the failure reaches the validator in its first query, as a failing disk would.
    // The file keeps the object of the base VFS; only its method table is a changed copy.
    class FailingPageReadVfs final {
      public:
        explicit FailingPageReadVfs(const int readError) {
            base_ = sqlite3_vfs_find(nullptr);
            REQUIRE(base_ != nullptr);
            readError_ = readError;
            vfs_ = *base_;
            vfs_.zName = "ssa_failing_page_read";
            vfs_.xOpen = &FailingPageReadVfs::openFile;
            REQUIRE(sqlite3_vfs_register(&vfs_, 1) == SQLITE_OK);
        }

        ~FailingPageReadVfs() {
            sqlite3_vfs_unregister(&vfs_);
        }

        FailingPageReadVfs(const FailingPageReadVfs&) = delete;
        FailingPageReadVfs& operator=(const FailingPageReadVfs&) = delete;

      private:
        static constexpr int kFileHeaderBytes = 100;

        static int openFile(sqlite3_vfs*, const char* name, sqlite3_file* file, const int flags,
                            int* outFlags) {
            const int result = base_->xOpen(base_, name, file, flags, outFlags);
            if (result == SQLITE_OK && (flags & SQLITE_OPEN_MAIN_DB) != 0) {
                baseMethods_ = file->pMethods;
                failingMethods_ = *baseMethods_;
                // Version 1 has no xFetch: page reads go through xRead, never a memory map.
                failingMethods_.iVersion = 1;
                failingMethods_.xRead = &FailingPageReadVfs::readPage;
                file->pMethods = &failingMethods_;
            }
            return result;
        }

        static int readPage(sqlite3_file* file, void* buffer, const int amount,
                            const sqlite3_int64 offset) {
            return amount > kFileHeaderBytes ? readError_
                                             : baseMethods_->xRead(file, buffer, amount, offset);
        }

        inline static sqlite3_vfs* base_ = nullptr;
        inline static const sqlite3_io_methods* baseMethods_ = nullptr;
        inline static sqlite3_io_methods failingMethods_{};
        inline static int readError_ = SQLITE_OK;
        sqlite3_vfs vfs_{};
    };

} // namespace

TEST_CASE("database validator rejects missing and non-regular paths") {
    const TemporaryDirectory temporary;
    const ssa::infra::sqlite::SqliteDatabaseValidator validator;

    const auto missing = validator.validate(temporary.path() / "missing.db");
    REQUIRE(missing.status == ssa::ports::DatabaseValidationStatus::Invalid);
    REQUIRE(missing.message == "O arquivo de banco n\xC3\xA3o existe");

    const auto directory = validator.validate(temporary.path());
    REQUIRE(directory.status == ssa::ports::DatabaseValidationStatus::Invalid);
    REQUIRE(directory.message == "O caminho selecionado n\xC3\xA3o \xC3\xA9 um arquivo regular");
}

TEST_CASE("database validator tells a folder out of reach from a missing file") {
    const TemporaryDirectory temporary;
    const ssa::infra::sqlite::SqliteDatabaseValidator validator;
    // A share that is down looks like the first one. The second fails with an error instead of "not
    // found": the name is longer than a file system takes (Windows answers "not found" for it).
    std::vector paths{temporary.path() / "gone" / "ssas.db"};
#ifndef _WIN32
    paths.push_back(temporary.path() / std::string(300, 'a'));
#endif
    for (const auto& path : paths) {
        const auto result = validator.validate(path);
        INFO(result.diagnostic);
        REQUIRE(result.status == ssa::ports::DatabaseValidationStatus::Failed);
        REQUIRE(result.message ==
                "Sem acesso \xC3\xA0 pasta do banco (rede, permiss\xC3\xA3o ou pasta removida)");
        REQUIRE_FALSE(result.diagnostic.empty());
    }
}

TEST_CASE("database validator rejects invalid SQLite and missing table") {
    const TemporaryDirectory temporary;
    const ssa::infra::sqlite::SqliteDatabaseValidator validator;
    const auto invalidPath = temporary.path() / "invalid.db";
    {
        std::ofstream invalid{invalidPath};
        invalid << "not sqlite";
    }

    const auto invalid = validator.validate(invalidPath);
    REQUIRE(invalid.status == ssa::ports::DatabaseValidationStatus::Invalid);
    REQUIRE(invalid.message == "O arquivo n\xC3\xA3o \xC3\xA9 um banco SQLite v\xC3\xA1lido");

    const auto missingTablePath = temporary.path() / "missing_table.db";
    executeSql(missingTablePath, "CREATE TABLE another_table (id INTEGER)");
    const auto missingTable = validator.validate(missingTablePath);
    REQUIRE(missingTable.status == ssa::ports::DatabaseValidationStatus::Invalid);
    REQUIRE(missingTable.message == "O banco n\xC3\xA3o cont\xC3\xA9m a tabela ssa_table");
}

TEST_CASE("database validator rejects incompatible and empty ssa_table") {
    const TemporaryDirectory temporary;
    const ssa::infra::sqlite::SqliteDatabaseValidator validator;

    const auto incompatiblePath = temporary.path() / "incompatible.db";
    executeSql(incompatiblePath, "CREATE TABLE ssa_table (id INTEGER PRIMARY KEY)");
    const auto incompatible = validator.validate(incompatiblePath);
    REQUIRE(incompatible.status == ssa::ports::DatabaseValidationStatus::Invalid);
    REQUIRE(incompatible.message == "Schema incompat\xC3\xADvel: coluna ausente numero_ssa");

    const auto emptyPath = temporary.path() / "empty.db";
    executeSql(emptyPath, compatibleSchema());
    const auto empty = validator.validate(emptyPath);
    REQUIRE(empty.status == ssa::ports::DatabaseValidationStatus::Invalid);
    REQUIRE(empty.message == "A tabela ssa_table n\xC3\xA3o cont\xC3\xA9m registros");
}

TEST_CASE("database validator accepts legacy and current populated databases read-only") {
    const TemporaryDirectory temporary;
    const ssa::infra::sqlite::SqliteDatabaseValidator validator;
    for (const int version : {0, ssa::domain::ColumnCatalog::legacySchemaVersion()}) {
        const auto databasePath = temporary.path() / ("valid_" + std::to_string(version) + ".db");
        executeSql(databasePath, compatibleSchema(true));
        executeSql(databasePath, "INSERT INTO ssa_table (id, numero_ssa) VALUES (1, 'SSA-1')");
        executeSql(databasePath, "PRAGMA user_version = " + std::to_string(version));

        std::filesystem::permissions(databasePath, std::filesystem::perms::owner_read,
                                     std::filesystem::perm_options::replace);
        const auto result = validator.validate(databasePath);
        std::filesystem::permissions(databasePath, std::filesystem::perms::owner_all,
                                     std::filesystem::perm_options::replace);

        INFO(version);
        REQUIRE(result.status == ssa::ports::DatabaseValidationStatus::Valid);
        REQUIRE(result.message.empty());
    }
}

TEST_CASE("database validator rejects a populated future schema") {
    const TemporaryDirectory temporary;
    const auto databasePath = temporary.path() / "future.db";
    executeSql(databasePath, compatibleSchema());
    executeSql(databasePath, "INSERT INTO ssa_table (id, numero_ssa) VALUES (1, 'SSA-1')");
    executeSql(databasePath,
               "PRAGMA user_version = " +
                   std::to_string(ssa::domain::ColumnCatalog::legacySchemaVersion() + 1));

    const ssa::infra::sqlite::SqliteDatabaseValidator validator;
    const auto result = validator.validate(databasePath);

    REQUIRE(result.status == ssa::ports::DatabaseValidationStatus::Invalid);
    REQUIRE(result.message ==
            "Schema incompat\xC3\xADvel: vers\xC3\xA3o 2 n\xC3\xA3o suportada (aceitas 0 e 1)");
}

TEST_CASE("P96 database validator reports a database damaged inside a valid header") {
    const TemporaryDirectory temporary;
    const auto databasePath = temporary.path() / "damaged.db";
    executeSql(databasePath, compatibleSchema());
    executeSql(databasePath, "PRAGMA page_size = 4096; VACUUM;"
                             "WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i + 1 FROM n "
                             "WHERE i < 400) INSERT INTO ssa_table (id, numero_ssa, descricao_ssa) "
                             "SELECT i, 'SSA-' || i, printf('%.300c', 'x') FROM n");
    {
        // Page 3 holds ssa_table rows; the 16-byte header on page 1 stays intact.
        std::fstream file(databasePath, std::ios::in | std::ios::out | std::ios::binary);
        file.seekp(4096 * 2);
        const std::string garbage(4096, '\xff');
        file.write(garbage.data(), static_cast<std::streamsize>(garbage.size()));
    }

    const ssa::infra::sqlite::SqliteDatabaseValidator validator;
    const auto result = validator.validate(databasePath);

    INFO(result.diagnostic);
    REQUIRE(result.status == ssa::ports::DatabaseValidationStatus::Invalid);
    REQUIRE(result.message ==
            "O banco est\xC3\xA1 danificado (a verifica\xC3\xA7\xC3\xA3o de integridade falhou)");
    REQUIRE_FALSE(result.diagnostic.empty());
}

TEST_CASE("database validator reports a database locked by another program as in use") {
    const TemporaryDirectory temporary;
    const auto databasePath = temporary.path() / "locked.db";
    executeSql(databasePath, compatibleSchema());
    executeSql(databasePath, "INSERT INTO ssa_table (id, numero_ssa) VALUES (1, 'SSA-1')");

    // Another program (the Python app importing) holds the write lock: a reader gets BUSY.
    sqlite3* holder = nullptr;
    const auto sqlitePath = ssa::qt::toUtf8(databasePath);
    REQUIRE(sqlite3_open(sqlitePath.c_str(), &holder) == SQLITE_OK);
    REQUIRE(sqlite3_exec(holder, "BEGIN EXCLUSIVE", nullptr, nullptr, nullptr) == SQLITE_OK);

    const ssa::infra::sqlite::SqliteDatabaseValidator validator;
    const auto result = validator.validate(databasePath);

    REQUIRE(sqlite3_exec(holder, "ROLLBACK", nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(holder) == SQLITE_OK);
    INFO(result.message);
    INFO(result.diagnostic);
    // The file is a good database; saying it is not SQLite would send the user to the wrong fix.
    REQUIRE(result.status == ssa::ports::DatabaseValidationStatus::Failed);
    REQUIRE(result.message == "O banco est\xC3\xA1 em uso por outro programa");
    REQUIRE_FALSE(result.diagnostic.empty());
}

TEST_CASE("P96 database validator reports a disk or permission failure while reading") {
    const TemporaryDirectory temporary;
    const auto databasePath = temporary.path() / "unreadable.db";
    executeSql(databasePath, compatibleSchema());
    executeSql(databasePath, "INSERT INTO ssa_table (id, numero_ssa) VALUES (1, 'SSA-1')");

    const ssa::infra::sqlite::SqliteDatabaseValidator validator;
    for (const int readError : {SQLITE_IOERR_READ, SQLITE_CANTOPEN, SQLITE_PERM}) {
        const auto result = [&] {
            const FailingPageReadVfs failingDisk(readError);
            return validator.validate(databasePath);
        }();

        INFO(readError);
        INFO(result.diagnostic);
        // A good file on a failing disk is not "not a SQLite database": the user checks the disk.
        REQUIRE(result.status == ssa::ports::DatabaseValidationStatus::Failed);
        REQUIRE(result.message ==
                "Falha de leitura do arquivo do banco (disco ou permiss\xC3\xA3o)");
        REQUIRE_FALSE(result.diagnostic.empty());
    }
}
