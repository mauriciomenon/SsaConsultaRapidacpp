// Implementation of UserPreferencesCoordinator: initial load, debounced async save and shutdown.
#include "presentation/UserPreferencesCoordinator.h"

#include "presentation/AsyncOperationErrorLog.h"
#include "qt/FilesystemPath.h"
#include "qt/StringList.h"

#include <QDebug>
#include <QThread>
#include <QtConcurrentRun>

#include <exception>
#include <mutex>
#include <system_error>
#include <utility>

namespace ssa::presentation {

    UserPreferencesCoordinator::UserPreferencesCoordinator(
        std::shared_ptr<ports::IUserPreferencesStore> preferencesStore, QObject* parent)
        : QObject(parent), preferencesStore_(std::move(preferencesStore)) {
        constexpr int kSaveDebounceMs = 500;
        saveTimer_.setSingleShot(true);
        saveTimer_.setInterval(kSaveDebounceMs);
        connect(&saveTimer_, &QTimer::timeout, this, &UserPreferencesCoordinator::flushPendingSave);
        connect(&watcher_, &QFutureWatcher<void>::finished, this,
                &UserPreferencesCoordinator::finishSave);
        connect(&fileWatcher_, &QFutureWatcher<void>::finished, this,
                &UserPreferencesCoordinator::finishFileTask);
    }

    UserPreferencesCoordinator::~UserPreferencesCoordinator() {
        shutdown();
    }

    void UserPreferencesCoordinator::shutdown() {
        // A copy or a read still running holds its own state; nothing waits for it.
        disconnect(&fileWatcher_, nullptr, this, nullptr);
        if (shuttingDown_) {
            disconnect(&watcher_, nullptr, this, nullptr);
            return;
        }
        shuttingDown_ = true;
        emit shutdownStarted();
        saveTimer_.stop();
        disconnect(&saveTimer_, nullptr, this, nullptr);
        disconnect(&watcher_, nullptr, this, nullptr);
        snapshotProvider_ = nullptr;
        hasPendingSnapshot_ = false;
        finalSnapshot_.reset();
        cancel();
        if (watcher_.isRunning()) {
            watcher_.waitForFinished();
        }
    }

    void UserPreferencesCoordinator::beginShutdown(
        std::optional<ports::UserPreferencesSnapshot> finalSnapshot) {
        if (shuttingDown_) {
            return;
        }
        shuttingDown_ = true;
        emit shutdownStarted();
        saveTimer_.stop();
        disconnect(&saveTimer_, nullptr, this, nullptr);
        disconnect(&fileWatcher_, nullptr, this, nullptr);
        snapshotProvider_ = nullptr;
        hasPendingSnapshot_ = false;
        finalSnapshot_ = std::move(finalSnapshot);
        if (running_) {
            cancel();
            return;
        }
        if (!preferencesStore_ || !finalSnapshot_) {
            finishShutdown();
            return;
        }
        auto snapshot = std::move(*finalSnapshot_);
        finalSnapshot_.reset();
        startFinalSave(std::move(snapshot));
    }

    void UserPreferencesCoordinator::retryFinalSave() {
        if (!finalSaveFailed_ || !finalAttempt_ || running_) {
            return;
        }
        finalSaveFailed_ = false;
        emit finalSaveFailedChanged();
        startSave(*finalAttempt_, true);
    }

    void UserPreferencesCoordinator::closeWithoutFinalSave() {
        if (!finalSaveFailed_) {
            return;
        }
        finalSaveFailed_ = false;
        finalAttempt_.reset();
        emit finalSaveFailedChanged();
        finishShutdown();
    }

    ports::UserPreferencesSnapshot UserPreferencesCoordinator::loadInitial() {
        if (!preferencesStore_) {
            return {};
        }
        try {
            auto snapshot = preferencesStore_->load();
            // P114 (owner 2026-11-25): a value of the wrong type became the default; say which.
            if (!snapshot.ignoredKeys.empty()) {
                const auto keys = qt::toQStringList(snapshot.ignoredKeys);
                loadNotice_ =
                    QStringLiteral(
                        "Prefer\u00EAncias com valor inv\u00E1lido, usado o padr\u00E3o: %1")
                        .arg(keys.join(QStringLiteral(", ")));
                qWarning().noquote() << "Preferences with a value of the wrong type, defaults used:"
                                     << keys.join(QStringLiteral(", "));
            }
            return snapshot;
        } catch (const std::exception& error) {
            // P114 (owner decision 2026-11-10): open with the defaults and say so on screen.
            // The bad file is moved aside first, so the next save cannot overwrite it; a store
            // that cannot move it keeps the startup failure.
            const auto setAside = preferencesStore_->setAsideUnreadable();
            if (!setAside) {
                throw;
            }
            loadNotice_ =
                QStringLiteral(
                    "As prefer\u00EAncias n\u00E3o puderam ser lidas e o aplicativo abriu com as "
                    "configura\u00E7\u00F5es padr\u00E3o.\n\nArquivo: %1\nMotivo: %2\n\nO arquivo "
                    "original foi guardado em:\n%3")
                    .arg(qt::toQString(setAside->original), QString::fromUtf8(error.what()),
                         qt::toQString(setAside->keptAs));
            qWarning().noquote() << "Preferences unreadable, defaults used:" << error.what()
                                 << "kept as" << qt::toQString(setAside->keptAs);
            return preferencesStore_->load();
        }
    }

