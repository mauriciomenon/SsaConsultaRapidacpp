// Waits for a frame, grabs the window content and saves the image off the GUI thread.
#include "DesktopSmokeScreenshotCapture.h"

#include <QCoreApplication>
#include <QDebug>
#include <QFutureWatcher>
#include <QImage>
#include <QPointer>
#include <QQuickItem>
#include <QQuickItemGrabResult>
#include <QQuickWindow>
#include <QSharedPointer>
#include <QTimer>
#include <QtConcurrent>

#include <exception>
#include <memory>
#include <utility>

#ifdef SSA_DESKTOP_CAPTURE_TESTING
#include <atomic>
#include <stdexcept>
#endif

namespace ssa::app::desktop {

    namespace {

        // Without a swapped frame in this time, the capture goes on with what is rendered.
        constexpr int captureWithoutFrameTimeoutMs = 1500;

#ifdef SSA_DESKTOP_CAPTURE_TESTING
        std::atomic<desktop_capture_testing::SaveFailure> saveFailureForTesting{
            desktop_capture_testing::SaveFailure::None};
#endif

        void saveScreenshot(QImage image, const QString& screenshotPath,
                            DesktopSmokeCaptureCompletion completion) {
            auto* watcher = new QFutureWatcher<bool>{QCoreApplication::instance()};
            QObject::connect(watcher, &QFutureWatcher<bool>::finished, watcher,
                             [watcher, screenshotPath, completion = std::move(completion)] {
                                 watcher->deleteLater();
                                 bool saved = false;
                                 try {
                                     saved = watcher->result();
                                 } catch (const std::exception& error) {
                                     qWarning().noquote()
                                         << "saveScreenshot failed:" << screenshotPath
                                         << error.what();
                                 } catch (...) {
                                     qWarning().noquote()
                                         << "saveScreenshot failed:" << screenshotPath
                                         << "unknown image writer error";
                                 }
                                 completion(saved ? 0 : 2);
                             });
            watcher->setFuture(
                QtConcurrent::run([image = std::move(image), screenshotPath]() mutable {
#ifdef SSA_DESKTOP_CAPTURE_TESTING
                    switch (saveFailureForTesting.load(std::memory_order_relaxed)) {
                    case desktop_capture_testing::SaveFailure::Standard:
                        throw std::runtime_error("injected image writer failure");
                    case desktop_capture_testing::SaveFailure::Unknown:
                        throw 7;
                    case desktop_capture_testing::SaveFailure::None:
                        break;
                    }
#endif
                    return !image.isNull() && image.save(screenshotPath);
                }));
        }

        void captureRenderedContent(const QPointer<QQuickWindow>& guardedWindow,
                                    const QString& outputPath,
                                    const DesktopSmokeCaptureCompletion& completion) {
            if (guardedWindow.isNull()) {
                completion(2);
                return;
            }
            QQuickItem* contentItem = guardedWindow->contentItem();
            if (contentItem == nullptr) {
                completion(2);
                return;
            }
            const QSharedPointer<QQuickItemGrabResult> result = contentItem->grabToImage();
            if (result.isNull()) {
                completion(2);
                return;
            }
            QObject::connect(result.data(), &QQuickItemGrabResult::ready,
                             QCoreApplication::instance(), [result, outputPath, completion] {
                                 saveScreenshot(result->image(), outputPath, completion);
                             });
        }

        DesktopSmokeCaptureCompletion completeOnce(DesktopSmokeCaptureCompletion completion,
                                                   const std::shared_ptr<bool>& done) {
            return [completion = std::move(completion), done](const int status) {
                if (*done) {
                    return;
                }
                *done = true;
                completion(status);
            };
        }

    } // namespace

#ifdef SSA_DESKTOP_CAPTURE_TESTING
    void desktop_capture_testing::setSaveFailure(const SaveFailure failure) {
        saveFailureForTesting.store(failure, std::memory_order_relaxed);
    }
#endif

    void DesktopSmokeScreenshotCapture::capture(QQuickWindow& window, const QString& outputPath,
                                                const int screenshotDelayMs,
                                                DesktopSmokeCaptureCompletion completion) {
        if (!window.isVisible()) {
            completion(2);
            return;
        }
        const QPointer<QQuickWindow> guardedWindow{&window};
        const auto done = std::make_shared<bool>(false);
        const auto captureStarted = std::make_shared<bool>(false);
        const auto claimCapture = [captureStarted] {
            if (*captureStarted) {
                return false;
            }
            *captureStarted = true;
            return true;
        };
        auto completionOnce = completeOnce(std::move(completion), done);
        QObject::connect(
            &window, &QQuickWindow::frameSwapped, &window,
            [guardedWindow, outputPath, screenshotDelayMs, completion = completionOnce,
             claimCapture] {
                if (!claimCapture()) {
                    return;
                }
                if (guardedWindow.isNull() || !guardedWindow->isVisible()) {
                    completion(2);
                    return;
                }
                if (screenshotDelayMs > 0) {
                    QTimer::singleShot(
                        screenshotDelayMs, guardedWindow, [guardedWindow, outputPath, completion] {
                            if (guardedWindow.isNull()) {
                                completion(2);
                                return;
                            }
                            captureRenderedContent(guardedWindow, outputPath, completion);
                        });
                } else {
                    captureRenderedContent(guardedWindow, outputPath, completion);
                }
            },
            Qt::SingleShotConnection);
        window.requestUpdate();
        QTimer::singleShot(captureWithoutFrameTimeoutMs, &window,
                           [guardedWindow, outputPath, completion = completionOnce, claimCapture] {
                               if (!claimCapture()) {
                                   return;
                               }
                               captureRenderedContent(guardedWindow, outputPath, completion);
                           });
    }

} // namespace ssa::app::desktop
