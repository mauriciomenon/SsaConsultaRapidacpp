// Implementation of SqliteSsaRepository: running the built queries inside read transactions,
// with the search index and the derived-count summary when available.

#include "infra/sqlite/SqliteSsaRepository.h"

#include "domain/WhitespaceTrim.h"
#include "infra/sqlite/SqliteDatabaseWriteLock.h"
#include "infra/sqlite/SqliteProgressHandler.h"
#include "ports/OperationError.h"
#include "query/SqlQueryText.h"

#include <atomic>
#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <stop_token>
#include <string_view>
#include <system_error>
#include <utility>

namespace ssa::infra::sqlite {

    namespace {

        // What every read of the main window opens (owner 2026-12-16, P180 (b)): a connection that
        // waits kMainWindowReadBusyWait while an import writes the database, and a progress
        // handler, both bound to the stop token. The semaphores signal the tests that the wait or
        // the work began.
        struct MainWindowRead {
            MainWindowRead(const std::filesystem::path& path, const SqliteOpenMode mode,
                           const std::stop_token& stopToken,
                           SqliteSynchronizationSemaphore* busyEntered = nullptr,
                           SqliteSynchronizationSemaphore* progressEntered = nullptr)
                : connection(path, mode),
                  busy(connection.handle(), stopToken, kMainWindowReadBusyWait, busyEntered),
                  progress(connection.handle(), stopToken, progressEntered) {}
            MainWindowRead(const std::filesystem::path& path, const SqliteOpenMode mode,
                           const std::stop_token& stopToken,
                           const SqliteSsaRepository::SynchronizationSignals& synchronization)
                : MainWindowRead(path, mode, stopToken, synchronization.busyEntered.get(),
                                 synchronization.progressEntered.get()) {}

            [[nodiscard]] sqlite3* handle() const noexcept {
                return connection.handle();
            }
            [[nodiscard]] const std::atomic_bool* cancel() const noexcept {
                return busy.cancellationObserved();
            }

            SqliteConnection connection;
            SqliteBusyHandler busy;
            SqliteProgressHandler progress;
        };

        // The search index only serves general-search terms; other queries skip its fingerprint.
        bool hasGeneralSearch(const domain::SsaPageRequest& request) {
            return !domain::trimWhitespace(request.searchText).empty();
        }

        bool hasGeneralSearch(const domain::DistinctValuesRequest& request) {
            return !request.filter.generalTerms.empty();
        }

        bool requestUsesDerivedCount(const domain::SsaPageRequest& request) {
            return std::ranges::any_of(request.visibleColumns,
                                       domain::ColumnCatalog::isDerivedCountColumn) ||
                   domain::ColumnCatalog::isDerivedCountColumn(request.sort.columnKey) ||
                   request.visibleColumns.empty();
        }

        bool isReadonlyDiagnostic(const std::string_view diagnostic) {
            return diagnostic.find("readonly") != std::string_view::npos ||
                   diagnostic.find("read-only") != std::string_view::npos;
        }

        bool hasDerivedCountColumns(sqlite3* db, const std::string& tableName,
                                    const std::atomic_bool* busyCanceled) {
            SqliteStatement statement(
                db, "PRAGMA table_info(" + query::quoteTableIdentifier(tableName) + ")",
                busyCanceled);
            bool hasNumber = false;
            bool hasDerivation = false;
            while (statement.step()) {
                const auto name = statement.columnText(1);
                hasNumber = hasNumber || name == domain::kSsaNumberColumnKey;
                hasDerivation = hasDerivation || name == "derivada_de";
            }
            return hasNumber && hasDerivation;
        }

        void bindAll(SqliteStatement& statement, const std::vector<std::string>& bindings) {
            int index = 1;
            for (const auto& binding : bindings) {
                statement.bindTextOneBased(index, binding);
                ++index;
            }
        }

        std::shared_ptr<const domain::SsaRecord::SchemaIndex>
        readSchema(SqliteStatement& statement) {
            const int count = statement.columnCount();
            auto schema = std::make_shared<domain::SsaRecord::SchemaIndex>();
            schema->keys.reserve(static_cast<std::size_t>(count));
            schema->indexByKey.reserve(static_cast<std::size_t>(count));
            for (int column = 0; column < count; ++column) {
                const auto key = statement.columnName(column);
                schema->indexByKey.emplace(key, static_cast<std::size_t>(column));
                schema->keys.push_back(key);
            }
            return schema;
        }

