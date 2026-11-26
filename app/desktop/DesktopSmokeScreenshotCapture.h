// Screenshot of a window for the smoke capture: grabs it after a rendered frame, saves the image
// and reports an exit code.
#pragma once

#include <QString>

#include <functional>

class QQuickWindow;

namespace ssa::app::desktop {

#ifdef SSA_DESKTOP_CAPTURE_TESTING
    namespace desktop_capture_testing {
        enum class SaveFailure { None, Standard, Unknown };
        void setSaveFailure(SaveFailure failure);
    } // namespace desktop_capture_testing
#endif

    using DesktopSmokeCaptureCompletion = std::function<void(int)>;

    class DesktopSmokeScreenshotCapture final {
      public:
        static void capture(QQuickWindow& window, const QString& outputPath, int screenshotDelayMs,
                            DesktopSmokeCaptureCompletion completion);
    };

} // namespace ssa::app::desktop
