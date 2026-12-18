// SqliteDerivadasPort: ports::IDerivadasPort that imports derivadas spreadsheets into the
// derivation tables of the database and cleans orphan derivations.

#pragma once

#include "infra/sqlite/SqliteProgressHandler.h"
#include "ports/IWorkflowPorts.h"

#include <filesystem>
#include <functional>
#include <memory>

namespace ssa::infra::importing {
    class DerivadasImportTestAccess;
    struct DerivadasSourceResult;
    class LegacySpreadsheetConverter;
} // namespace ssa::infra::importing

namespace ssa::infra::sqlite {

    struct DerivadasSyncInput;

    class SqliteDerivadasPort final : public ports::IDerivadasPort {
      public:
        using SynchronizationSemaphore = SqliteSynchronizationSemaphore;

        struct SynchronizationSignals {
            std::shared_ptr<SynchronizationSemaphore> busyEntered;
        };

        // inputFolder: docs_entrada, where each imported file is kept (P191 (1)); empty keeps
        // none (tests that import from a temporary folder).
        SqliteDerivadasPort(std::filesystem::path databasePath,
                            std::shared_ptr<importing::LegacySpreadsheetConverter> legacyConverter,
                            std::filesystem::path inputFolder = {},
                            SynchronizationSignals synchronization = {});

        [[nodiscard]] bool legacySpreadsheetConverterAvailable() const override;
        [[nodiscard]] ports::WorkflowResult
        importDerivations(const ports::ImportDerivationsRequest& request,
                          std::stop_token stopToken = {}) override;

        [[nodiscard]] ports::WorkflowResult
        cleanOrphanDerivations(std::stop_token stopToken = {}) override;

      private:
        friend class importing::DerivadasImportTestAccess;

        using TestCheckpoint = std::function<void()>;

        struct TestCheckpoints {
            TestCheckpoint afterFirstParsingChunk;
        };

        [[nodiscard]] static importing::DerivadasSourceResult
        readLegacySource(const std::filesystem::path& source,
                         const importing::LegacySpreadsheetConverter& converter,
                         const std::stop_token& stopToken,
                         const TestCheckpoint& afterFirstParsingChunk);
        [[nodiscard]] static importing::DerivadasSourceResult
        readSource(const std::filesystem::path& source,
                   const importing::LegacySpreadsheetConverter& converter,
                   const std::stop_token& stopToken, const TestCheckpoint& afterFirstParsingChunk);
        [[nodiscard]] ports::WorkflowResult
        importDerivations(const ports::ImportDerivationsRequest& request,
                          const std::stop_token& stopToken, const TestCheckpoints& checkpoints);
        // P191: what "Substituir relacoes pela planilha" would change; writes nothing.
        [[nodiscard]] ports::WorkflowResult
        replacementPreview(const ports::ImportDerivationsRequest& request,
                           const DerivadasSyncInput& input, const std::stop_token& stopToken) const;

        std::filesystem::path databasePath_;
        std::shared_ptr<importing::LegacySpreadsheetConverter> legacyConverter_;
        SynchronizationSignals synchronization_;
        std::filesystem::path inputFolder_;
    };

} // namespace ssa::infra::sqlite
