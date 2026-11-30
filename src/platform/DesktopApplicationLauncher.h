// DesktopApplicationLauncher: ports::IApplicationLauncher that starts a new instance of the app
// with another database or other configured targets, keeping the current startup options.

#pragma once

#include "platform/StartupOptions.h"
#include "ports/IDatabaseSwitchPorts.h"

#include <QStringList>

namespace ssa::platform {

    class DesktopApplicationLauncher final : public ports::IApplicationLauncher {
      public:
        explicit DesktopApplicationLauncher(const StartupOptions& options);

        [[nodiscard]] ports::ApplicationLaunchResult
        launchWithDatabase(const std::filesystem::path& path) override;
        [[nodiscard]] ports::ApplicationLaunchResult
        launchConfigured(const ports::ApplicationLaunchTargets& targets) override;
        [[nodiscard]] QStringList argumentsForDatabase(const std::filesystem::path& path) const;
        [[nodiscard]] QStringList
        argumentsForConfigured(const ports::ApplicationLaunchTargets& targets) const;
        // The portable wrapper exports its own path in SSA_PORTABLE_LAUNCHER: a relaunch through
        // it runs the copy its build extracted once, which the wrapper never deletes while the
        // program runs. Otherwise the running executable.
        [[nodiscard]] static QString relaunchExecutable();

      private:
        QStringList persistentArguments_;
        QString samBaseUrl_;
    };

} // namespace ssa::platform
