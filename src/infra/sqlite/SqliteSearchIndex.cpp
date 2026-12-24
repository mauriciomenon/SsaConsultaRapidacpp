// Implementation of SqliteSearchIndex: the currency check of the sidecar, the rebuild into a
// temporary file and its publication, and the worker loop.

#include "infra/sqlite/SqliteSearchIndex.h"

#include "domain/ColumnCatalog.h"
#include "infra/sqlite/SqliteConnection.h"
#include "infra/sqlite/SqliteProgressHandler.h"
#include "ports/OperationError.h"
#include "qt/FilesystemPath.h"
#include "query/SqlQueryText.h"

#include <QDebug>
#include <QFile>
#include <QSaveFile>
#include <QTemporaryFile>

#include <set>
#include <stdexcept>
#include <string>
#include <system_error>

namespace ssa::infra::sqlite {
    namespace {

        std::string columnList() {
            std::string columns;
            for (const auto& key : domain::ColumnCatalog::generalSearchKeys()) {
                if (!columns.empty()) {
                    columns += ',';
                }
                columns += query::quoteColumnIdentifier(key);
            }
            return columns;
        }

        std::string fileStamp(const std::filesystem::path& path) {
            if (!std::filesystem::exists(path) || std::filesystem::file_size(path) == 0) {
                return "missing";
            }
            QFile file(qt::toQString(path));
            if (!file.open(QIODevice::ReadOnly)) {
                throw std::runtime_error("cannot read search source header: " +
                                         file.errorString().toStdString());
            }
            // The header includes the SQLite change counter or the WAL salts/checksums.
            // nanoseconds: libc++ file_time_type counts in __int128, which to_string rejects.
            const auto modified = std::chrono::duration_cast<std::chrono::nanoseconds>(
                std::filesystem::last_write_time(path).time_since_epoch());
            return std::to_string(std::filesystem::file_size(path)) + ":" +
                   std::to_string(modified.count()) + ":" + file.read(100).toHex().toStdString();
        }

        std::string sourceStamp(const std::filesystem::path& path) {
            auto wal = path;
            wal += "-wal";
            return fileStamp(path) + ":" + fileStamp(wal);
        }

        std::string fingerprint(sqlite3* db, const std::filesystem::path& path) {
            const auto before = sourceStamp(path);
            SqliteStatement stats(db, "SELECT (SELECT COUNT(*) FROM main.ssa_table), "
                                      "(SELECT COALESCE(MAX(id),0) FROM main.ssa_table)");
            if (!stats.step()) {
                throw std::runtime_error("search source statistics unavailable");
            }
            SqliteStatement version(db, "PRAGMA main.user_version");
            if (!version.step()) {
                throw std::runtime_error("search source version unavailable");
            }
            int moved = 0;
            const bool sourceMoved =
                sqlite3_file_control(db, "main", SQLITE_FCNTL_HAS_MOVED, &moved) == SQLITE_OK &&
                moved != 0;
            if (sourceMoved || sourceStamp(path) != before) {
                throw std::runtime_error("search source changed while opening snapshot");
            }
            return "trigram-v1:" + before + ":" + std::to_string(stats.columnInt64(0)) + ":" +
                   std::to_string(stats.columnInt64(1)) + ":" +
                   std::to_string(version.columnInt64(0));
        }

        void attach(sqlite3* db, const std::filesystem::path& path) {
            SqliteStatement statement(db, "ATTACH DATABASE ? AS search");
            statement.bindTextOneBased(1, qt::toUtf8(path));
            statement.executeAndReset();
        }

        bool matches(sqlite3* db, const std::string& source, const std::string_view schema) {
            SqliteStatement metadata(db, "SELECT fingerprint, columns FROM " + std::string{schema} +
                                             ".meta WHERE id=1");
            return metadata.step() && metadata.columnText(0) == source &&
                   metadata.columnText(1) == columnList();
        }

