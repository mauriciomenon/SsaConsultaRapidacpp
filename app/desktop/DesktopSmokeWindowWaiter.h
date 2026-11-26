// Starts the screenshot of the window a smoke run targets, or fails at once when it is absent.
#pragma once

#include "DesktopSmokeScreenshotCapture.h"
#include "DesktopSmokeWindowLocator.h"

#include <QString>

class QQmlApplicationEngine;

namespace ssa::app::desktop {

    class DesktopSmokeWindowWaiter final {
      public:
        static void capture(QQmlApplicationEngine& engine, const QString& screenshotPath,
                            DesktopSmokeCaptureTarget target,
                            const DesktopSmokeCaptureCompletion& completion);
    };

} // namespace ssa::app::desktop
