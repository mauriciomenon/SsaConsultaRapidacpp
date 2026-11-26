// StartupOptions: project root, database path, config directory and SAM base URL taken from the
// command line, with their defaults.

#pragma once

#include <QCommandLineParser>
#include <QString>

namespace ssa::platform {

    class StartupOptions final {
      public:
        [[nodiscard]] static StartupOptions fromParser(const QCommandLineParser& parser);
        [[nodiscard]] static QString defaultSamBaseUrl();
        [[nodiscard]] static QString defaultUserDataRoot();

        QString projectRoot;
        QString databasePath;
        QString configDir;
        QString samBaseUrl;
    };

} // namespace ssa::platform
