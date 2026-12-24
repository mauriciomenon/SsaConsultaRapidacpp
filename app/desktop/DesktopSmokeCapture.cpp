// Parses the smoke options, requests the window or probe through the controller, waits for its
// report and captures the screenshot, ending the process with the result.
#include "DesktopSmokeCapture.h"

#include "DesktopSmokeCaptureFileSystem.h"
#include "DesktopSmokeScreenshotCapture.h"
#include "DesktopSmokeWindowLocator.h"
#include "DesktopSmokeWindowWaiter.h"

#include <QCommandLineParser>
#include <QCoreApplication>
#include <QDebug>
#include <QJsonDocument>
#include <QPointer>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QSize>
#include <QTimer>
#include <QUrl>

#include <atomic>
#include <memory>

namespace ssa::app::desktop {

    namespace {

        constexpr int smokeCaptureFailureExitCode = 2;
        constexpr int smokeCaptureTimeoutMs = 12000;
        constexpr int smokeMetricsTimeoutMs = 5000;
        constexpr int defaultScreenshotDelayMs = 900;
        constexpr int smokeWindowSizeReapplyLimit = 3;

        struct DesktopSmokeCaptureOptions {
            QString screenshotPath;
            bool openPreferences = false;
            bool openAdvancedFilters = false;
            bool openAdvancedPopup = false;
            bool openDetailsWindow = false;
            bool probeLayout = false;
            int screenshotDelayMs = defaultScreenshotDelayMs;
            int windowWidth = 0;
            int windowHeight = 0;
        };

        DesktopSmokeCaptureTarget targetForRequest(const bool openPreferences,
                                                   const bool openAdvancedFilters,
                                                   const bool openDetailsWindow) {
            if (openPreferences) {
                return DesktopSmokeCaptureTarget::PreferencesWindow;
            }
            if (openDetailsWindow) {
                return DesktopSmokeCaptureTarget::DetailsWindow;
            }
            if (openAdvancedFilters) {
                return DesktopSmokeCaptureTarget::RootWindowWithAdvancedFilters;
            }
            return DesktopSmokeCaptureTarget::RootWindow;
        }

        bool parseCaptureOptions(const QCommandLineParser& parser,
                                 DesktopSmokeCaptureOptions& options) {
            bool delayParsed = true;
            bool widthParsed = true;
            bool heightParsed = true;
            options.screenshotPath = parser.value("screenshot");
            options.openPreferences = parser.isSet("open-preferences");
            options.openAdvancedFilters = parser.isSet("open-advanced-filters");
            options.openAdvancedPopup = parser.isSet("smoke-advanced-popup");
            options.openDetailsWindow = parser.isSet("open-details-window");
            options.probeLayout = parser.isSet("smoke-layout");
            const int requestedWindows = static_cast<int>(options.openPreferences) +
                                         static_cast<int>(options.openAdvancedFilters) +
                                         static_cast<int>(options.openAdvancedPopup) +
                                         static_cast<int>(options.openDetailsWindow) +
                                         static_cast<int>(options.probeLayout);
            options.screenshotDelayMs =
                parser.isSet("screenshot-delay-ms")
                    ? parser.value("screenshot-delay-ms").toInt(&delayParsed)
                    : defaultScreenshotDelayMs;
            options.windowWidth = parser.isSet("smoke-window-width")
                                      ? parser.value("smoke-window-width").toInt(&widthParsed)
                                      : 0;
            options.windowHeight = parser.isSet("smoke-window-height")
                                       ? parser.value("smoke-window-height").toInt(&heightParsed)
                                       : 0;
            return delayParsed && widthParsed && heightParsed && options.screenshotDelayMs >= 0 &&
                   options.windowWidth >= 0 && options.windowHeight >= 0 && requestedWindows <= 1;
        }

