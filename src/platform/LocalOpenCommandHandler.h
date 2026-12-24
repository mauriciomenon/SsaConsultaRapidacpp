// LocalOpenCommandHandler: opens a local path or one of the configured folders and files with
// the desktop default application, after OpenPathPolicy accepts the path.

#pragma once

#include "platform/OpenPathPolicy.h"
#include "ports/IExternalCommandPort.h"

#include <filesystem>
#include <string>

namespace ssa::platform {

    struct LocalOpenPaths {
        std::filesystem::path inputFolder;
        std::filesystem::path processedFolder;
        std::filesystem::path redundantFolder;
        std::filesystem::path installationGuide;
    };

    class LocalOpenCommandHandler final {
      public:
        LocalOpenCommandHandler(LocalOpenPaths paths, OpenPathPolicy policy);

        // Both check the path before they return, which may wait for a network folder: never on
        // the GUI thread. The function returned opens the path, on the GUI thread, or says why it
        // was refused.
        [[nodiscard]] ports::PreparedCommand preparePath(const std::string& path) const;
        [[nodiscard]] ports::PreparedCommand
        prepareConfigured(std::filesystem::path LocalOpenPaths::* path) const;

      private:
        [[nodiscard]] ports::PreparedCommand
        prepareFileSystemPath(const std::filesystem::path& path) const;

        LocalOpenPaths paths_;
        OpenPathPolicy policy_;
    };

} // namespace ssa::platform
