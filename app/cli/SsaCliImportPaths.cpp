// Resolves the docs_entrada folder when --docs-dir is absent and detects the rescan options.
#include "SsaCliImportPaths.h"

#include "qt/FilesystemPath.h"

#include <QString>

namespace ssa::app::cli {

    std::filesystem::path
    SsaCliImportPaths::docsDirectory(const QCommandLineParser& parser,
                                     const std::filesystem::path& databaseFilePath) {
        if (parser.isSet("docs-dir")) {
            return ssa::qt::toFileSystemPath(parser.value("docs-dir"));
        }
        const auto absoluteDatabasePath =
            std::filesystem::absolute(databaseFilePath).lexically_normal();
        const auto databaseDirectory = absoluteDatabasePath.parent_path();
        if (databaseDirectory.filename() == "data") {
            return databaseDirectory.parent_path() / "docs_entrada";
        }
        auto currentDocs = std::filesystem::current_path() / "docs_entrada";
        if (std::filesystem::exists(currentDocs)) {
            return currentDocs;
        }
        auto databaseSiblingDocs = databaseDirectory / "docs_entrada";
        if (std::filesystem::exists(databaseSiblingDocs)) {
            return databaseSiblingDocs;
        }
        return {};
    }

    bool SsaCliImportPaths::isRescanOperation(const QCommandLineParser& parser) {
        return parser.isSet("rescan") || parser.isSet("force-rescan") ||
               parser.isSet("incremental-rescan");
    }

} // namespace ssa::app::cli
