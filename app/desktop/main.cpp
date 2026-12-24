// Entry point of the desktop executable: application identity, font and style, command line
// options and user data directories, then the runtime and the main QML window.
#include "BuildInfo.h"
#include "DesktopApplicationRuntime.h"

#include <QCommandLineOption>
#include <QCommandLineParser>
#include <QDebug>
#include <QDir>
#include <QFont>
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QTimer>
#include <QtGlobal>

#include <chrono>
#include <cstdlib>
#include <exception>
#include <iostream>
#include <memory>
#include <thread>

#ifdef SSA_SAM_PAGE
#include <QtWebEngineQuick/qtwebenginequickglobal.h>
#endif

#if defined(_MSC_VER) && defined(_DEBUG)
#include <crtdbg.h>
#endif

#ifndef SSA_PROJECT_VERSION
#define SSA_PROJECT_VERSION "0.0.0"
#endif

namespace {

    // P49: the most the teardown after the event loop may take, and the exit code of the
    // watchdog that ends the process when it takes longer.
    constexpr std::chrono::seconds teardownLimit{20};
    constexpr int teardownWatchdogExitCode = 3;

} // namespace

int main(int argc, char* argv[]) {
#if defined(_MSC_VER) && defined(_DEBUG)
    // A debug CRT failure (heap corruption, assert) goes to stderr and ends the process instead
    // of a modal dialog that hangs smoke tests and pops up on the desktop (2026-11-09).
    for (const int report : {_CRT_WARN, _CRT_ERROR, _CRT_ASSERT}) {
        _CrtSetReportMode(report, _CRTDBG_MODE_FILE | _CRTDBG_MODE_DEBUG);
        _CrtSetReportFile(report, _CRTDBG_FILE_STDERR);
    }
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
#endif
#ifdef SSA_SAM_PAGE
    // P126: the SAM tabs use Qt WebEngine, which asks for this before the application object.
    QtWebEngineQuick::initialize();
#endif
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName("SSA Consulta Rapida");
    QGuiApplication::setApplicationVersion(QString::fromUtf8(SSA_PROJECT_VERSION));
    QGuiApplication::setOrganizationName("Menon");
    QFont uiFont;
#if defined(Q_OS_MACOS)
    uiFont.setFamilies({"Arial", "Helvetica Neue", "Helvetica"});
#elif defined(Q_OS_WIN)
    uiFont.setFamilies({"Segoe UI", "Arial"});
#else
    uiFont.setFamilies({"DejaVu Sans", "Noto Sans", "Liberation Sans", "Arial"});
#endif
    QGuiApplication::setFont(uiFont);
    // P49: teardown after the event loop gets a bounded time. Connected first, so it starts
    // before any aboutToQuit slot that waits for a worker thread.
    QObject::connect(&app, &QCoreApplication::aboutToQuit, [] {
        std::thread([] {
            std::this_thread::sleep_for(teardownLimit);
            std::cerr << "shutdown watchdog: teardown exceeded " << teardownLimit.count()
                      << " s, terminating\n";
            std::_Exit(teardownWatchdogExitCode);
        }).detach();
    });
    QQuickStyle::setStyle("Fusion");

    QCommandLineParser parser;
    parser.setApplicationDescription("SSA Consulta Rapida C++/QML");
    parser.addHelpOption();
    parser.addOption(
        QCommandLineOption(QStringList{"v", "version"}, "Display version and build information."));
    parser.addOption(QCommandLineOption(QStringList{"project-root"},
                                        "Project root used for default paths.", "path"));
    parser.addOption(QCommandLineOption(QStringList{"db", "database", "database-path"},
                                        "SQLite database path.", "path"));
    parser.addOption(QCommandLineOption(QStringList{"config-dir"},
                                        "Configuration directory used for the preferences file.",
                                        "path"));
    parser.addOption(QCommandLineOption(QStringList{"sam-url"},
                                        "SAM base URL used by external open commands.", "url"));
    parser.addOption(QCommandLineOption(
        QStringList{"smoke-exit-ms"}, "Exit smoke run automatically after N milliseconds.", "ms"));
    parser.addOption(QCommandLineOption(QStringList{"screenshot"},
                                        "Write the startup window screenshot and exit.", "path"));
    parser.addOption(QCommandLineOption(QStringList{"screenshot-delay-ms"},
                                        "Delay screenshot capture after a rendered frame.", "ms"));
    parser.addOption(QCommandLineOption(QStringList{"open-preferences"},
                                        "Open preferences before screenshot smoke capture."));
    parser.addOption(QCommandLineOption(QStringList{"open-advanced-filters"},
                                        "Open advanced filters before screenshot smoke capture."));
    parser.addOption(QCommandLineOption(QStringList{"smoke-advanced-popup"},
                                        "Open the advanced value popup with smoke data."));
    parser.addOption(QCommandLineOption(QStringList{"smoke-window-width"},
                                        "Set the root window width for smoke capture.", "pixels"));
    parser.addOption(QCommandLineOption(QStringList{"smoke-window-height"},
                                        "Set the root window height for smoke capture.", "pixels"));
    parser.addOption(QCommandLineOption(QStringList{"smoke-layout"},
                                        "Validate root layout bounds before smoke capture."));
    parser.addOption(
        QCommandLineOption(QStringList{"open-details-window"},
                           "Open details graph window before screenshot smoke capture."));
    parser.process(app);

    if (parser.isSet("version")) {
        std::cout << QCoreApplication::applicationName().toStdString() << ' '
                  << QCoreApplication::applicationVersion().toStdString() << '\n'
                  << ssa::app::buildInformation().toStdString() << std::endl;
        return std::cout ? 0 : 1;
    }

    if (!parser.isSet("project-root")) {
        const auto userDataRoot = ssa::platform::StartupOptions::defaultUserDataRoot();
        if (!QDir{}.mkpath(userDataRoot)) {
            std::cerr << "startup error: cannot create user data directory: "
                      << userDataRoot.toStdString() << '\n';
            return 2;
        }
        const auto dataDirectory = QDir(userDataRoot).filePath("data");
        if (!QDir{}.mkpath(dataDirectory)) {
            std::cerr << "startup error: cannot create data directory: "
                      << dataDirectory.toStdString() << '\n';
            return 2;
        }
    }

    std::unique_ptr<ssa::app::desktop::DesktopApplicationRuntime> runtime;
    try {
        runtime = std::make_unique<ssa::app::desktop::DesktopApplicationRuntime>(parser);
    } catch (const std::exception& exc) {
        std::cerr << "startup error: " << exc.what() << '\n';
        return 2;
    } catch (...) {
        std::cerr << "startup error: unknown exception while creating desktop runtime\n";
        return 2;
    }

    QQmlApplicationEngine engine;
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
        [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    // Main.qml ends the process with Qt.exit() after the shutdown drain (P49).
    QObject::connect(&engine, &QQmlEngine::exit, &app, &QCoreApplication::exit,
                     Qt::QueuedConnection);
    // The runtime installed the log file: a GUI build has no console to show std::cerr.
    try {
        runtime->loadMainWindow(engine);
        runtime->installSmokeCapture(parser, engine);
    } catch (const std::exception& exc) {
        qCritical().noquote() << "Startup failed:" << exc.what();
        std::cerr << "startup error: " << exc.what() << '\n';
        return 2;
    } catch (...) {
        qCritical() << "Startup failed: unknown exception while loading desktop runtime";
        std::cerr << "startup error: unknown exception while loading desktop runtime\n";
        return 2;
    }
    if (parser.isSet("smoke-exit-ms")) {
        bool ok = false;
        const int delayMs = parser.value("smoke-exit-ms").toInt(&ok);
        if (!ok || delayMs <= 0) {
            std::cerr << "startup error: --smoke-exit-ms must be a positive integer\n";
            return 2;
        }
        QTimer::singleShot(delayMs, &app, &QCoreApplication::quit);
    }
    return app.exec();
}
