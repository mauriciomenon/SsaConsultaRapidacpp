// Implementation of SqliteImportRegistry: attach, generation check and the version and
// sighting writes.

#include "infra/sqlite/SqliteImportRegistry.h"

#include "infra/sqlite/SqliteConnection.h"
#include "infra/sqlite/SqliteProgressHandler.h"
#include "qt/FilesystemPath.h"

#include <QString>
#include <QUuid>

#include <map>
#include <stdexcept>
#include <string>

namespace ssa::infra::sqlite {

    namespace {

        // The generation link is the only table this feature adds to main.
        constexpr const char* kRegistryDdl = R"(
CREATE TABLE IF NOT EXISTS main.ssa_import_link (
    id INTEGER PRIMARY KEY CHECK (id = 1),
    generation TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS import_db.import_meta (
    id INTEGER PRIMARY KEY CHECK (id = 1),
    generation TEXT NOT NULL
);
CREATE TABLE IF NOT EXISTS import_db.import_files (
    file_id INTEGER PRIMARY KEY,
    file_sha256 TEXT NOT NULL,
    sheet TEXT NOT NULL,
    file_timestamp TEXT NOT NULL,
    file_name TEXT NOT NULL,
    UNIQUE (file_sha256, sheet, file_timestamp)
);
CREATE TABLE IF NOT EXISTS import_db.import_row_versions (
    version_id INTEGER PRIMARY KEY,
    numero_ssa TEXT NOT NULL,
    fingerprint TEXT NOT NULL,
    UNIQUE (numero_ssa, fingerprint)
);
CREATE TABLE IF NOT EXISTS import_db.import_row_sightings (
    file_id INTEGER NOT NULL,
    row INTEGER NOT NULL,
    version_id INTEGER NOT NULL,
    PRIMARY KEY (file_id, row)
) WITHOUT ROWID)";

        constexpr const char* kRestartSql = "DELETE FROM import_db.import_row_sightings; "
                                            "DELETE FROM import_db.import_row_versions; "
                                            "DELETE FROM import_db.import_files; "
                                            "DELETE FROM import_db.import_meta";

        // Same smallest-name rule as ssa_source_files.
        constexpr const char* kUpsertFile = R"(
INSERT INTO import_db.import_files (file_sha256, sheet, file_timestamp, file_name)
VALUES (?, ?, ?, ?)
ON CONFLICT (file_sha256, sheet, file_timestamp) DO UPDATE SET file_name = excluded.file_name
WHERE excluded.file_name < file_name)";

    } // namespace

    std::filesystem::path SqliteImportRegistry::sidecarPath(const std::filesystem::path& dbPath) {
        return std::filesystem::path{dbPath}.replace_extension(".import.db");
    }

    void SqliteImportRegistry::attach(sqlite3* db,
                                      const std::atomic_bool* busyCancellationObserved) {
        const char* mainFile = sqlite3_db_filename(db, "main");
        if (mainFile == nullptr || *mainFile == '\0') {
            throw std::invalid_argument("import registry requires a database file");
        }
        SqliteStatement statement(db, "ATTACH DATABASE ? AS import_db", busyCancellationObserved);
        statement.bindTextOneBased(
            1, qt::toUtf8(sidecarPath(qt::toFileSystemPath(QString::fromUtf8(mainFile)))));
        statement.executeAndReset();
    }

    std::string SqliteImportRegistry::prepare(sqlite3* db, const bool restart,
                                              const std::atomic_bool* busyCancellationObserved) {
        executeSqlScript(db, kRegistryDdl, busyCancellationObserved, "sqlite import registry");
        SqliteStatement linked(db,
                               "SELECT EXISTS (SELECT 1 FROM main.ssa_import_link AS link "
                               "JOIN import_db.import_meta AS meta USING (generation))",
                               busyCancellationObserved);
        if (restart || !linked.step() || linked.columnInt64(0) == 0) {
            executeSqlScript(db, kRestartSql, busyCancellationObserved,
                             "sqlite import registry restart");
        }
        return QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
    }

    void SqliteImportRegistry::persist(sqlite3* db, const domain::SsaSourceValueSet& values,
                                       const std::string& generation,
                                       const std::stop_token& stopToken,
                                       const std::atomic_bool* busyCancellationObserved) {
        if (values.rows().empty()) {
            return;
        }
        for (const auto* table : {"main.ssa_import_link", "import_db.import_meta"}) {
            SqliteStatement stamp(db,
                                  std::string{"INSERT OR REPLACE INTO "} + table + " VALUES (1, ?)",
                                  busyCancellationObserved);
            stamp.bindTextOneBased(1, generation);
            stamp.executeAndReset();
        }
        SqliteStatement upsertFile(db, kUpsertFile, busyCancellationObserved);
        SqliteStatement fileId(db,
                               "SELECT file_id FROM import_db.import_files "
                               "WHERE file_sha256 = ? AND sheet = ? AND file_timestamp = ?",
                               busyCancellationObserved);
        std::map<domain::SsaSourceValueSet::FileKey, long long> fileIds;
        for (const auto& [key, file] : values.files()) {
            throwIfCanceled(stopToken);
            upsertFile.bindTextOneBased(1, file.fileSha256);
            upsertFile.bindTextOneBased(2, file.sheet);
            upsertFile.bindTextOneBased(3, file.fileTimestamp);
            upsertFile.bindTextOneBased(4, file.fileName);
            upsertFile.executeAndReset();
            fileId.bindTextOneBased(1, file.fileSha256);
            fileId.bindTextOneBased(2, file.sheet);
            fileId.bindTextOneBased(3, file.fileTimestamp);
            if (!fileId.step()) {
                throw std::runtime_error("import registry file row missing after upsert");
            }
            fileIds.emplace(key, fileId.columnInt64(0));
            fileId.resetAndClearBindings();
        }
        SqliteStatement findVersion(db,
                                    "SELECT version_id FROM import_db.import_row_versions "
                                    "WHERE numero_ssa = ? AND fingerprint = ?",
                                    busyCancellationObserved);
        SqliteStatement insertVersion(
            db, "INSERT INTO import_db.import_row_versions (numero_ssa, fingerprint) VALUES (?, ?)",
            busyCancellationObserved);
        SqliteStatement sighting(db,
                                 "INSERT OR REPLACE INTO import_db.import_row_sightings "
                                 "VALUES (?, ?, ?)",
                                 busyCancellationObserved);
        for (const auto& [at, row] : values.rows()) {
            throwIfCanceled(stopToken);
            const auto file = fileIds.find({at.file, at.sheet, at.timestamp});
            if (file == fileIds.end()) {
                throw std::logic_error("import registry row of an unregistered sheet");
            }
            findVersion.bindTextOneBased(1, row.numeroSsa);
            findVersion.bindTextOneBased(2, row.fingerprint);
            long long versionId = 0;
            if (findVersion.step()) {
                versionId = findVersion.columnInt64(0);
            } else {
                insertVersion.bindTextOneBased(1, row.numeroSsa);
                insertVersion.bindTextOneBased(2, row.fingerprint);
                insertVersion.executeAndReset();
                versionId = sqlite3_last_insert_rowid(db);
            }
            findVersion.resetAndClearBindings();
            sighting.bindInt64OneBased(1, file->second);
            sighting.bindInt64OneBased(2, at.row);
            sighting.bindInt64OneBased(3, versionId);
            sighting.executeAndReset();
        }
    }

} // namespace ssa::infra::sqlite
