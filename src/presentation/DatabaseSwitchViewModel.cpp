// Implementation of DatabaseSwitchViewModel: async database validation and application launch.
#include "presentation/DatabaseSwitchViewModel.h"

#include "presentation/AsyncOperationErrorLog.h"
#include "qt/FilesystemPath.h"

#include <QDebug>
#include <QThreadPool>
#include <QtConcurrentRun>

#include <exception>
#include <utility>

namespace ssa::presentation {

    DatabaseSwitchViewModel::DatabaseSwitchViewModel(
        std::shared_ptr<ports::IDatabaseValidator> validator,
        std::shared_ptr<ports::IApplicationLauncher> launcher, QObject* parent)
        : QObject(parent), validator_(std::move(validator)), launcher_(std::move(launcher)) {
        connect(&watcher_, &QFutureWatcher<void>::finished, this,
                &DatabaseSwitchViewModel::finishValidation);
    }

    DatabaseSwitchViewModel::~DatabaseSwitchViewModel() {
        shutdown();
    }

    bool DatabaseSwitchViewModel::running() const {
        return running_;
    }

    bool DatabaseSwitchViewModel::canceling() const {
        return canceling_;
    }

    bool DatabaseSwitchViewModel::canCancel() const {
        return running_ && !canceling_;
    }

    QString DatabaseSwitchViewModel::errorMessage() const {
        return errorMessage_;
    }

    QUrl DatabaseSwitchViewModel::currentFolder() const {
        return currentFolder_;
    }

    void DatabaseSwitchViewModel::setCurrentDatabase(const std::filesystem::path& databasePath) {
        currentFolder_ = QUrl::fromLocalFile(qt::toQString(databasePath.parent_path()));
        emit stateChanged();
    }

    void DatabaseSwitchViewModel::openDatabase(const QUrl& url) {
        if (running_ || shuttingDown_) {
            return;
        }
        if (!url.isLocalFile() || url.toLocalFile().isEmpty()) {
            setErrorMessage(QStringLiteral("Selecione um arquivo de banco local"));
            return;
        }
        if (!validator_ || !launcher_) {
            setErrorMessage(QStringLiteral("A troca de banco nao esta configurada"));
            return;
        }

        setErrorMessage({});
        pendingPath_ = qt::toFileSystemPath(url.toLocalFile());
        const auto state = std::make_shared<ValidationState>();
        validationState_ = state;
        const auto validator = validator_;
        const auto path = pendingPath_;
        validationStopSource_ = std::stop_source{};
        const auto stopToken = validationStopSource_.get_token();
        setRunning(true);
        watcher_.setFuture(
            QtConcurrent::run(QThreadPool::globalInstance(), [state, validator, path, stopToken] {
                try {
                    auto result = validator->validate(path, stopToken);
                    const std::scoped_lock lock(state->mutex);
                    state->result = std::move(result);
                } catch (...) {
                    const std::scoped_lock lock(state->mutex);
                    state->error = std::current_exception();
                    logAsyncOperationError("Database validation failed:", std::current_exception());
                }
            }));
    }

    void DatabaseSwitchViewModel::shutdown() {
        if (shuttingDown_) {
            return;
        }
        shuttingDown_ = true;
        disconnect(&watcher_, nullptr, this, nullptr);
        cancel();
        validationState_.reset();
        pendingPath_.clear();
        running_ = false;
        canceling_ = false;
    }

    void DatabaseSwitchViewModel::cancel() {
        if (!canCancel()) {
            return;
        }
        canceling_ = true;
        emit stateChanged();
        validationStopSource_.request_stop();
    }

    void DatabaseSwitchViewModel::finishValidation() {
        std::optional<ports::DatabaseValidationResult> validation;
        std::exception_ptr error;
        if (validationState_) {
            const std::scoped_lock lock(validationState_->mutex);
            validation = std::move(validationState_->result);
            error = validationState_->error;
        }
        validationState_.reset();

        if (validation && !validation->diagnostic.empty()) {
            qWarning().noquote() << "Database validation diagnostic:"
                                 << QString::fromStdString(validation->diagnostic);
        }

        if (canceling_) {
            pendingPath_.clear();
            setRunning(false);
            setErrorMessage({});
            return;
        }

        if (error) {
            setRunning(false);
            setErrorMessage(QStringLiteral("Falha ao validar o banco selecionado"));
            return;
        }
        if (!validation) {
            setRunning(false);
            setErrorMessage(QStringLiteral("A validacao do banco nao retornou resultado"));
            return;
        }
        if (validation->status == ports::DatabaseValidationStatus::Canceled) {
            setRunning(false);
            setErrorMessage({});
            return;
        }
        if (!validation->valid()) {
            setRunning(false);
            setErrorMessage(QString::fromStdString(validation->message));
            return;
        }

        ports::ApplicationLaunchResult launch;
        try {
            launch = launcher_->launchWithDatabase(pendingPath_);
        } catch (const std::exception& exception) {
            qWarning() << "DatabaseSwitchViewModel::finishValidation launch"
                       << qt::toQString(pendingPath_) << exception.what();
            setRunning(false);
            setErrorMessage(QStringLiteral("Falha ao abrir a nova instancia"));
            return;
        } catch (...) {
            qWarning() << "DatabaseSwitchViewModel::finishValidation launch"
                       << qt::toQString(pendingPath_) << "unknown error";
            setRunning(false);
            setErrorMessage(QStringLiteral("Falha interna ao abrir a nova instancia"));
            return;
        }
        pendingPath_.clear();
        setRunning(false);
        if (!launch.started) {
            setErrorMessage(QString::fromStdString(launch.message));
            return;
        }
        emit replacementStarted();
    }

    void DatabaseSwitchViewModel::setRunning(const bool isRunning) {
        if (running_ == isRunning) {
            return;
        }
        running_ = isRunning;
        if (!running_) {
            canceling_ = false;
        }
        emit runningChanged();
        emit stateChanged();
    }

    void DatabaseSwitchViewModel::setErrorMessage(QString message) {
        if (errorMessage_ == message) {
            return;
        }
        errorMessage_ = std::move(message);
        emit errorMessageChanged();
    }

} // namespace ssa::presentation