    const QString& UserPreferencesCoordinator::loadNotice() const {
        return loadNotice_;
    }

    bool UserPreferencesCoordinator::running() const {
        return running_;
    }

    bool UserPreferencesCoordinator::fileTaskRunning() const {
        return fileWatcher_.isRunning();
    }

    bool UserPreferencesCoordinator::canceling() const {
        return canceling_;
    }

    void UserPreferencesCoordinator::cancel() {
        if (!running_ || canceling_) {
            return;
        }
        canceling_ = true;
        activeStopSource_.request_stop();
        emit stateChanged();
    }

    bool UserPreferencesCoordinator::ensureOwnerThread(const char* operation) {
        if (thread() == QThread::currentThread()) {
            return true;
        }
        qWarning() << "UserPreferencesCoordinator" << operation << "called outside owner thread";
        emit this->saveFailed(QStringLiteral(
            "Falha interna ao salvar prefer\u00EAncias: chamada fora da thread da GUI"));
        return false;
    }

    void UserPreferencesCoordinator::scheduleSave(
        std::function<ports::UserPreferencesSnapshot()> snapshotProvider) {
        if (!ensureOwnerThread("scheduleSave")) {
            return;
        }
        if (!preferencesStore_ || shuttingDown_) {
            return;
        }
        snapshotProvider_ = std::move(snapshotProvider);
        saveTimer_.start();
    }

    void UserPreferencesCoordinator::saveNowOrSchedule(ports::UserPreferencesSnapshot snapshot) {
        if (!ensureOwnerThread("saveNowOrSchedule")) {
            return;
        }
        if (shuttingDown_) {
            return;
        }
        if (!preferencesStore_) {
            emit saved();
            return;
        }
        pendingSnapshot_ = std::move(snapshot);
        hasPendingSnapshot_ = true;
        snapshotProvider_ = nullptr;
        if (watcher_.isRunning()) {
            return;
        }
        saveTimer_.stop();
        flushPendingSave();
    }

    void UserPreferencesCoordinator::requestBackup(ports::UserPreferencesSnapshot current) {
        if (!ensureOwnerThread("requestBackup") || shuttingDown_) {
            return;
        }
        if (!preferencesStore_) {
            // No store, no file: nothing to copy.
            emit backupFinished({}, {});
            return;
        }
        // The options on screen are saved first, in place of a change still waiting for its
        // delay, so the copy holds the last one (P148 o2).
        saveNowOrSchedule(std::move(current));
        backupRequested_ = true;
        startFileTaskIfReady();
    }

    void UserPreferencesCoordinator::requestRead(std::filesystem::path path) {
        if (!ensureOwnerThread("requestRead") || shuttingDown_) {
            return;
        }
        if (!preferencesStore_) {
            emit fileRead({},
                          QStringLiteral("estas prefer\u00EAncias n\u00E3o leem outro arquivo"));
            return;
        }
        readRequest_ = std::move(path);
        startFileTaskIfReady();
    }

    void UserPreferencesCoordinator::startFileTaskIfReady() {
        // After the saves: the copy must hold the last one (P148 o2).
        if (shuttingDown_ || fileWatcher_.isRunning() || watcher_.isRunning() ||
            hasPendingSnapshot_ || (!backupRequested_ && !readRequest_)) {
            return;
        }
        const auto task = std::make_shared<FileTaskState>();
        if (backupRequested_) {
            backupRequested_ = false;
        } else {
            task->readPath = std::exchange(readRequest_, std::nullopt);
        }
        fileTask_ = task;
        fileWatcher_.setFuture(QtConcurrent::run([store = preferencesStore_, task] {
            std::string error;
            std::optional<std::filesystem::path> copy;
            ports::UserPreferencesSnapshot read;
            try {
                if (task->readPath) {
                    read = store->loadFile(*task->readPath);
                } else {
                    copy = store->backup();
                }
            } catch (const std::exception& exception) {
                error = failureText(exception);
            } catch (...) {
                error = "erro desconhecido";
            }
            if (!error.empty()) {
                qWarning() << "UserPreferencesCoordinator file task" << error.c_str();
            }
            const std::scoped_lock lock(task->mutex);
            task->error = std::move(error);
            task->copy = std::move(copy);
            task->read = std::move(read);
        }));
    }