        // P114: checked on its own short connection. A stale sidecar attached to a reader stays
        // open until the read transaction ends (DETACH is refused while it is read), and on
        // Windows that open handle makes the publication of the rebuilt index fail.
        bool sidecarMatches(const std::filesystem::path& sidecar, const std::string& source) {
            const SqliteConnection connection(sidecar, SqliteOpenMode::ReadOnly);
            return matches(connection.handle(), source, "main");
        }

        void publish(const std::filesystem::path& temporary, const std::filesystem::path& target,
                     const std::stop_token& stopToken) {
            if (std::filesystem::is_symlink(std::filesystem::symlink_status(target))) {
                throw std::runtime_error("search sidecar must not be a symbolic link");
            }
            QFile input(qt::toQString(temporary));
            QSaveFile output(qt::toQString(target));
            output.setDirectWriteFallback(false);
            if (!input.open(QIODevice::ReadOnly) || !output.open(QIODevice::WriteOnly)) {
                throw std::runtime_error("cannot open search index for atomic publication");
            }
            while (!input.atEnd()) {
                throwIfCanceled(stopToken);
                constexpr qint64 publicationChunkBytes = 1024LL * 1024;
                const auto chunk = input.read(publicationChunkBytes);
                if (chunk.isEmpty() && input.error() != QFileDevice::NoError) {
                    throw std::runtime_error("cannot read completed search index");
                }
                if (output.write(chunk) != chunk.size()) {
                    throw std::runtime_error("cannot write search index publication");
                }
            }
            throwIfCanceled(stopToken);
            if (!output.commit()) {
                throw std::runtime_error("cannot publish search index atomically: " +
                                         output.errorString().toStdString());
            }
        }

    } // namespace

    SqliteSearchIndex::SqliteSearchIndex(std::filesystem::path databasePath, const bool enabled)
        : databasePath_(std::move(databasePath)), enabled_(enabled) {}

    SqliteSearchIndex::~SqliteSearchIndex() {
        worker_.request_stop();
        wake_.notify_all();
        // jthread joins before the state it references is destroyed.
    }

    bool SqliteSearchIndex::supportsFts5() {
        static const bool supported = [] {
            const SqliteConnection probe(":memory:", SqliteOpenMode::ReadWriteCreate);
            return sqlite3_exec(probe.handle(),
                                "CREATE VIRTUAL TABLE temp.fts_probe USING "
                                "fts5(value, content='', tokenize='trigram')",
                                nullptr, nullptr, nullptr) == SQLITE_OK;
        }();
        return supported;
    }

    std::filesystem::path SqliteSearchIndex::sidecarPath(const std::filesystem::path& path) {
        return std::filesystem::path(path).replace_extension(".search.db");
    }

    // Every search asks again: each reason is logged once until the index serves a search, then
    // again (it was logged only once per process before). A set, not the last reason: two
    // reasons taking turns would log on every search (review 2026-12-13).
    void SqliteSearchIndex::logFallback(const std::string_view reason) {
        std::scoped_lock guard(mutex_);
        if (loggedFallbackReasons_.emplace(reason).second) {
            qInfo().noquote() << "sqlite general search uses LIKE:"
                              << QString::fromUtf8(reason.data(),
                                                   static_cast<qsizetype>(reason.size()));
        }
    }

    bool SqliteSearchIndex::attachIfCurrent(sqlite3* db, const std::stop_token& stopToken) {
        throwIfCanceled(stopToken);
        if (!enabled_ || !supportsFts5()) {
            logFallback("FTS5 disabled or unavailable");
            return false;
        }
        std::string source;
        try {
            source = fingerprint(db, databasePath_);
        } catch (const std::exception& error) {
            throwIfCanceled(stopToken);
            logFallback(error.what());
            return false;
        }
        try {
            const auto sidecar = sidecarPath(databasePath_);
            if (std::filesystem::exists(sidecar) && sidecarMatches(sidecar, source)) {
                attach(db, sidecar);
                // A publication between the two checks only swaps in a newer index.
                if (matches(db, source, "search")) {
                    // Check that this is an FTS table, not just a matching metadata file.
                    SqliteStatement probe(
                        db, "SELECT rowid FROM search.ssa_fts WHERE ssa_fts MATCH ? LIMIT 0");
                    probe.bindTextOneBased(1, "\"probe\"");
                    static_cast<void>(probe.step());
                    std::scoped_lock guard(mutex_);
                    loggedFallbackReasons_.clear();
                    return true;
                }
            }
            logFallback("index missing, stale or rebuilding");
        } catch (const std::exception& error) {
            throwIfCanceled(stopToken);
            logFallback(error.what());
        }
        requestRebuild();
        return false;
    }

