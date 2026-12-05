// SqliteFrozenSearchPort: ports::IFrozenSearchPort that copies the rows of a search into a
// private database in the application work folder, so the result stays as captured.
// Contract: docs/contracts/frozen-search.md.

#pragma once

#include "ports/IFrozenSearchPort.h"

#include <filesystem>
#include <memory>
#include <mutex>

namespace ssa::infra::sqlite {

    class SqliteFrozenSearchPort final : public ports::IFrozenSearchPort {
      public:
        // workRoot belongs to the application, never the system temp folder that cleanups empty.
        // Folders left by a crashed instance are removed; folders of live instances are kept.
        // Owner 2026-12-04 (P148 o7): the folder is made, and the old ones removed, by the first
        // capture (on its worker), not by this constructor on the GUI thread at startup.
        SqliteFrozenSearchPort(std::filesystem::path liveDatabase,
                               std::shared_ptr<ports::ISsaBrowsePort> liveBrowsePort,
                               std::filesystem::path workRoot);

        [[nodiscard]] ports::FrozenSearchSnapshot
        capture(const domain::SsaPageRequest& request,
                std::stop_token stopToken = {}) const override;

        // Lock-owned folder shared by the port and the snapshots captured in it.
        struct WorkFolder;

      private:
        [[nodiscard]] std::shared_ptr<WorkFolder> workFolder() const;

        std::filesystem::path liveDatabase_;
        std::shared_ptr<ports::ISsaBrowsePort> liveBrowsePort_;
        std::filesystem::path workRoot_;
        mutable std::mutex folderMutex_;
        mutable std::shared_ptr<WorkFolder> folder_;
    };

} // namespace ssa::infra::sqlite
