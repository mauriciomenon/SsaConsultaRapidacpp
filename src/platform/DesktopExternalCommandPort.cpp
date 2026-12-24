// Implementation of DesktopExternalCommandPort: the dispatch by command kind.

#include "platform/DesktopExternalCommandPort.h"

#include <QCoreApplication>
#include <QThread>

#include <string>
#include <utility>

namespace ssa::platform {

    namespace {

        // A parameter that is missing is empty: the handlers refuse an empty one.
        std::string parameter(const ports::ExternalCommand& command, const std::string& name) {
            const auto it = command.parameters.find(name);
            return it == command.parameters.end() ? std::string{} : it->second;
        }

        bool onGuiThread() {
            const auto* application = QCoreApplication::instance();
            return application != nullptr && application->thread() == QThread::currentThread();
        }

    } // namespace

    DesktopExternalCommandPort::DesktopExternalCommandPort(
        QUrl samBaseUrl, LocalOpenPaths paths, std::vector<std::filesystem::path> allowedOpenRoots)
        : sam_(std::move(samBaseUrl)),
          localOpen_(std::move(paths), OpenPathPolicy{std::move(allowedOpenRoots)}) {}

    ports::PreparedCommand
    DesktopExternalCommandPort::prepare(const ports::ExternalCommand& command) const {
        return [open = prepareByKind(command)]() -> ports::ExternalCommandResult {
            // QDesktopServices opens from the GUI thread only.
            if (!onGuiThread()) {
                return {ports::ExternalCommandStatus::Rejected, "Falha interna ao abrir",
                        "external commands must run on the GUI thread"};
            }
            return open();
        };
    }

    ports::PreparedCommand
    DesktopExternalCommandPort::prepareByKind(const ports::ExternalCommand& command) const {
        using Kind = ports::ExternalCommandKind;
        switch (command.kind) {
        case Kind::OpenSamHome:
            return [this] { return sam_.openHome(); };
        case Kind::OpenSsa:
            return
                [this, number = parameter(command, "ssa_number")] { return sam_.openSsa(number); };
        case Kind::OpenWebPage:
            return
                [url = parameter(command, "url")] { return SamCommandHandler::openWebPage(url); };
        case Kind::OpenPath:
            return localOpen_.preparePath(parameter(command, "path"));
        case Kind::OpenInputFolder:
            return localOpen_.prepareConfigured(&LocalOpenPaths::inputFolder);
        case Kind::OpenProcessedFolder:
            return localOpen_.prepareConfigured(&LocalOpenPaths::processedFolder);
        case Kind::OpenRedundantFolder:
            return localOpen_.prepareConfigured(&LocalOpenPaths::redundantFolder);
        case Kind::OpenInstallationGuide:
            return localOpen_.prepareConfigured(&LocalOpenPaths::installationGuide);
        }
        return []() -> ports::ExternalCommandResult {
            return {ports::ExternalCommandStatus::NotImplemented,
                    "Comando ainda n\xC3\xA3o dispon\xC3\xADvel",
                    "external command is not implemented"};
        };
    }

} // namespace ssa::platform