    void SqliteSearchIndex::requestRebuild() {
        if (!enabled_ || !supportsFts5()) {
            logFallback("FTS5 disabled or unavailable");
            return;
        }
        std::scoped_lock guard(mutex_);
        if (running_ || std::chrono::steady_clock::now() < retryAfter_) {
            return;
        }
        pending_ = true;
        if (!worker_.joinable()) {
            worker_ = std::jthread([this](const std::stop_token& stopToken) { run(stopToken); });
        }
        wake_.notify_all();
    }

    void SqliteSearchIndex::run(const std::stop_token& stopToken) try {
        while (!stopToken.stop_requested()) {
            {
                std::unique_lock guard(mutex_);
                if (!wake_.wait(guard, stopToken, [this] { return pending_; })) {
                    return;
                }
                pending_ = false;
                running_ = true;
            }
            try {
                for (int attempt = 0; attempt < 30 && !stopToken.stop_requested(); ++attempt) {
                    if (rebuild(stopToken)) {
                        break;
                    }
                    std::unique_lock guard(mutex_);
                    wake_.wait_for(guard, stopToken, std::chrono::milliseconds{100},
                                   [] { return false; });
                }
            } catch (const std::exception& error) {
                const auto* systemError = dynamic_cast<const std::system_error*>(&error);
                const bool canceled =
                    systemError != nullptr &&
                    systemError->code() == std::make_error_code(std::errc::operation_canceled);
                if (!canceled) {
                    const auto* operationError = dynamic_cast<const ports::OperationError*>(&error);
                    qWarning().noquote()
                        << "SqliteSearchIndex::run database=" << qt::toQString(databasePath_)
                        << "rebuild failed:"
                        << QString::fromStdString(operationError ? operationError->diagnostic()
                                                                 : error.what());
                }
            } catch (...) {
                qWarning().noquote()
                    << "SqliteSearchIndex::run database=" << qt::toQString(databasePath_)
                    << "rebuild failed: unknown exception";
            }
            std::scoped_lock guard(mutex_);
            running_ = false;
            retryAfter_ = std::chrono::steady_clock::now() + std::chrono::seconds{1};
        }
    } catch (const std::exception& error) {
        qWarning().noquote() << "SqliteSearchIndex::run database=" << qt::toQString(databasePath_)
                             << "worker stopped:" << error.what();
    } catch (...) {
        qWarning().noquote() << "SqliteSearchIndex::run database=" << qt::toQString(databasePath_)
                             << "worker stopped: unknown exception";
    }

