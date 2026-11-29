// Desktop bootstrap: owns the startup options, paths, log sink and main view model, loads the
// main QML window and installs the smoke capture.
#pragma once

#include "DesktopSmokeCapture.h"
#include "platform/AppPaths.h"
#include "platform/SamPageLinks.h"
#include "platform/StartupOptions.h"
#include "platform/SystemThemeResolver.h"
#include "presentation/MainViewModel.h"

#include <memory>

class QCommandLineParser;
class QQmlApplicationEngine;

namespace ssa::app::desktop {

    class DesktopLogSink;

    class DesktopApplicationRuntime final {
      public:
        explicit DesktopApplicationRuntime(const QCommandLineParser& parser);
        ~DesktopApplicationRuntime();

        void loadMainWindow(QQmlApplicationEngine& engine);
        void installSmokeCapture(const QCommandLineParser& parser, QQmlApplicationEngine& engine);

      private:
        static void forceShutdown();

        ssa::platform::StartupOptions options_;
        ssa::platform::AppPaths paths_;
        ssa::platform::SystemThemeResolver systemThemeResolver_;
        // Declared before the view model so shutdown messages still reach the log file.
        std::unique_ptr<DesktopLogSink> logSink_;
        std::unique_ptr<ssa::presentation::MainViewModel> mainViewModel_;
        DesktopSmokeController smokeController_;
        ssa::platform::SamPageLinks samPageLinks_;
    };

} // namespace ssa::app::desktop