        domain::SsaRecord readRecord(SqliteStatement& statement,
                                     std::shared_ptr<const domain::SsaRecord::SchemaIndex> schema) {
            std::vector<std::string> values(schema->keys.size());
            for (int column = 0; column < statement.columnCount(); ++column) {
                values[static_cast<std::size_t>(column)] = statement.columnText(column);
            }
            return domain::SsaRecord{std::move(schema), std::move(values)};
        }

    } // namespace

    SqliteSsaRepository::SqliteSsaRepository(std::filesystem::path dbPath)
        : SqliteSsaRepository(std::move(dbPath), query::SqlQueryBuilder{}) {}

    SqliteSsaRepository::SqliteSsaRepository(std::filesystem::path dbPath, const Mode mode,
                                             std::shared_ptr<const void> storageOwner)
        : SqliteSsaRepository(std::move(dbPath), mode == Mode::Live) {
        storageOwner_ = std::move(storageOwner);
        if (mode == Mode::Frozen) {
            openMode_ = SqliteOpenMode::ReadOnly;
            derivedCountSummaryAvailable_ = true;
        }
    }

    SqliteSsaRepository::SqliteSsaRepository(std::filesystem::path dbPath,
                                             const bool enableSearchIndex)
        : SqliteSsaRepository(
              std::move(dbPath), query::SqlQueryBuilder{},
              [] { return std::chrono::steady_clock::now(); }, {}, enableSearchIndex) {}

    SqliteSsaRepository::SqliteSsaRepository(std::filesystem::path dbPath,
                                             query::SqlQueryBuilder queryBuilder)
        : SqliteSsaRepository(std::move(dbPath), std::move(queryBuilder),
                              [] { return std::chrono::steady_clock::now(); }, {}) {}

    SqliteSsaRepository::SqliteSsaRepository(std::filesystem::path dbPath,
                                             query::SqlQueryBuilder queryBuilder,
                                             DerivedCountCooldownNow now)
        : SqliteSsaRepository(std::move(dbPath), std::move(queryBuilder), std::move(now), {}) {}

    SqliteSsaRepository::SqliteSsaRepository(
        std::filesystem::path dbPath, query::SqlQueryBuilder queryBuilder,
        DerivedCountCooldownNow now,
        const SynchronizationSignals& synchronization, // NOLINT(modernize-pass-by-value)
        const bool enableSearchIndex)
        : dbPath_(std::move(dbPath)), queryBuilder_(std::move(queryBuilder)), now_(std::move(now)),
          synchronization_(synchronization),
          searchIndex_(dbPath_, enableSearchIndex && queryBuilder_.rawTableName() == "ssa_table") {}

