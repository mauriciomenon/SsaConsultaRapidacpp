// Implementation of SqliteDatabaseValidator: the checks and the user message of each failure.

#include "infra/sqlite/SqliteDatabaseValidator.h"

#include "domain/AsciiText.h"

#include "domain/ColumnCatalog.h"
#include "infra/sqlite/SqliteConnection.h"
#include "infra/sqlite/SqliteProgressHandler.h"
#include "ports/OperationError.h"

#include <algorithm>
#include <filesystem>
#include <map>
#include <string>
#include <system_error>

namespace ssa::infra::sqlite {

    namespace {

        enum class SqliteAffinity {
            Integer,
            Text,
            Other,
        };

        SqliteAffinity affinity(const std::string& declaredType) {
            const auto type = domain::ascii::uppercase(declaredType);
            if (type.find("INT") != std::string::npos) {
                return SqliteAffinity::Integer;
            }
            if (type.find("CHAR") != std::string::npos || type.find("CLOB") != std::string::npos ||
                type.find("TEXT") != std::string::npos) {
                return SqliteAffinity::Text;
            }
            return SqliteAffinity::Other;
        }

        // Empty when the integrity check passes, else the first problem SQLite reports.
        std::string integrityProblem(sqlite3* database) {
            SqliteStatement check(database, "PRAGMA quick_check(1)");
            if (!check.step()) {
                return "quick_check returned no row";
            }
            auto result = check.columnText(0);
            return result == "ok" ? std::string{} : result;
        }

        constexpr const char* kDamagedDatabase =
            "O banco est\xC3\xA1 danificado (a verifica\xC3\xA7\xC3\xA3o de integridade falhou)";

        bool hasSsaTable(sqlite3* database) {
            return tableExists(database, std::string{domain::ColumnCatalog::schemaTableName()});
        }

        std::map<std::string, SqliteAffinity> schema(sqlite3* database) {
            std::map<std::string, SqliteAffinity> columns;
            SqliteStatement tableInfo(
                database,
                "PRAGMA table_info(" + std::string{domain::ColumnCatalog::schemaTableName()} + ")");
            while (tableInfo.step()) {
                columns.emplace(tableInfo.columnText(1), affinity(tableInfo.columnText(2)));
            }
            return columns;
        }

        ports::DatabaseValidationResult validateSchema(sqlite3* database) {
            SqliteStatement version(database, "PRAGMA user_version");
            if (!version.step()) {
                return {ports::DatabaseValidationStatus::Invalid,
                        "Schema incompat\xC3\xADvel: PRAGMA user_version indispon\xC3\xADvel",
                        {}};
            }
            const auto actualVersion = version.columnInt64(0);
            const auto legacyVersion = domain::ColumnCatalog::legacySchemaVersion();
            if (actualVersion != 0 && actualVersion != legacyVersion) {
                return {ports::DatabaseValidationStatus::Invalid,
                        "Schema incompat\xC3\xADvel: vers\xC3\xA3o " +
                            std::to_string(actualVersion) + " n\xC3\xA3o suportada (aceitas 0 e " +
                            std::to_string(legacyVersion) + ")",
                        {}};
            }
            const auto actual = schema(database);
            for (const auto& expected : domain::ColumnCatalog::schemaColumns()) {
                const auto found = actual.find(expected.key);
                // Both apps add valores_originais on the first real write, not at creation.
                if (found == actual.end() && expected.key == "valores_originais") {
                    continue;
                }
                if (found == actual.end()) {
                    return {ports::DatabaseValidationStatus::Invalid,
                            "Schema incompat\xC3\xADvel: coluna ausente " + expected.key,
                            {}};
                }
                const auto expectedAffinity = expected.type == domain::ColumnType::Integer
                                                  ? SqliteAffinity::Integer
                                                  : SqliteAffinity::Text;
                if (found->second != expectedAffinity) {
                    const auto name =
                        expectedAffinity == SqliteAffinity::Integer ? "INTEGER" : "TEXT";
                    return {ports::DatabaseValidationStatus::Invalid,
                            "Schema incompat\xC3\xADvel: " + expected.key +
                                " deve usar afinidade " + name,
                            {}};
                }
            }
            return {ports::DatabaseValidationStatus::Valid, {}, {}};
        }

        bool hasRecords(sqlite3* database) {
            SqliteStatement records(
                database, "SELECT 1 FROM " + std::string{domain::ColumnCatalog::schemaTableName()} +
                              " LIMIT 1");
            return records.step();
        }

    } // namespace

