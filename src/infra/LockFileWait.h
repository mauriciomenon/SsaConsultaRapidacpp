// tryLockWithin: takes a QLockFile within a wait that a stop request ends at once. Shared by the
// JSON stores, the import lock and the database write lock (owner 2026-12-17: "verificacao muito
// boa na politica de trava ... fail safe para o usuario sem quebrar tudo").
#pragma once

#include <QDeadlineTimer>
#include <QLockFile>
#include <QString>

#include <chrono>
#include <stop_token>
#include <string>
#include <thread>

namespace ssa::infra {

    // Pause between two tries of a lock file in use.
    inline constexpr std::chrono::milliseconds kLockRetry{10};

    // Tries again while another process holds the lock (LockFailedError) or, P132, while Windows
    // still deletes the lock file its last holder removed (PermissionError for a moment); any other
    // error, the end of `wait` or a stop request gives up. A zero wait tries once. Every try is
    // short and kLockRetry apart: QLockFile's own wait sleeps 100, 200, 400 ms... between tries,
    // so a writer that relocked at once kept the other out for the whole wait (2026-12-16).
    [[nodiscard]] inline bool tryLockWithin(QLockFile& lock, const std::chrono::milliseconds wait,
                                            const std::stop_token& stopToken = {}) {
        const QDeadlineTimer deadline{wait};
        // The stop is checked before every try, so a cancel during the pause never takes a lock
        // its holder released meanwhile (review 2026-12-17).
        while (!stopToken.stop_requested()) {
            if (lock.tryLock(0)) {
                return true;
            }
            const auto error = lock.error();
            if ((error != QLockFile::LockFailedError && error != QLockFile::PermissionError) ||
                deadline.hasExpired()) {
                return false;
            }
            std::this_thread::sleep_for(kLockRetry);
        }
        return false;
    }

    // Who holds `lock`, for the log and the technical diagnostic: " (held by <app>, process
    // <pid>)", or empty when the lock file says nothing. No host name: the report can be shared.
    [[nodiscard]] inline std::string lockHolderText(const QLockFile& lock) {
        qint64 pid = 0;
        QString host;
        QString app;
        if (!lock.getLockInfo(&pid, &host, &app)) {
            return {};
        }
        return " (held by " + (app.isEmpty() ? std::string{"unknown program"} : app.toStdString()) +
               ", process " + std::to_string(pid) + ")";
    }

} // namespace ssa::infra