    bool SqliteSsaRepository::ensureDerivedCountSummary(const std::stop_token stopToken) const {
        throwIfCanceled(stopToken);
        {
            std::unique_lock guard(derivedCountSummaryMutex_);
            if (derivedCountSummaryAvailable_) {
                return true;
            }
            if (derivedCountSummaryUnsupported_ || derivedCountSummaryInitializing_ ||
                now_() < derivedCountSummaryRetryAfter_) {
                return false;
            }
            derivedCountSummaryInitializing_ = true;
        }

        const auto markAvailable = [this] {
            std::unique_lock guard(derivedCountSummaryMutex_);
            derivedCountSummaryAvailable_ = true;
            derivedCountSummaryFailure_ = DerivedCountSummaryFailure::None;
            derivedCountSummaryRetryAfter_ = {};
            derivedCountSummaryInitializing_ = false;
        };
        try {
            {
                // Every start after the first finds it ready: no write transaction for a long
                // reader to fail (owner, 2026-11-23: "database is locked" when opening the app).
                const SqliteConnection sqlite(dbPath_, SqliteOpenMode::ReadOnly);
                SqliteBusyHandler busy(sqlite.handle(), stopToken, kMainWindowReadBusyWait);
                if (derivedCountSummaryReady(sqlite.handle(), queryBuilder_.rawTableName(),
                                             busy.cancellationObserved())) {
                    markAvailable();
                    return true;
                }
            }
            const SqliteDatabaseWriteLock writeLock(dbPath_);
            if (!writeLock.acquired()) {
                const auto failure = writeLock.error() == QLockFile::LockFailedError
                                         ? DerivedCountSummaryFailure::LockHeld
                                         : DerivedCountSummaryFailure::LockError;
                bool shouldLog = false;
                {
                    std::unique_lock guard(derivedCountSummaryMutex_);
                    shouldLog = derivedCountSummaryFailure_ != failure;
                    derivedCountSummaryFailure_ = failure;
                    derivedCountSummaryRetryAfter_ = now_() + std::chrono::seconds{1};
                    derivedCountSummaryInitializing_ = false;
                }
                if (shouldLog) {
                    std::clog << "sqlite derived count summary unavailable while database write "
                                 "lock cannot be acquired: "
                              << writeLock.diagnostic() << '\n';
                }
                return false;
            }
            if (synchronization_.derivedCountWriteLockAcquired != nullptr) {
                synchronization_.derivedCountWriteLockAcquired->release();
            }
            SqliteConnection sqlite(dbPath_, SqliteOpenMode::ReadWrite);
            SqliteBusyHandler busy(sqlite.handle(), stopToken, kDefaultBusyWait,
                                   synchronization_.busyEntered.get());
            SqliteProgressHandler progress(sqlite.handle(), stopToken);
            // Another process may have created it while this one waited for the lock.
            if (derivedCountSummaryReady(sqlite.handle(), queryBuilder_.rawTableName(),
                                         busy.cancellationObserved())) {
                markAvailable();
                return true;
            }
            if (!hasDerivedCountColumns(sqlite.handle(), queryBuilder_.rawTableName(),
                                        busy.cancellationObserved())) {
                std::unique_lock guard(derivedCountSummaryMutex_);
                derivedCountSummaryUnsupported_ = true;
                derivedCountSummaryInitializing_ = false;
                return false;
            }
            SqliteWriteTransaction transaction(sqlite.handle(), busy.cancellationObserved());
            ssa::infra::sqlite::ensureDerivedCountSummary(
                sqlite.handle(), queryBuilder_.rawTableName(),
                domain::ColumnCatalog::schemaColumns(), busy.cancellationObserved());
            transaction.commit();
            markAvailable();
            return true;
        } catch (const ports::OperationError& error) {
            // Lock audit 2026-12-10 (R3): a reader refusing the commit is retried as readonly is.
            const bool locked = isDatabaseLocked(error);
            if (!locked && !isReadonlyDiagnostic(error.diagnostic())) {
                std::unique_lock guard(derivedCountSummaryMutex_);
                derivedCountSummaryInitializing_ = false;
                throw;
            }
            const auto failure = locked ? DerivedCountSummaryFailure::LockHeld
                                        : DerivedCountSummaryFailure::Readonly;
            bool shouldLog = false;
            {
                std::unique_lock guard(derivedCountSummaryMutex_);
                shouldLog = derivedCountSummaryFailure_ != failure;
                derivedCountSummaryFailure_ = failure;
                derivedCountSummaryRetryAfter_ = now_() + std::chrono::seconds{1};
                derivedCountSummaryInitializing_ = false;
            }
            if (shouldLog) {
                std::clog << (locked ? "sqlite derived count summary unavailable while the "
                                       "database is in use: "
                                     : "sqlite derived count summary unavailable in readonly "
                                       "database: ")
                          << error.diagnostic() << '\n';
            }
            return false;
        } catch (const std::runtime_error& error) {
            if (!isReadonlyDiagnostic(error.what())) {
                std::unique_lock guard(derivedCountSummaryMutex_);
                derivedCountSummaryInitializing_ = false;
                throw;
            }
            bool shouldLog = false;
            {
                std::unique_lock guard(derivedCountSummaryMutex_);
                shouldLog = derivedCountSummaryFailure_ != DerivedCountSummaryFailure::Readonly;
                derivedCountSummaryFailure_ = DerivedCountSummaryFailure::Readonly;
                derivedCountSummaryRetryAfter_ = now_() + std::chrono::seconds{1};
                derivedCountSummaryInitializing_ = false;
            }
            if (shouldLog) {
                std::clog << "sqlite derived count summary unavailable in readonly database: "
                          << error.what() << '\n';
            }
            return false;
        } catch (...) {
            std::unique_lock guard(derivedCountSummaryMutex_);
            derivedCountSummaryInitializing_ = false;
            throw;
        }
    }

