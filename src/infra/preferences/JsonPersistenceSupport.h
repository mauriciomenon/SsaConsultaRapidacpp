// Shared file I/O of the JSON stores: bounded cancelable read, atomic write through QSaveFile
// and the schema_version check.

#pragma once

#include <QByteArray>
#include <QDeadlineTimer>
#include <QFile>
#include <QJsonObject>
#include <QLockFile>
#include <QSaveFile>

#include "qt/FilesystemPath.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>

namespace ssa::infra::preferences::json_persistence {

    inline constexpr qint64 kMaxJsonFileBytes = 1024LL * 1024LL;
    inline constexpr qint64 kJsonIoBlockBytes = 64LL * 1024LL;
    // Wait for the <file>.lock another window (another process) holds while it writes.
    inline constexpr int kFileLockTimeoutMs = 3000;
    // Pause between two tries of a lock file in use.
    inline constexpr std::chrono::milliseconds kLockRetry{10};

    // Takes the <file>.lock within kFileLockTimeoutMs. P132: on Windows QLockFile reports
    // PermissionError, and gives up at once, while the lock file another writer just removed is
    // still pending deletion (measured 2026-12-15: 3 of 25 runs of two writers under load). That
    // lock is in use, so it is tried again up to the same deadline; a real permission error
    // fails at the deadline. 2026-12-16: every try is short and 10 ms apart. QLockFile's own wait
    // sleeps 100, 200, 400 ms... between tries, so a writer that relocked at once kept the other
    // out for the whole 3 s (CI Linux of 2894a5cb: 1 of 100 appends failed).
    [[nodiscard]] inline bool tryLockFile(QLockFile& lock) {
        const QDeadlineTimer deadline{kFileLockTimeoutMs};
        while (!lock.tryLock(0)) {
            const auto error = lock.error();
            if ((error != QLockFile::LockFailedError && error != QLockFile::PermissionError) ||
                deadline.hasExpired()) {
                return false;
            }
            std::this_thread::sleep_for(kLockRetry);
        }
        return true;
    }

    inline void throwIfCanceled(const std::stop_token& stopToken) {
        if (stopToken.stop_requested()) {
            throw std::system_error(std::make_error_code(std::errc::operation_canceled));
        }
    }

    [[nodiscard]] inline std::string errorMessage(const std::string_view operation,
                                                  const std::string_view subject,
                                                  const std::filesystem::path& path) {
        return std::string{operation} + " " + std::string{subject} + ": " + qt::toUtf8(path);
    }

    [[nodiscard]] inline QByteArray readBounded(const std::filesystem::path& path,
                                                const std::string_view subject,
                                                const std::stop_token& stopToken = {}) {
        throwIfCanceled(stopToken);
        QFile input(qt::toQString(path));
        if (!input.open(QIODevice::ReadOnly)) {
            throw std::runtime_error(errorMessage("cannot read", subject, path));
        }

        QByteArray payload;
        payload.reserve(static_cast<qsizetype>(kMaxJsonFileBytes));
        while (!input.atEnd()) {
            throwIfCanceled(stopToken);
            const auto block = input.read(kJsonIoBlockBytes);
            if (input.error() != QFileDevice::NoError) {
                throw std::runtime_error(errorMessage("cannot read", subject, path) + ": " +
                                         input.errorString().toStdString());
            }
            payload.append(block);
            if (payload.size() > kMaxJsonFileBytes) {
                throw std::runtime_error(errorMessage("size limit exceeded for", subject, path));
            }
        }
        throwIfCanceled(stopToken);
        return payload;
    }

    inline void writeFully(QIODevice& output, const QByteArray& payload,
                           const std::string_view subject, const std::filesystem::path& path,
                           const std::stop_token& stopToken = {}) {
        qint64 offset = 0;
        while (offset < payload.size()) {
            throwIfCanceled(stopToken);
            const auto blockSize = (std::min)(kJsonIoBlockBytes, payload.size() - offset);
            const qint64 written = output.write(payload.constData() + offset, blockSize);
            if (written <= 0) {
                throw std::runtime_error(errorMessage("cannot write", subject, path) + ": " +
                                         output.errorString().toStdString());
            }
            offset += written;
        }
    }

    inline void commitOrThrow(QSaveFile& output, const std::string_view subject,
                              const std::filesystem::path& path) {
        if (!output.commit()) {
            throw std::runtime_error(errorMessage("cannot commit", subject, path) + ": " +
                                     output.errorString().toStdString());
        }
    }

    inline void writeAtomically(const std::filesystem::path& path, const QByteArray& payload,
                                const std::string_view subject,
                                const std::stop_token& stopToken = {}) {
        throwIfCanceled(stopToken);
        if (payload.size() > kMaxJsonFileBytes) {
            throw std::runtime_error(errorMessage("size limit exceeded for", subject, path));
        }

        QSaveFile output(qt::toQString(path));
        output.setDirectWriteFallback(false);
        if (!output.open(QIODevice::WriteOnly)) {
            throw std::runtime_error(errorMessage("cannot write", subject, path));
        }

        writeFully(output, payload, subject, path, stopToken);
        throwIfCanceled(stopToken);
        commitOrThrow(output, subject, path);
    }

    [[nodiscard]] inline int schemaVersion(const QJsonObject& root, const int currentVersion,
                                           const std::string_view subject) {
        const auto value = root.value("schema_version");
        if (!value.isDouble()) {
            throw std::runtime_error("missing or invalid schema_version in " +
                                     std::string{subject});
        }
        const double rawVersion = value.toDouble();
        if (rawVersion > currentVersion) {
            throw std::runtime_error("unsupported future schema_version in " +
                                     std::string{subject});
        }
        if (rawVersion < 1.0 || rawVersion != static_cast<int>(rawVersion)) {
            throw std::runtime_error("invalid schema_version in " + std::string{subject});
        }
        return static_cast<int>(rawVersion);
    }

} // namespace ssa::infra::preferences::json_persistence
