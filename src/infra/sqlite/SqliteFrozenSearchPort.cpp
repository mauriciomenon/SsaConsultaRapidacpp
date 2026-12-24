// Implementation of SqliteFrozenSearchPort: the lock-owned work folder, cleanup of folders left
// by dead instances and the row copy of a capture.

#include "infra/sqlite/SqliteFrozenSearchPort.h"

#include "infra/export/CsvExportPort.h"
#include "infra/sqlite/SqliteConnection.h"
#include "infra/sqlite/SqliteProgressHandler.h"
#include "infra/sqlite/SqliteSsaRepository.h"
#include "ports/OperationError.h"
#include "qt/FilesystemPath.h"
#include "query/SsaQueryService.h"

#include <QDebug>
#include <QDir>
#include <QLockFile>
#include <QTemporaryDir>
#include <QUuid>

#include <system_error>

namespace ssa::infra::sqlite {

    // Declaration order matters: the folder is removed before its ownership lock is released.
    struct SqliteFrozenSearchPort::WorkFolder {
        QLockFile lock;
        QTemporaryDir directory;

        explicit WorkFolder(const QString& owner)
            : lock(owner + ".lock"), directory(owner + "-XXXXXX") {
            lock.setStaleLockTime(0);
        }
    };

    namespace {

        // Only a dead owner makes a lock stale (never its age), so live instances keep their data.
        void removeCrashedOwnerFolders(const QDir& root) {
            const QStringList lockNames = root.entryList({"frozen-search-*.lock"}, QDir::Files);
            for (const auto& lockName : lockNames) {
                QLockFile owner(root.filePath(lockName));
                owner.setStaleLockTime(0);
                if (!owner.tryLock()) {
                    continue;
                }
                const auto prefix = lockName.chopped(5) + "-*";
                const QStringList folders =
                    root.entryList({prefix}, QDir::Dirs | QDir::NoDotAndDotDot | QDir::NoSymLinks);
                for (const auto& folder : folders) {
                    if (!QDir(root.filePath(folder)).removeRecursively()) {
                        qWarning().noquote()
                            << "frozen search orphan cleanup failed:" << root.filePath(folder);
                    }
                }
            }
        }

        struct SnapshotStorage {
            std::shared_ptr<SqliteFrozenSearchPort::WorkFolder> folder;
            std::filesystem::path path;

            ~SnapshotStorage() {
                std::error_code error;
                std::filesystem::remove(path, error);
                if (error) {
                    qWarning().noquote() << "frozen search cleanup failed:"
                                         << QString::fromStdString(error.message());
                }
            }
        };

        std::size_t copyRows(sqlite3* source, sqlite3* destination, const query::SqlQuery& query,
                             const std::string& table, const std::stop_token stopToken) {
            SqliteStatement rows(source, query.sql);
            for (std::size_t index = 0; index < query.bindings.size(); ++index) {
                rows.bindTextOneBased(static_cast<int>(index + 1), query.bindings[index]);
            }
            const int columns = sqlite3_column_count(rows.handle());
            std::string insert = "INSERT INTO " + table + " VALUES (";
            for (int column = 0; column < columns; ++column) {
                insert += column == 0 ? "?" : ",?";
            }
            SqliteStatement writer(destination, insert + ")");
            std::size_t count = 0;
            while (rows.step()) {
                throwIfCanceled(stopToken);
                for (int column = 0; column < columns; ++column) {
                    if (sqlite3_bind_value(writer.handle(), column + 1,
                                           sqlite3_column_value(rows.handle(), column)) !=
                        SQLITE_OK) {
                        throw ports::OperationError("Falha ao copiar pesquisa para nova aba",
                                                    sqlite3_errmsg(destination));
                    }
                }
                writer.executeAndReset();
                ++count;
            }
            return count;
        }

    } // namespace

    SqliteFrozenSearchPort::SqliteFrozenSearchPort(
        std::filesystem::path liveDatabase, std::shared_ptr<ports::ISsaBrowsePort> liveBrowsePort,
        std::filesystem::path workRoot)
        : liveDatabase_(std::move(liveDatabase)), liveBrowsePort_(std::move(liveBrowsePort)),
          workRoot_(std::move(workRoot)) {
        if (!liveBrowsePort_) {
            throw ports::OperationError("Falha ao preparar pesquisa em aba",
                                        "live browse port unavailable");
        }
    }

