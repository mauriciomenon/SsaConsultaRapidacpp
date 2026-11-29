// Creates the log sink before the view model, hands the view model and build texts to Main.qml
// and ends the process on a forced shutdown.
#include "DesktopApplicationRuntime.h"

#include "BuildInfo.h"
#include "DesktopLogSink.h"
#include "DesktopMainViewModelFactory.h"
#include "HelpText.h"
#include "diagnostics/StartupTrace.h"
#include "platform/SupervisedProcess.h"
#include "qt/FilesystemPath.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDebug>
#include <QElapsedTimer>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QString>
#include <QTimer>
#include <QUrl>
#include <QVariant>

#include <cstdlib>
#include <exception>

namespace ssa::app::desktop {

    namespace {

#ifdef SSA_SAM_PAGE
        constexpr bool kSamPageAvailable = true;
#else
        constexpr bool kSamPageAvailable = false;
#endif

    } // namespace

    DesktopApplicationRuntime::DesktopApplicationRuntime(const QCommandLineParser& parser)
        : options_(ssa::platform::StartupOptions::fromParser(parser)),
          paths_(options_.projectRoot, options_.configDir),
          samPageLinks_(QUrl{options_.samBaseUrl}) {
        ssa::diagnostics::traceStartupEvent("runtime_start", "thread=gui");
        paths_.ensureConfigDirectory();
        // Installed first: a GUI build or app bundle has no console, so startup failures must
        // reach the log file.
        logSink_ = std::make_unique<DesktopLogSink>(paths_.configDirectoryPath());
        try {
            mainViewModel_ = DesktopMainViewModelFactory::create(options_, paths_);
        } catch (const std::exception& error) {
            qCritical().noquote() << "Startup failed:" << error.what();
            throw;
        }
        logSink_->attachModel(*mainViewModel_->logs());
        QObject::connect(mainViewModel_.get(),
                         &ssa::presentation::MainViewModel::forcedShutdownRequested,
                         QCoreApplication::instance(), &DesktopApplicationRuntime::forceShutdown);
        QObject::connect(&systemThemeResolver_,
                         &ssa::platform::SystemThemeResolver::systemThemeChanged,
                         mainViewModel_->ui(), [ui = mainViewModel_->ui(), this] {
                             ui->setSystemTheme(systemThemeResolver_.currentTheme());
                         });
        mainViewModel_->ui()->setSystemTheme(systemThemeResolver_.currentTheme());
    }

    DesktopApplicationRuntime::~DesktopApplicationRuntime() {
        // The log list dies with the view model; worker threads may still be logging.
        logSink_->detachModel();
    }

    void DesktopApplicationRuntime::forceShutdown() {
        constexpr qint64 forceShutdownTimeoutMs = 5'000;
        static QElapsedTimer drainTimer;
        if (!drainTimer.isValid()) {
            drainTimer.start();
        }
        const auto status = ssa::platform::SupervisedProcess::requestForceStopAll();
        if (status == ssa::platform::ForceStopRequestStatus::Drained) {
            std::_Exit(EXIT_SUCCESS);
        }
        if (status == ssa::platform::ForceStopRequestStatus::Failed && drainTimer.elapsed() < 25) {
            qCritical() << "Forced shutdown could not signal process cleanup";
        }
        if (drainTimer.elapsed() >= forceShutdownTimeoutMs) {
            qCritical() << "Forced shutdown timed out before process drain";
            std::_Exit(EXIT_FAILURE);
        }
        QTimer::singleShot(25, QCoreApplication::instance(),
                           &DesktopApplicationRuntime::forceShutdown);
    }

    void DesktopApplicationRuntime::loadMainWindow(QQmlApplicationEngine& engine) {
        engine.setInitialProperties(
            {{"mainViewModel", QVariant::fromValue(mainViewModel_.get())},
             {"smokeController", QVariant::fromValue(&smokeController_)},
             {"samPageLinks", QVariant::fromValue(&samPageLinks_)},
             {"samPageAvailable", kSamPageAvailable},
             {"buildCompiler", ssa::app::buildCompilerDescription()},
             {"buildInformation", ssa::app::buildInformation()},
             {"helpText", ssa::app::helpText()},
             {"logFileUrl", QUrl::fromLocalFile(qt::toQString(
                                DesktopLogSink::logFilePath(paths_.configDirectoryPath())))}});
        QObject::connect(
            &engine, &QQmlApplicationEngine::objectCreated, &engine,
            [](QObject* object, const QUrl&) {
                ssa::diagnostics::traceStartupEvent(
                    "qml_object_created", object == nullptr ? "thread=gui outcome=failure"
                                                            : "thread=gui outcome=success");
                auto* window = qobject_cast<QQuickWindow*>(object);
                if (window == nullptr) {
                    return;
                }
                QObject::connect(
                    window, &QQuickWindow::frameSwapped, window,
                    [] {
                        ssa::diagnostics::traceStartupEvent("first_frame_swapped", "thread=gui");
                    },
                    Qt::SingleShotConnection);
            },
            Qt::SingleShotConnection);
        engine.loadFromModule("SsaConsultaRapida", "Main");
    }

    void DesktopApplicationRuntime::installSmokeCapture(const QCommandLineParser& parser,
                                                        QQmlApplicationEngine& engine) {
        DesktopSmokeCapture::installIfRequested(parser, engine, smokeController_);
    }

} // namespace ssa::app::desktop
