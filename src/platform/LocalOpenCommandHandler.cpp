// Implementation of LocalOpenCommandHandler through QDesktopServices.

#include "platform/LocalOpenCommandHandler.h"

#include "qt/FilesystemPath.h"

#include <QDesktopServices>
#include <QUrl>

#include <map>

namespace ssa::platform {

    LocalOpenCommandHandler::LocalOpenCommandHandler(LocalOpenPaths paths, OpenPathPolicy policy)
        : paths_(std::move(paths)), policy_(std::move(policy)) {}

    ports::ExternalCommandResult LocalOpenCommandHandler::openPath(const std::string& path) const {
        const auto value = QString::fromUtf8(path.data(), static_cast<qsizetype>(path.size()));
        return openFileSystemPath(qt::toFileSystemPath(value));
    }

    ports::ExternalCommandResult
    LocalOpenCommandHandler::openFileSystemPath(const std::filesystem::path& path) const {
        // The request itself is validated (absolute, no control characters, inside a root), then
        // the resolved path is opened (audit 2026-12-01 E1). Resolving first let a relative path
        // through, since resolving makes it absolute (audit 2026-12-01 night, C2).
        // The path opened is the one validate checked: resolving the request again here could
        // follow a link retargeted in between (review of pull request 13).
        std::filesystem::path resolved;
        auto validation = policy_.validate(path, &resolved);
        if (!validation.ok()) {
            return validation;
        }
        // GUI thread on purpose (Claude triage 2026-12-04, GUI-thread sweep item 10; no written
        // owner source, audit G1/G2 2026-12-08):
        // QDesktopServices::openUrl must be called from the GUI thread; it hands the path to the
        // system and returns.
        if (!QDesktopServices::openUrl(QUrl::fromLocalFile(qt::toQString(resolved)))) {
            return {ports::ExternalCommandStatus::Failed, "failed to open path"};
        }
        return {ports::ExternalCommandStatus::Succeeded, "path opened"};
    }

    std::optional<ports::ExternalCommandResult>
    LocalOpenCommandHandler::executeConfigured(const ports::ExternalCommandKind kind) const {
        const auto path = configuredPathFor(kind);
        if (!path) {
            return std::nullopt;
        }
        return openConfiguredPath(*path);
    }

    ports::ExternalCommandResult
    LocalOpenCommandHandler::openConfiguredPath(const std::filesystem::path& path) const {
        if (path.empty()) {
            return {ports::ExternalCommandStatus::Rejected, "configured path is empty"};
        }
        return openFileSystemPath(path);
    }

    std::optional<std::filesystem::path>
    LocalOpenCommandHandler::configuredPathFor(const ports::ExternalCommandKind kind) const {
        using PathMember = std::filesystem::path LocalOpenPaths::*;
        static const std::map<ports::ExternalCommandKind, PathMember> kConfiguredPaths{
            {ports::ExternalCommandKind::OpenInputFolder, &LocalOpenPaths::inputFolder},
            {ports::ExternalCommandKind::OpenProcessedFolder, &LocalOpenPaths::processedFolder},
            {ports::ExternalCommandKind::OpenRedundantFolder, &LocalOpenPaths::redundantFolder},
            {ports::ExternalCommandKind::OpenInstallationGuide, &LocalOpenPaths::installationGuide},
        };
        const auto it = kConfiguredPaths.find(kind);
        if (it == kConfiguredPaths.end()) {
            return std::nullopt;
        }
        return paths_.*(it->second);
    }

} // namespace ssa::platform
