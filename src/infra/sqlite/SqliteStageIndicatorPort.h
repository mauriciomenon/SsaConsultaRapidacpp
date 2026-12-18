// SqliteStageIndicatorPort: ports::IStageIndicatorPort over SQLite. Counts the stages in SQL over
// the rows of a browse request, compiled as the browse compiles it, lists the SSAs of one stage
// over the same rows, and reads the trend from the weekly stock of the analytics sidecar.

#pragma once

#include "ports/IStageIndicatorPort.h"

#include <cstddef>
#include <filesystem>

namespace ssa::infra::sqlite {

    class SqliteStageIndicatorPort final : public ports::IStageIndicatorPort {
      public:
        explicit SqliteStageIndicatorPort(std::filesystem::path databasePath);

        [[nodiscard]] std::vector<domain::StageIndicator>
        stageIndicators(const domain::SsaPageRequest& request, const std::string& observedDate,
                        std::stop_token stopToken = {}) const override;

        [[nodiscard]] domain::StageSsaList stageSsas(
            const domain::SsaPageRequest& request, domain::SsaStage stage, std::size_t rowLimit,
            domain::StageSsaOrder order = domain::StageSsaOrder::NumberDescending,
            const std::string& observedDate = {}, std::stop_token stopToken = {}) const override;

      private:
        std::filesystem::path databasePath_;
    };

} // namespace ssa::infra::sqlite
