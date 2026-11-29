// QtTest smoke test of the smoke screenshot capture: a failed writer reports an error and recovers.
#include "DesktopSmokeScreenshotCapture.h"

#include <QDir>
#include <QImage>
#include <QPointer>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTest>

namespace {

    class DesktopSmokeScreenshotCaptureTest final : public QObject {
        Q_OBJECT

      private slots:
        void failedWriterReportsErrorAndRecovers_data() {
            QTest::addColumn<bool>("unknownError");
            QTest::newRow("standard-exception") << false;
            QTest::newRow("unknown-exception") << true;
        }

        void failedWriterReportsErrorAndRecovers() {
            QFETCH(bool, unknownError);
            using ssa::app::desktop::DesktopSmokeScreenshotCapture;
            using ssa::app::desktop::desktop_capture_testing::SaveFailure;
            using ssa::app::desktop::desktop_capture_testing::setSaveFailure;
            QTemporaryDir temporaryDirectory(QDir::currentPath() + "/capture-test-XXXXXX");
            QVERIFY(temporaryDirectory.isValid());
            QQuickWindow window;
            window.resize(180, 140);
            window.setColor(Qt::white);
            window.show();
            QVERIFY(QTest::qWaitForWindowExposed(&window));
            const QPointer<QQuickWindow> guardedWindow(&window);
            const auto outputPath = temporaryDirectory.filePath("capture.png");
            const auto resetFailure = qScopeGuard([] { setSaveFailure(SaveFailure::None); });
            setSaveFailure(unknownError ? SaveFailure::Unknown : SaveFailure::Standard);
            QTest::ignoreMessage(
                QtWarningMsg, QRegularExpression("^saveScreenshot failed: " +
                                                 QRegularExpression::escape(outputPath) + " .+"));
            int callbackCount = 0;
            int status = -1;
            DesktopSmokeScreenshotCapture::capture(window, outputPath, 0, [&](const int result) {
                ++callbackCount;
                status = result;
            });
            QTRY_COMPARE_WITH_TIMEOUT(callbackCount, 1, 5000);
            QCOMPARE(status, 2);
            QVERIFY(!guardedWindow.isNull());
            QVERIFY(window.isVisible());
            QVERIFY(QImage(outputPath).isNull());

            setSaveFailure(SaveFailure::None);
            DesktopSmokeScreenshotCapture::capture(window, outputPath, 0, [&](const int result) {
                ++callbackCount;
                status = result;
            });
            QTRY_COMPARE_WITH_TIMEOUT(callbackCount, 2, 5000);
            QCOMPARE(status, 0);
            QVERIFY(!guardedWindow.isNull());
            QVERIFY(!QImage(outputPath).isNull());
        }
    };

} // namespace

QTEST_MAIN(DesktopSmokeScreenshotCaptureTest)

#include "DesktopSmokeScreenshotCaptureTest.moc"