        // A real Windows window can take back its QML size after the smoke size was set
        // (2026-12-14, packaged app: 6 of 9 captures asked at 1366x768, 1180x760 and 1500x900 came
        // out at 1580x940). Set the requested size again when the window changes it, a bounded
        // number of times; offscreen the first set already holds.
        void keepRequestedSize(QQuickWindow& window, const DesktopSmokeCaptureOptions& options) {
            const auto reapplied = std::make_shared<int>(0);
            // One platform resize emits widthChanged and heightChanged before our new size lands;
            // the second call sees the same wrong size and is skipped, so each correction counts
            // once (PR #19 review, cubic and Amazon Q).
            const auto handledWrongSize = std::make_shared<QSize>();
            const QPointer<QQuickWindow> guardedWindow{&window};
            const auto reapply = [guardedWindow, options, reapplied, handledWrongSize] {
                if (guardedWindow.isNull() || *reapplied >= smokeWindowSizeReapplyLimit) {
                    return;
                }
                const bool wrongWidth =
                    options.windowWidth > 0 && guardedWindow->width() != options.windowWidth;
                const bool wrongHeight =
                    options.windowHeight > 0 && guardedWindow->height() != options.windowHeight;
                if (!wrongWidth && !wrongHeight) {
                    *handledWrongSize = QSize{};
                    return;
                }
                if (guardedWindow->size() == *handledWrongSize) {
                    return;
                }
                *handledWrongSize = guardedWindow->size();
                ++*reapplied;
                if (wrongWidth) {
                    guardedWindow->setWidth(options.windowWidth);
                }
                if (wrongHeight) {
                    guardedWindow->setHeight(options.windowHeight);
                }
            };
            QObject::connect(&window, &QWindow::widthChanged, &window, reapply);
            QObject::connect(&window, &QWindow::heightChanged, &window, reapply);
        }

        // A requested size that did not hold fails the capture instead of saving a picture of the
        // wrong size (external review 2026-12-14; every capture path since the PR #19 review).
        bool requestedSizeHolds(const QPointer<QQuickWindow>& window,
                                const DesktopSmokeCaptureOptions& options) {
            if (window.isNull() ||
                ((options.windowWidth <= 0 || window->width() == options.windowWidth) &&
                 (options.windowHeight <= 0 || window->height() == options.windowHeight))) {
                return true;
            }
            qWarning().noquote() << "Smoke capture: window is" << window->width() << "x"
                                 << window->height() << "instead of" << options.windowWidth << "x"
                                 << options.windowHeight;
            return false;
        }

