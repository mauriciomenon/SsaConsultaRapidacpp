// DesktopExternalCommandPort: ports::IExternalCommandPort that dispatches each external command
// to the SAM or the local-open handler. Contract: docs/contracts/external-commands.md.

#pragma once

#include "platform/LocalOpenCommandHandler.h"
#include "platform/SamCommandHandler.h"
#include "ports/IExternalCommandPort.h"

#include <QUrl>

#include <filesystem>
#include <vector>

namespace ssa::platform {

    class DesktopExternalCommandPort final : public ports::IExternalCommandPort {
      public:
        explicit DesktopExternalCommandPort(
            QUrl samBaseUrl, LocalOpenPaths paths = {},
            std::vector<std::filesystem::path> allowedOpenRoots = {});

        [[nodiscard]] ports::PreparedCommand
        prepare(const ports::ExternalCommand& command) const override;

      private:
        [[nodiscard]] ports::PreparedCommand
        prepareByKind(const ports::ExternalCommand& command) const;

        SamCommandHandler sam_;
        LocalOpenCommandHandler localOpen_;
    };

} // namespace ssa::platform
