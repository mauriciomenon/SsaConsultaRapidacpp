// SqliteActivityAnalyticsInitializer: startup step that prepares the analytics sidecar of a
// database and captures the current week when the stored history does not have it yet.

#pragma once

#include "infra/sqlite/SqliteActivityAnalyticsProjection.h"
#include "ports/IActivityAnalyticsPreparationPort.h"

#include <filesystem>
#include <stop_token>
#include <string>

namespace ssa::infra::sqlite {

    class SqliteActivityAnalyticsInitializer final
        : public ports::IActivityAnalyticsPreparationPort {
      public:
        // The week and date the program started in: prepare() captures that week (owner
        // 2026-12-04, P148 o7: on a worker after the window opens, no longer before it).
        SqliteActivityAnalyticsInitializer(std::filesystem::path dbPath, int observedIsoYearWeek,
                                           std::string observedDate);

        [[nodiscard]] bool prepare(const std::stop_token& stopToken) const override;

        [[nodiscard]] static ActivityAnalyticsCaptureResult
        initialize(const std::filesystem::path& dbPath, int observedIsoYearWeek,
                   std::string observedDate, const std::stop_token& stopToken = {});

      private:
        // initialize() once the caller holds the database write lock.
        [[nodiscard]] static ActivityAnalyticsCaptureResult
        initializeLocked(const std::filesystem::path& dbPath, int observedIsoYearWeek,
                         std::string observedDate, const std::stop_token& stopToken);

        std::filesystem::path dbPath_;
        int observedIsoYearWeek_;
        std::string observedDate_;
    };

} // namespace ssa::infra::sqlite
