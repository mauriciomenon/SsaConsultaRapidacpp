// Implementation of DesktopApplicationLauncher: the command-line arguments of the new instance
// and its detached start.

#include "platform/DesktopApplicationLauncher.h"

#include "qt/FilesystemPath.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QProcess>

namespace ssa::platform {

    namespace {

        ports::ApplicationLaunchResult launchCurrentExecutable(const QStringList& arguments) {
            const auto executable = DesktopApplicationLauncher::relaunchExecutable();
            if (executable.isEmpty()) {
                return {false,
                        "O execut\xC3\xA1vel atual n\xC3\xA3o est\xC3\xA1 dispon\xC3\xADvel"};
            }

            qint64 processId = 0;
            const bool started = QProcess::startDetached(executable, arguments, {}, &processId);
            if (!started || processId <= 0) {
                return {false, "A nova inst\xC3\xA2ncia n\xC3\xA3o iniciou"};
            }
            return {true, {}};
        }

    } // namespace

    QString DesktopApplicationLauncher::relaunchExecutable() {
        const auto wrapper = qEnvironmentVariable("SSA_PORTABLE_LAUNCHER");
        return !wrapper.isEmpty() && QFileInfo(wrapper).isFile()
                   ? wrapper
                   : QCoreApplication::applicationFilePath();
    }

    DesktopApplicationLauncher::DesktopApplicationLauncher(const StartupOptions& options)
        : persistentArguments_{QStringLiteral("--project-root"), options.projectRoot,
                               QStringLiteral("--config-dir"),   options.configDir,
                               QStringLiteral("--sam-url"),      options.samBaseUrl},
          samBaseUrl_(options.samBaseUrl) {}

    ports::ApplicationLaunchResult
    DesktopApplicationLauncher::launchWithDatabase(const std::filesystem::path& path) {
        return launchCurrentExecutable(argumentsForDatabase(path));
    }

    ports::ApplicationLaunchResult
    DesktopApplicationLauncher::launchConfigured(const ports::ApplicationLaunchTargets& targets) {
        return launchCurrentExecutable(argumentsForConfigured(targets));
    }

    QStringList
    DesktopApplicationLauncher::argumentsForDatabase(const std::filesystem::path& path) const {
        auto arguments = persistentArguments_;
        arguments.append({QStringLiteral("--db"), qt::toQString(path)});
        return arguments;
    }

    QStringList DesktopApplicationLauncher::argumentsForConfigured(
        const ports::ApplicationLaunchTargets& targets) const {
        return {QStringLiteral("--project-root"), qt::toQString(targets.projectRoot),
                QStringLiteral("--config-dir"),   qt::toQString(targets.configDir),
                QStringLiteral("--sam-url"),      samBaseUrl_,
                QStringLiteral("--db"),           qt::toQString(targets.databasePath)};
    }

} // namespace ssa::platform
