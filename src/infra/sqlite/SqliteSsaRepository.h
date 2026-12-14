// SqliteSsaRepository: ports::ISsaRepository over SQLite (pages, counts, record lookup, distinct
// values, direct derivations, full reads) plus the executadas report. Synchronous.

#pragma once

#include "infra/sqlite/SqliteConnection.h"
#include "infra/sqlite/SqliteDerivedCountSummary.h"
#include "infra/sqlite/SqliteProgressHandler.h"
#include "infra/sqlite/SqliteSearchIndex.h"
#include "ports/IExecutadasReportPort.h"
#include "ports/ISsaRepository.h"
#include "query/SqlQueryBuilder.h"

#include <chrono>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>

namespace ssa::infra::sqlite {

    // Synchronous storage port implementation.
    // GUI callers must use presentation::PageQueryCoordinator or another worker boundary.
    class SqliteSsaRepository final : public ports::ISsaRepository,
                                      public ports::IExecutadasReportPort {
      public:
        enum class Mode { Live, Frozen };
        using DerivedCountCooldownNow = std::function<std::chrono::steady_clock::time_point()>;
        using SynchronizationSemaphore = SqliteSynchronizationSemaphore;

        struct SynchronizationSignals {
            std::shared_ptr<SynchronizationSemaphore> derivedCountWriteLockAcquired = nullptr;
            std::shared_ptr<SynchronizationSemaphore> busyEntered = nullptr;
            std::shared_ptr<SynchronizationSemaphore> progressEntered = nullptr;
        };

        explicit SqliteSsaRepository(std::filesystem::path dbPath);
        SqliteSsaRepository(std::filesystem::path dbPath, Mode mode,
                            std::shared_ptr<const void> storageOwner = nullptr);
        SqliteSsaRepository(std::filesystem::path dbPath, bool enableSearchIndex);
        SqliteSsaRepository(std::filesystem::path dbPath, query::SqlQueryBuilder queryBuilder);
        SqliteSsaRepository(std::filesystem::path dbPath, query::SqlQueryBuilder queryBuilder,
                            DerivedCountCooldownNow now);
        SqliteSsaRepository(std::filesystem::path dbPath, query::SqlQueryBuilder queryBuilder,
                            DerivedCountCooldownNow now,
                            const SynchronizationSignals& synchronization,
                            bool enableSearchIndex = true);

        [[nodiscard]] domain::SsaPageResult page(const domain::SsaPageRequest& request,
                                                 std::stop_token stopToken = {}) const override;

        [[nodiscard]] std::size_t count(const domain::SsaPageRequest& request,
                                        std::stop_token stopToken = {}) const override;

        [[nodiscard]] std::optional<domain::SsaRecord>
        recordBySsaNumber(const domain::SsaNumber& number,
                          std::stop_token stopToken = {}) const override;

        [[nodiscard]] std::vector<domain::SsaDerivadaEntry>
        derivadasDiretas(const domain::SsaNumber& number,
                         std::stop_token stopToken = {}) const override;

        [[nodiscard]] std::vector<std::string>
        distinctValues(const domain::DistinctValuesRequest& request,
                       std::stop_token stopToken = {}) const override;

        [[nodiscard]] std::size_t maxValueLength(std::string_view columnKey,
                                                 std::stop_token stopToken = {}) const override;

        [[nodiscard]] ports::SsaReadResult readAll(const domain::SsaPageRequest& request,
                                                   ports::SsaRecordConsumer consume,
                                                   std::stop_token stopToken = {}) const override;

        [[nodiscard]] std::vector<domain::SsaExecutadasReportRow>
        executadasReport(const domain::SsaPageRequest& request, bool byDivision,
                         std::stop_token stopToken = {}) const override;

      private:
        enum class DerivedCountSummaryFailure { None, LockHeld, LockError, Readonly };

        [[nodiscard]] bool ensureDerivedCountSummary(std::stop_token stopToken) const;
        // The query builder of one request; the search index is attached only for a general
        // search.
        [[nodiscard]] query::SqlQueryBuilder requestBuilder(sqlite3* db, bool generalSearch,
                                                            const std::stop_token& stopToken) const;

        [[nodiscard]] static std::size_t executeCount(sqlite3* db, const query::SqlQuery& query,
                                                      const std::stop_token& stopToken,
                                                      const std::atomic_bool* busyCanceled);
        [[nodiscard]] static std::vector<domain::SsaRecord>
        executeRows(sqlite3* db, const query::SqlQuery& query, const std::stop_token& stopToken,
                    const std::atomic_bool* busyCanceled);
        [[nodiscard]] static ports::SsaReadResult
        consumeRows(sqlite3* db, const query::SqlQuery& query,
                    const ports::SsaRecordConsumer& consume, const std::stop_token& stopToken,
                    const std::atomic_bool* busyCanceled);

        std::filesystem::path dbPath_;
        SqliteOpenMode openMode_{SqliteOpenMode::QueryOnly};
        std::shared_ptr<const void> storageOwner_;
        query::SqlQueryBuilder queryBuilder_;
        DerivedCountCooldownNow now_;
        SynchronizationSignals synchronization_;
        mutable SqliteSearchIndex searchIndex_;
        mutable std::mutex derivedCountSummaryMutex_;
        mutable bool derivedCountSummaryInitializing_{false};
        mutable bool derivedCountSummaryAvailable_{false};
        mutable bool derivedCountSummaryUnsupported_{false};
        mutable DerivedCountSummaryFailure derivedCountSummaryFailure_{
            DerivedCountSummaryFailure::None};
        mutable std::chrono::steady_clock::time_point derivedCountSummaryRetryAfter_{};
    };

} // namespace ssa::infra::sqlite