        void prepareCapture(QQmlApplicationEngine& engine,
                            const DesktopSmokeCaptureOptions& options,
                            const QPointer<DesktopSmokeController>& controller,
                            const DesktopSmokeCaptureCompletion& completion) {
            if (!DesktopSmokeCaptureFileSystem::ensureScreenshotDirectory(options.screenshotPath)) {
                completion(smokeCaptureFailureExitCode);
                return;
            }
            if ((options.openPreferences || options.openAdvancedFilters ||
                 options.openAdvancedPopup || options.openDetailsWindow) &&
                controller.isNull()) {
                completion(smokeCaptureFailureExitCode);
                return;
            }
            auto* rootWindow = engine.rootObjects().isEmpty()
                                   ? nullptr
                                   : qobject_cast<QQuickWindow*>(engine.rootObjects().constFirst());
            if ((options.windowWidth > 0 || options.windowHeight > 0) && rootWindow == nullptr) {
                completion(smokeCaptureFailureExitCode);
                return;
            }
            if (options.windowWidth > 0) {
                rootWindow->setWidth(options.windowWidth);
            }
            if (options.windowHeight > 0) {
                rootWindow->setHeight(options.windowHeight);
            }
            if (options.windowWidth > 0 || options.windowHeight > 0) {
                keepRequestedSize(*rootWindow, options);
            }
            const QPointer<QQuickWindow> guardedRoot{rootWindow};
            if (options.probeLayout) {
                if (!requestedSizeHolds(guardedRoot, options)) {
                    completion(smokeCaptureFailureExitCode);
                    return;
                }
                const QPointer<QQmlApplicationEngine> guardedEngine{&engine};
                const auto metricsReported = std::make_shared<bool>(false);
                QObject::connect(
                    controller, &DesktopSmokeController::layoutMetricsReady, &engine,
                    [guardedEngine, guardedRoot, options, completion,
                     metricsReported](const QVariantMap& metrics) {
                        *metricsReported = true;
                        const auto json =
                            QJsonDocument::fromVariant(metrics).toJson(QJsonDocument::Compact);
                        qInfo().noquote() << "QML_LAYOUT_SMOKE" << json;
                        if (!metrics.value(QStringLiteral("success")).toBool() ||
                            guardedEngine.isNull() || !requestedSizeHolds(guardedRoot, options)) {
                            completion(smokeCaptureFailureExitCode);
                            return;
                        }
                        DesktopSmokeWindowWaiter::capture(*guardedEngine, options.screenshotPath,
                                                          DesktopSmokeCaptureTarget::RootWindow,
                                                          completion);
                    },
                    Qt::SingleShotConnection);
                QTimer::singleShot(smokeMetricsTimeoutMs, &engine, [completion, metricsReported] {
                    if (!*metricsReported) {
                        *metricsReported = true;
                        completion(smokeCaptureFailureExitCode);
                    }
                });
                controller->requestLayoutProbe();
                return;
            }
            if (options.openAdvancedPopup) {
                const QPointer<QQmlApplicationEngine> guardedEngine{&engine};
                const auto metricsReported = std::make_shared<bool>(false);
                QObject::connect(
                    controller, &DesktopSmokeController::advancedPopupMetricsReady, &engine,
                    [guardedEngine, guardedRoot, options, completion,
                     metricsReported](const QVariantMap& metrics) {
                        *metricsReported = true;
                        const auto json =
                            QJsonDocument::fromVariant(metrics).toJson(QJsonDocument::Compact);
                        qInfo().noquote() << "QML_POPUP_SMOKE" << json;
                        if (!metrics.value(QStringLiteral("success")).toBool() ||
                            guardedEngine.isNull() || !requestedSizeHolds(guardedRoot, options)) {
                            completion(smokeCaptureFailureExitCode);
                            return;
                        }
                        DesktopSmokeWindowWaiter::capture(
                            *guardedEngine, options.screenshotPath,
                            DesktopSmokeCaptureTarget::RootWindowWithAdvancedFilters, completion);
                    },
                    Qt::SingleShotConnection);
                QTimer::singleShot(smokeMetricsTimeoutMs, &engine, [completion, metricsReported] {
                    if (!*metricsReported) {
                        *metricsReported = true;
                        completion(smokeCaptureFailureExitCode);
                    }
                });
                controller->requestOpenAdvancedPopup();
                return;
            }
            if (options.openDetailsWindow) {
                const QPointer<QQmlApplicationEngine> guardedEngine{&engine};
                QObject::connect(
                    controller, &DesktopSmokeController::detailsReady, &engine,
                    [guardedEngine, screenshotPath = options.screenshotPath, completion] {
                        if (guardedEngine.isNull()) {
                            completion(smokeCaptureFailureExitCode);
                            return;
                        }
                        DesktopSmokeWindowWaiter::capture(*guardedEngine, screenshotPath,
                                                          DesktopSmokeCaptureTarget::DetailsWindow,
                                                          completion);
                    },
                    Qt::SingleShotConnection);
                controller->requestOpenDetailsWindow();
                return;
            }
            if (options.openPreferences) {
                controller->requestOpenPreferences();
            }
            if (options.openAdvancedFilters) {
                controller->requestOpenAdvancedFilters();
            }
            const QPointer<QQmlApplicationEngine> guardedEngine{&engine};
            if (guardedEngine.isNull()) {
                completion(smokeCaptureFailureExitCode);
                return;
            }
            const DesktopSmokeCaptureTarget target = targetForRequest(
                options.openPreferences, options.openAdvancedFilters, options.openDetailsWindow);
            QTimer::singleShot(options.screenshotDelayMs, guardedEngine,
                               [guardedEngine, guardedRoot, options, target, completion] {
                                   if (!requestedSizeHolds(guardedRoot, options)) {
                                       completion(smokeCaptureFailureExitCode);
                                       return;
                                   }
                                   DesktopSmokeWindowWaiter::capture(
                                       *guardedEngine, options.screenshotPath, target, completion);
                               });
        }