    query::SqlQueryBuilder
    SqliteSsaRepository::requestBuilder(sqlite3* db, const bool generalSearch,
                                        const std::stop_token& stopToken) const {
        return query::SqlQueryBuilder{queryBuilder_.rawTableName(),
                                      generalSearch && searchIndex_.attachIfCurrent(db, stopToken),
                                      openMode_ == SqliteOpenMode::ReadOnly ? "ssa_relation_context"
                                                                            : ""};
    }

    domain::SsaPageResult SqliteSsaRepository::page(const domain::SsaPageRequest& request,
                                                    std::stop_token stopToken) const {
        const bool usesDerivedCount =
            requestUsesDerivedCount(request) && ensureDerivedCountSummary(stopToken);
        const MainWindowRead read(dbPath_, openMode_, stopToken, synchronization_);
        SqliteReadTransaction transaction(read.handle(), stopToken, read.cancel());
        const auto builder = requestBuilder(read.handle(), hasGeneralSearch(request), stopToken);
        const auto queries = builder.build(request, usesDerivedCount);

        domain::SsaPageResult result;
        result.totalRows = executeCount(read.handle(), queries.count, stopToken, read.cancel());
        result.pageIndex = request.pageIndex;
        result.pageSize = request.pageSize;
        result.rows = executeRows(read.handle(), queries.page, stopToken, read.cancel());
        transaction.commit();

        return result;
    }

    std::size_t SqliteSsaRepository::count(const domain::SsaPageRequest& request,
                                           std::stop_token stopToken) const {
        const MainWindowRead read(dbPath_, openMode_, stopToken);
        SqliteReadTransaction transaction(read.handle(), stopToken, read.cancel());
        const auto builder = requestBuilder(read.handle(), hasGeneralSearch(request), stopToken);
        const auto result =
            executeCount(read.handle(), builder.buildCount(request), stopToken, read.cancel());
        transaction.commit();
        return result;
    }

    std::optional<domain::SsaRecord>
    SqliteSsaRepository::recordBySsaNumber(const domain::SsaNumber& number,
                                           std::stop_token stopToken) const {
        const auto query = queryBuilder_.buildRecordBySsaNumber(number);
        const MainWindowRead read(dbPath_, openMode_, stopToken);
        SqliteStatement statement(read.handle(), query.record.sql, read.cancel());
        bindAll(statement, query.record.bindings);
        if (!statement.step()) {
            return std::nullopt;
        }
        throwIfCanceled(stopToken);
        return readRecord(statement, readSchema(statement));
    }

    std::vector<std::string>
    SqliteSsaRepository::distinctValues(const domain::DistinctValuesRequest& request,
                                        std::stop_token stopToken) const {
        const MainWindowRead read(dbPath_, openMode_, stopToken);
        SqliteReadTransaction transaction(read.handle(), stopToken, read.cancel());
        const auto builder = requestBuilder(read.handle(), hasGeneralSearch(request), stopToken);
        const auto query = builder.buildDistinctValues(request);
        SqliteStatement statement(read.handle(), query.sql, read.cancel());
        bindAll(statement, query.bindings);

        std::vector<std::string> values;
        while (statement.step()) {
            throwIfCanceled(stopToken);
            const auto value = statement.columnText(0);
            if (!value.empty()) {
                values.push_back(value);
            }
        }
        transaction.commit();
        return values;
    }

    std::size_t SqliteSsaRepository::maxValueLength(const std::string_view columnKey,
                                                    std::stop_token stopToken) const {
        const auto query = queryBuilder_.buildMaxValueLength(columnKey);
        const MainWindowRead read(dbPath_, openMode_, stopToken);
        return executeCount(read.handle(), query, stopToken, read.cancel());
    }

    std::vector<domain::SsaDerivadaEntry>
    SqliteSsaRepository::derivadasDiretas(const domain::SsaNumber& number,
                                          std::stop_token stopToken) const {
        const auto query = queryBuilder_.buildDirectDerivations(number);
        const MainWindowRead read(dbPath_, openMode_, stopToken);
        SqliteStatement statement(read.handle(), query.sql, read.cancel());
        bindAll(statement, query.bindings);
        std::vector<domain::SsaDerivadaEntry> entries;
        while (statement.step()) {
            throwIfCanceled(stopToken);
            domain::SsaDerivadaEntry entry;
            entry.number = statement.columnText(0);
            entry.situacao = statement.columnText(1);
            if (!entry.number.empty()) {
                entries.push_back(std::move(entry));
            }
        }
        return entries;
    }

