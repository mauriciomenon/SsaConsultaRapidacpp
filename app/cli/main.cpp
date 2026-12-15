// Entry point of the CLI executable: sets the application identity, answers --check-fts5 and
// hands the arguments to the CLI runtime.
#include "SsaCliApplicationRuntime.h"
#include "infra/sqlite/SqliteSearchIndex.h"

#include <QCoreApplication>
#include <QScopeGuard>
#include <iostream>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

#ifndef SSA_PROJECT_VERSION
#define SSA_PROJECT_VERSION "0.0.0"
#endif

int main(int argc, char* argv[]) {
#ifdef Q_OS_WIN
    // P178: the CLI writes UTF-8 (accented data and messages); a console left on code page 850
    // would garble it. The console gets its own code page back when the CLI ends.
    const UINT previousCodePage = GetConsoleOutputCP();
    if (previousCodePage != 0) {
        SetConsoleOutputCP(CP_UTF8);
    }
    const auto restoreCodePage = qScopeGuard([previousCodePage] {
        if (previousCodePage != 0) {
            SetConsoleOutputCP(previousCodePage);
        }
    });
#endif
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
