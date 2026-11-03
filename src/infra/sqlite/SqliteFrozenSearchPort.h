#pragma once

#include "ports/IFrozenSearchPort.h"

#include <QTemporaryDir>

namespace ssa::infra::sqlite {

    class SqliteFrozenSearchPort final : public ports::IFrozenSearchPort {
      public:
        SqliteFrozenSearchPort(std::filesystem::path liveDatabase,
                               std::shared_ptr<ports::ISsaBrowsePort> liveBrowsePort);

        [[nodiscard]] ports::FrozenSearchSnapshot
        capture(const domain::SsaPageRequest& request,
                std::stop_token stopToken = {}) const override;

      private:
        std::filesystem::path liveDatabase_;
        std::shared_ptr<ports::ISsaBrowsePort> liveBrowsePort_;
        std::shared_ptr<QTemporaryDir> directory_;
    };

} // namespace ssa::infra::sqlite