    bool SqliteSearchIndex::rebuild(const std::stop_token& stopToken) {
        throwIfCanceled(stopToken);
        if (!enabled_ || !supportsFts5()) {
            return false;
        }
        QTemporaryFile temporary(qt::toQString(sidecarPath(databasePath_)) + ".XXXXXX");
        if (!temporary.open()) {
            throw std::runtime_error("cannot create temporary search index");
        }
        const auto temporaryPath = qt::toFileSystemPath(temporary.fileName());
        temporary.close();
        std::string source;
        const auto fields = columnList();
        {
            // Never take the import write lock: an import must not wait for or fail on the index.
            // The stored fingerprint keeps a snapshot that a later write invalidates from being
            // used. Separate connections keep the source strictly read-only.
            const SqliteConnection sqlite(databasePath_, SqliteOpenMode::ReadOnly);
            SqliteBusyHandler busy(sqlite.handle(), stopToken);
            SqliteProgressHandler progress(sqlite.handle(), stopToken);
            SqliteReadTransaction transaction(sqlite.handle(), stopToken,
                                              busy.cancellationObserved());
            source = fingerprint(sqlite.handle(), databasePath_);
            std::set<std::string> actualColumns;
            SqliteStatement columns(sqlite.handle(), "PRAGMA main.table_info(ssa_table)");
            while (columns.step()) {
                actualColumns.insert(columns.columnText(1));
            }
            for (const auto& key : domain::ColumnCatalog::generalSearchKeys()) {
                if (!actualColumns.contains(key)) {
                    throw std::runtime_error("search source column missing: " + key);
                }
            }
            const SqliteConnection staging(temporaryPath, SqliteOpenMode::ReadWrite);
            SqliteProgressHandler stagingProgress(staging.handle(), stopToken);
            executeSqlScript(staging.handle(), "PRAGMA auto_vacuum=FULL");
            SqliteWriteTransaction stagingTransaction(staging.handle());
            executeSqlScript(staging.handle(),
                             "CREATE TABLE source_rows(id INTEGER PRIMARY KEY," + fields +
                                 "); CREATE TABLE meta(id INTEGER PRIMARY KEY CHECK(id=1), "
                                 "fingerprint TEXT NOT NULL, columns TEXT NOT NULL);",
                             nullptr, "search source snapshot");
            SqliteStatement rows(sqlite.handle(), "SELECT id," + fields + " FROM main.ssa_table",
                                 busy.cancellationObserved());
            std::string placeholders = "?";
            for (int column = 1; column < rows.columnCount(); ++column) {
                placeholders += ",?";
            }
            SqliteStatement insert(staging.handle(),
                                   "INSERT INTO source_rows VALUES(" + placeholders + ")");
            while (rows.step()) {
                throwIfCanceled(stopToken);
                for (int column = 0; column < rows.columnCount(); ++column) {
                    if (sqlite3_bind_value(insert.handle(), column + 1,
                                           sqlite3_column_value(rows.handle(), column)) !=
                        SQLITE_OK) {
                        throw std::runtime_error("cannot bind search snapshot value: " +
                                                 std::string{sqlite3_errmsg(staging.handle())});
                    }
                }
                insert.executeAndReset();
            }
            SqliteStatement metadata(staging.handle(), "INSERT INTO meta VALUES(1,?,?)");
            metadata.bindTextOneBased(1, source);
            metadata.bindTextOneBased(2, fields);
            metadata.executeAndReset();
            stagingTransaction.commit();
            transaction.commit();
        }
        {
            const SqliteConnection sqlite(temporaryPath, SqliteOpenMode::ReadWrite);
            SqliteBusyHandler busy(sqlite.handle(), stopToken);
            SqliteProgressHandler progress(sqlite.handle(), stopToken);
            SqliteWriteTransaction transaction(sqlite.handle(), busy.cancellationObserved());
            executeSqlScript(sqlite.handle(),
                             "CREATE VIRTUAL TABLE ssa_fts USING fts5(" + fields +
                                 ", content='', tokenize='trigram');"
                                 "INSERT INTO ssa_fts(rowid," +
                                 fields + ") SELECT id," + fields +
                                 " FROM source_rows; DROP TABLE source_rows;",
                             busy.cancellationObserved(), "search index build");
            transaction.commit();
        }
        // A write during the build makes the snapshot stale: do not publish it.
        {
            const SqliteConnection sqlite(databasePath_, SqliteOpenMode::ReadOnly);
            SqliteReadTransaction transaction(sqlite.handle(), stopToken);
            if (fingerprint(sqlite.handle(), databasePath_) != source) {
                logFallback("source changed during index build");
                return false;
            }
            publish(temporaryPath, sidecarPath(databasePath_), stopToken);
            transaction.commit();
        }
        return true;
    }

} // namespace ssa::infra::sqlite