    ports::DatabaseValidationResult
    SqliteDatabaseValidator::validate(const std::filesystem::path& path,
                                      const std::stop_token stopToken) const {
        if (stopToken.stop_requested()) {
            return {ports::DatabaseValidationStatus::Canceled,
                    "Valida\xC3\xA7\xC3\xA3o do banco cancelada",
                    {}};
        }
        std::error_code error;
        const bool exists = std::filesystem::exists(path, error);
        // Windows answers "not found" for a file on a server it cannot reach: the file is only
        // known to be missing when its folder answers.
        std::error_code folderError;
        const bool folderAnswers = exists || !path.has_parent_path() ||
                                   std::filesystem::is_directory(path.parent_path(), folderError);
        if (error || !folderAnswers) {
            return {ports::DatabaseValidationStatus::Failed,
                    "Sem acesso \xC3\xA0 pasta do banco (rede, permiss\xC3\xA3o ou pasta removida)",
                    "database file error " + std::to_string(error.value()) + ", folder error " +
                        std::to_string(folderError.value())};
        }
        if (!exists) {
            return {ports::DatabaseValidationStatus::Invalid,
                    "O arquivo de banco n\xC3\xA3o existe",
                    {}};
        }
        if (!std::filesystem::is_regular_file(path, error) || error) {
            return {ports::DatabaseValidationStatus::Invalid,
                    "O caminho selecionado n\xC3\xA3o \xC3\xA9 um arquivo regular",
                    {}};
        }

        try {
            SqliteConnection connection(path, SqliteOpenMode::ReadOnly);
            SqliteProgressHandler progress(connection.handle(), stopToken);
            SqliteReadTransaction transaction(connection.handle(), stopToken);
            // P96 item 3, owner option B: the integrity check runs on switch and import only,
            // never on the normal start.
            if (auto problem = integrityProblem(connection.handle()); !problem.empty()) {
                return {ports::DatabaseValidationStatus::Invalid, kDamagedDatabase,
                        std::move(problem)};
            }
            if (!hasSsaTable(connection.handle())) {
                return {ports::DatabaseValidationStatus::Invalid,
                        "O banco n\xC3\xA3o cont\xC3\xA9m a tabela ssa_table",
                        {}};
            }
            if (auto result = validateSchema(connection.handle()); !result.valid()) {
                return result;
            }
            if (!hasRecords(connection.handle())) {
                return {ports::DatabaseValidationStatus::Invalid,
                        "A tabela ssa_table n\xC3\xA3o cont\xC3\xA9m registros",
                        {}};
            }
            transaction.commit();
            return {ports::DatabaseValidationStatus::Valid, {}, {}};
        } catch (const std::system_error& exception) {
            if (exception.code() == std::errc::operation_canceled) {
                return {ports::DatabaseValidationStatus::Canceled,
                        "Valida\xC3\xA7\xC3\xA3o do banco cancelada",
                        {}};
            }
            return {ports::DatabaseValidationStatus::Invalid,
                    "O arquivo n\xC3\xA3o \xC3\xA9 um banco SQLite v\xC3\xA1lido",
                    exception.what()};
        } catch (const ports::OperationError& exception) {
            // A good file that another program holds is not an invalid one. Only SQLITE_BUSY, as
            // isDatabaseLocked: SQLITE_LOCKED comes from this connection (audit 2026-12-10).
            const auto primaryCode = exception.nativeCode() & 0xFF;
            if (primaryCode == SQLITE_BUSY) {
                return {ports::DatabaseValidationStatus::Failed,
                        "O banco est\xC3\xA1 em uso por outro programa", exception.diagnostic()};
            }
            if (primaryCode == SQLITE_CORRUPT) {
                return {ports::DatabaseValidationStatus::Invalid, kDamagedDatabase,
                        exception.diagnostic()};
            }
            // A disk or permission failure says nothing about the file being a database.
            if (primaryCode == SQLITE_IOERR || primaryCode == SQLITE_CANTOPEN ||
                primaryCode == SQLITE_PERM) {
                return {ports::DatabaseValidationStatus::Failed,
                        "Falha de leitura do arquivo do banco (disco ou permiss\xC3\xA3o)",
                        exception.diagnostic()};
            }
            return {ports::DatabaseValidationStatus::Invalid,
                    "O arquivo n\xC3\xA3o \xC3\xA9 um banco SQLite v\xC3\xA1lido",
                    exception.diagnostic()};
        } catch (const std::exception& exception) {
            return {ports::DatabaseValidationStatus::Failed, "Falha ao validar o banco selecionado",
                    exception.what()};
        }
    }

} // namespace ssa::infra::sqlite
