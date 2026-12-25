// Port for desktop integration commands (open SAM, an SSA, a path or an application folder) and
// their result model. Contract: docs/contracts/external-commands.md.
#pragma once

#include <functional>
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
        // For the screen, in Portuguese; empty when the command was done.
        std::string message;
        // Why it was not done, for the log only.
        std::string diagnostic;

        [[nodiscard]] bool ok() const noexcept {
            return status == ExternalCommandStatus::Succeeded;
        }
    };

    // The part of a command left for the GUI thread once its checks are done.
    using PreparedCommand = std::function<ExternalCommandResult()>;

    class IExternalCommandPort {
      public:
        virtual ~IExternalCommandPort() = default;

        // Runs the checks of the command, on any thread: they may wait for the file system (a
        // network folder), so never on the GUI thread. The function returned runs the command, or
        // says why it was refused; it is called on the GUI thread, while the port is alive.
        [[nodiscard]] virtual PreparedCommand prepare(const ExternalCommand& command) const = 0;
    };

} // namespace ssa::ports