    // A folder that cannot be made fails this capture with the message; the next one tries again.
    std::shared_ptr<SqliteFrozenSearchPort::WorkFolder> SqliteFrozenSearchPort::workFolder() const {
        const std::scoped_lock lock(folderMutex_);
        if (folder_) {
            return folder_;
        }
        std::error_code rootError;
        std::filesystem::create_directories(workRoot_, rootError);
        if (rootError) {
            throw ports::OperationError("Falha ao preparar pesquisa em aba",
                                        "work root unavailable: " + rootError.message());
        }
        const QDir root(qt::toQString(workRoot_));
        removeCrashedOwnerFolders(root);
        const auto owner =
            root.filePath("frozen-search-" + QUuid::createUuid().toString(QUuid::WithoutBraces));
        auto folder = std::make_shared<WorkFolder>(owner);
        if (!folder->lock.tryLock() || !folder->directory.isValid()) {
            throw ports::OperationError("Falha ao preparar pesquisa em aba",
                                        "temporary directory unavailable");
        }
        folder_ = std::move(folder);
        return folder_;
    }

    ports::FrozenSearchSnapshot
    SqliteFrozenSearchPort::capture(const domain::SsaPageRequest& request,
                                    const std::stop_token stopToken) const {
        const auto started = std::chrono::steady_clock::now();
        const auto folder = workFolder();
        const auto storage = std::make_shared<SnapshotStorage>();
        storage->folder = folder;
        storage->path = qt::toFileSystemPath(folder->directory.filePath(
            QUuid::createUuid().toString(QUuid::WithoutBraces) + ".sqlite"));
        ports::FrozenSearchSnapshot result;
        result.temporaryPath = storage->path;
        // A user cleanup may remove the folder while the application runs.
        std::filesystem::create_directories(storage->path.parent_path());
        {
            SqliteConnection source(liveDatabase_);
            SqliteBusyHandler sourceBusy(source.handle(), stopToken);
            SqliteProgressHandler sourceProgress(source.handle(), stopToken);
            SqliteReadTransaction read(source.handle(), stopToken,
                                       sourceBusy.cancellationObserved());
            SqliteStatement schema(
                source.handle(),
                "SELECT sql FROM sqlite_schema WHERE type='table' AND name='ssa_table'");
            if (!schema.step()) {
                throw ports::OperationError("Falha ao copiar pesquisa para nova aba",
                                            "ssa_table is missing");
            }
            result.capturedAt = std::chrono::system_clock::now();
            SqliteConnection destination(storage->path, SqliteOpenMode::ReadWriteCreate);
            SqliteProgressHandler destinationProgress(destination.handle(), stopToken);
            SqliteWriteTransaction write(destination.handle());
            executeSqlScript(destination.handle(), schema.columnText(0));
            const query::SqlQueryBuilder builder;
            result.rowCount = copyRows(source.handle(), destination.handle(),
                                       builder.buildSnapshotRows(request), "ssa_table", stopToken);

            // Only children of captured rows are needed for relational predicates and counts.
            const auto parents =
                builder.buildSnapshotRows(request, "TRIM(COALESCE(numero_ssa, ''))");
            const query::SqlQuery relations{
                "SELECT numero_ssa, derivada_de, situacao FROM ssa_table "
                "WHERE TRIM(COALESCE(derivada_de, '')) <> '' AND "
                "TRIM(COALESCE(derivada_de, '')) IN (" +
                    parents.sql + ")",
                parents.bindings};
            executeSqlScript(
                destination.handle(),
                "CREATE TABLE ssa_relation_context(numero_ssa, derivada_de, situacao)");
            copyRows(source.handle(), destination.handle(), relations, "ssa_relation_context",
                     stopToken);
            read.commit();
            executeSqlScript(
                destination.handle(),
                "CREATE TABLE ssa_table_derived_counts(parent_ssa TEXT PRIMARY KEY, qtd_derivadas "
                "INTEGER);"
                "INSERT INTO ssa_table_derived_counts SELECT TRIM(derivada_de), COUNT(*) "
                "FROM ssa_relation_context GROUP BY TRIM(derivada_de);"
                "CREATE INDEX frozen_ssa_number ON ssa_table(numero_ssa);"
                "CREATE INDEX frozen_parent ON ssa_relation_context(derivada_de)");
            write.commit();
        }
        const auto repository = std::make_shared<SqliteSsaRepository>(
            storage->path, SqliteSsaRepository::Mode::Frozen, storage);
        result.browsePort =
            std::make_shared<query::SsaQueryService>(repository, nullptr, liveBrowsePort_);
        result.detailsPort = liveBrowsePort_;
        result.exportPort = std::make_shared<exporting::CsvExportPort>(repository);
        result.files = storage;
        result.fileBytes = std::filesystem::file_size(storage->path);
        result.captureDuration = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - started);
        return result;
    }

} // namespace ssa::infra::sqlite
