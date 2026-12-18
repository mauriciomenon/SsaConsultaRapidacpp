// Stand-in for the import, export, maintenance and derivadas ports when no adapter is available:
// every workflow operation returns NotImplemented.
#pragma once

#include "ports/IWorkflowPorts.h"

namespace ssa::application {

    class UnavailableWorkflowPort final : public ports::IImportWorkflowPort,
                                          public ports::IExportPort,
                                          public ports::IDatabaseMaintenancePort,
                                          public ports::IDerivadasPort {
      public:
        [[nodiscard]] ports::WorkflowResult
        importExternalFiles(const ports::ImportExternalFilesRequest& request,
                            std::stop_token stopToken = {}) override;
        [[nodiscard]] ports::WorkflowResult rescan(const ports::RescanRequest& request,
                                                   std::stop_token stopToken = {}) override;
        [[nodiscard]] ports::WorkflowResult
        exportFilteredList(const ports::ExportFilteredListRequest& request,
                           std::stop_token stopToken = {}) override;
        [[nodiscard]] ports::WorkflowResult resetDatabase(std::stop_token stopToken = {}) override;
        [[nodiscard]] ports::WorkflowResult
        resetDatabaseKeepingHistory(std::stop_token stopToken = {}) override;
        [[nodiscard]] ports::WorkflowResult cleanData(std::stop_token stopToken = {}) override;
        [[nodiscard]] ports::WorkflowResult vacuumAnalyze(std::stop_token stopToken = {}) override;
        [[nodiscard]] ports::WorkflowResult
        importDerivations(const ports::ImportDerivationsRequest& request,
                          std::stop_token stopToken = {}) override;
        [[nodiscard]] bool legacySpreadsheetConverterAvailable() const override;
        [[nodiscard]] ports::WorkflowResult
        cleanOrphanDerivations(std::stop_token stopToken = {}) override;
        [[nodiscard]] ports::WorkflowResult checkWriteLock(std::stop_token stopToken = {}) override;

      private:
        [[nodiscard]] static ports::WorkflowResult unavailable(const char* operation);
    };

} // namespace ssa::application
