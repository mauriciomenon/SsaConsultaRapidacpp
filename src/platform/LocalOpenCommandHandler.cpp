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
        // Audit 2026-12-01 (E1): open the resolved path that was validated, not the raw text,
        // so a link or ".." in the request cannot point the open somewhere else afterwards.
        const auto resolved = OpenPathPolicy::canonicalizePath(path);
        if (!resolved) {
            return {ports::ExternalCommandStatus::Rejected, "path cannot be resolved"};
        }
        auto validation = policy_.validate(*resolved);
        if (!validation.ok()) {
            return validation;
        }
        if (!QDesktopServices::openUrl(QUrl::fromLocalFile(qt::toQString(*resolved)))) {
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
