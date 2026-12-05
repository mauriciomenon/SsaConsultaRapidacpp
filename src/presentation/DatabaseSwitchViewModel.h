// DatabaseSwitchViewModel: "Carregar outro banco". Validates the chosen database file off the GUI
// thread and, when it is valid, launches the application on it.
#pragma once

#include "ports/IDatabaseSwitchPorts.h"

#include <QFutureWatcher>
#include <QObject>
#include <QString>
#include <QUrl>

#include <exception>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>

namespace ssa::presentation {

    class DatabaseSwitchViewModel final : public QObject {
        Q_OBJECT
        Q_PROPERTY(bool running READ running NOTIFY runningChanged)
        Q_PROPERTY(bool canceling READ canceling NOTIFY stateChanged)
        Q_PROPERTY(bool canCancel READ canCancel NOTIFY stateChanged)
        Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY errorMessageChanged)
        // Folder of the database in use, where "Carregar outro banco" starts (not Downloads).
        Q_PROPERTY(QUrl currentFolder READ currentFolder NOTIFY stateChanged)

      public:
        DatabaseSwitchViewModel(std::shared_ptr<ports::IDatabaseValidator> validator,
                                std::shared_ptr<ports::IApplicationLauncher> launcher,
                                QObject* parent = nullptr);
        ~DatabaseSwitchViewModel() override;

        [[nodiscard]] bool running() const;
        [[nodiscard]] bool canceling() const;
        [[nodiscard]] bool canCancel() const;
        [[nodiscard]] QString errorMessage() const;
        [[nodiscard]] QUrl currentFolder() const;
        void setCurrentDatabase(const std::filesystem::path& databasePath);
        Q_INVOKABLE void openDatabase(const QUrl& url);
        Q_INVOKABLE void cancel();
        void shutdown();

      signals:
        void runningChanged();
        void stateChanged();
        void errorMessageChanged();
        void replacementStarted();

      private:
        struct ValidationState final {
            std::mutex mutex;
            std::optional<ports::DatabaseValidationResult> result;
            std::exception_ptr error;
        };

        void finishValidation();
        void setRunning(bool isRunning);
        void setErrorMessage(QString message);

        std::shared_ptr<ports::IDatabaseValidator> validator_;
        std::shared_ptr<ports::IApplicationLauncher> launcher_;
        QFutureWatcher<void> watcher_;
        std::shared_ptr<ValidationState> validationState_;
        std::stop_source validationStopSource_;
        std::filesystem::path pendingPath_;
        QString errorMessage_;
        QUrl currentFolder_;
        bool running_ = false;
        bool canceling_ = false;
        bool launching_ = false;
        bool shuttingDown_ = false;
    };

} // namespace ssa::presentation
