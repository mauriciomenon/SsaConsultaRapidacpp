// DataSetupPort: ports::IDataSetupPort for the initial data setup, which builds the database
// (empty, from an existing database and/or from spreadsheets) in a private area and publishes it.

#pragma once

#include "ports/IDatabaseSwitchPorts.h"

#include <filesystem>

namespace ssa::infra::importing {

    // SQLite creates the database file when it opens it, so a first write that fails leaves
    // a regular file of 0 bytes: no data to lose. The app treats it as no database and the
    // setup replaces it; a file with content is never touched.
    [[nodiscard]] bool isEmptyRegularFile(const std::filesystem::path& path);

    // Every SQLite file starts with a 16-byte header. A destination with content but without it
    // cannot be the database: the app treats it as none and the setup keeps it renamed.
    [[nodiscard]] bool hasSqliteHeader(const std::filesystem::path& path);

    class DataSetupPort final : public ports::IDataSetupPort {
      public:
        explicit DataSetupPort(ports::ExclusiveFilePublisher& filePublisher);

        [[nodiscard]] ports::DataSetupResult execute(const ports::DataSetupRequest& request,
                                                     std::stop_token stopToken = {}) override;

      private:
        ports::ExclusiveFilePublisher& filePublisher_;
    };

} // namespace ssa::infra::importing
