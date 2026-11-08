#pragma once

#include "ports/IDatabaseSwitchPorts.h"

#include <filesystem>

namespace ssa::infra::importing {

    // SQLite creates the database file when it opens it, so a first write that fails leaves
    // a regular file of 0 bytes: no data to lose. The app treats it as no database and the
    // setup replaces it; a file with content is never touched.
    [[nodiscard]] bool isEmptyRegularFile(const std::filesystem::path& path);

    class DataSetupPort final : public ports::IDataSetupPort {
      public:
        explicit DataSetupPort(ports::ExclusiveFilePublisher& filePublisher);

        [[nodiscard]] ports::DataSetupResult execute(const ports::DataSetupRequest& request,
                                                     std::stop_token stopToken = {}) override;

      private:
        ports::ExclusiveFilePublisher& filePublisher_;
    };

} // namespace ssa::infra::importing
