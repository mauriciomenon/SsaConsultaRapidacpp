// Application service for the long workflows: import, rescan, export, database maintenance,
// derivations and SAM refresh. Delegates to the workflow ports; a missing port is NotImplemented.
#pragma once

#include "ports/IWorkflowPorts.h"

#include <memory>
#include <stop_token>

namespace ssa::application {

    class SsaWorkflowService final {
      public:
        explicit SsaWorkflowService(
            std::shared_ptr<ports::IImportWorkflowPort> importPort = nullptr,
            std::shared_ptr<ports::IExportPort> exportPort = nullptr,
            std::shared_ptr<ports::IDatabaseMaintenancePort> maintenancePort = nullptr,
            std::shared_ptr<ports::IDerivadasPort> derivadasPort = nullptr,
            std::shared_ptr<ports::ISamRefreshPort> samPort = nullptr,
            std::shared_ptr<ports::ISamImportPort> samImportPort = nullptr);

        [[nodiscard]] ports::WorkflowResult
        importExternalFiles(const ports::ImportExternalFilesRequest& request,
                            std::stop_token stopToken = {}) const;
        [[nodiscard]] ports::WorkflowResult rescan(const ports::RescanRequest& request,
                                                   std::stop_token stopToken = {}) const;
        [[nodiscard]] ports::WorkflowResult
        exportFilteredList(const ports::ExportFilteredListRequest& request,
                           std::stop_token stopToken = {}) const;
        [[nodiscard]] ports::WorkflowResult resetDatabase(std::stop_token stopToken = {}) const;
        [[nodiscard]] ports::WorkflowResult
        resetDatabaseKeepingHistory(std::stop_token stopToken = {}) const;
        [[nodiscard]] ports::WorkflowResult cleanData(std::stop_token stopToken = {}) const;
        [[nodiscard]] ports::WorkflowResult vacuumAnalyze(std::stop_token stopToken = {}) const;
        [[nodiscard]] ports::WorkflowResult checkWriteLock(std::stop_token stopToken = {}) const;
        [[nodiscard]] ports::WorkflowResult
        importDerivations(const ports::ImportDerivationsRequest& request,
                          std::stop_token stopToken = {}) const;
        [[nodiscard]] bool legacySpreadsheetConverterAvailable() const;
        [[nodiscard]] ports::WorkflowResult
        cleanOrphanDerivations(std::stop_token stopToken = {}) const;
        [[nodiscard]] ports::WorkflowResult refreshSam(const ports::SamRefreshRequest& request,
                                                       const std::stop_token& stopToken = {}) const;

      private:
        [[nodiscard]] static ports::WorkflowResult notImplemented(const char* operation);

        std::shared_ptr<ports::IImportWorkflowPort> importPort_;
        std::shared_ptr<ports::IExportPort> exportPort_;
        std::shared_ptr<ports::IDatabaseMaintenancePort> maintenancePort_;
        std::shared_ptr<ports::IDerivadasPort> derivadasPort_;
        std::shared_ptr<ports::ISamRefreshPort> samPort_;
        std::shared_ptr<ports::ISamImportPort> samImportPort_;
    };

} // namespace ssa::application
