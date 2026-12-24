// SqliteDatabaseWriteLock: cross-process lock file in the temp folder, keyed by the database
// path, that a writer takes before it changes the database, at once or within a short wait.

#pragma once

#include "infra/LockFileWait.h"
#include "ports/WorkflowCodes.h"
#include "qt/FilesystemPath.h"

#include <QCryptographicHash>
#include <QDebug>
#include <QDir>
#include <QLockFile>

#include <chrono>
#include <filesystem>
#include <stop_token>
#include <string>
#include <string_view>

namespace ssa::infra::sqlite {

    // How long a writer the user started waits for another writer of the program (the analytics
    // preparation at start, the derived count summary) before it reports the database in use.
    // 2026-12-17 (lock review P2-1, asked by the owner): those hold the lock for seconds; failing
    // at once made an import fail behind the program's own work.
    inline constexpr std::chrono::milliseconds kWriterLockWait{5000};

    class SqliteDatabaseWriteLock final {
      public:
        // A zero wait tries once. A lock left by a process that died is taken over (stale lock
        // time 0: Qt checks the owner's process id).
        explicit SqliteDatabaseWriteLock(const std::filesystem::path& databasePath,
                                         const std::chrono::milliseconds wait = {},
                                         const std::stop_token& stopToken = {})
            : lock_(qt::toQString(pathForDatabase(databasePath))) {
            lock_.setStaleLockTime(0);
            acquired_ = tryLockWithin(lock_, wait, stopToken);
        }

        SqliteDatabaseWriteLock(const SqliteDatabaseWriteLock&) = delete;
        SqliteDatabaseWriteLock& operator=(const SqliteDatabaseWriteLock&) = delete;

        [[nodiscard]] bool acquired() const noexcept {
            return acquired_;
        }

        [[nodiscard]] QLockFile::LockError error() const noexcept {
            return lock_.error();
        }

        // Who holds the lock when it was not acquired (process id 0 when the file names none).
        [[nodiscard]] LockHolder holder() const {
            return lockHolder(lock_);
        }

        // The message of a workflow result when the lock was not acquired. Only a lock in use
        // sends the user to wait for another writer (review 2026-12-24).
        [[nodiscard]] std::string failureMessage() const {
            namespace codes = ports::lock_failure;
            return lock_.error() == QLockFile::LockFailedError
                       ? codes::message(codes::kDatabaseWriteLock, holder().pid)
                       : codes::kDatabaseLockUnavailable;
        }

        // diagnostic() with the holder of the lock when the lock file names one.
        [[nodiscard]] std::string diagnosticWithHolder() const {
            return std::string{diagnostic()} + lockHolderText(holder());
        }

        [[nodiscard]] std::string_view diagnostic() const noexcept {
            switch (lock_.error()) {
            case QLockFile::NoError:
                return "sqlite database write lock acquisition failed without an error code";
            case QLockFile::LockFailedError:
                return "sqlite database write lock is held by another process";
            case QLockFile::PermissionError:
                return "sqlite database write lock permission denied";
            case QLockFile::UnknownError:
                return "sqlite database write lock reported an unknown filesystem error";
            }
            return "sqlite database write lock reported an invalid error code";
        }

        [[nodiscard]] static std::filesystem::path
        pathForDatabase(const std::filesystem::path& databasePath) {
            std::error_code error;
            auto normalized = std::filesystem::weakly_canonical(databasePath, error);
            if (error) {
                // Logged (review 2026-12-13): a process that resolved the path keys another lock
                // file, so the two writers would not exclude each other.
                qWarning().noquote()
                    << "database write lock uses the unresolved path:"
                    << qt::toQString(databasePath) << QString::fromStdString(error.message());
                normalized = std::filesystem::absolute(databasePath).lexically_normal();
            }
            const auto digest = QCryptographicHash::hash(qt::toQString(normalized).toUtf8(),
                                                         QCryptographicHash::Sha256)
                                    .toHex()
                                    .toStdString();
            return qt::toFileSystemPath(QDir::tempPath()) / (".ssa_import_db_" + digest + ".lock");
        }

      private:
        QLockFile lock_;
        bool acquired_{false};
    };

} // namespace ssa::infra::sqlite
