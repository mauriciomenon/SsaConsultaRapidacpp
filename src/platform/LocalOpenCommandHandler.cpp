// Implementation of LocalOpenCommandHandler through QDesktopServices.

#include "platform/LocalOpenCommandHandler.h"

#include "qt/FilesystemPath.h"

#include <QDesktopServices>
#include <QUrl>

#include <utility>

namespace ssa::platform {

    namespace {

        ports::ExternalCommandResult openResolvedPath(const std::filesystem::path& resolved) {
            // GUI thread on purpose (Claude triage 2026-12-04, GUI-thread sweep item 10; no
            // written owner source, audit G1/G2 2026-12-08):
            // QDesktopServices::openUrl must be called from the GUI thread; it hands the path to
            // the system and returns.
            if (!QDesktopServices::openUrl(QUrl::fromLocalFile(qt::toQString(resolved)))) {
                return {ports::ExternalCommandStatus::Failed,
                        "O sistema n\xC3\xA3o abriu o caminho", "failed to open path"};
            }
            return {};
        }

    } // namespace

    LocalOpenCommandHandler::LocalOpenCommandHandler(LocalOpenPaths paths, OpenPathPolicy policy)
        : paths_(std::move(paths)), policy_(std::move(policy)) {}

    ports::PreparedCommand LocalOpenCommandHandler::preparePath(const std::string& path) const {
        const auto value = QString::fromUtf8(path.data(), static_cast<qsizetype>(path.size()));
        return prepareFileSystemPath(qt::toFileSystemPath(value));
    }

    ports::PreparedCommand LocalOpenCommandHandler::prepareConfigured(
        std::filesystem::path LocalOpenPaths::* const path) const {
        return prepareFileSystemPath(paths_.*path);
    }

    ports::PreparedCommand
    LocalOpenCommandHandler::prepareFileSystemPath(const std::filesystem::path& path) const {
        // The request itself is validated (absolute, no control characters, inside a root), then
        // the resolved path is opened (audit 2026-12-01 E1). Resolving first let a relative path
        // through, since resolving makes it absolute (audit 2026-12-01 night, C2).
        // The path opened is the one validate checked: resolving the request again here could
        // follow a link retargeted in between (review of pull request 13).
        std::filesystem::path resolved;
        auto validation = policy_.validate(path, &resolved);
        if (!validation.ok()) {
            return [validation = std::move(validation)] { return validation; };
        }
        return [resolved = std::move(resolved)] { return openResolvedPath(resolved); };
    }

} // namespace ssa::platform
