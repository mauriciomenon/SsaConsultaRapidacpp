// Implementation of classifyRescanChanges: the previous database attached to the candidate and
// the row-by-row comparison.

#include "infra/sqlite/SqliteRescanChangeClassifier.h"

#include "domain/SsaImportPolicy.h"
#include "domain/WhitespaceTrim.h"
#include "infra/sqlite/SqliteConnection.h"
#include "qt/FilesystemPath.h"
#include "query/SqlQueryText.h"

#include <cstring>
#include <system_error>

namespace ssa::infra::sqlite {

    namespace {

        // Non-null columns of the current row; the row id is neither business nor source data.
        domain::SsaImportPolicy::Values readRow(const SqliteStatement& statement) {
            domain::SsaImportPolicy::Values values;
            for (int index = 0; index < statement.columnCount(); ++index) {
                auto name = statement.columnName(index);
                if (name != "id" && sqlite3_column_type(statement.handle(), index) != SQLITE_NULL) {
                    values.emplace(std::move(name), statement.columnText(index));
                }
            }
            domain::SsaImportPolicy::dropNullValues(values);
            return values;
        }

        // Same columns with the same stored bytes: unchanged without the field comparison, which
        // is the common case of a rescan.
        bool sameStoredRow(const SqliteStatement& left, const SqliteStatement& right) {
            const int columns = left.columnCount();
            if (columns != right.columnCount()) {
                return false;
            }
            for (int index = 0; index < columns; ++index) {
                const char* name = sqlite3_column_name(left.handle(), index);
                if (std::strcmp(name, sqlite3_column_name(right.handle(), index)) != 0) {
                    return false;
                }
                if (std::strcmp(name, "id") == 0) {
                    continue;
                }
                const int type = sqlite3_column_type(left.handle(), index);
                if (type != sqlite3_column_type(right.handle(), index)) {
                    return false;
                }
                const auto* leftText = sqlite3_column_text(left.handle(), index);
                const auto* rightText = sqlite3_column_text(right.handle(), index);
                const int bytes = sqlite3_column_bytes(left.handle(), index);
                if (bytes != sqlite3_column_bytes(right.handle(), index) ||
                    (bytes > 0 && std::memcmp(leftText, rightText, bytes) != 0)) {
                    return false;
                }
            }
            return true;
        }

    } // namespace

    std::optional<RescanChangeCounts>
    classifyRescanChanges(const std::filesystem::path& previousDatabase,
                          const std::filesystem::path& candidateDatabase,
                          const std::string& tableName, const std::stop_token& stopToken,
                          const std::unordered_map<std::string, std::size_t>& winningSources) {
        if (!std::filesystem::is_regular_file(previousDatabase)) {
            return std::nullopt; // first import: nothing to compare against
        }
        const SqliteConnection connection(candidateDatabase, SqliteOpenMode::ReadOnly);
        sqlite3* db = connection.handle();
        {
            SqliteStatement attach(db, "ATTACH DATABASE ?1 AS previous");
            attach.bindTextOneBased(1, qt::toUtf8(previousDatabase));
            attach.executeAndReset();
        }
        SqliteReadTransaction transaction(db, stopToken);
        {
            SqliteStatement table(
                db, "SELECT 1 FROM previous.sqlite_master WHERE type = 'table' AND name = ?1");
            table.bindTextOneBased(1, tableName);
            if (!table.step()) {
                return std::nullopt;
            }
        }
        const auto quoted = query::quoteTableIdentifier(tableName);
        SqliteStatement candidates(db, "SELECT * FROM main." + quoted);
        SqliteStatement previous(db, "SELECT * FROM previous." + quoted + " WHERE numero_ssa = ?1");
        int numberColumn = -1;
        for (int index = 0; index < candidates.columnCount(); ++index) {
            if (candidates.columnName(index) == "numero_ssa") {
                numberColumn = index;
            }
        }
        if (numberColumn < 0) {
            return std::nullopt;
        }
        RescanChangeCounts counts;
        while (candidates.step()) {
            if (stopToken.stop_requested()) {
                throw std::system_error(std::make_error_code(std::errc::operation_canceled),
                                        "rescan change classification canceled");
            }
            const auto number = domain::trimWhitespace(candidates.columnText(numberColumn));
            if (number.empty()) {
                continue;
            }
            auto& sourceCounts = counts.bySource[winningSources.at(number)];
            previous.bindTextOneBased(1, number);
            if (!previous.step()) {
                ++counts.inserted;
                ++sourceCounts.rowsInserted;
            } else if (sameStoredRow(candidates, previous)) {
                ++counts.unchanged;
                ++sourceCounts.rowsUnchanged;
            } else {
                switch (domain::SsaImportPolicy::classifyChange(readRow(previous),
                                                                readRow(candidates))) {
                case domain::SsaImportPolicy::StoredChange::Unchanged:
                    ++counts.unchanged;
                    ++sourceCounts.rowsUnchanged;
                    break;
                case domain::SsaImportPolicy::StoredChange::Verified:
                    ++counts.verified;
                    ++sourceCounts.rowsVerified;
                    break;
                case domain::SsaImportPolicy::StoredChange::Updated:
                    ++counts.updated;
                    ++sourceCounts.rowsUpdated;
                    break;
                }
            }
            previous.resetAndClearBindings();
        }
        transaction.commit();
        return counts;
    }

} // namespace ssa::infra::sqlite