        void scheduleCapture(QQmlApplicationEngine& engine, DesktopSmokeController& controller,
                             const DesktopSmokeCaptureOptions& options,
                             const DesktopSmokeCaptureCompletion& completion) {
            const QPointer<QQmlApplicationEngine> guardedEngine{&engine};
            const QPointer<DesktopSmokeController> guardedController{&controller};
            const auto startCapture = [guardedEngine, guardedController, options, completion] {
                if (guardedEngine.isNull()) {
                    completion(smokeCaptureFailureExitCode);
                    return;
                }
                prepareCapture(*guardedEngine, options, guardedController, completion);
            };
            if (!engine.rootObjects().isEmpty()) {
                QTimer::singleShot(0, &engine, startCapture);
                return;
            }
            QObject::connect(
                &engine, &QQmlApplicationEngine::objectCreated, &engine,
                [startCapture, completion](QObject* object, const QUrl&) {
                    if (object == nullptr) {
                        completion(smokeCaptureFailureExitCode);
                        return;
                    }
                    startCapture();
                },
                Qt::SingleShotConnection);
        }

    } // namespace

    DesktopSmokeController::DesktopSmokeController(QObject* parent) : QObject(parent) {}

    void DesktopSmokeController::requestOpenPreferences() {
        emit openPreferencesRequested();
    }

    void DesktopSmokeController::requestOpenAdvancedFilters() {
        emit openAdvancedFiltersRequested();
    }

    void DesktopSmokeController::requestOpenAdvancedPopup() {
        emit openAdvancedPopupRequested();
    }

    void DesktopSmokeController::requestOpenDetailsWindow() {
        emit openDetailsWindowRequested();
    }

    void DesktopSmokeController::requestLayoutProbe() {
        emit layoutProbeRequested();
    }

    void DesktopSmokeController::reportAdvancedPopupMetrics(const QVariantMap& metrics) {
        emit advancedPopupMetricsReady(metrics);
    }

    void DesktopSmokeController::reportLayoutMetrics(const QVariantMap& metrics) {
        emit layoutMetricsReady(metrics);
    }

    void DesktopSmokeController::reportCaptureFailure() {
        emit captureFailureReported();
    }

    void DesktopSmokeController::reportDetailsReady() {
        emit detailsReady();
    }

    void DesktopSmokeCapture::installIfRequested(const QCommandLineParser& parser,
                                                 QQmlApplicationEngine& engine,
                                                 DesktopSmokeController& controller) {
        if (!parser.isSet("screenshot")) {
            return;
        }
        DesktopSmokeCaptureOptions options;
        if (!parseCaptureOptions(parser, options)) {
            QTimer::singleShot(0, &engine,
                               [] { QCoreApplication::exit(smokeCaptureFailureExitCode); });
            return;
        }
        const auto completed = std::make_shared<std::atomic_bool>(false);
        const DesktopSmokeCaptureCompletion completion = [completed](const int status) {
            if (completed->exchange(true)) {
                return;
            }
            if (status == 0) {
                QCoreApplication::quit();
            } else {
                QCoreApplication::exit(status);
            }
        };
        QObject::connect(
            &controller, &DesktopSmokeController::captureFailureReported, &engine,
            [completion] { completion(smokeCaptureFailureExitCode); }, Qt::SingleShotConnection);
        QTimer::singleShot(smokeCaptureTimeoutMs, &engine, [completion] {
            qWarning() << "Smoke screenshot capture timed out.";
            completion(smokeCaptureFailureExitCode);
        });
        scheduleCapture(engine, controller, options, completion);
    }

} // namespace ssa::app::desktop
