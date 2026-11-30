// Port for desktop integration commands (open SAM, an SSA, a path or an application folder) and
// their result model. Contract: docs/contracts/external-commands.md.
#pragma once

#include <map>
#include <string>
#include <vector>

namespace ssa::ports {

    enum class ExternalCommandKind {
        OpenSamHome,
        OpenSsa,
        OpenPath,
        OpenInputFolder,
        OpenProcessedFolder,
        OpenRedundantFolder,
        OpenInstallationGuide,
        // A page of the SAM tabs handed to the system browser (parameter "url", http or https).
        OpenWebPage,
    };

    enum class ExternalCommandStatus {
        Succeeded,
        NotImplemented,
        Rejected,
        Failed,
    };

    struct ExternalCommand {
        ExternalCommandKind kind{ExternalCommandKind::OpenSamHome};
        std::map<std::string, std::string> parameters;
    };

    struct ExternalCommandResult {
        ExternalCommandStatus status{ExternalCommandStatus::Succeeded};
        std::string message;

        [[nodiscard]] bool ok() const noexcept {
            return status == ExternalCommandStatus::Succeeded;
        }
    };

    class IExternalCommandPort {
      public:
        virtual ~IExternalCommandPort() = default;

        [[nodiscard]] virtual ExternalCommandResult execute(const ExternalCommand& command) = 0;
    };

} // namespace ssa::ports
