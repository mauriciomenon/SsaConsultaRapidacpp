// Checks that --db was given and names an existing regular file; anything else is a usage error.
#include "SsaCliDatabasePath.h"

#include "SsaCliUsageError.h"
#include "qt/FilesystemPath.h"

#include <string>

namespace ssa::app::cli {

    std::filesystem::path SsaCliDatabasePath::required(const QCommandLineParser& parser) {
        if (!parser.isSet("db")) {
            throw SsaCliUsageError("missing required --db");
        }

        const auto dbPath = ssa::qt::toFileSystemPath(parser.value("db"));
        if (!std::filesystem::exists(dbPath)) {
            throw SsaCliUsageError("database path does not exist: " + ssa::qt::toUtf8(dbPath));
        }
        if (!std::filesystem::is_regular_file(dbPath)) {
            throw SsaCliUsageError("database path is not a regular file: " +
                                   ssa::qt::toUtf8(dbPath));
        }
        return dbPath;
    }

} // namespace ssa::app::cli
