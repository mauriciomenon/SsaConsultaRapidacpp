// Entry point of the CLI executable: sets the application identity, answers --check-fts5 and
// hands the arguments to the CLI runtime.
#include "SsaCliApplicationRuntime.h"
#include "infra/sqlite/SqliteSearchIndex.h"
#include "platform/Utf8ConsoleOutput.h"

#include <QCoreApplication>
#include <iostream>

#ifndef SSA_PROJECT_VERSION
#define SSA_PROJECT_VERSION "0.0.0"
#endif

int main(int argc, char* argv[]) {
    // P178: UTF-8 console for the accented output; the console code page comes back at the end.
    const ssa::platform::Utf8ConsoleOutput utf8Console;
    if (utf8Console.refused()) {
        std::cerr << "warning: the console refused UTF-8; accented text may show wrong"
                  << std::endl;
    }
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName("ssa_consulta_rapida_cli");
    QCoreApplication::setApplicationVersion(SSA_PROJECT_VERSION);

    if (QCoreApplication::arguments().contains("--check-fts5")) {
        const bool supported = ssa::infra::sqlite::SqliteSearchIndex::supportsFts5();
        std::cout << "SQLite " << sqlite3_libversion() << " FTS5 trigram=" << supported
                  << std::endl;
        return supported && std::cout ? 0 : 1;
    }

    ssa::app::cli::SsaCliApplicationRuntime runtime;
    return runtime.run(QCoreApplication::arguments());
}