    ports::SsaReadResult SqliteSsaRepository::readAll(const domain::SsaPageRequest& request,
                                                      ports::SsaRecordConsumer consume,
                                                      std::stop_token stopToken) const {
        // P114: one query for every page size. consumeRows already hands rows over one at a
        // time, so LIMIT/OFFSET chunks bounded nothing: each chunk re-ran the filter and the
        // sort, skipped a growing prefix, and could repeat or drop rows tied in the sort.
        auto unpaged = request;
        unpaged.pageIndex = 0;
        unpaged.pageSize = 0;
        const bool usesDerivedCount =
            requestUsesDerivedCount(unpaged) && ensureDerivedCountSummary(stopToken);
        const MainWindowRead read(dbPath_, openMode_, stopToken, synchronization_);
        SqliteReadTransaction transaction(read.handle(), stopToken, read.cancel());
        const auto builder = requestBuilder(read.handle(), hasGeneralSearch(unpaged), stopToken);
        const auto query = builder.buildRows(unpaged, usesDerivedCount);
        const auto result = consumeRows(read.handle(), query, consume, stopToken, read.cancel());
        if (result.ok()) {
            transaction.commit();
        }
        return result;
    }

    std::vector<domain::SsaExecutadasReportRow>
    SqliteSsaRepository::executadasReport(const domain::SsaPageRequest& request,
                                          const bool byDivision,
                                          const std::stop_token stopToken) const {
        const MainWindowRead read(dbPath_, openMode_, stopToken);
        SqliteReadTransaction transaction(read.handle(), stopToken, read.cancel());
        const auto builder = requestBuilder(read.handle(), hasGeneralSearch(request), stopToken);
        const auto query = builder.buildExecutadasReport(request, byDivision);
        SqliteStatement statement(read.handle(), query.sql, read.cancel());
        bindAll(statement, query.bindings);

        std::vector<domain::SsaExecutadasReportRow> rows;
        while (statement.step()) {
            throwIfCanceled(stopToken);
            rows.push_back(domain::SsaExecutadasReportRow{
                statement.columnText(0), statement.columnText(1), statement.columnText(2),
                static_cast<int>(statement.columnInt64(3))});
        }
        transaction.commit();
        return rows;
    }

    std::size_t SqliteSsaRepository::executeCount(sqlite3* db, const query::SqlQuery& query,
                                                  [[maybe_unused]] const std::stop_token& stopToken,
                                                  const std::atomic_bool* busyCanceled) {
        SqliteStatement statement(db, query.sql, busyCanceled);
        bindAll(statement, query.bindings);
        if (!statement.step()) {
            throw std::runtime_error("sqlite count query did not return a result");
        }
        return static_cast<std::size_t>(statement.columnInt64(0));
    }

    std::vector<domain::SsaRecord>
    SqliteSsaRepository::executeRows(sqlite3* db, const query::SqlQuery& query,
                                     const std::stop_token& stopToken,
                                     const std::atomic_bool* busyCanceled) {
        std::vector<domain::SsaRecord> rows;
        const auto result = consumeRows(
            db, query,
            [&rows](const domain::SsaRecord& row) {
                rows.push_back(row);
                return std::nullopt;
            },
            stopToken, busyCanceled);
        if (!result.ok()) {
            throw std::runtime_error(result.error);
        }
        return rows;
    }

    ports::SsaReadResult SqliteSsaRepository::consumeRows(sqlite3* db, const query::SqlQuery& query,
                                                          const ports::SsaRecordConsumer& consume,
                                                          const std::stop_token& stopToken,
                                                          const std::atomic_bool* busyCanceled) {
        SqliteStatement statement(db, query.sql, busyCanceled);
        bindAll(statement, query.bindings);

        std::size_t rowCount = 0;
        std::shared_ptr<const domain::SsaRecord::SchemaIndex> schema;
        while (statement.step()) {
            throwIfCanceled(stopToken);
            if (!schema) {
                schema = readSchema(statement);
            }
            auto record = readRecord(statement, schema);
            ++rowCount;
            if (auto error = consume(record); error.has_value()) {
                return {rowCount, *error};
            }
            throwIfCanceled(stopToken);
        }
        return {rowCount, {}};
    }

} // namespace ssa::infra::sqlite
