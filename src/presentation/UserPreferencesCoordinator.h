// UserPreferencesCoordinator: loads the user preferences at startup and saves them through
// IUserPreferencesStore on a worker thread, debounced, with a final save at shutdown.
#pragma once

#include "ports/IUserPreferencesStore.h"

#include <QFutureWatcher>
#include <QObject>
#include <QString>
#include <QTimer>

#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <string>

namespace ssa::presentation {

    class UserPreferencesCoordinator final : public QObject {
        Q_OBJECT

      public:
        explicit UserPreferencesCoordinator(
            std::shared_ptr<ports::IUserPreferencesStore> preferencesStore,
            QObject* parent = nullptr);
        ~UserPreferencesCoordinator() override;

        [[nodiscard]] ports::UserPreferencesSnapshot loadInitial();
        // What the user must read when loadInitial fell back to the defaults; empty otherwise.
        [[nodiscard]] const QString& loadNotice() const;
        [[nodiscard]] bool running() const;
        // A copy or read of the options file still on its worker: only the exit waits for it.
        [[nodiscard]] bool fileTaskRunning() const;
        [[nodiscard]] bool canceling() const;
        [[nodiscard]] bool canCancel() const;
        void scheduleSave(std::function<ports::UserPreferencesSnapshot()> snapshotProvider);
        void saveNowOrSchedule(ports::UserPreferencesSnapshot snapshot);
        // Owner 2026-12-03 (A33, A34): a copy of the preferences file beside it, and another
        // preferences file read by this version. Owner 2026-12-04 (P148 o2, o7): both run on a
        // worker, never on the GUI thread, one at a time, and answer with backupFinished or
        // fileRead. `current` (the options on screen) is saved first, after the save in flight
        // and in place of one still waiting for its delay, so the copy holds the last change.
        void requestBackup(ports::UserPreferencesSnapshot current);
        void requestRead(std::filesystem::path path);
        void beginShutdown(std::optional<ports::UserPreferencesSnapshot> finalSnapshot);
        // P151 (26), UI rule 32: a final save that failed holds the exit until the user tries it
        // again or closes without saving (before, only the log knew and the options were lost).
        [[nodiscard]] bool finalSaveFailed() const {
            return finalSaveFailed_;
        }
        void retryFinalSave();
        void closeWithoutFinalSave();
        void cancel();
        void shutdown();

      signals:
        void shutdownStarted();
        void shutdownFinished();
        void finalSaveFailedChanged();
        void stateChanged();
        void saved();
        void saveFailed(QString message);
        // The file name of the copy, empty when there was no file to copy; or the reason it failed.
        void backupFinished(const QString& copyName, const QString& error);
        // The file read, or the reason it could not be read (then the snapshot is empty).
        void fileRead(const ssa::ports::UserPreferencesSnapshot& snapshot, const QString& error);

      private slots:
        void flushPendingSave();
        void finishSave();
        void finishFileTask();

      private:
        struct SaveTaskState final {
            std::mutex mutex;
            std::string error;
            bool canceled{false};
            bool finalSave{false};
        };
        // A copy (no read path) or a read of another file.
        struct FileTaskState final {
            std::mutex mutex;
            std::optional<std::filesystem::path> readPath;
            std::optional<std::filesystem::path> copy;
            ports::UserPreferencesSnapshot read;
            std::string error;
        };

        bool ensureOwnerThread(const char* operation);
        void startSave(ports::UserPreferencesSnapshot snapshot, bool finalSave);
        // The final save keeps its snapshot, for a retry after a failure.
        void startFinalSave(ports::UserPreferencesSnapshot snapshot);
        void startFileTaskIfReady();
        void finishShutdown();

        // Null store is a supported no-persistence mode for tests and temporary sessions.
        std::shared_ptr<ports::IUserPreferencesStore> preferencesStore_;
        // void watcher: avoids QFutureInterface<QString>'s ResultStore, which has a
        // data race (QString move-emplace vs destruction) when the watcher is torn
        // down while the worker reports its result. The error is carried via a
        // mutex-protected std::string so the worker write and the finishSave read
        // are properly synchronized.
        QFutureWatcher<void> watcher_;
        QTimer saveTimer_;
        std::function<ports::UserPreferencesSnapshot()> snapshotProvider_;
        ports::UserPreferencesSnapshot pendingSnapshot_;
        std::shared_ptr<SaveTaskState> activeTask_;
        std::stop_source activeStopSource_;
        std::optional<ports::UserPreferencesSnapshot> finalSnapshot_;
        std::optional<ports::UserPreferencesSnapshot> finalAttempt_;
        QFutureWatcher<void> fileWatcher_;
        std::shared_ptr<FileTaskState> fileTask_;
        std::optional<std::filesystem::path> readRequest_;
        bool backupRequested_{false};
        QString loadNotice_;
        bool hasPendingSnapshot_{false};
        bool shuttingDown_{false};
        bool shutdownFinished_{false};
        bool finalSaveFailed_{false};
        bool running_{false};
        bool canceling_{false};
    };

} // namespace ssa::presentation