    void UserPreferencesCoordinator::finishFileTask() {
        const auto task = std::exchange(fileTask_, nullptr);
        if (!task) {
            return;
        }
        std::unique_lock lock(task->mutex);
        const auto error = QString::fromUtf8(task->error);
        const QString copyName = task->copy ? qt::toQString(task->copy->filename()) : QString{};
        const auto read = std::move(task->read);
        lock.unlock();
        if (task->readPath) {
            emit fileRead(read, error);
        } else {
            emit backupFinished(copyName, error);
        }
        startFileTaskIfReady();
    }

    void UserPreferencesCoordinator::flushPendingSave() {
        if (!ensureOwnerThread("flushPendingSave")) {
            return;
        }
        if (!preferencesStore_ || shuttingDown_ || watcher_.isRunning()) {
            return;
        }
        if (snapshotProvider_) {
            const auto provider = std::move(snapshotProvider_);
            snapshotProvider_ = nullptr;
            // A failed provider still lets an earlier queued snapshot be saved below.
            try {
                pendingSnapshot_ = provider();
                hasPendingSnapshot_ = true;
            } catch (const std::exception& error) {
                qWarning() << "UserPreferencesCoordinator::flushPendingSave snapshot"
                           << error.what();
                emit saveFailed(QStringLiteral("Falha ao preparar prefer\u00EAncias"));
            } catch (...) {
                qWarning() << "UserPreferencesCoordinator::flushPendingSave snapshot unknown error";
                emit saveFailed(QStringLiteral("Falha interna ao preparar prefer\u00EAncias"));
            }
        }
        if (!hasPendingSnapshot_) {
            return;
        }

        auto snapshot = std::move(pendingSnapshot_);
        hasPendingSnapshot_ = false;
        startSave(std::move(snapshot), false);
    }

    void UserPreferencesCoordinator::startSave(ports::UserPreferencesSnapshot snapshot,
                                               const bool finalSave) {
        const auto store = preferencesStore_;
        const auto task = std::make_shared<SaveTaskState>();
        task->finalSave = finalSave;
        activeTask_ = task;
        activeStopSource_ = std::stop_source{};
        const auto stopToken = activeStopSource_.get_token();
        running_ = true;
        canceling_ = false;
        emit stateChanged();
        watcher_.setFuture(
            QtConcurrent::run([store, snapshot = std::move(snapshot), task, stopToken] {
                std::string error;
                bool canceled = false;
                try {
                    store->save(snapshot, stopToken);
                } catch (const std::system_error& exception) {
                    if (exception.code() == std::errc::operation_canceled) {
                        canceled = true;
                    } else {
                        error = failureText(exception);
                    }
                } catch (const std::exception& exc) {
                    error = failureText(exc);
                } catch (...) {
                    error = "erro desconhecido";
                }
                if (!error.empty()) {
                    qWarning() << "UserPreferencesCoordinator::startSave" << error.c_str();
                }
                const std::scoped_lock lock(task->mutex);
                task->error = std::move(error);
                task->canceled = canceled;
            }));
    }

    void UserPreferencesCoordinator::startFinalSave(ports::UserPreferencesSnapshot snapshot) {
        finalAttempt_ = snapshot;
        startSave(std::move(snapshot), true);
    }

    void UserPreferencesCoordinator::finishSave() {
        if (!ensureOwnerThread("finishSave")) {
            return;
        }
        std::string error;
        bool canceled = false;
        bool finalSave = false;
        const auto task = activeTask_;
        if (task) {
            const std::scoped_lock lock(task->mutex);
            error = task->error;
            canceled = task->canceled;
            finalSave = task->finalSave;
        }
        activeTask_.reset();
        running_ = false;
        canceling_ = false;
        emit stateChanged();
        if (!canceled && error.empty() && !shuttingDown_) {
            emit saved();
        } else if (!canceled && !error.empty()) {
            if (!shuttingDown_) {
                emit this->saveFailed(QStringLiteral("Falha ao salvar prefer\u00EAncias"));
            }
        }
        if (shuttingDown_) {
            if (!finalSave && finalSnapshot_ && preferencesStore_) {
                auto snapshot = std::move(*finalSnapshot_);
                finalSnapshot_.reset();
                startFinalSave(std::move(snapshot));
                return;
            }
            if (finalSave && !canceled && !error.empty() && finalAttempt_) {
                finalSaveFailed_ = true;
                emit finalSaveFailedChanged();
                return;
            }
            finalAttempt_.reset();
            finishShutdown();
            return;
        }
        if (hasPendingSnapshot_ || snapshotProvider_) {
            flushPendingSave();
        } else if (backupRequested_ && (canceled || !error.empty())) {
            // The copy would miss the options on screen: no copy, so nothing is replaced.
            backupRequested_ = false;
            emit backupFinished({}, canceled ? QStringLiteral("o salvamento foi cancelado")
                                             : QString::fromUtf8(error));
        }
        startFileTaskIfReady();
    }

    void UserPreferencesCoordinator::finishShutdown() {
        if (shutdownFinished_) {
            return;
        }
        shutdownFinished_ = true;
        emit shutdownFinished();
        emit stateChanged();
    }

} // namespace ssa::presentation
