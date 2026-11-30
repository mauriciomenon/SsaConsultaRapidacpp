// SqliteSsaTimelinePort: ports::ISsaTimelinePort that reads the situation observations and the
// event records of one SSA.

#pragma once

#include "ports/ISsaTimelinePort.h"

#include <filesystem>

namespace ssa::infra::sqlite {

    class SqliteSsaTimelinePort final : public ports::ISsaTimelinePort {
      public:
        explicit SqliteSsaTimelinePort(std::filesystem::path databasePath);

        [[nodiscard]] ports::SsaTimelineData timeline(const std::string& numeroSsa,
                                                      std::stop_token stopToken) const override;

      private:
        std::filesystem::path databasePath_;
    };

} // namespace ssa::infra::sqlite
