// Catch2 tests of the spreadsheet import workflow and SQLite writer: rescan, setup, recovery.
#include "SqliteSsaImportWriterTestAccess.h"
#include "SsaSourceValuesTestSql.h"
#include "application/SsaWorkflowService.h"
#include "domain/ColumnCatalog.h"
#include "domain/SsaFieldRanks.h"
#include "infra/import/CancelableFileCopy.h"
#include "infra/import/DataSetupPort.h"
#include "infra/import/ImportFileConsolidator.h"
#include "infra/import/ImportFileStager.h"
#include "infra/import/ImportPathValidation.h"
#include "infra/import/LegacySpreadsheetConverter.h"
#include "infra/import/SourceFileCapture.h"
#include "infra/import/SpreadsheetImportWorkflowPort.h"
#include "infra/import/SsaImportConflictResolver.h"
#include "infra/import/SsaSpreadsheetMapper.h"
#include "infra/import/XlsxPackage.h"
#include "infra/import/XlsxWorkbookReader.h"
#include "infra/sqlite/SqliteActivityAnalyticsProjection.h"
#include "infra/sqlite/SqliteConnection.h"
#include "infra/sqlite/SqliteDatabaseValidator.h"
#include "infra/sqlite/SqliteDatabaseWriteLock.h"
#include "infra/sqlite/SqliteDerivadasPort.h"
#include "infra/sqlite/SqliteImportRegistry.h"
#include "infra/sqlite/SqliteMaintenancePort.h"
#include "infra/sqlite/SqliteSsaImportWriter.h"
#include "infra/sqlite/SqliteSsaRepository.h"
#include "platform/ExclusiveFilePublisher.h"
#include "ports/OperationError.h"
#include "qt/FilesystemPath.h"
#include "query/SqlQueryBuilder.h"

#include <QByteArray>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QProcess>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTimeZone>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers.hpp>
#include <miniz.h>
#include <sqlite3.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <future>
#include <latch>
#include <memory>
#include <optional>
#include <semaphore>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <tuple>
#include <unordered_set>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace {

    using Port = ssa::infra::importing::SpreadsheetImportWorkflowPort;
    using Writer = ssa::infra::sqlite::SqliteSsaImportWriter;

    // Every test here works in a temporary folder that must exist.
    class TempDir final : public QTemporaryDir {
      public:
        TempDir() {
            REQUIRE(isValid());
        }
    };

    // A raw handle the test closes itself (closing releases the file before the next run).
    sqlite3* openDatabase(const std::filesystem::path& path) {
        sqlite3* db = nullptr;
        REQUIRE(sqlite3_open(path.string().c_str(), &db) == SQLITE_OK);
        return db;
    }

    // The usual project layout: docs_entrada and data/ exist, the database does not yet.
    struct Workspace final {
        TempDir tempDir;
        std::filesystem::path root{tempDir.path().toStdString()};
        std::filesystem::path inputDirectory{root / "docs_entrada"};
        std::filesystem::path dbPath{root / "data" / "ssas.db"};

        Workspace() {
            std::filesystem::create_directories(inputDirectory);
            std::filesystem::create_directories(dbPath.parent_path());
        }
    };

    // The columns the CLI and the desktop pass to the writer (no display-only columns).
    std::vector<ssa::domain::ColumnDef> importColumns() {
        return ssa::domain::ColumnCatalog::schemaColumns();
    }

    ssa::infra::sqlite::SqliteSsaImportWriterAccess sqliteWriterAccess() {
        return ssa::infra::sqlite::SqliteSsaImportWriterTestAccess::access();
    }

    QByteArray waitForCrashProbeReady(QProcess& child) {
        QByteArray output = child.readAllStandardOutput();
        QElapsedTimer deadline;
        deadline.start();
        while (!output.contains("READY")) {
            constexpr int timeoutMilliseconds = 5000;
            const auto remaining = timeoutMilliseconds - deadline.elapsed();
            if (remaining <= 0 || !child.waitForReadyRead(remaining)) {
                output += child.readAllStandardOutput();
                return output;
            }
            output += child.readAllStandardOutput();
        }
        return output;
    }

    void addZipEntry(mz_zip_archive& zip, const char* path, const std::string& content) {
        REQUIRE(mz_zip_writer_add_mem(&zip, path, content.data(), content.size(),
                                      MZ_BEST_COMPRESSION) != 0);
    }

    void createSparseFile(const std::filesystem::path& path, std::uintmax_t size);

    // The batches of an external import are cut by file date, and files of the same date are
    // never split between two batches. A workbook with no date in its name is dated by its
    // modification time in milliseconds, so workbooks written in one burst can share a clock
    // tick and move a batch boundary by a file (P97). Each workbook written here gets its
    // own millisecond, increasing with the writes and a day in the past: the order is the
    // order written, and it ranks after the dated names of 2026-07 as a fresh file did.
    // A test that needs a given time sets it after writing.
    void stampUniqueModificationTime(const std::filesystem::path& path) {
        static const auto base = QDateTime::currentDateTimeUtc().addDays(-1);
        static qint64 written = 0;
        QFile file{ssa::qt::toQString(path)};
        REQUIRE(file.open(QIODeviceBase::ReadWrite));
        REQUIRE(file.setFileTime(base.addMSecs(10 * ++written), QFileDevice::FileModificationTime));
    }

    void writeWorkbook(const std::filesystem::path& path, const std::string& rowsXml,
                       const std::uintmax_t paddingBytes = 0,
                       const std::string& sharedStringsXml = {}) {
        mz_zip_archive zip = {};
        const auto utf8Path = ssa::qt::toUtf8(path);
        REQUIRE(mz_zip_writer_init_file(&zip, utf8Path.c_str(), 0) != 0);
        addZipEntry(zip, "[Content_Types].xml", R"(<?xml version="1.0" encoding="UTF-8"?>
<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">
<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>
<Default Extension="xml" ContentType="application/xml"/>
</Types>)");
        addZipEntry(zip, "xl/workbook.xml", R"(<?xml version="1.0" encoding="UTF-8"?>
<workbook xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"
xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships">
<sheets><sheet name="Consulta SSA" sheetId="1" r:id="rId1"/></sheets>
</workbook>)");
        addZipEntry(zip, "xl/_rels/workbook.xml.rels", R"(<?xml version="1.0" encoding="UTF-8"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">
<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet" Target="worksheets/sheet1.xml"/>
</Relationships>)");
        if (!sharedStringsXml.empty()) {
            addZipEntry(zip, "xl/sharedStrings.xml", sharedStringsXml);
        }
        addZipEntry(zip, "xl/worksheets/sheet1.xml",
                    R"(<?xml version="1.0" encoding="UTF-8"?>
<worksheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main">
<dimension ref="A1:E4"/><sheetData>)" +
                        rowsXml + "</sheetData></worksheet>");
        auto paddingPath = path;
        paddingPath += ".padding";
        if (paddingBytes > 0) {
            createSparseFile(paddingPath, paddingBytes);
            const auto utf8PaddingPath = ssa::qt::toUtf8(paddingPath);
            REQUIRE(mz_zip_writer_add_file(&zip, "padding.bin", utf8PaddingPath.c_str(), nullptr, 0,
                                           MZ_NO_COMPRESSION) != 0);
        }
        REQUIRE(mz_zip_writer_finalize_archive(&zip) != 0);
        REQUIRE(mz_zip_writer_end(&zip) != 0);
        if (paddingBytes > 0) {
            REQUIRE(std::filesystem::remove(paddingPath));
        }
        stampUniqueModificationTime(path);
    }

    void writeWorkbookSheets(const std::filesystem::path& path,
                             const std::vector<std::string>& sheets) {
        mz_zip_archive zip{};
        const auto utf8Path = ssa::qt::toUtf8(path);
        REQUIRE(mz_zip_writer_init_file(&zip, utf8Path.c_str(), 0) != 0);
        addZipEntry(zip, "[Content_Types].xml", R"(<?xml version="1.0" encoding="UTF-8"?>
<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">
<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>
<Default Extension="xml" ContentType="application/xml"/>
</Types>)");
        std::string workbook = R"(<?xml version="1.0" encoding="UTF-8"?>
<workbook xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"
xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships"><sheets>)";
        std::string relationships = R"(<?xml version="1.0" encoding="UTF-8"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">)";
        for (std::size_t index = 0; index < sheets.size(); ++index) {
            const auto number = std::to_string(index + 1);
            workbook += "<sheet name=\"Sheet" + number + "\" sheetId=\"" + number +
                        "\" r:id=\"rId" + number + "\"/>";
            relationships += "<Relationship Id=\"rId" + number +
                             "\" "
                             "Type=\"http://schemas.openxmlformats.org/officeDocument/2006/"
                             "relationships/worksheet\" Target=\"worksheets/sheet" +
                             number + ".xml\"/>";
            addZipEntry(zip, ("xl/worksheets/sheet" + number + ".xml").c_str(),
                        R"(<?xml version="1.0" encoding="UTF-8"?>
<worksheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"><sheetData>)" +
                            sheets[index] + "</sheetData></worksheet>");
        }
        workbook += "</sheets></workbook>";
        relationships += "</Relationships>";
        addZipEntry(zip, "xl/workbook.xml", workbook);
        addZipEntry(zip, "xl/_rels/workbook.xml.rels", relationships);
        REQUIRE(mz_zip_writer_finalize_archive(&zip) != 0);
        REQUIRE(mz_zip_writer_end(&zip) != 0);
        stampUniqueModificationTime(path);
    }

    std::string inlineCell(const char* ref, const std::string& value) {
        return std::string{"<c r=\""} + ref + "\" t=\"inlineStr\"><is><t>" + value +
               "</t></is></c>";
    }

    std::string row(const int index, const std::vector<std::string>& cells) {
        std::string xml = "<row r=\"" + std::to_string(index) + "\">";
        for (const auto& cell : cells) {
            xml += cell;
        }
        xml += "</row>";
        return xml;
    }

    std::string samWorkbookRows(const std::string& number, const std::string& executor,
                                const std::string& description,
                                const std::string& yearWeek = "202629") {
        return row(1, {inlineCell("A1", "ssa_number"), inlineCell("B1", "localization"),
                       inlineCell("C1", "description"), inlineCell("D1", "issue_datetime"),
                       inlineCell("E1", "emission_datetime"), inlineCell("F1", "emitter_sector"),
                       inlineCell("G1", "executor_sector"), inlineCell("H1", "year_week"),
                       inlineCell("I1", "situation_desc"), inlineCell("J1", "process_status"),
                       inlineCell("K1", "detail_present")}) +
               row(2, {inlineCell("A2", number), inlineCell("B2", "LOC-SAM"),
                       inlineCell("C2", description), inlineCell("D2", "2026-07-15T08:00:00Z"),
                       inlineCell("E2", "2026-07-15T09:00:00Z"), inlineCell("F2", "IEE2"),
                       inlineCell("G2", executor), inlineCell("H2", yearWeek),
                       inlineCell("I2", "STE - SERVICO TERMINADO"),
                       inlineCell("J2", "SSA Terminada"), inlineCell("K2", "true")});
    }

    int scalarInt(sqlite3* db, const char* sql) {
        sqlite3_stmt* statement = nullptr;
        REQUIRE(sqlite3_prepare_v2(db, sql, -1, &statement, nullptr) == SQLITE_OK);
        REQUIRE(sqlite3_step(statement) == SQLITE_ROW);
        const int value = sqlite3_column_int(statement, 0);
        REQUIRE(sqlite3_finalize(statement) == SQLITE_OK);
        return value;
    }

    std::string scalarText(sqlite3* db, const char* sql, const int column = 0) {
        sqlite3_stmt* statement = nullptr;
        REQUIRE(sqlite3_prepare_v2(db, sql, -1, &statement, nullptr) == SQLITE_OK);
        REQUIRE(sqlite3_step(statement) == SQLITE_ROW);
        const auto* text = reinterpret_cast<const char*>(sqlite3_column_text(statement, column));
        std::string value = text == nullptr ? std::string{} : std::string{text};
        REQUIRE(sqlite3_finalize(statement) == SQLITE_OK);
        return value;
    }

    void requireClassificationMessage(const ssa::ports::WorkflowResult& result) {
        REQUIRE(result.importSummary.has_value());
        const auto& summary = *result.importSummary;
        const auto suffix = " ignored=" + std::to_string(summary.ignored) +
                            " rejected=" + std::to_string(summary.rejected) +
                            " failed_files=" + std::to_string(summary.failed);
        REQUIRE(result.message.ends_with(suffix));
    }

    void executeBoundBytes(sqlite3* db, const char* sql, const std::string& value,
                           const bool bindAsBlob) {
        sqlite3_stmt* statement = nullptr;
        REQUIRE(sqlite3_prepare_v2(db, sql, -1, &statement, nullptr) == SQLITE_OK);
        const auto size = static_cast<int>(value.size());
        const int bindResult =
            bindAsBlob ? sqlite3_bind_blob(statement, 1, value.data(), size, SQLITE_TRANSIENT)
                       : sqlite3_bind_text(statement, 1, value.data(), size, SQLITE_TRANSIENT);
        REQUIRE(bindResult == SQLITE_OK);
        REQUIRE(sqlite3_step(statement) == SQLITE_DONE);
        REQUIRE(sqlite3_finalize(statement) == SQLITE_OK);
    }

    constexpr std::string_view kFullUniqueSsaIndexSql =
        "CREATE UNIQUE INDEX \"ux_ssa_table_numero_ssa\" ON \"ssa_table\" (\"numero_ssa\")";

    constexpr std::string_view kFullDirtyCanonicalLedgerSql =
        "CREATE INDEX \"idx_ssa_table_import_dirty_canonical\" ON \"ssa_table\" "
        "(\"numero_ssa\") WHERE (\"numero_ssa\" IS NULL OR TYPEOF(\"numero_ssa\") <> 'text' "
        "OR INSTR(\"numero_ssa\", CHAR(0)) <> 0 OR \"numero_ssa\" NOT GLOB "
        "'[0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9]') OR (\"derivada_de\" IS NOT "
        "NULL AND (TYPEOF(\"derivada_de\") <> 'text' OR INSTR(\"derivada_de\", CHAR(0)) <> 0 "
        "OR (\"derivada_de\" <> '' AND \"derivada_de\" NOT GLOB "
        "'[0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9]'))) OR "
        "(\"numero_ssa_relacionada_1\" IS NOT NULL AND (TYPEOF(\"numero_ssa_relacionada_1\") "
        "<> 'text' OR INSTR(\"numero_ssa_relacionada_1\", CHAR(0)) <> 0 OR "
        "(\"numero_ssa_relacionada_1\" <> '' AND \"numero_ssa_relacionada_1\" NOT GLOB "
        "'[0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9]'))) OR "
        "(\"numero_ssa_relacionada_2\" IS NOT NULL AND (TYPEOF(\"numero_ssa_relacionada_2\") "
        "<> 'text' OR INSTR(\"numero_ssa_relacionada_2\", CHAR(0)) <> 0 OR "
        "(\"numero_ssa_relacionada_2\" <> '' AND \"numero_ssa_relacionada_2\" NOT GLOB "
        "'[0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9]'))) OR "
        "(\"numero_ssa_relacionada_3\" IS NOT NULL AND (TYPEOF(\"numero_ssa_relacionada_3\") "
        "<> 'text' OR INSTR(\"numero_ssa_relacionada_3\", CHAR(0)) <> 0 OR "
        "(\"numero_ssa_relacionada_3\" <> '' AND \"numero_ssa_relacionada_3\" NOT GLOB "
        "'[0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9]')))";

    std::string readFile(const std::filesystem::path& path) {
        std::ifstream input(path, std::ios::binary);
        return {std::istreambuf_iterator<char>{input}, std::istreambuf_iterator<char>{}};
    }

    std::size_t directWorkbookCount(const std::filesystem::path& directory) {
        std::error_code error;
        std::size_t count = 0;
        for (std::filesystem::directory_iterator iterator(directory, error), end;
             !error && iterator != end; iterator.increment(error)) {
            const auto extension = iterator->path().extension();
            if (iterator->is_regular_file(error) && (extension == ".xls" || extension == ".xlsx")) {
                ++count;
            }
            error.clear();
        }
        REQUIRE_FALSE(error);
        return count;
    }

    void createSparseFile(const std::filesystem::path& path, const std::uintmax_t size) {
        std::ofstream output(path, std::ios::binary);
        REQUIRE(output.good());
        output.close();
        std::filesystem::resize_file(path, size);
    }

    void setLocalModificationTime(const std::filesystem::path& path, const int year,
                                  const int month, const int day, const int hour,
                                  const int minute) {
        const QDateTime modified{QDate{year, month, day}, QTime{hour, minute},
                                 QTimeZone::LocalTime};
        REQUIRE(modified.isValid());
        QFile file{ssa::qt::toQString(path)};
        REQUIRE(file.open(QIODeviceBase::ReadWrite));
        REQUIRE(file.setFileTime(modified, QFileDevice::FileModificationTime));
    }

} // namespace

TEST_CASE("external import rejects a symlink source before copying") {
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto source = root / "source.xlsx";
    const auto link = root / "selected.xlsx";
    createSparseFile(source, 1);
    std::error_code error;
    std::filesystem::create_symlink(source, link, error);
    if (error) {
        SKIP("symbolic links are unavailable in this environment");
    }

    const ssa::infra::importing::ImportFileStager stager(root / "docs_entrada");
    const auto result = stager.stageExternalFiles({link});

    REQUIRE(result.rejectionReason == "source_symlink");
    REQUIRE(result.files.empty());
    REQUIRE_FALSE(std::filesystem::exists(root / "docs_entrada"));
    REQUIRE(std::filesystem::exists(source));
    REQUIRE(std::filesystem::exists(link));

    Port port(root / "docs_entrada", root / "data" / "ssas.db", importColumns());
    const auto workflow = port.importExternalFiles({.files = {link}});

    REQUIRE(workflow.status == ssa::ports::WorkflowStatus::Rejected);
    REQUIRE(workflow.message.find("source_symlink") != std::string::npos);
    REQUIRE(workflow.importSummary.has_value());
    REQUIRE(workflow.importSummary->rejected == 1);
    REQUIRE(workflow.importSummary->ignored == 0);
    REQUIRE(workflow.importSummary->failed == 0);
    REQUIRE(workflow.importSummary->files.front().status == ssa::ports::ImportFileStatus::Rejected);
}

TEST_CASE("external import reports a source that is gone as an operational failure") {
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto missing = root / "removed.xlsx";

    const ssa::infra::importing::ImportFileStager stager(root / "docs_entrada");
    const auto result = stager.stageExternalFiles({missing});

    // The picked file was deleted before the import: the source failed, not the workbook.
    REQUIRE(result.rejectionReason == "file_size_unavailable");
    REQUIRE(result.operationalFailure);
    REQUIRE(result.files.empty());

    Port port(root / "docs_entrada", root / "data" / "ssas.db", importColumns());
    const auto workflow = port.importExternalFiles({.files = {missing}});

    REQUIRE(workflow.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(workflow.message.find("file_size_unavailable") != std::string::npos);
    REQUIRE(workflow.importSummary.has_value());
    REQUIRE(workflow.importSummary->failed == 1);
    REQUIRE(workflow.importSummary->rejected == 0);
    REQUIRE(workflow.importSummary->files.front().status == ssa::ports::ImportFileStatus::Failed);
}

TEST_CASE("SAM import rolls back every sector when a later workbook cannot be read") {
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "sam";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto validWorkbook = sourceDirectory / "valid.xlsx";
    const auto corruptWorkbook = sourceDirectory / "corrupt.xlsx";
    writeWorkbook(validWorkbook, samWorkbookRows("202600713", "IEE3", "First sector"));
    {
        std::ofstream output{corruptWorkbook, std::ios::binary};
        REQUIRE(output.is_open());
        output << "not an xlsx package";
    }
    ssa::infra::importing::ResolvedSsaImportRows seedRows;
    seedRows.rows.push_back({{"numero_ssa", "202600700"},
                             {"descricao_ssa", "Existing row"},
                             {"data_cadastro", "2026-07-14"}});
    const ssa::infra::sqlite::SqliteSsaImportWriter seedWriter(sqliteWriterAccess(), dbPath,
                                                               importColumns());
    REQUIRE(seedWriter.write(seedRows, 1, 0, false).rowsWritten == 1);
    Port port(inputDirectory, dbPath, importColumns());

    const auto result = port.importSamArtifacts(
        {{{validWorkbook, "IEE3", 1, 1, 0}, {corruptWorkbook, "MEL4", 1, 1, 0}}});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    sqlite3* db = openDatabase(dbPath);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600713'") == 0);
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
    REQUIRE(std::filesystem::exists(validWorkbook));
    REQUIRE(std::filesystem::exists(corruptWorkbook));
    REQUIRE_FALSE(std::filesystem::exists(inputDirectory / "processadas"));
}

TEST_CASE("sqlite import writer rejects a future schema before mutation") {
    TempDir tempDir;

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    {
        ssa::infra::sqlite::SqliteConnection connection(
            dbPath, ssa::infra::sqlite::SqliteOpenMode::ReadWriteCreate);
        REQUIRE(sqlite3_exec(connection.handle(),
                             "CREATE TABLE sentinel(value TEXT);"
                             "INSERT INTO sentinel VALUES('preserved');"
                             "PRAGMA user_version=2;",
                             nullptr, nullptr, nullptr) == SQLITE_OK);
    }
    const Writer writer(sqliteWriterAccess(), dbPath, importColumns());

    REQUIRE_THROWS_AS(writer.startSession(false), ssa::ports::OperationError);

    ssa::infra::sqlite::SqliteConnection verification(dbPath,
                                                      ssa::infra::sqlite::SqliteOpenMode::ReadOnly);
    REQUIRE(scalarInt(verification.handle(), "PRAGMA user_version") == 2);
    REQUIRE(scalarText(verification.handle(), "SELECT value FROM sentinel") == "preserved");
    REQUIRE(scalarInt(verification.handle(),
                      "SELECT COUNT(*) FROM sqlite_schema WHERE type='table' AND "
                      "name IN ('ssa_table','ssa_import_consolidation_journal')") == 0);
}

TEST_CASE("sqlite import cancellation rolls back rows and permits a second write") {
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(dbPath.parent_path());
    const Writer writer(sqliteWriterAccess(), dbPath, importColumns());
    ssa::infra::importing::ResolvedSsaImportRows previous;
    previous.rows.push_back({{"numero_ssa", "202600200"}, {"descricao_ssa", "Anterior"}});
    REQUIRE(writer.write(previous, 1, 0, false).rowsWritten == 1);

    ssa::infra::importing::ResolvedSsaImportRows replacement;
    replacement.rows.push_back({{"numero_ssa", "202600201"}, {"descricao_ssa", "Nova"}});
    std::stop_source stopSource;
    {
        auto session = writer.startSession(true, stopSource.get_token());
        REQUIRE(session.write(replacement, 1, 0).conflictRows == 0);
        stopSource.request_stop();
        REQUIRE_THROWS_AS(session.finish(), std::system_error);
        REQUIRE_NOTHROW(session.rollback());
        REQUIRE_THROWS_AS(session.write(replacement, 1, 0), std::logic_error);
        REQUIRE_THROWS_AS(session.finish(), std::logic_error);
    }

    sqlite3* db = openDatabase(dbPath);
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600200'") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600201'") == 0);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    REQUIRE(writer.write(replacement, 1, 0, true).rowsWritten == 1);
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600200'") == 0);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600201'") == 1);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("sqlite import writer honors zero busy wait under an exclusive lock") {
    TempDir tempDir;

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const Writer writer(sqliteWriterAccess(), dbPath, importColumns());
    ssa::infra::importing::ResolvedSsaImportRows previous;
    previous.rows.push_back({{"numero_ssa", "202600216"}, {"descricao_ssa", "Anterior"}});
    REQUIRE(writer.write(previous, 1, 0, false).rowsWritten == 1);

    ssa::infra::sqlite::SqliteConnection blocker(dbPath,
                                                 ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
    REQUIRE(sqlite3_exec(blocker.handle(), "BEGIN EXCLUSIVE", nullptr, nullptr, nullptr) ==
            SQLITE_OK);
    QElapsedTimer elapsed;
    elapsed.start();

    REQUIRE_THROWS_AS(writer.startSession(false, {}, std::chrono::milliseconds{0}),
                      ssa::ports::OperationError);
    CHECK(elapsed.elapsed() < 500);
    REQUIRE(sqlite3_exec(blocker.handle(), "ROLLBACK", nullptr, nullptr, nullptr) == SQLITE_OK);

    auto retry = writer.startSession(false, {}, std::chrono::milliseconds{0});
    REQUIRE_NOTHROW(retry.rollback());
}

TEST_CASE("spreadsheet workflow resumes committed consolidation after process death") {
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    for (const auto scenario : {"journal-before-move", "journal-after-move"}) {
        const auto scenarioRoot = root / scenario;
        const auto inputDirectory = scenarioRoot / "docs_entrada";
        const auto dbPath = scenarioRoot / "data" / "ssas.db";
        const auto readyPath = scenarioRoot / "data" / "ready";
        const auto source = inputDirectory / ".ssa-staged-crashed_123_0.xlsx";
        const auto destination = inputDirectory / "processadas" / "pending.xlsx";
        std::filesystem::create_directories(inputDirectory);
        std::filesystem::create_directories(dbPath.parent_path());
        createSparseFile(source, 1);

        QProcess child;
        child.start(QString::fromUtf8(SSA_SQLITE_CRASH_PROBE_PATH),
                    {ssa::qt::toQString(dbPath), ssa::qt::toQString(readyPath), scenario,
                     ssa::qt::toQString(source), ssa::qt::toQString(destination)});
        REQUIRE(child.waitForStarted(5000));
        const auto readyOutput = waitForCrashProbeReady(child);
        INFO(readyOutput.toStdString());
        INFO(child.readAllStandardError().toStdString());
        REQUIRE(readyOutput.contains("READY"));
        REQUIRE(std::filesystem::exists(readyPath));
        child.kill();
        REQUIRE(child.waitForFinished(5000));
        REQUIRE(child.exitStatus() == QProcess::CrashExit);

        sqlite3* db = nullptr;
        REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
        REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
        REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_import_consolidation_journal") == 1);
        REQUIRE(sqlite3_close(db) == SQLITE_OK);

        Port port(inputDirectory, dbPath, importColumns());
        const auto resumed = port.rescan({ssa::ports::RescanMode::Incremental});

        INFO(resumed.message);
        INFO(resumed.diagnostic);
        REQUIRE(resumed.status == ssa::ports::WorkflowStatus::Succeeded);
        REQUIRE_FALSE(std::filesystem::exists(source));
        REQUIRE(std::filesystem::exists(destination));
        REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
        REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM sqlite_master WHERE "
                              "name='ssa_import_consolidation_journal'") == 0);
        REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
        REQUIRE(sqlite3_close(db) == SQLITE_OK);

        const auto second = port.rescan({ssa::ports::RescanMode::Incremental});
        REQUIRE(second.status == ssa::ports::WorkflowStatus::Rejected);
        REQUIRE(std::filesystem::exists(destination));
    }
}

TEST_CASE("a pending consolidation whose spreadsheet was deleted or changed is discarded") {
    // Scan 2026-11-11, owner decision C: a journal row that can never complete (the
    // file was deleted, or saved again so its identity changed) blocked every later import.
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    for (const auto change : {"deleted", "changed"}) {
        const auto scenarioRoot = root / change;
        const auto inputDirectory = scenarioRoot / "docs_entrada";
        const auto dbPath = scenarioRoot / "data" / "ssas.db";
        const auto readyPath = scenarioRoot / "data" / "ready";
        const auto source = inputDirectory / ".ssa-staged-crashed_123_0.xlsx";
        const auto destination = inputDirectory / "processadas" / "pending.xlsx";
        std::filesystem::create_directories(inputDirectory);
        std::filesystem::create_directories(dbPath.parent_path());
        createSparseFile(source, 1);

        QProcess child;
        child.start(QString::fromUtf8(SSA_SQLITE_CRASH_PROBE_PATH),
                    {ssa::qt::toQString(dbPath), ssa::qt::toQString(readyPath),
                     "journal-before-move", ssa::qt::toQString(source),
                     ssa::qt::toQString(destination)});
        REQUIRE(child.waitForStarted(5000));
        REQUIRE(waitForCrashProbeReady(child).contains("READY"));
        child.kill();
        REQUIRE(child.waitForFinished(5000));

        if (std::string_view{change} == "deleted") {
            REQUIRE(std::filesystem::remove(source));
        } else {
            createSparseFile(source, 2);
        }
        Port port(inputDirectory, dbPath, importColumns());
        const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

        INFO(change);
        INFO(result.message);
        INFO(result.diagnostic);
        REQUIRE(result.message.find("import_consolidation_resume_failed") == std::string::npos);
        REQUIRE_FALSE(std::filesystem::exists(destination));
        sqlite3* db = nullptr;
        REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
        REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM sqlite_master WHERE "
                              "name='ssa_import_consolidation_journal'") == 0);
        REQUIRE(sqlite3_close(db) == SQLITE_OK);
        // The journal source is the importer's own staged copy, so its cleanup removes it.
        REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
        REQUIRE(result.message.find("discarded=1") != std::string::npos);
        REQUIRE(result.diagnostic.find("consolidation journal rows discarded=1") !=
                std::string::npos);
    }
}

TEST_CASE("a pending consolidation that no run can finish is discarded and the import goes on") {
    // External review 2026-12-28: after a stop between the move and the journal, the archived copy
    // was replaced (a sync client) or the same report was dropped in the input folder again. The
    // row could never finish and refused every later import (owner decision C of 2026-11-11).
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    for (const auto change : {"archived copy replaced", "both files present"}) {
        const auto scenarioRoot = root / change;
        const auto inputDirectory = scenarioRoot / "docs_entrada";
        const auto dbPath = scenarioRoot / "data" / "ssas.db";
        const auto readyPath = scenarioRoot / "data" / "ready";
        const auto source = inputDirectory / ".ssa-staged-crashed_123_0.xlsx";
        const auto destination = inputDirectory / "processadas" / "pending.xlsx";
        std::filesystem::create_directories(inputDirectory);
        std::filesystem::create_directories(dbPath.parent_path());
        createSparseFile(source, 1);

        QProcess child;
        child.start(QString::fromUtf8(SSA_SQLITE_CRASH_PROBE_PATH),
                    {ssa::qt::toQString(dbPath), ssa::qt::toQString(readyPath),
                     "journal-after-move", ssa::qt::toQString(source),
                     ssa::qt::toQString(destination)});
        REQUIRE(child.waitForStarted(5000));
        REQUIRE(waitForCrashProbeReady(child).contains("READY"));
        child.kill();
        REQUIRE(child.waitForFinished(5000));
        REQUIRE(std::filesystem::exists(destination));

        createSparseFile(std::string_view{change} == "both files present" ? source : destination,
                         2);
        const auto archivedSize = std::filesystem::file_size(destination);
        Port port(inputDirectory, dbPath, importColumns());
        const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

        INFO(change);
        INFO(result.message);
        INFO(result.diagnostic);
        REQUIRE(result.message.find("import_consolidation_resume_failed") == std::string::npos);
        REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
        REQUIRE(result.diagnostic.find("consolidation journal rows discarded=1") !=
                std::string::npos);
        // The archived file is the user's: it stays as it is.
        REQUIRE(std::filesystem::file_size(destination) == archivedSize);
        sqlite3* db = nullptr;
        REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
        REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM sqlite_master WHERE "
                              "name='ssa_import_consolidation_journal'") == 0);
        REQUIRE(sqlite3_close(db) == SQLITE_OK);
    }
}

TEST_CASE("P63 a source already archived with the same bytes is removed and nothing is left") {
    // POSIX removes it by renaming it aside first and checking the renamed file (P63).
    TempDir tempDir;
    const auto inputDirectory = std::filesystem::path{tempDir.path().toStdString()} / "in";
    const auto processedDirectory = inputDirectory / "processadas";
    std::filesystem::create_directories(processedDirectory);
    const auto source = inputDirectory / "same.xlsx";
    const auto archived = processedDirectory / "same.xlsx";
    std::ofstream{source, std::ios::binary} << "same bytes";
    std::filesystem::copy_file(source, archived);

    const ssa::infra::importing::ImportFileConsolidator consolidator(inputDirectory);
    const auto plan = consolidator.plan({{{source}, true}});
    REQUIRE(plan.error.empty());
    REQUIRE(plan.entries.front().moves.size() == 1);
    REQUIRE_FALSE(plan.entries.front().moves.front().archivedIdentity.empty());

    const auto result = consolidator.consolidate(plan);

    INFO(result.error);
    REQUIRE(result.failed == 0);
    REQUIRE(result.entries.front().completed == 1);
    REQUIRE(readFile(archived) == "same bytes");
    std::vector<std::string> inputEntries;
    for (const auto& entry : std::filesystem::directory_iterator(inputDirectory)) {
        inputEntries.push_back(entry.path().filename().string());
    }
    REQUIRE(inputEntries == std::vector<std::string>{"processadas"});
}

TEST_CASE("spreadsheet import workflow rolls analytics failure back before commit") {
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto databasePath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(databasePath.parent_path());
    const auto workbook = inputDirectory / "analytics-failure.xlsx";
    writeWorkbook(
        workbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600901"), inlineCell("B2", "SPG"),
                    inlineCell("C2", "Must roll back"), inlineCell("D2", "2026-07-18")}));

    const Writer writer(sqliteWriterAccess(), databasePath, importColumns());
    ssa::infra::importing::ResolvedSsaImportRows seed;
    seed.rows.push_back({{"numero_ssa", "202600900"}, {"descricao_ssa", "Existing"}});
    REQUIRE(writer.write(seed, 1, 0, false).rowsWritten == 1);

    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(databasePath.string().c_str(), &db) == SQLITE_OK);
    ssa::infra::sqlite::SqliteActivityAnalyticsProjection::attachSidecar(db);
    REQUIRE(sqlite3_exec(db, "CREATE TABLE analytics.activity_analytics_point(broken TEXT)",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    Port port(inputDirectory, databasePath, importColumns());
    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(result.diagnostic.find("activity analytics SQL failed") != std::string::npos);
    REQUIRE(std::filesystem::exists(workbook));
    REQUIRE_FALSE(std::filesystem::exists(inputDirectory / "processadas" / workbook.filename()));
    REQUIRE(writer.pendingConsolidation().empty());

    REQUIRE(sqlite3_open(databasePath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600901'") == 0);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM sqlite_master "
                          "WHERE name LIKE '%activity_analytics%'") == 0);
    ssa::infra::sqlite::SqliteActivityAnalyticsProjection::attachSidecar(db);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM analytics.sqlite_master WHERE "
                          "name='activity_analytics_snapshot'") == 0);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM analytics.sqlite_master WHERE "
                          "name='activity_analytics_meta'") == 0);
    REQUIRE(scalarText(db, "SELECT sql FROM analytics.sqlite_master WHERE "
                           "name='activity_analytics_point'")
                .find("broken TEXT") != std::string::npos);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("import defers a source changed during capture and retries it next run") {
#ifdef _WIN32
    SKIP("Windows denies writers while the capture handle is open");
#else
    TempDir tempDir;
    const int scenario = GENERATE(0, 1, 2);
    INFO("0=selected staging, 1=incremental capture, 2=full rescan capture: " << scenario);
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto source = (scenario == 0 ? root : inputDirectory) / "source.xlsx";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    Writer::createEmpty(dbPath, importColumns());
    {
        ssa::infra::sqlite::SqliteConnection seed(dbPath,
                                                  ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
        REQUIRE(sqlite3_exec(seed.handle(),
                             "INSERT INTO ssa_table(numero_ssa, descricao_ssa) "
                             "VALUES('202600001', 'Preserved before deferred capture')",
                             nullptr, nullptr, nullptr) == SQLITE_OK);
    }
    const auto rows =
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
        row(2, {inlineCell("A2", "202600502"), inlineCell("B2", "APV"), inlineCell("C2", "Capture"),
                inlineCell("D2", "2026-07-01")});
    writeWorkbook(source, rows, 2ULL * 1024ULL * 1024ULL);
    const auto originalTime = std::filesystem::last_write_time(source);
    std::size_t captureAttempts = 0;
    ssa::infra::importing::SpreadsheetImportWorkflowPort::SynchronizationSignals synchronization;
    const auto changeDuringRead = [&] {
        ++captureAttempts;
        std::fstream changed(source, std::ios::binary | std::ios::in | std::ios::out);
        changed.put('X');
        changed.close();
        REQUIRE(changed.good());
        std::filesystem::last_write_time(source, originalTime + std::chrono::seconds{1});
    };
    if (scenario == 0) {
        synchronization.afterFirstChunkWritten = changeDuringRead;
    } else {
        synchronization.afterFirstSourceChunkRead = changeDuringRead;
    }
    Port port(inputDirectory, dbPath, importColumns(), true, synchronization);
    const auto mode =
        scenario == 2 ? ssa::ports::RescanMode::Full : ssa::ports::RescanMode::Incremental;
    const auto result =
        scenario == 0 ? port.importExternalFiles({.files = {source}}) : port.rescan({mode});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(captureAttempts == 1);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Rejected);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->rejected == 1);
    REQUIRE(result.importSummary->files.front().reason == "source_changed_during_read");
    for (const auto* field : {"before", "after", "size", "mtime", "identity"}) {
        REQUIRE(result.diagnostic.find(field) != std::string::npos);
    }
    REQUIRE(std::filesystem::exists(source));
    REQUIRE(directWorkbookCount(inputDirectory) == (scenario == 0 ? 0 : 1));
    REQUIRE_FALSE(std::filesystem::exists(inputDirectory / "processadas" / "source.xlsx"));
    const Writer writer(sqliteWriterAccess(), dbPath, importColumns());
    REQUIRE(writer.pendingConsolidation().empty());
    {
        ssa::infra::sqlite::SqliteConnection verification(dbPath);
        REQUIRE(scalarInt(verification.handle(), "SELECT COUNT(*) FROM ssa_table") == 1);
        REQUIRE(scalarText(verification.handle(), "SELECT numero_ssa FROM ssa_table") ==
                "202600001");
    }

    writeWorkbook(source, rows);
    ssa::infra::importing::SpreadsheetImportWorkflowPort retry(inputDirectory, dbPath,
                                                               importColumns());
    const auto retried =
        scenario == 0 ? retry.importExternalFiles({.files = {source}}) : retry.rescan({mode});
    INFO(retried.message);
    INFO(retried.diagnostic);
    REQUIRE(retried.ok());
    ssa::infra::sqlite::SqliteConnection verification(dbPath);
    REQUIRE(scalarInt(verification.handle(),
                      "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600502'") == 1);
#endif
}

TEST_CASE("derivadas reports accepted files and keeps sheets in place on first and repeat runs") {
    const auto mode = GENERATE(0, 1, 2);
    const auto onlySheets = mode == 2 ? false : GENERATE(false, true);
    CAPTURE(mode, onlySheets);
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto input = root / "docs_entrada";
    const auto external = root / "external";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(input / "processadas" / "nosurvivor");
    std::filesystem::create_directories(external);
    std::filesystem::create_directories(dbPath.parent_path());
    Writer::createEmpty(dbPath, importColumns());
    const auto source =
        (mode == 1 ? external : input) / "SSAs Derivadas e Relacionadas_01-07-2026.xlsx";
    const auto regular = (mode == 1 ? external : input) / "Consulta SSA.xlsx";
    if (!onlySheets) {
        writeWorkbook(regular,
                      row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao da SSA"),
                              inlineCell("C1", "Data de emissao")}) +
                          row(2, {inlineCell("A2", "202600601"), inlineCell("B2", "Parent"),
                                  inlineCell("C2", "2026-07-01")}));
    }
    writeWorkbook(source,
                  row(1, {inlineCell("A1", "parent_ssa"), inlineCell("B1", "child_ssa")}) +
                      row(2, {inlineCell("A2", "202600601"), inlineCell("B2", "202600602")}) +
                      row(3, {inlineCell("A3", "202600601"), inlineCell("B3", "202600601")}));
    Port port(input, dbPath, importColumns());
    for (int run = 0; run < 2; ++run) {
        CAPTURE(run);
        const auto result =
            mode == 1 ? port.importExternalFiles(
                            {onlySheets ? std::vector{source} : std::vector{regular, source}})
                      : port.rescan({mode == 2 ? ssa::ports::RescanMode::Full
                                               : ssa::ports::RescanMode::Incremental});
        INFO(result.message);
        INFO(result.diagnostic);
        REQUIRE(result.ok());
        REQUIRE(result.importSummary);
        const auto& summary = *result.importSummary;
        CHECK(summary.ignored == 0);
        const auto file = std::ranges::find(summary.files, source.filename().string(),
                                            &ssa::ports::ImportFileResult::source);
        REQUIRE(file != summary.files.end());
        CHECK(file->status == (run == 0 || mode == 2 ? ssa::ports::ImportFileStatus::Applied
                                                     : ssa::ports::ImportFileStatus::NoChanges));
        CHECK(file->reason.empty());
        REQUIRE(file->derivadas);
        CHECK(file->derivadas->acceptedEdges == 1);
        CHECK(file->derivadas->droppedEdges == 1);
        CHECK(file->validRows == 0);
        CHECK(file->invalidRows == 0);
        CHECK_FALSE(file->consolidated);
        CHECK_FALSE(file->noSurvivor);
        CHECK(summary.accepted == (onlySheets || (mode == 0 && run == 1) ? 1 : 2));
        CHECK(std::filesystem::exists(input / source.filename()));
        CHECK_FALSE(std::filesystem::exists(input / "processadas" / source.filename()));
        CHECK(std::filesystem::exists(source));
        ssa::infra::sqlite::SqliteConnection verification(dbPath);
        CHECK(scalarText(verification.handle(),
                         "SELECT parent_ssa || '>' || child_ssa FROM ssa_derivada_matrix "
                         "WHERE active = 1") == "202600601>202600602");
    }
    if (mode == 1) {
        const auto result = port.rescan({ssa::ports::RescanMode::Incremental});
        REQUIRE(result.ok());
        REQUIRE(result.importSummary);
        CHECK(result.importSummary->ignored == 0);
        CHECK(result.importSummary->accepted == 2);
        for (const auto& file : result.importSummary->files) {
            CHECK(file.status == ssa::ports::ImportFileStatus::NoChanges);
            REQUIRE(file.derivadas);
            CHECK(file.derivadas->acceptedEdges == 1);
            CHECK(file.derivadas->droppedEdges == 1);
        }
        CHECK(std::filesystem::exists(input / source.filename()));
    }
}

TEST_CASE("a failed derivadas sync fails the import and leaves no staged copy behind") {
    // Scan 2026-11-11, owner decision E3: the sync failure follows the standard
    // failure path instead of reporting Succeeded and leaving the hidden staged copy.
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto input = root / "docs_entrada";
    const auto external = root / "external";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(input);
    std::filesystem::create_directories(external);
    std::filesystem::create_directories(dbPath.parent_path());
    Writer::createEmpty(dbPath, importColumns());
    const auto regular = external / "Consulta SSA.xlsx";
    const auto sheet = external / "SSAs Derivadas e Relacionadas_01-07-2026.xlsx";
    writeWorkbook(regular,
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao da SSA"),
                          inlineCell("C1", "Data de emissao")}) +
                      row(2, {inlineCell("A2", "202600701"), inlineCell("B2", "Parent"),
                              inlineCell("C2", "2026-07-01")}));
    writeWorkbook(sheet, row(1, {inlineCell("A1", "unknown"), inlineCell("B1", "columns")}) +
                             row(2, {inlineCell("A2", "202600701"), inlineCell("B2", "x")}));

    Port port(input, dbPath, importColumns());
    const auto result = port.importExternalFiles({std::vector{regular, sheet}});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(result.importSummary);
    const auto file = std::ranges::find(result.importSummary->files, sheet.filename().string(),
                                        &ssa::ports::ImportFileResult::source);
    REQUIRE(file != result.importSummary->files.end());
    CHECK(file->status == ssa::ports::ImportFileStatus::Failed);
    for (const auto& entry : std::filesystem::directory_iterator(input)) {
        CHECK_FALSE(entry.path().filename().string().starts_with(".ssa-staged"));
    }
    CHECK(std::filesystem::exists(sheet));
}

// External review 2026-12-28: a cancel while the relations were read was told as a failure.
TEST_CASE("a cancel during the derivadas sync is told as a cancel and not as a failure") {
    const bool rescan = GENERATE(false, true);
    CAPTURE(rescan);
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto input = root / "docs_entrada";
    const auto external = root / "external";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(input);
    std::filesystem::create_directories(external);
    std::filesystem::create_directories(dbPath.parent_path());
    Writer::createEmpty(dbPath, importColumns());
    const auto regular = (rescan ? input : external) / "Consulta SSA.xlsx";
    const auto sheet =
        (rescan ? input : external) / "SSAs Derivadas e Relacionadas_01-07-2026.xlsx";
    writeWorkbook(regular,
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao da SSA"),
                          inlineCell("C1", "Data de emissao")}) +
                      row(2, {inlineCell("A2", "202600711"), inlineCell("B2", "Parent"),
                              inlineCell("C2", "2026-07-01")}));
    writeWorkbook(sheet,
                  row(1, {inlineCell("A1", "parent_ssa"), inlineCell("B1", "child_ssa")}) +
                      row(2, {inlineCell("A2", "202600711"), inlineCell("B2", "202600712")}));

    std::stop_source cancel;
    const auto cancelAfterTheWrite = [&cancel](const ssa::ports::WorkflowProgress& update) {
        // The last report of the write: "Transacao confirmada" or "Copia de validacao atualizada".
        if (update.status.ends_with("confirmada") || update.status.ends_with("atualizada")) {
            cancel.request_stop();
        }
    };
    Port port(input, dbPath, importColumns());
    const auto result =
        rescan
            ? port.rescan({.mode = ssa::ports::RescanMode::Full, .progress = cancelAfterTheWrite},
                          cancel.get_token())
            : port.importExternalFiles({.files = {regular, sheet}, .progress = cancelAfterTheWrite},
                                       cancel.get_token());

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(cancel.stop_requested());
    // The import had committed its rows; the full rescan had not published its copy yet.
    CHECK(result.status ==
          (rescan ? ssa::ports::WorkflowStatus::Canceled : ssa::ports::WorkflowStatus::Succeeded));
    CHECK((rescan || result.warning));
    REQUIRE(result.importSummary);
    CHECK(result.importSummary->failed == 0);
    const auto file = std::ranges::find(result.importSummary->files, sheet.filename().string(),
                                        &ssa::ports::ImportFileResult::source);
    REQUIRE(file != result.importSummary->files.end());
    CHECK(file->status == ssa::ports::ImportFileStatus::Canceled);
    CHECK(std::filesystem::exists(sheet));
    ssa::infra::sqlite::SqliteConnection verification(dbPath);
    CHECK(scalarText(verification.handle(), "SELECT count(*) FROM ssa_table") ==
          (rescan ? "0" : "1"));
}

// External review 2026-12-28: the same cancel in a round without new files was told as a
// rejected import.
TEST_CASE("a cancel of a round without files is told as a cancel and not as a rejection") {
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto input = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(input);
    std::filesystem::create_directories(dbPath.parent_path());
    const Writer writer(sqliteWriterAccess(), dbPath, importColumns());
    ssa::infra::importing::ResolvedSsaImportRows rows;
    rows.rows.push_back(
        {{"numero_ssa", "202600002"}, {"descricao_ssa", "Filha"}, {"derivada_de", "202600001"}});
    REQUIRE(writer.write(rows, 1, 0, false).rowsWritten == 1);
    Port port(input, dbPath, importColumns());

    std::stop_source cancel;
    const auto status = [&] {
        // Readers get in, so the round finds the relations to write and waits for its turn.
        ssa::infra::sqlite::SqliteConnection blocker(dbPath,
                                                     ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
        REQUIRE(sqlite3_exec(blocker.handle(), "BEGIN IMMEDIATE", nullptr, nullptr, nullptr) ==
                SQLITE_OK);
        std::jthread canceler([&cancel] {
            std::this_thread::sleep_for(std::chrono::milliseconds{300});
            cancel.request_stop();
        });
        return port.rescan({ssa::ports::RescanMode::Incremental}, cancel.get_token()).status;
    }();

    CHECK(status == ssa::ports::WorkflowStatus::Canceled);
    CHECK(port.rescan({ssa::ports::RescanMode::Incremental}).status ==
          ssa::ports::WorkflowStatus::Succeeded);
}

// P65 (owner 2026-11-09: no Python parity needed here): above 64 files the import runs in
// batches, and a batch sync used to deactivate the sheet edges an earlier batch had accepted.
TEST_CASE("P65 an import above 64 files keeps the derivadas edges of every sheet it brought") {
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto input = root / "docs_entrada";
    const auto external = root / "external";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(input);
    std::filesystem::create_directories(external);
    std::filesystem::create_directories(dbPath.parent_path());
    Writer::createEmpty(dbPath, importColumns());
    std::vector<std::filesystem::path> files;
    for (int index = 0; index < 65; ++index) {
        char name[64];
        std::snprintf(name, sizeof name, "Consulta SSA - %02d-%02d-2026_0900AM.xlsx",
                      1 + index % 28, 1 + index / 28);
        const auto number = std::to_string(202600001 + index);
        files.push_back(external / name);
        writeWorkbook(files.back(),
                      row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao da SSA"),
                              inlineCell("C1", "Data de emissao")}) +
                          row(2, {inlineCell("A2", number), inlineCell("B2", "SSA " + number),
                                  inlineCell("C2", "2026-01-01")}));
    }
    // Oldest first: the first sheet sorts into the first batch, the second into the last one.
    const std::vector<std::tuple<std::string, std::string, std::string>> sheets{
        {"SSAs Derivadas e Relacionadas_02-01-2026_0901AM.xlsx", "202600001", "202600002"},
        {"SSAs Derivadas e Relacionadas_28-12-2026_0900AM.xlsx", "202600003", "202600004"}};
    for (const auto& [name, parent, child] : sheets) {
        files.push_back(external / name);
        writeWorkbook(files.back(),
                      row(1, {inlineCell("A1", "parent_ssa"), inlineCell("B1", "child_ssa")}) +
                          row(2, {inlineCell("A2", parent), inlineCell("B2", child)}));
    }
    Port port(input, dbPath, importColumns());

    const auto result = port.importExternalFiles({files});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.ok());
    ssa::infra::sqlite::SqliteConnection verification(dbPath);
    ssa::infra::sqlite::SqliteStatement active(
        verification.handle(), "SELECT parent_ssa || '>' || child_ssa FROM ssa_derivada_matrix "
                               "WHERE active = 1 ORDER BY 1");
    std::vector<std::string> edges;
    while (active.step()) {
        edges.push_back(active.columnText(0));
    }
    REQUIRE(edges == std::vector<std::string>{"202600001>202600002", "202600003>202600004"});
}

// P64: the rescan publishes the analytics sidecar ahead of its database. When the database then
// fails to publish (here another program holds it locked), the published sidecar is put back.
TEST_CASE("P64 a rescan whose database fails to publish keeps the previous analytics sidecar") {
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto input = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    const auto sidecar = ssa::infra::sqlite::SqliteActivityAnalyticsProjection::sidecarPath(dbPath);
    std::filesystem::create_directories(input);
    std::filesystem::create_directories(dbPath.parent_path());
    Writer::createEmpty(dbPath, importColumns());
    const auto workbook = [&](const std::string& name, const std::string& number) {
        writeWorkbook(input / name,
                      row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao da SSA"),
                              inlineCell("C1", "Data de emissao")}) +
                          row(2, {inlineCell("A2", number), inlineCell("B2", "SSA " + number),
                                  inlineCell("C2", "2026-07-01")}));
    };
    const auto revision = [&] {
        ssa::infra::sqlite::SqliteConnection analytics(sidecar);
        return scalarText(analytics.handle(), "SELECT active_source_revision FROM "
                                              "activity_analytics_meta WHERE dataset='SSA'");
    };
    workbook("Consulta SSA - 01-07-2026_0900AM.xlsx", "202600001");
    {
        Port port(input, dbPath, importColumns());
        const auto first = port.rescan({ssa::ports::RescanMode::Full});
        INFO(first.message);
        REQUIRE(first.ok());
    }
    REQUIRE(std::filesystem::exists(sidecar));
    const auto before = revision();
    REQUIRE_FALSE(before.empty());

    workbook("Consulta SSA - 02-07-2026_0900AM.xlsx", "202600002");
    std::optional<ssa::infra::sqlite::SqliteConnection> holder;
    ssa::infra::importing::SpreadsheetImportWorkflowPort::SynchronizationSignals synchronization;
    synchronization.afterFirstSourceChunkRead = [&] {
        if (!holder) {
            holder.emplace(dbPath, ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
            // Readers still get in (the rescan compares the stored rows); only a writer waits.
            REQUIRE(sqlite3_exec(holder->handle(), "BEGIN IMMEDIATE", nullptr, nullptr, nullptr) ==
                    SQLITE_OK);
        }
    };
    Port port(input, dbPath, importColumns(), true, synchronization);
    ssa::ports::RescanRequest request{ssa::ports::RescanMode::Full};
    request.execution.sqliteBusyWait = std::chrono::milliseconds{50};
    const auto second = port.rescan(request);
    holder.reset();

    INFO(second.message);
    INFO(second.diagnostic);
    REQUIRE_FALSE(second.ok());
    REQUIRE(second.diagnostic.find("sqlite backup publication") != std::string::npos);
    REQUIRE(revision() == before);
    REQUIRE_FALSE(std::filesystem::exists(std::filesystem::path{sidecar} += ".before-publication"));
}

// Lock audit 2026-12-10 (R1): the publication copies the rescan into the database the program is
// reading. A list that ends within the busy wait is waited for; one that outlasts it fails the
// publication and keeps the previous sidecars, as P64.
TEST_CASE("a rescan publication waits for a reader of the database within the busy wait") {
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto input = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    const auto sidecar = ssa::infra::sqlite::SqliteActivityAnalyticsProjection::sidecarPath(dbPath);
    std::filesystem::create_directories(input);
    std::filesystem::create_directories(dbPath.parent_path());
    Writer::createEmpty(dbPath, importColumns());
    const auto workbook = [&](const std::string& name, const std::string& number) {
        writeWorkbook(input / name,
                      row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao da SSA"),
                              inlineCell("C1", "Data de emissao")}) +
                          row(2, {inlineCell("A2", number), inlineCell("B2", "SSA " + number),
                                  inlineCell("C2", "2026-07-01")}));
    };
    const auto revision = [&] {
        ssa::infra::sqlite::SqliteConnection analytics(sidecar);
        return scalarText(analytics.handle(), "SELECT active_source_revision FROM "
                                              "activity_analytics_meta WHERE dataset='SSA'");
    };
    // A read transaction on the database, opened while the rescan runs and ended `hold` after
    // the publication starts to wait for it.
    const auto rescanWithReader = [&](const std::chrono::milliseconds busyWait,
                                      const std::chrono::milliseconds hold) {
        const auto publicationWaits = std::make_shared<Port::SynchronizationSemaphore>(0);
        std::optional<ssa::infra::sqlite::SqliteConnection> reader;
        std::atomic_bool waited{false};
        std::atomic_int ended{-1};
        std::jthread releaser;
        Port::SynchronizationSignals synchronization;
        synchronization.snapshotLocked = publicationWaits;
        synchronization.afterFirstSourceChunkRead = [&] {
            if (reader) {
                return;
            }
            reader.emplace(dbPath, ssa::infra::sqlite::SqliteOpenMode::ReadOnly);
            REQUIRE(sqlite3_exec(reader->handle(), "BEGIN; SELECT COUNT(*) FROM ssa_table", nullptr,
                                 nullptr, nullptr) == SQLITE_OK);
            releaser = std::jthread([&reader, &waited, &ended, publicationWaits, hold] {
                waited = publicationWaits->try_acquire_for(std::chrono::seconds{10});
                std::this_thread::sleep_for(hold);
                ended = sqlite3_exec(reader->handle(), "COMMIT", nullptr, nullptr, nullptr);
            });
        };
        Port port(input, dbPath, importColumns(), true, synchronization);
        ssa::ports::RescanRequest request{ssa::ports::RescanMode::Full};
        request.execution.sqliteBusyWait = busyWait;
        auto result = port.rescan(request);
        if (releaser.joinable()) {
            releaser.join();
        }
        CHECK(waited);
        CHECK(ended == SQLITE_OK);
        return result;
    };
    workbook("Consulta SSA - 01-07-2026_0900AM.xlsx", "202600001");
    {
        Port port(input, dbPath, importColumns());
        const auto first = port.rescan({ssa::ports::RescanMode::Full});
        INFO(first.message);
        REQUIRE(first.ok());
    }
    const auto first = revision();

    workbook("Consulta SSA - 02-07-2026_0900AM.xlsx", "202600002");
    const auto waitedFor = rescanWithReader(
        ssa::ports::ImportExecutionOptions::kDefaultSqliteBusyWait, std::chrono::milliseconds{300});
    INFO(waitedFor.message);
    INFO(waitedFor.diagnostic);
    REQUIRE(waitedFor.ok());
    const auto second = revision();
    REQUIRE(second != first);

    workbook("Consulta SSA - 03-07-2026_0900AM.xlsx", "202600003");
    const auto outlasted =
        rescanWithReader(std::chrono::milliseconds{50}, std::chrono::milliseconds{1000});
    INFO(outlasted.diagnostic);
    REQUIRE_FALSE(outlasted.ok());
    REQUIRE(outlasted.diagnostic.find("sqlite backup publication") != std::string::npos);
    REQUIRE(revision() == second);
    REQUIRE_FALSE(std::filesystem::exists(std::filesystem::path{sidecar} += ".before-publication"));
}

// P103: the full rescan rebuilds the import database beside its working copy and publishes it
// with the database; a failed publication leaves both previous files linked.
TEST_CASE("P103 a full rescan publishes the import database linked to its database") {
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto input = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    const auto registry = ssa::infra::sqlite::SqliteImportRegistry::sidecarPath(dbPath);
    std::filesystem::create_directories(input);
    std::filesystem::create_directories(dbPath.parent_path());
    Writer::createEmpty(dbPath, importColumns());
    const auto workbook = [&](const std::string& name, const std::string& number) {
        writeWorkbook(input / name,
                      row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao da SSA"),
                              inlineCell("C1", "Data de emissao")}) +
                          row(2, {inlineCell("A2", number), inlineCell("B2", "SSA " + number),
                                  inlineCell("C2", "2026-07-01")}));
    };
    // Generation shared by both files, and the sightings the import database holds.
    const auto linked = [&] {
        ssa::infra::sqlite::SqliteConnection main(dbPath);
        ssa::infra::sqlite::SqliteConnection imports(registry);
        const auto generation =
            scalarText(main.handle(), "SELECT generation FROM ssa_import_link WHERE id=1");
        REQUIRE(scalarText(imports.handle(), "SELECT generation FROM import_meta WHERE id=1") ==
                generation);
        return std::pair{generation, scalarText(imports.handle(), "SELECT COUNT(*) FROM "
                                                                  "import_row_sightings")};
    };
    workbook("Consulta SSA - 01-07-2026_0900AM.xlsx", "202600001");
    {
        Port port(input, dbPath, importColumns());
        const auto first = port.rescan({ssa::ports::RescanMode::Full});
        INFO(first.message);
        REQUIRE(first.ok());
    }
    const auto [firstGeneration, firstSightings] = linked();
    REQUIRE(firstSightings == "1");

    workbook("Consulta SSA - 02-07-2026_0900AM.xlsx", "202600002");
    {
        Port port(input, dbPath, importColumns());
        const auto second = port.rescan({ssa::ports::RescanMode::Full});
        INFO(second.message);
        REQUIRE(second.ok());
    }
    const auto [secondGeneration, secondSightings] = linked();
    REQUIRE(secondGeneration != firstGeneration);
    REQUIRE(secondSightings == "2");

    workbook("Consulta SSA - 03-07-2026_0900AM.xlsx", "202600003");
    std::optional<ssa::infra::sqlite::SqliteConnection> holder;
    ssa::infra::importing::SpreadsheetImportWorkflowPort::SynchronizationSignals synchronization;
    synchronization.afterFirstSourceChunkRead = [&] {
        if (!holder) {
            holder.emplace(dbPath, ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
            REQUIRE(sqlite3_exec(holder->handle(), "BEGIN IMMEDIATE", nullptr, nullptr, nullptr) ==
                    SQLITE_OK);
        }
    };
    Port port(input, dbPath, importColumns(), true, synchronization);
    ssa::ports::RescanRequest request{ssa::ports::RescanMode::Full};
    request.execution.sqliteBusyWait = std::chrono::milliseconds{50};
    const auto failed = port.rescan(request);
    holder.reset();
    REQUIRE_FALSE(failed.ok());
    REQUIRE(linked() == std::pair{secondGeneration, secondSightings});
    REQUIRE_FALSE(
        std::filesystem::exists(std::filesystem::path{registry} += ".before-publication"));
}

TEST_CASE("P42 import report attributes every SSA to one winning file") {
    const auto mode = GENERATE("external", "full", "incremental");
    INFO(mode);
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto seedDirectory = root / "seed";
    const auto inputDirectory = root / "docs_entrada";
    const auto sourceDirectory =
        std::string_view{mode} == "external" ? root / "external" : inputDirectory;
    const auto dbPath = root / "ssas.db";
    std::filesystem::create_directories(seedDirectory);
    std::filesystem::create_directories(sourceDirectory);
    const auto header =
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")});
    ssa::infra::importing::SsaImportRunRows seedRows;
    std::vector<std::filesystem::path> sources;
    for (int index = 0; index < 12; ++index) {
        const auto number = std::to_string(202690100 + index);
        const auto original =
            row(2, {inlineCell("A2", number), inlineCell("B2", "APV"), inlineCell("C2", "Original"),
                    inlineCell("D2", "2026-10-01")});
        const auto shared =
            row(3, {inlineCell("A3", "202690999"), inlineCell("B3", "APV"),
                    inlineCell("C3", "Shared SSA"), inlineCell("D3", "2026-10-01")});
        const auto seedName = "Consulta " + std::to_string(index) + "_" +
                              std::to_string(10 + index) + "-10-2026_0900AM.xlsx";
        if (index < 10) {
            const auto seed = seedDirectory / seedName;
            writeWorkbook(seed, header + original + (index >= 2 ? shared : ""));
            setLocalModificationTime(seed, 2026, 10, 10 + index, 9, 0);
            seedRows.add(ssa::infra::importing::SsaSpreadsheetMapper::map(
                             ssa::infra::importing::XlsxWorkbookReader::readFirstSheet(seed)),
                         static_cast<std::size_t>(index));
        }
        const int day = index == 0 ? 21 : index == 1 ? 20 : index == 10 ? 9 : 10 + index;
        const auto source = sourceDirectory / ("Consulta " + std::to_string(index) + "_" +
                                               std::to_string(day) + "-10-2026_0900AM.xlsx");
        auto content = header;
        if (index == 0) {
            content +=
                row(2, {inlineCell("A2", number), inlineCell("B2", "APV"),
                        inlineCell("C2", "Updated description"), inlineCell("D2", "2026-10-01")});
        } else if (index != 10) {
            content += original;
        }
        if (index >= 2 && index <= 10) {
            content += shared;
        }
        if (index == 10) {
            content += row(4, {inlineCell("A4", "invalid"), inlineCell("C4", "Invalid SSA")});
            content += row(5, {inlineCell("C5", "Payload without an SSA number")});
        }
        writeWorkbook(source, content);
        setLocalModificationTime(source, 2026, 10, day, 9, 0);
        sources.push_back(source);
    }
    const ssa::infra::sqlite::SqliteSsaImportWriter seedWriter(sqliteWriterAccess(), dbPath,
                                                               importColumns());
    REQUIRE(seedWriter.write(seedRows.resolve(), 10, 0, false).rowsInserted == 11);
    Port port(inputDirectory, dbPath, importColumns());
    const auto result =
        std::string_view{mode} == "external"
            ? port.importExternalFiles({.files = sources})
            : port.rescan({std::string_view{mode} == "full" ? ssa::ports::RescanMode::Full
                                                            : ssa::ports::RescanMode::Incremental});
    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.ok());
    REQUIRE(result.importSummary.has_value());
    const auto& summary = *result.importSummary;
    REQUIRE(summary.files.size() == 12);
    CHECK(summary.inserts == 1);
    CHECK(summary.updates == 1);
    CHECK(summary.verified == 1);
    CHECK(summary.unchangedRows == 9);
    CHECK(summary.duplicateRows == 8);
    CHECK(summary.invalidRows > 0);
    CHECK(summary.skippedRows > 0);
    std::size_t inserted = 0;
    std::size_t updated = 0;
    std::size_t verified = 0;
    std::size_t unchanged = 0;
    for (std::size_t index = 0; index < sources.size(); ++index) {
        const auto file = std::ranges::find(summary.files, sources[index].filename().string(),
                                            &ssa::ports::ImportFileResult::source);
        REQUIRE(file != summary.files.end());
        INFO(file->source);
        CHECK(file->inserts == (index == 11 ? 1 : 0));
        CHECK(file->updates == (index == 0 ? 1 : 0));
        CHECK(file->verified == (index == 1 ? 1 : 0));
        CHECK(file->unchangedRows == (index == 9 ? 2 : index >= 2 && index < 9 ? 1 : 0));
        inserted += file->inserts;
        updated += file->updates;
        verified += file->verified;
        unchanged += file->unchangedRows;
    }
    CHECK(inserted == summary.inserts);
    CHECK(updated == summary.updates);
    CHECK(verified == summary.verified);
    CHECK(unchanged == summary.unchangedRows);
}

TEST_CASE("P99 rescan sets a damaged workbook aside and publishes the others") {
    // Owner decision P99 replaces P43, where this file failed the rescan. One case per reader
    // layer: package (not a zip, empty, truncated), worksheet XML, shared strings.
    const auto mode = GENERATE(ssa::ports::RescanMode::Full, ssa::ports::RescanMode::Incremental);
    const auto damage =
        GENERATE(as<std::string>{}, "not_zip", "empty", "truncated", "sheet_xml", "shared_string");
    INFO(damage);
    TempDir tempDir;
    const auto inputDirectory =
        std::filesystem::path{tempDir.path().toStdString()} / "docs_entrada";
    const auto dbPath = inputDirectory.parent_path() / "ssas.db";
    std::filesystem::create_directories(inputDirectory / "processadas");
    Writer::createEmpty(dbPath, importColumns());
    const auto header = row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                                inlineCell("C1", "Data de emissao")});
    writeWorkbook(inputDirectory / "a-valid.xlsx",
                  header + row(2, {inlineCell("A2", "202690200"), inlineCell("B2", "Valid"),
                                   inlineCell("C2", "2026-10-01")}));
    // The full rescan also reads processadas, where an old damaged copy used to block it.
    const auto damaged =
        (mode == ssa::ports::RescanMode::Full ? inputDirectory / "processadas" : inputDirectory) /
        "z-damaged.xlsx";
    if (damage == "not_zip") {
        std::ofstream{damaged, std::ios::binary} << "not an XLSX package";
    } else if (damage == "empty") {
        std::ofstream{damaged, std::ios::binary}.close();
    } else if (damage == "truncated") {
        writeWorkbook(damaged, header);
        std::filesystem::resize_file(damaged, std::filesystem::file_size(damaged) / 2);
    } else if (damage == "sheet_xml") {
        writeWorkbook(damaged, header + "<row r=\"2\"><c r=\"A2\"");
    } else {
        writeWorkbook(damaged, R"(<row r="1"><c r="A1" t="s"><v>7</v></c></row>)", 0, "<sst/>");
    }
    Port port(inputDirectory, dbPath, importColumns());

    const auto result = port.rescan({mode});

    INFO(result.message);
    REQUIRE(result.ok());
    REQUIRE(result.warning);
    const auto& summary = *result.importSummary;
    CHECK(summary.ignored == 1);
    CHECK(summary.failed + summary.rejected == 0);
    const auto file = std::ranges::find(summary.files, std::string{"z-damaged.xlsx"},
                                        &ssa::ports::ImportFileResult::source);
    REQUIRE(file != summary.files.end());
    CHECK(file->status == ssa::ports::ImportFileStatus::Ignored);
    CHECK(file->reason == "damaged_workbook");
    CHECK(std::filesystem::exists(damaged));
    ssa::infra::sqlite::SqliteConnection verification(dbPath);
    CHECK(scalarInt(verification.handle(), "SELECT COUNT(*) FROM ssa_table") == 1);
}

TEST_CASE("P99 external import still reports a damaged workbook as failed") {
    // Only the rescan sets a damaged workbook aside; a file the operator picked fails the run.
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto picked = root / "picked";
    const auto dbPath = root / "ssas.db";
    std::filesystem::create_directories(root / "docs_entrada");
    std::filesystem::create_directories(picked);
    Writer::createEmpty(dbPath, importColumns());
    writeWorkbook(picked / "a-valid.xlsx",
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                          inlineCell("C1", "Data de emissao")}) +
                      row(2, {inlineCell("A2", "202690201"), inlineCell("B2", "Valid"),
                              inlineCell("C2", "2026-10-01")}));
    std::ofstream{picked / "z-damaged.xlsx", std::ios::binary} << "not an XLSX package";
    Port port(root / "docs_entrada", dbPath, importColumns());

    const auto result =
        port.importExternalFiles({.files = {picked / "a-valid.xlsx", picked / "z-damaged.xlsx"}});

    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(result.importSummary.has_value());
    const auto status = [&](const std::string& name) {
        const auto file = std::ranges::find(result.importSummary->files, name,
                                            &ssa::ports::ImportFileResult::source);
        REQUIRE(file != result.importSummary->files.end());
        return file->status;
    };
    CHECK(status("z-damaged.xlsx") == ssa::ports::ImportFileStatus::Failed);
    // Observed 2026-11-09: the readable file is still applied (not "lote revertido").
    CHECK(status("a-valid.xlsx") == ssa::ports::ImportFileStatus::Applied);
    ssa::infra::sqlite::SqliteConnection verification(dbPath);
    CHECK(scalarInt(verification.handle(), "SELECT COUNT(*) FROM ssa_table") == 1);
}

TEST_CASE("P204 a workbook that is not of SSA is ignored without the rest of its sheet") {
    // The owner's 18 MB report passed the XML limit long after its header was known not to be of
    // SSA, and the whole import ended as failed. A row out of order stands for that limit here:
    // the reader refuses it when it reads it.
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto picked = root / "picked";
    const auto dbPath = root / "ssas.db";
    std::filesystem::create_directories(root / "docs_entrada");
    std::filesystem::create_directories(picked);
    Writer::createEmpty(dbPath, importColumns());
    writeWorkbook(picked / "a-valid.xlsx",
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                          inlineCell("C1", "Data de emissao")}) +
                      row(2, {inlineCell("A2", "202690204"), inlineCell("B2", "Valid"),
                              inlineCell("C2", "2026-10-01")}));
    writeWorkbook(picked / "z-other-report.xlsx",
                  row(1, {inlineCell("A1", "Station"), inlineCell("B1", "Reading")}) +
                      row(2, {inlineCell("A2", "U01"), inlineCell("B2", "7")}) +
                      row(3, {inlineCell("A3", "U02"), inlineCell("B3", "8")}) +
                      row(2, {inlineCell("A2", "U03"), inlineCell("B2", "9")}));
    Port port(root / "docs_entrada", dbPath, importColumns());
    ssa::ports::ImportExternalFilesRequest request;
    request.files = {picked / "a-valid.xlsx", picked / "z-other-report.xlsx"};
    request.execution.rowsPerChunk = 2; // the first chunk is the header and one filled row

    const auto result = port.importExternalFiles(request);

    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(result.importSummary.has_value());
    CHECK(result.importSummary->failed == 0);
    CHECK(result.importSummary->ignored == 1);
    const auto file = [&](const std::string& name) {
        const auto found = std::ranges::find(result.importSummary->files, name,
                                             &ssa::ports::ImportFileResult::source);
        REQUIRE(found != result.importSummary->files.end());
        return *found;
    };
    CHECK(file("z-other-report.xlsx").status == ssa::ports::ImportFileStatus::Ignored);
    CHECK(file("z-other-report.xlsx").reason == "header_not_recognized");
    CHECK(file("a-valid.xlsx").status == ssa::ports::ImportFileStatus::Applied);
}

TEST_CASE("external import rejects a workbook without the required date column") {
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "external";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto source = sourceDirectory / "schema-incompleto.xlsx";
    writeWorkbook(source, row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                                  inlineCell("C1", "Descricao da SSA")}) +
                              row(2, {inlineCell("A2", "202600503"), inlineCell("B2", "ASE"),
                                      inlineCell("C2", "Sem coluna de data")}));
    Port port(inputDirectory, dbPath, importColumns());

    const auto result = port.importExternalFiles({.files = {source}});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Rejected);
    REQUIRE(result.message.find("required_columns_missing") != std::string::npos);
    REQUIRE(result.message.find("schema-incompleto.xlsx") != std::string::npos);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->rejected == 1);
    REQUIRE(result.importSummary->ignored == 0);
    REQUIRE(result.importSummary->failed == 0);
    REQUIRE(result.importSummary->files.front().reason == "required_columns_missing");
    REQUIRE(std::filesystem::exists(source));
    REQUIRE_FALSE(std::filesystem::exists(inputDirectory / "processadas"));
    sqlite3* db = openDatabase(dbPath);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM sqlite_master WHERE type='table' AND "
                          "name='ssa_table'") == 0);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("external import keeps a malformed related SSA as text as the Python import") {
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "external";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto source = sourceDirectory / "malformed-related-number.xlsx";
    writeWorkbook(
        source,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Numero SSA"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600719"), inlineCell("B2", "INVALID-REF"),
                    inlineCell("C2", "Malformed relation"), inlineCell("D2", "2026-07-15")}));
    Port port(inputDirectory, dbPath, importColumns());

    const auto result = port.importExternalFiles({.files = {source}});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    ssa::infra::sqlite::SqliteConnection verification(dbPath);
    REQUIRE(scalarText(verification.handle(), "SELECT numero_ssa_relacionada_1 FROM ssa_table "
                                              "WHERE numero_ssa = '202600719'") == "INVALID-REF");
}

TEST_CASE("a malformed related SSA kept as text does not block the next import") {
    // Scan 2026-11-11: the dirty-ledger check counted the kept text as unnormalized, so every
    // later import failed while opening the write session.
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "external";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto header =
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Numero SSA"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")});
    const auto first = sourceDirectory / "malformed-related-first.xlsx";
    writeWorkbook(
        first,
        header + row(2, {inlineCell("A2", "202600719"), inlineCell("B2", "INVALID-REF"),
                         inlineCell("C2", "Malformed relation"), inlineCell("D2", "2026-07-15")}));
    const auto second = sourceDirectory / "malformed-related-second.xlsx";
    writeWorkbook(second,
                  header + row(2, {inlineCell("A2", "202600720"), inlineCell("B2", ""),
                                   inlineCell("C2", "Next day"), inlineCell("D2", "2026-07-16")}));
    Port port(inputDirectory, dbPath, importColumns());
    REQUIRE(port.importExternalFiles({.files = {first}}).status ==
            ssa::ports::WorkflowStatus::Succeeded);

    const auto result = port.importExternalFiles({.files = {second}});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    ssa::infra::sqlite::SqliteConnection verification(dbPath);
    REQUIRE(scalarText(verification.handle(), "SELECT numero_ssa_relacionada_1 FROM ssa_table "
                                              "WHERE numero_ssa = '202600719'") == "INVALID-REF");
    REQUIRE(scalarInt(verification.handle(),
                      "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa = '202600720'") == 1);
}

TEST_CASE("rescan recovers a database whose writer died with a hot journal") {
    TempDir tempDir;

    const auto root = ssa::qt::toFileSystemPath(tempDir.path());
    const auto livePath = root / "live" / "ssas.db";
    const auto crashedPath = root / "data" / "ssas.db";
    const auto inputDirectory = root / "docs_entrada";
    std::filesystem::create_directories(livePath.parent_path());
    std::filesystem::create_directories(crashedPath.parent_path());
    std::filesystem::create_directories(inputDirectory);
    Writer::createEmpty(livePath, importColumns());
    // A tiny cache spills the open transaction into the database file: copying both files
    // now is what a writer killed before COMMIT leaves behind.
    sqlite3* writer = nullptr;
    REQUIRE(sqlite3_open(livePath.string().c_str(), &writer) == SQLITE_OK);
    REQUIRE(sqlite3_exec(writer,
                         "PRAGMA journal_mode=DELETE; "
                         "INSERT INTO ssa_table (numero_ssa, descricao_ssa) "
                         "VALUES ('202600001', 'committed'); "
                         "PRAGMA cache_size=10; PRAGMA cache_spill=1; BEGIN; "
                         "WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i + 1 FROM n "
                         "WHERE i < 30000) INSERT INTO ssa_table (numero_ssa, descricao_ssa) "
                         "SELECT printf('2027%05d', i), hex(randomblob(200)) FROM n;",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    std::filesystem::copy_file(livePath, crashedPath);
    auto liveJournal = livePath;
    liveJournal += "-journal";
    auto crashedJournal = crashedPath;
    crashedJournal += "-journal";
    std::filesystem::copy_file(liveJournal, crashedJournal);
    REQUIRE(sqlite3_exec(writer, "ROLLBACK", nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(writer) == SQLITE_OK);
    sqlite3* reader = nullptr;
    REQUIRE(sqlite3_open_v2(crashedPath.string().c_str(), &reader, SQLITE_OPEN_READONLY, nullptr) ==
            SQLITE_OK);
    REQUIRE(sqlite3_exec(reader, "SELECT COUNT(*) FROM sqlite_schema", nullptr, nullptr, nullptr) !=
            SQLITE_OK);
    REQUIRE(sqlite3_extended_errcode(reader) == SQLITE_READONLY_ROLLBACK);
    REQUIRE(sqlite3_close(reader) == SQLITE_OK);
    Port port(inputDirectory, crashedPath, importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.message.find("resume_failed") == std::string::npos);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(crashedPath.string().c_str(), &db) == SQLITE_OK);
    // Only the committed row survives: the rescan rolled the hot journal back.
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 1);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
    REQUIRE_FALSE(std::filesystem::exists(crashedJournal));
}

TEST_CASE("external import keeps the summary of committed batches when a later batch aborts") {
    TempDir tempDir;

    const auto root = ssa::qt::toFileSystemPath(tempDir.path());
    const auto sourceDirectory = root / "external";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    Writer::createEmpty(dbPath, importColumns());
    // RAISE(ROLLBACK) ends the whole transaction, as SQLite does on a full disk, so the
    // file savepoint is gone when the import tries to roll the file back.
    sqlite3* db = openDatabase(dbPath);
    REQUIRE(sqlite3_exec(db,
                         "CREATE TRIGGER abort_batch BEFORE INSERT ON ssa_table "
                         "WHEN NEW.numero_ssa = '202600999' "
                         "BEGIN SELECT RAISE(ROLLBACK, 'injected abort'); END;",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
    const auto header =
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")});
    std::vector<std::filesystem::path> files;
    // One batch (nothing committed) and two batches (the first committed).
    const int fileCount = GENERATE(2, 65);
    for (int index = 1; index <= fileCount; ++index) {
        const auto number = index == fileCount ? std::string{"202600999"}
                                               : "2026001" + std::string(index < 10 ? "0" : "") +
                                                     std::to_string(index);
        // Zero-padded: the batches go oldest file first, then by path.
        files.push_back(sourceDirectory /
                        ((index < 10 ? "file_0" : "file_") + std::to_string(index) + ".xlsx"));
        writeWorkbook(files.back(),
                      header + row(2, {inlineCell("A2", number), inlineCell("B2", "APV"),
                                       inlineCell("C2", "Row"), inlineCell("D2", "2026-07-01")}));
    }
    Port port(inputDirectory, dbPath, importColumns());

    const auto result = port.importExternalFiles({.files = files});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->inserts == (fileCount > 64 ? 64U : 0U));
    REQUIRE(result.importSummary->files.size() == static_cast<std::size_t>(fileCount));
    REQUIRE(result.importSummary->files.back().status == ssa::ports::ImportFileStatus::Failed);
    REQUIRE(result.diagnostic.find("injected abort") != std::string::npos);
    // The aborted batch was never committed: its staged copy is gone too.
    for (const auto& entry : std::filesystem::directory_iterator(inputDirectory)) {
        INFO(entry.path().filename().string());
        REQUIRE_FALSE(entry.path().filename().string().starts_with(".ssa-staged"));
    }
}

namespace {

    ssa::ports::ExclusiveFilePublishResult
    publishAllButTheDatabase(const std::filesystem::path& source,
                             const std::filesystem::path& destination) {
        if (destination.filename() == "ssas.db") {
            return {ssa::ports::ExclusiveFilePublishStatus::Failed, "injected failure"};
        }
        return ssa::platform::publishFileExclusively(source, destination);
    }

} // namespace

TEST_CASE("initial data setup publishes the database with its processed workbooks") {
    TempDir tempDir;

    const auto root = ssa::qt::toFileSystemPath(tempDir.path());
    const auto source = root / "external" / "A_SSA_06-07-2026_0922AM.xlsx";
    const auto projectRoot = root / "project";
    const auto processedCopy = projectRoot / "docs_entrada" / "processadas" / source.filename();
    std::filesystem::create_directories(source.parent_path());
    writeWorkbook(source, row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                                  inlineCell("C1", "Descricao da SSA"),
                                  inlineCell("D1", "Data de emissao")}) +
                              row(2, {inlineCell("A2", "202600801"), inlineCell("B2", "APV"),
                                      inlineCell("C2", "First"), inlineCell("D2", "2026-07-01")}));
    ssa::infra::importing::DataSetupPort port(ssa::platform::publishFileExclusively);
    const ssa::ports::DataSetupRequest request{.action = ssa::ports::DataSetupAction::ImportXlsx,
                                               .projectRoot = projectRoot,
                                               .xlsxFiles = {source}};

    SECTION("an empty project root receives both") {
        const auto result = port.execute(request);

        INFO(result.message);
        INFO(result.diagnostic);
        REQUIRE(result.ok);
        REQUIRE(std::filesystem::exists(processedCopy));
        REQUIRE(std::filesystem::exists(source));
        sqlite3* db = nullptr;
        REQUIRE(sqlite3_open((projectRoot / "data" / "ssas.db").string().c_str(), &db) ==
                SQLITE_OK);
        REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 1);
        REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM sqlite_master WHERE "
                              "name='ssa_import_consolidation_journal'") == 0);
        REQUIRE(sqlite3_close(db) == SQLITE_OK);
        std::vector<std::filesystem::path> dataFiles;
        for (const auto& entry :
             std::filesystem::recursive_directory_iterator(projectRoot / "data")) {
            dataFiles.push_back(entry.path().filename());
        }
        // The analytics and the import database (P103 step 3: the source values live there)
        // the import built travel with the database, as in a rescan.
        std::ranges::sort(dataFiles);
        REQUIRE(dataFiles == std::vector<std::filesystem::path>{"ssas.analytics.db", "ssas.db",
                                                                "ssas.import.db"});
        // Only the processed workbook reaches docs_entrada, and no private area is left.
        std::vector<std::string> inputEntries;
        for (const auto& entry :
             std::filesystem::recursive_directory_iterator(projectRoot / "docs_entrada")) {
            inputEntries.push_back(
                entry.path().lexically_relative(projectRoot / "docs_entrada").generic_string());
        }
        std::ranges::sort(inputEntries);
        REQUIRE(inputEntries == std::vector<std::string>{"processadas",
                                                         "processadas/A_SSA_06-07-2026_0922AM.xlsx",
                                                         "processadas/nosurvivor"});
    }

    SECTION("an existing processed workbook is kept and the copy takes the next name") {
        std::filesystem::create_directories(processedCopy.parent_path());
        std::ofstream{processedCopy} << "kept";

        const auto result = port.execute(request);

        INFO(result.diagnostic);
        REQUIRE(result.ok);
        REQUIRE(readFile(processedCopy) == "kept");
        REQUIRE(std::filesystem::exists(processedCopy.parent_path() /
                                        "A_SSA_06-07-2026_0922AM__1.xlsx"));
        REQUIRE(std::filesystem::exists(projectRoot / "data" / "ssas.db"));
    }

    SECTION("a symlinked processadas folder is refused and nothing leaves the project") {
        const auto outside = root / "outside";
        std::filesystem::create_directories(outside);
        std::filesystem::create_directories(processedCopy.parent_path().parent_path());
        std::error_code linkError;
        std::filesystem::create_directory_symlink(outside, processedCopy.parent_path(), linkError);
        if (linkError) {
            SKIP("directory symlinks are unavailable: " << linkError.message());
        }

        const auto result = port.execute(request);

        REQUIRE_FALSE(result.ok);
        REQUIRE(result.diagnostic.find("symlink") != std::string::npos);
        REQUIRE(std::filesystem::is_empty(outside));
        REQUIRE_FALSE(std::filesystem::exists(projectRoot / "data" / "ssas.db"));
    }

    SECTION("a failed database publication takes the moved workbooks back") {
        ssa::infra::importing::DataSetupPort failingPort(publishAllButTheDatabase);

        const auto result = failingPort.execute(request);

        REQUIRE_FALSE(result.ok);
        REQUIRE(result.message == "Falha ao publicar o banco de dados");
        REQUIRE_FALSE(std::filesystem::exists(processedCopy));
        REQUIRE_FALSE(std::filesystem::exists(projectRoot / "data" / "ssas.db"));
        REQUIRE(std::filesystem::exists(source));
    }
}

// The sidecars are published before the database: a setup that fails at the database removes
// them and gives the file it kept aside its name back, so the data folder is as it was found.
TEST_CASE("a failed initial data setup leaves the data folder as it found it") {
    TempDir tempDir;

    const auto root = ssa::qt::toFileSystemPath(tempDir.path());
    const auto source = root / "external" / "A_SSA_06-07-2026_0922AM.xlsx";
    const auto projectRoot = root / "project";
    const auto dataDirectory = projectRoot / "data";
    std::filesystem::create_directories(source.parent_path());
    std::filesystem::create_directories(dataDirectory);
    writeWorkbook(source, row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                                  inlineCell("C1", "Descricao da SSA"),
                                  inlineCell("D1", "Data de emissao")}) +
                              row(2, {inlineCell("A2", "202600801"), inlineCell("B2", "APV"),
                                      inlineCell("C2", "First"), inlineCell("D2", "2026-07-01")}));
    std::ofstream{dataDirectory / "ssas.import.db"} << "marker";
    ssa::infra::importing::DataSetupPort failingPort(publishAllButTheDatabase);

    const auto result = failingPort.execute({.action = ssa::ports::DataSetupAction::ImportXlsx,
                                             .projectRoot = projectRoot,
                                             .xlsxFiles = {source}});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE_FALSE(result.ok);
    // The kept-aside notice would name a file that is gone again.
    REQUIRE(result.message == "Falha ao publicar o banco de dados");
    REQUIRE(readFile(dataDirectory / "ssas.import.db") == "marker");
    REQUIRE_FALSE(std::filesystem::exists(dataDirectory / "ssas.analytics.db"));
    REQUIRE_FALSE(std::filesystem::exists(dataDirectory / "ssas.db"));
    for (const auto& entry : std::filesystem::directory_iterator(dataDirectory)) {
        INFO(entry.path().filename().string());
        REQUIRE(entry.path().filename().string().find(".anterior-") == std::string::npos);
    }
}

// The kept name carries the second of the setup; a file kept by a setup in the same second
// (or the next, should the clock turn meanwhile) is never replaced.
TEST_CASE("initial data setup never replaces a file kept aside in the same second") {
    TempDir tempDir;

    const auto projectRoot = ssa::qt::toFileSystemPath(tempDir.path()) / "project";
    const auto dataDirectory = projectRoot / "data";
    std::filesystem::create_directories(dataDirectory);
    std::ofstream{dataDirectory / "ssas.import.db"} << "leftover";
    const auto now = QDateTime::currentDateTime();
    for (const auto& moment : {now, now.addSecs(1)}) {
        std::ofstream{dataDirectory /
                      ("ssas.import.db.anterior-" +
                       moment.toString(QStringLiteral("yyyyMMdd-HHmmss")).toStdString())}
            << "earlier";
    }
    ssa::infra::importing::DataSetupPort port(ssa::platform::publishFileExclusively);

    const auto result = port.execute(
        {.action = ssa::ports::DataSetupAction::CreateEmpty, .projectRoot = projectRoot});

    INFO(result.diagnostic);
    REQUIRE(result.ok);
    std::vector<std::string> kept;
    for (const auto& entry : std::filesystem::directory_iterator(dataDirectory)) {
        if (entry.path().filename().string().starts_with("ssas.import.db.anterior-")) {
            kept.push_back(readFile(entry.path()));
        }
    }
    std::ranges::sort(kept);
    REQUIRE(kept == std::vector<std::string>{"earlier", "earlier", "leftover"});
}

TEST_CASE("P107 initial data setup hands the import warnings to the user") {
    TempDir tempDir;
    const auto root = ssa::qt::toFileSystemPath(tempDir.path());
    const auto first = root / "external" / "A_SSA_06-07-2026_0922AM.xlsx";
    const auto second = root / "external" / "A_SSA_07-07-2026_0922AM.xlsx";
    std::filesystem::create_directories(first.parent_path());
    const auto header =
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")});
    // The same SSA in two snapshots is folded without loss: a notice, not an error.
    writeWorkbook(first,
                  header + row(2, {inlineCell("A2", "202600801"), inlineCell("B2", "APV"),
                                   inlineCell("C2", "First"), inlineCell("D2", "2026-07-01")}));
    writeWorkbook(second,
                  header + row(2, {inlineCell("A2", "202600801"), inlineCell("B2", "SPG"),
                                   inlineCell("C2", "First"), inlineCell("D2", "2026-07-01")}));
    ssa::infra::importing::DataSetupPort port(ssa::platform::publishFileExclusively);

    const auto result = port.execute({.action = ssa::ports::DataSetupAction::ImportXlsx,
                                      .projectRoot = root / "project",
                                      .xlsxFiles = {first, second}});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.ok);
    REQUIRE_FALSE(result.notice.empty());
}

// Slice 4B (F1 at the stored row): a terminal row keeps its state but receives the other fields.
namespace {

    ssa::infra::importing::SsaImportRow
    ssaRow(const std::string& situacao, const std::string& date,
           std::initializer_list<std::pair<const char*, const char*>> extra = {}) {
        ssa::infra::importing::SsaImportRow row{{"numero_ssa", "202600131"},
                                                {"descricao_ssa", "Description"},
                                                {"situacao", situacao},
                                                {"data_planilha", date}};
        for (const auto& [key, value] : extra) {
            row[key] = value;
        }
        return row;
    }

    // One file, one row; `file` only names the observation in the test.
    ssa::infra::importing::ResolvedSsaImportRows
    fileRows(const ssa::infra::importing::SsaImportRow& row, const std::string& /*file*/) {
        ssa::infra::importing::ResolvedSsaImportRows rows;
        rows.rows.push_back(row);
        rows.fieldOwners.push_back(ssa::domain::SsaFieldRanks::ownersOfRow(row));
        return rows;
    }

    std::string storedRow(const std::filesystem::path& dbPath) {
        sqlite3* db = nullptr;
        REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
        const auto row = scalarText(
            db, "SELECT COALESCE(situacao,'') || '|' || COALESCE(descricao_ssa,'') || '|' || "
                "COALESCE(substr(prazo_limite,1,10),'') || '|' || "
                "COALESCE(semana_executada,'') || '|' || "
                "COALESCE(substr(data_planilha,1,10),'') || '|' || COALESCE(campos_rank,'') "
                "FROM ssa_table WHERE numero_ssa='202600131'");
        REQUIRE(sqlite3_close(db) == SQLITE_OK);
        return row;
    }

} // namespace

TEST_CASE("slice 4 one run and separate runs through the resolver give the same stored row") {
    // Four files of one SSA, with crossed dates, a terminal row and a field only some carry.
    struct File {
        std::string name;
        std::string status;
        std::string date;
        std::vector<std::pair<std::string, std::string>> extra;
    };
    const std::vector<File> files{
        {"a.xlsx", "ADM", "2026-07-03", {{"semana_executada", "202603"}}},
        {"b.xlsx", "STE", "2026-07-05", {{"setor_executor", "MEL1"}}},
        {"c.xlsx",
         "ADM",
         "2026-07-04",
         {{"semana_executada", "202604"}, {"prazo_limite", "2026-08-01"}}},
        {"d.xlsx", "ADM", "2026-07-06", {{"descricao_ssa", "Latest text"}}},
    };
    const auto batchOf = [&](const File& file) {
        ssa::infra::importing::SsaImportBatch batch;
        batch.sourcePath = "C:/inbox/" + file.name;
        ssa::infra::importing::SsaImportRow row{{"numero_ssa", "202600131"},
                                                {"descricao_ssa", "Description"},
                                                {"situacao", file.status},
                                                {"data_planilha", file.date}};
        for (const auto& [key, value] : file.extra) {
            row[key] = value;
        }
        batch.rows = {row};
        return batch;
    };
    const auto importSplit = [&](const std::vector<std::size_t>& order, const bool oneRun) {
        QTemporaryDir tempDir;
        REQUIRE(tempDir.isValid());
        const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
        const Writer writer(sqliteWriterAccess(), dbPath, importColumns());
        std::vector<ssa::infra::importing::SsaImportBatch> batches;
        for (const auto index : order) {
            batches.push_back(batchOf(files[index]));
        }
        const ssa::infra::importing::SsaImportConflictResolver resolver;
        if (oneRun) {
            static_cast<void>(
                writer.write(resolver.resolveBySsaNumberKeepingUnkeyedRows(batches), 1, 0, false));
        } else {
            for (const auto& batch : batches) {
                static_cast<void>(writer.write(
                    resolver.resolveBySsaNumberKeepingUnkeyedRows({batch}), 1, 0, false));
            }
        }
        return storedRow(dbPath);
    };

    std::vector<std::size_t> order{0, 1, 2, 3};
    const auto expected = importSplit(order, true);
    REQUIRE(expected.starts_with("STE|Latest text|2026-08-01|202604|2026-07-05|v1\t"));
    do {
        REQUIRE(importSplit(order, true) == expected);
        REQUIRE(importSplit(order, false) == expected);
    } while (std::ranges::next_permutation(order).found);
}

TEST_CASE("slice 4 an incremental import refuses a damaged rank and takes a missing or stale one "
          "as a single observation") {
    TempDir tempDir;
    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const Writer writer(sqliteWriterAccess(), dbPath, importColumns());
    REQUIRE(
        writer.write(fileRows(ssaRow("ADM", "2026-05-01"), "a.xlsx"), 1, 0, false).rowsWritten ==
        1);
    const auto before = storedRow(dbPath);
    const auto incoming =
        fileRows(ssaRow("ADM", "2026-05-02", {{"prazo_limite", "2026-06-01"}}), "b.xlsx");
    const auto change = [&](const char* sql) {
        sqlite3* db = nullptr;
        REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
        REQUIRE(sqlite3_exec(db, sql, nullptr, nullptr, nullptr) == SQLITE_OK);
        REQUIRE(sqlite3_close(db) == SQLITE_OK);
    };

    // A damaged rank text is not trusted: refused, nothing written.
    change("UPDATE ssa_table SET campos_rank = 'v9'");
    REQUIRE_THROWS_AS(writer.write(incoming, 1, 0, false), ssa::ports::OperationError);
    REQUIRE(storedRow(dbPath).starts_with("ADM|Description||"));
    REQUIRE(before.starts_with("ADM|Description||"));

    // A row that never had a rank (written before slice 4) is one observation, not refused.
    change("UPDATE ssa_table SET campos_rank = NULL");
    REQUIRE(writer.write(incoming, 1, 0, false).rowsWritten == 1);
    REQUIRE(storedRow(dbPath).find("|v1\t") != std::string::npos);

    // Another program changed a value and left the rank: it no longer describes the row, so the
    // row is taken as one observation again (not refused) and the rank is rewritten.
    change("UPDATE ssa_table SET descricao_ssa = 'Edited elsewhere'");
    const auto edited =
        fileRows(ssaRow("ADM", "2026-05-03", {{"prazo_limite", "2026-06-02"}}), "c.xlsx");
    REQUIRE(writer.write(edited, 1, 0, false).rowsWritten == 1);
    REQUIRE(storedRow(dbPath).starts_with("ADM|Description|2026-06-02||2026-05-03|v1\t"));
}

TEST_CASE("ssa import update drops originals of columns outside the catalog and keeps the rank "
          "valid") {
    TempDir tempDir;
    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const Writer writer(sqliteWriterAccess(), dbPath, importColumns());
    const auto first = fileRows(ssaRow("ADM", "2026-05-01",
                                       {{"justificativa", "Reason"},
                                        {"valores_originais", R"({"justificativa":" Reason "})"}}),
                                "a.xlsx");
    REQUIRE(writer.write(first, 1, 0, false).rowsWritten == 1);

    // Another program (the Python app) stored the original of a column the C++ catalog lacks.
    sqlite3* db = openDatabase(dbPath);
    REQUIRE(sqlite3_exec(db,
                         "UPDATE ssa_table SET valores_originais = "
                         R"('{"campo_livre":" x ","justificativa":" Reason "}')",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_changes(db) == 1);

    // A newer file really changes the SSA, so the row is rewritten.
    const auto incoming =
        fileRows(ssaRow("ADM", "2026-05-02", {{"prazo_limite", "2026-06-01"}}), "b.xlsx");
    const auto updated = writer.write(incoming, 1, 0, false);
    REQUIRE(updated.rowsWritten == 1);
    REQUIRE(updated.rowsUpdated == 1);
    REQUIRE(storedRow(dbPath).starts_with("ADM|Description|2026-06-01||2026-05-02|v1\t"));
    // The original of the catalog column still applies and stays; the stray key is gone.
    REQUIRE(scalarText(db, "SELECT justificativa FROM ssa_table") == "Reason");
    REQUIRE(scalarText(db, "SELECT valores_originais FROM ssa_table") ==
            R"({"justificativa":" Reason "})");

    // The stored rank describes the row as written: the same data is unchanged, not refused.
    const auto before = storedRow(dbPath);
    const auto repeated = writer.write(incoming, 1, 0, false);
    REQUIRE(repeated.rowsWritten == 0);
    REQUIRE(repeated.rowsUnchanged == 1);
    REQUIRE(storedRow(dbPath) == before);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("P116 an update keeps a non-integer value stored by the Python app and reports it") {
    const auto stored = GENERATE(as<std::string>{}, "2.5", "-");
    TempDir tempDir;
    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const Writer writer(sqliteWriterAccess(), dbPath, importColumns());
    REQUIRE(
        writer.write(fileRows(ssaRow("ADM", "2026-05-01"), "a.xlsx"), 1, 0, false).rowsWritten ==
        1);
    // The Python app before da8d1ea5 stored the cell text of an integer column as it came.
    sqlite3* db = openDatabase(dbPath);
    REQUIRE(sqlite3_exec(db, ("UPDATE ssa_table SET num_reprobaciones = '" + stored + "'").c_str(),
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
    static QStringList reported;
    reported.clear();
    const auto previous =
        qInstallMessageHandler([](QtMsgType, const QMessageLogContext&, const QString& text) {
            if (text.startsWith("Import kept a stored value")) {
                reported << text;
            }
        });
    const auto restore = qScopeGuard([previous] { qInstallMessageHandler(previous); });

    // A newer file changes the SSA without the column: the stored value is carried over as it is.
    const auto incoming =
        fileRows(ssaRow("ADM", "2026-05-02", {{"prazo_limite", "2026-06-01"}}), "b.xlsx");
    const auto updated = writer.write(incoming, 1, 0, false);
    REQUIRE(updated.rowsUpdated == 1);
    REQUIRE(storedRow(dbPath).starts_with("ADM|Description|2026-06-01|"));
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "SELECT num_reprobaciones FROM ssa_table") == stored);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
    REQUIRE(reported == QStringList{QString::fromStdString(
                            "Import kept a stored value that is not an integer: ssa=202600131 "
                            "field=num_reprobaciones stored=\"" +
                            stored + "\"")});
}

// P116, audit of 2026-12-15: only a value the new sheet does not bring is carried over. A sheet
// that brings the same invalid text as the stored one is still refused.
TEST_CASE("P116 a sheet that brings an invalid integer is refused even when it equals the stored "
          "text") {
    TempDir tempDir;
    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const Writer writer(sqliteWriterAccess(), dbPath, importColumns());
    REQUIRE(
        writer.write(fileRows(ssaRow("ADM", "2026-05-01"), "a.xlsx"), 1, 0, false).rowsWritten ==
        1);
    sqlite3* db = openDatabase(dbPath);
    REQUIRE(sqlite3_exec(db, "UPDATE ssa_table SET num_reprobaciones = '2.5'", nullptr, nullptr,
                         nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    const auto incoming =
        fileRows(ssaRow("ADM", "2026-05-02", {{"num_reprobaciones", "2.5"}}), "b.xlsx");
    REQUIRE_THROWS_AS(writer.write(incoming, 1, 0, false), ssa::ports::OperationError);
}

TEST_CASE("sqlite import rejects semantic SSA collisions before mutation") {
    TempDir tempDir;

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const Writer writer(sqliteWriterAccess(), dbPath, importColumns());
    ssa::infra::importing::ResolvedSsaImportRows legacy;
    legacy.rows = {{{"numero_ssa", "202600512"}, {"descricao_ssa", "First"}},
                   {{"numero_ssa", "202600599"}, {"descricao_ssa", "Second"}}};
    REQUIRE(writer.write(legacy, 1, 0, false).rowsWritten == 2);
    sqlite3* db = openDatabase(dbPath);
    REQUIRE(sqlite3_exec(db,
                         "UPDATE ssa_table SET numero_ssa='2026-00512' WHERE "
                         "descricao_ssa='First'",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db,
                         "UPDATE ssa_table SET numero_ssa='202600512.0' WHERE "
                         "descricao_ssa='Second'",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    ssa::infra::importing::ResolvedSsaImportRows incoming;
    incoming.rows.push_back({{"numero_ssa", "202600513"}, {"descricao_ssa", "Must not enter"}});

    REQUIRE_THROWS(writer.write(incoming, 1, 0, false));

    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 2);
    REQUIRE(scalarText(db, "SELECT numero_ssa FROM ssa_table WHERE descricao_ssa='First'") ==
            "2026-00512");
    REQUIRE(scalarText(db, "SELECT numero_ssa FROM ssa_table WHERE descricao_ssa='Second'") ==
            "202600512.0");
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600513'") == 0);
    REQUIRE(scalarText(db, "SELECT sql FROM sqlite_master WHERE "
                           "name='ux_ssa_table_numero_ssa'") == kFullUniqueSsaIndexSql);
    REQUIRE(scalarText(db, "SELECT sql FROM sqlite_master WHERE "
                           "name='idx_ssa_table_import_dirty_canonical'") ==
            kFullDirtyCanonicalLedgerSql);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM sqlite_master WHERE "
                          "name='idx_ssa_table_numero_ssa'") == 0);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("sqlite import normalizes unique legacy SSA values transactionally") {
    TempDir tempDir;

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const Writer writer(sqliteWriterAccess(), dbPath, importColumns());
    ssa::infra::importing::ResolvedSsaImportRows legacy;
    legacy.rows = {{{"numero_ssa", "202600514"}, {"descricao_ssa", "Legacy"}},
                   {{"numero_ssa", "202600515"},
                    {"descricao_ssa", "Child"},
                    {"derivada_de", "202600514"},
                    {"numero_ssa_relacionada_1", "202600514"}}};
    REQUIRE(writer.write(legacy, 1, 0, false).rowsWritten == 2);
    sqlite3* db = openDatabase(dbPath);
    REQUIRE(sqlite3_exec(db,
                         "UPDATE ssa_table SET numero_ssa='2026-00514.0' WHERE "
                         "numero_ssa='202600514'",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db,
                         "UPDATE ssa_table SET derivada_de='2026-00514.0', "
                         "numero_ssa_relacionada_1='2026-00514.0' WHERE "
                         "numero_ssa='202600515'",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    ssa::infra::importing::ResolvedSsaImportRows incoming;
    incoming.rows.push_back({{"numero_ssa", "202600516"}, {"descricao_ssa", "Incoming"}});
    const auto summary = writer.write(incoming, 1, 0, false);
    REQUIRE(summary.rowsWritten == 3);
    REQUIRE(summary.rowsUpdated == 2);

    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600514'") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='2026-00514.0'") == 0);
    REQUIRE(scalarText(db, "SELECT derivada_de FROM ssa_table WHERE numero_ssa='202600515'") ==
            "202600514");
    REQUIRE(scalarText(db, "SELECT numero_ssa_relacionada_1 FROM ssa_table WHERE "
                           "numero_ssa='202600515'") == "202600514");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("sqlite import normalizes a legacy SSA number whose related SSA stays invalid text") {
    // Scan 2026-11-11: the row stays in the ledger index after its number is normalized; the
    // normalization cursor must not visit it twice and report a false semantic collision.
    TempDir tempDir;

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const Writer writer(sqliteWriterAccess(), dbPath, importColumns());
    ssa::infra::importing::ResolvedSsaImportRows legacy;
    legacy.rows = {{{"numero_ssa", "202600514"},
                    {"descricao_ssa", "Legacy"},
                    {"numero_ssa_relacionada_1", "INVALID-REF"}}};
    REQUIRE(writer.write(legacy, 1, 0, false).rowsWritten == 1);
    sqlite3* db = openDatabase(dbPath);
    REQUIRE(sqlite3_exec(db,
                         "UPDATE ssa_table SET numero_ssa='2026-00514.0' WHERE "
                         "numero_ssa='202600514'",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    ssa::infra::importing::ResolvedSsaImportRows incoming;
    incoming.rows.push_back({{"numero_ssa", "202600516"}, {"descricao_ssa", "Incoming"}});
    const auto summary = writer.write(incoming, 1, 0, false);
    REQUIRE(summary.rowsUpdated == 1);

    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "SELECT numero_ssa_relacionada_1 FROM ssa_table WHERE "
                           "numero_ssa='202600514'") == "INVALID-REF");
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600516'") == 1);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("sqlite import fails closed for embedded-NUL identities and references") {
    struct EmbeddedNulCase {
        bool identity;
        bool blob;
    };
    const EmbeddedNulCase testCases[] = {
        {.identity = true, .blob = false},
        {.identity = true, .blob = true},
        {.identity = false, .blob = false},
        {.identity = false, .blob = true},
    };

    for (const auto testCase : testCases) {
        DYNAMIC_SECTION((testCase.identity ? "identity" : "reference")
                        << " stored as " << (testCase.blob ? "BLOB" : "TEXT")) {
            QTemporaryDir tempDir;
            REQUIRE(tempDir.isValid());

            const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
            const Writer writer(sqliteWriterAccess(), dbPath, importColumns());
            ssa::infra::importing::ResolvedSsaImportRows seed;
            if (testCase.identity) {
                seed.rows.push_back({{"numero_ssa", "202600681"}, {"descricao_ssa", "Target"}});
            } else {
                seed.rows = {{{"numero_ssa", "202600680"}, {"descricao_ssa", "Parent"}},
                             {{"numero_ssa", "202600681"},
                              {"descricao_ssa", "Target"},
                              {"derivada_de", "202600680"}}};
            }
            REQUIRE(writer.write(seed, 1, 0, false).rowsWritten == seed.rows.size());

            const auto column = testCase.identity ? "numero_ssa" : "derivada_de";
            const auto selector =
                testCase.identity ? "descricao_ssa='Target'" : "numero_ssa='202600681'";
            const auto updateSql =
                "UPDATE ssa_table SET " + std::string{column} + "=? WHERE " + selector;
            const auto typeSql =
                "SELECT typeof(" + std::string{column} + ") FROM ssa_table WHERE " + selector;
            const auto byteLengthSql = "SELECT length(CAST(" + std::string{column} +
                                       " AS BLOB)) FROM ssa_table WHERE " + selector;
            const auto storageLengthSql =
                "SELECT length(" + std::string{column} + ") FROM ssa_table WHERE " + selector;
            const auto hexSql =
                "SELECT hex(" + std::string{column} + ") FROM ssa_table WHERE " + selector;
            std::string invalidValue{"202600680"};
            invalidValue.push_back('\0');
            invalidValue.append("suffix");

            sqlite3* db = nullptr;
            REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
            executeBoundBytes(db, updateSql.c_str(), invalidValue, testCase.blob);
            const std::string expectedType = testCase.blob ? "blob" : "text";
            REQUIRE(scalarText(db, typeSql.c_str()) == expectedType);
            REQUIRE(scalarInt(db, byteLengthSql.c_str()) == static_cast<int>(invalidValue.size()));
            REQUIRE(scalarInt(db, storageLengthSql.c_str()) ==
                    (testCase.blob ? static_cast<int>(invalidValue.size()) : 9));
            const auto rawHex = scalarText(db, hexSql.c_str());
            REQUIRE_FALSE(rawHex.empty());
            REQUIRE(sqlite3_close(db) == SQLITE_OK);

            ssa::infra::importing::ResolvedSsaImportRows incoming;
            incoming.rows.push_back(
                {{"numero_ssa", "202600682"}, {"descricao_ssa", "Must not enter"}});
            CHECK_THROWS(writer.write(incoming, 1, 0, false));

            REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
            CHECK(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600682'") ==
                  0);
            CHECK(scalarText(db, typeSql.c_str()) == expectedType);
            CHECK(scalarInt(db, byteLengthSql.c_str()) == static_cast<int>(invalidValue.size()));
            CHECK(scalarText(db, hexSql.c_str()) == rawHex);
            REQUIRE(sqlite3_close(db) == SQLITE_OK);
        }
    }
}

// P175 (2026-12-16): the consolidation counters of the summary had no assert before the marking
// moved out of rescanInternal (consolidateRescan) and importDiscoveredFiles
// (markConsolidatedOutcomes). Pins today's behavior of both paths, including their one
// difference: a workbook without rows is "consolidated" after a rescan, not after an import.
TEST_CASE("the summary counts consolidated, no-survivor and preserved workbooks after a run") {
    const auto mode = GENERATE(std::string_view{"external"}, std::string_view{"incremental"});
    INFO(mode);
    const Workspace workspace;
    const auto& [tempDir, root, inputDirectory, dbPath] = workspace;
    const auto sourceDirectory = mode == "external" ? root / "external" : inputDirectory;
    std::filesystem::create_directories(sourceDirectory);
    const auto header =
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")});
    const auto valid = sourceDirectory / "valid.xlsx";
    const auto empty = sourceDirectory / "empty.xlsx";
    writeWorkbook(
        valid, header + row(2, {inlineCell("A2", "202600140"), inlineCell("B2", "ASE"),
                                inlineCell("C2", "Linha valida"), inlineCell("D2", "2026-07-01")}));
    writeWorkbook(empty, header);
    Port port(inputDirectory, dbPath, importColumns());

    const auto result = mode == "external" ? port.importExternalFiles({.files = {valid, empty}})
                                           : port.rescan({ssa::ports::RescanMode::Incremental});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.ok());
    REQUIRE(result.importSummary);
    const auto& summary = *result.importSummary;
    REQUIRE(summary.files.size() == 2);
    CHECK(summary.consolidated == 1);
    CHECK(summary.noSurvivor == 1);
    CHECK(summary.preserved == 0);
    for (const auto& file : summary.files) {
        INFO(file.source);
        const bool hasRows = file.source.ends_with("valid.xlsx");
        CHECK(file.noSurvivor == !hasRows);
        CHECK(file.consolidated == (hasRows || mode == "incremental"));
    }
}

TEST_CASE("incremental rescan consolidates only committed input workbooks") {
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto processedDirectory = inputDirectory / "processadas";
    const auto noSurvivorDirectory = processedDirectory / "nosurvivor";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    ssa::infra::importing::ResolvedSsaImportRows previous;
    previous.rows.push_back({{"numero_ssa", "202600119"}, {"descricao_ssa", "Anterior"}});
    const Writer writer(sqliteWriterAccess(), dbPath, importColumns());
    REQUIRE(writer.write(previous, 1, 0, false).rowsWritten == 1);

    const auto validWorkbook = inputDirectory / "valid.xlsx";
    writeWorkbook(
        validWorkbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600120"), inlineCell("B2", "ASE"),
                    inlineCell("C2", "Linha valida"), inlineCell("D2", "2026-07-01")}));
    const auto emptyWorkbook = inputDirectory / "empty.xlsx";
    writeWorkbook(
        emptyWorkbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}));
    const auto unknown = inputDirectory / "pending.txt";
    {
        std::ofstream output(unknown);
        output << "pending";
    }

    Port port(inputDirectory, dbPath, importColumns());
    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE_FALSE(result.warning);
    REQUIRE(std::filesystem::exists(processedDirectory / "valid.xlsx"));
    REQUIRE(std::filesystem::exists(noSurvivorDirectory / "empty.xlsx"));
    REQUIRE(std::filesystem::exists(unknown));
    REQUIRE_FALSE(std::filesystem::exists(validWorkbook));
    REQUIRE_FALSE(std::filesystem::exists(emptyWorkbook));

    sqlite3* db = openDatabase(dbPath);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 2);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600119'") == 1);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("rescan keeps an open reader attached to the published database") {
    const Workspace workspace;
    const auto& [tempDir, root, inputDirectory, dbPath] = workspace;
    ssa::infra::importing::ResolvedSsaImportRows seedRows;
    seedRows.rows.push_back({{"numero_ssa", "202600125"}, {"descricao_ssa", "Linha anterior"}});
    const ssa::infra::sqlite::SqliteSsaImportWriter seedWriter(sqliteWriterAccess(), dbPath,
                                                               importColumns());
    REQUIRE(seedWriter.write(seedRows, 1, 0, false).rowsWritten == 1);

    sqlite3* openReader = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &openReader) == SQLITE_OK);
    REQUIRE(scalarInt(openReader, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600125'") ==
            1);

    const auto workbook = inputDirectory / "open-reader.xlsx";
    writeWorkbook(
        workbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600126"), inlineCell("B2", "ASE"),
                    inlineCell("C2", "Published to open reader"), inlineCell("D2", "2026-07-01")}));
    Port port(inputDirectory, dbPath, importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE_FALSE(result.warning);
    REQUIRE_FALSE(std::filesystem::exists(workbook));
    REQUIRE(std::filesystem::exists(inputDirectory / "processadas" / workbook.filename()));
    REQUIRE(scalarInt(openReader, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600125'") ==
            1);
    REQUIRE(scalarInt(openReader, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600126'") ==
            1);
    REQUIRE(scalarText(openReader, "PRAGMA integrity_check") == "ok");
    REQUIRE(sqlite3_close(openReader) == SQLITE_OK);
    REQUIRE_FALSE(std::filesystem::exists(dbPath.string() + "-journal"));
    REQUIRE_FALSE(std::filesystem::exists(dbPath.string() + "-wal"));
    REQUIRE_FALSE(std::filesystem::exists(dbPath.string() + "-shm"));
}

// P175 (2026-12-16): the sweep of working copies a killed rescan left had no test before its
// code moved out of rescanInternal. Only copies of this database go; another database's stays.
TEST_CASE("a rescan removes the working copy a killed rescan of the same database left") {
    const Workspace workspace;
    const auto& [tempDir, root, inputDirectory, dbPath] = workspace;
    const auto databaseDirectory = dbPath.parent_path();
    const auto ownPrefix = ".ssa-rescan-" + dbPath.filename().string() + "-";
    const auto abandoned = databaseDirectory / (ownPrefix + "AbCdEf");
    const auto otherDatabaseCopy = databaseDirectory / ".ssa-rescan-other.db-AbCdEf";
    std::filesystem::create_directories(abandoned);
    std::filesystem::create_directories(otherDatabaseCopy);
    {
        std::ofstream output(abandoned / dbPath.filename());
        output << "left by a killed rescan";
    }
    // A plain file with the same prefix is no working copy (review 2026-12-16).
    const auto plainFile = databaseDirectory / (ownPrefix + "plain.txt");
    {
        std::ofstream output(plainFile);
        output << "not a rescan copy";
    }
    writeWorkbook(
        inputDirectory / "after-a-killed-rescan.xlsx",
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2,
                {inlineCell("A2", "202600127"), inlineCell("B2", "ASE"),
                 inlineCell("C2", "Depois da copia abandonada"), inlineCell("D2", "2026-07-01")}));
    Port port(inputDirectory, dbPath, importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE_FALSE(std::filesystem::exists(abandoned));
    REQUIRE(std::filesystem::is_directory(otherDatabaseCopy));
    std::size_t ownCopiesLeft = 0;
    for (const auto& entry : std::filesystem::directory_iterator(databaseDirectory)) {
        ownCopiesLeft +=
            entry.is_directory() && entry.path().filename().string().starts_with(ownPrefix) ? 1 : 0;
    }
    REQUIRE(ownCopiesLeft == 0);
    REQUIRE(std::filesystem::is_regular_file(plainFile));
}

TEST_CASE("spreadsheet import workflow rejects a second instance before discovery") {
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    QLockFile heldLock(ssa::qt::toQString(root / ".ssa_import.lock"));
    heldLock.setStaleLockTime(0);
    REQUIRE(heldLock.tryLock(0));
    const auto workbook = inputDirectory / "pending.xlsx";
    std::filesystem::create_directories(inputDirectory);
    createSparseFile(workbook, 0);
    Port port(inputDirectory, dbPath, importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(result.message.starts_with("import_already_running"));
    requireClassificationMessage(result);
    REQUIRE(std::filesystem::exists(workbook));
    REQUIRE_FALSE(std::filesystem::exists(dbPath));
}

// Owner 2026-12-17 (P185, "chave por dentro"): the result names the process that holds the
// import lock, for the screen to say which one to close.
TEST_CASE("spreadsheet import workflow names the process that holds the import lock") {
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    QLockFile heldLock(ssa::qt::toQString(root / ".ssa_import.lock"));
    heldLock.setStaleLockTime(0);
    REQUIRE(heldLock.tryLock(0));
    std::filesystem::create_directories(inputDirectory);
    createSparseFile(inputDirectory / "pending.xlsx", 0);
    Port port(inputDirectory, root / "data" / "ssas.db", importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    CAPTURE(result.message);
    REQUIRE(result.message.starts_with("import_already_running holder_pid=" +
                                       std::to_string(QCoreApplication::applicationPid()) + " "));
}

// P185 (owner 2026-12-17, lock review): a crash leaves the import lock file behind; the next import
// takes it over because its owner process is gone, instead of reporting another import running.
TEST_CASE("spreadsheet import workflow takes over the import lock of a process that died") {
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    std::filesystem::create_directories(inputDirectory);
    const auto lockPath = ssa::qt::toQString(root / ".ssa_import.lock");
    QByteArray content;
    {
        QLockFile genuine(lockPath);
        REQUIRE(genuine.tryLock());
        QFile written(lockPath);
        REQUIRE(written.open(QIODevice::ReadOnly));
        content = written.readAll();
    }
    // A genuine record of this host and boot whose owner process id does not exist.
    content.replace(0, content.indexOf('\n'), "2147483644");
    {
        QFile crashed(lockPath);
        REQUIRE(crashed.open(QIODevice::WriteOnly));
        REQUIRE(crashed.write(content) == content.size());
    }
    Port port(inputDirectory, root / "data" / "ssas.db", importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    CAPTURE(result.message);
    REQUIRE_FALSE(result.message.starts_with("import_already_running"));
    REQUIRE_FALSE(result.message.starts_with("import_lock_failed"));
}

// Review of PR #22: a cancel during the wait for either lock ends the import as canceled,
// for the import and for the chosen file, and leaves the database alone.
TEST_CASE(
    "spreadsheet import workflow cancel during a lock wait marks the import and file canceled") {
    constexpr std::chrono::milliseconds kStillWaiting{50};
    constexpr std::chrono::milliseconds kCancelReach{500};
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    const auto workbook = root / "pending.xlsx";
    createSparseFile(workbook, 0);
    QLockFile corpusLock(ssa::qt::toQString(root / ".ssa_import.lock"));
    corpusLock.setStaleLockTime(0);
    std::unique_ptr<ssa::infra::sqlite::SqliteDatabaseWriteLock> databaseLock;
    SECTION("the import lock is held") {
        REQUIRE(corpusLock.tryLock(0));
    }
    SECTION("the database write lock is held") {
        databaseLock = std::make_unique<ssa::infra::sqlite::SqliteDatabaseWriteLock>(dbPath);
        REQUIRE(databaseLock->acquired());
    }
    Port port(inputDirectory, dbPath, importColumns());
    std::stop_source stopSource;
    auto operation = std::async(std::launch::async, [&] {
        return port.importExternalFiles({.files = {workbook}}, stopSource.get_token());
    });

    REQUIRE(operation.wait_for(kStillWaiting) == std::future_status::timeout);
    stopSource.request_stop();
    REQUIRE(operation.wait_for(kCancelReach) == std::future_status::ready);
    const auto result = operation.get();

    CAPTURE(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Canceled);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->files.size() == 1);
    REQUIRE(result.importSummary->files[0].status == ssa::ports::ImportFileStatus::Canceled);
    REQUIRE(std::filesystem::exists(workbook));
    REQUIRE_FALSE(std::filesystem::exists(dbPath));
    if (databaseLock) {
        // The import lock it took while waiting for the database is released again.
        REQUIRE(corpusLock.tryLock(0));
    }
}

#ifdef _WIN32
// Import, lock and database on a network share. Runs only when CMake has
// SSA_ENABLE_WINDOWS_UNC_CONTRACT=ON, with SSA_WINDOWS_UNC_TEST_ROOT naming a writable share.
// Back since 2026-12-24 (P200): c6de10a2 cut it and left its CMake entry with nothing to run.
TEST_CASE("Windows UNC same-machine share import contract", "[windows-unc]") {
    const QString shareRoot =
        QDir::fromNativeSeparators(qEnvironmentVariable("SSA_WINDOWS_UNC_TEST_ROOT"));
    const auto shareSegments = shareRoot.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    REQUIRE(shareRoot.startsWith(QStringLiteral("//")));
    REQUIRE(shareSegments.size() >= 2);
    REQUIRE(shareSegments.front() != QStringLiteral("?"));
    REQUIRE(shareSegments.front() != QStringLiteral("."));

    const QTemporaryDir tempDir(shareRoot + QString::fromUtf8("/ssa_windows_unc_\xC3\xA7_XXXXXX"));
    REQUIRE(tempDir.isValid());
    const auto root = ssa::qt::toFileSystemPath(tempDir.path());
    const auto inputDirectory = root / "docs_entrada";
    const auto processedDirectory = inputDirectory / "processadas";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto writeSheet = [](const std::filesystem::path& path, const char* number) {
        writeWorkbook(
            path,
            row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                    inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
                row(2, {inlineCell("A2", number), inlineCell("B2", "ASE"),
                        inlineCell("C2", "Pasta de rede"), inlineCell("D2", "2026-07-19")}));
    };
    const auto requireDatabaseWith = [&dbPath](const int ssaCount, const char* lastNumber) {
        const ssa::infra::sqlite::SqliteConnection verification(
            dbPath, ssa::infra::sqlite::SqliteOpenMode::ReadOnly);
        REQUIRE(scalarText(verification.handle(), "PRAGMA integrity_check") == "ok");
        REQUIRE(scalarInt(verification.handle(), "SELECT COUNT(*) FROM ssa_table") == ssaCount);
        REQUIRE(scalarText(verification.handle(), "SELECT MAX(numero_ssa) FROM ssa_table") ==
                lastNumber);
    };
    Port port(inputDirectory, dbPath, importColumns());

    const auto firstWorkbook = inputDirectory / "unc-first.xlsx";
    writeSheet(firstWorkbook, "202600801");
    const auto first = port.rescan({ssa::ports::RescanMode::Full});
    INFO(first.message);
    INFO(first.diagnostic);
    REQUIRE(first.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE_FALSE(std::filesystem::exists(firstWorkbook));
    REQUIRE(std::filesystem::exists(processedDirectory / firstWorkbook.filename()));
    requireDatabaseWith(1, "202600801");

    const auto secondWorkbook = inputDirectory / "unc-second.xlsx";
    writeSheet(secondWorkbook, "202600802");
    QLockFile heldLock(ssa::qt::toQString(root / ".ssa_import.lock"));
    heldLock.setStaleLockTime(0);
    REQUIRE(heldLock.tryLock(0));
    const auto locked = port.rescan({ssa::ports::RescanMode::Full});
    INFO(locked.message);
    INFO(locked.diagnostic);
    REQUIRE(locked.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(locked.message.starts_with("import_already_running"));
    requireClassificationMessage(locked);
    REQUIRE(std::filesystem::exists(secondWorkbook));
    heldLock.unlock();

    // A full rescan reads the root and processadas/, so both SSAs are there.
    const auto resumed = port.rescan({ssa::ports::RescanMode::Full});
    INFO(resumed.message);
    INFO(resumed.diagnostic);
    REQUIRE(resumed.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE_FALSE(std::filesystem::exists(secondWorkbook));
    REQUIRE(std::filesystem::exists(processedDirectory / secondWorkbook.filename()));
    requireDatabaseWith(2, "202600802");
}
#endif

// The real report of 12-06-2026 has a 40 MB sharedStrings.xml and a 80 MB sheet (120 MB of XML
// in a 21 MB zip). The limits were 32 MB per held entry, 96 MB per streamed entry and 96 MB in
// total, so it was rejected with "xlsx entry too large". Same profile here.
TEST_CASE("P86 rescan staging has no total size limit across the input and processed folders") {
    TempDir tempDir;

    constexpr std::uintmax_t maxFileBytes = 128ULL * 1024ULL * 1024ULL;
    const auto inputDirectory =
        std::filesystem::path{tempDir.path().toStdString()} / "docs_entrada";
    const auto processedDirectory = inputDirectory / "processadas";
    std::filesystem::create_directories(processedDirectory);
    // Nine files at the per-file limit pass 1 GiB; the rescan lists them without copying.
    for (std::size_t index = 0; index < 8; ++index) {
        createSparseFile(inputDirectory / ("input_" + std::to_string(index) + ".xlsx"),
                         maxFileBytes);
    }
    createSparseFile(processedDirectory / "processed.xlsx", maxFileBytes);
    const ssa::infra::importing::ImportFileStager stager(inputDirectory);

    const auto result = stager.stageInputFiles({}, true);

    INFO(result.diagnostic);
    REQUIRE(result.rejectionReason.empty());
    REQUIRE_FALSE(result.operationalFailure);
    REQUIRE(result.files.size() == 9);
}

TEST_CASE("spreadsheet import workflow full rescan replaces existing rows") {
    const Workspace workspace;
    const auto& [tempDir, root, inputDirectory, dbPath] = workspace;

    const auto workbook = inputDirectory / "first.xlsx";
    writeWorkbook(
        workbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600010"), inlineCell("B2", "ASE"),
                    inlineCell("C2", "Linha nova"), inlineCell("D2", "2026-07-01")}));

    const auto noSurvivorDirectory = inputDirectory / "processadas" / "nosurvivor";
    std::filesystem::create_directories(noSurvivorDirectory);
    writeWorkbook(noSurvivorDirectory / "ignored.xlsx",
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                          inlineCell("C1", "Descricao da SSA")}) +
                      row(2, {inlineCell("A2", "202600011"), inlineCell("B2", "ASE"),
                              inlineCell("C2", "Nao deve voltar")}));

    Port port(inputDirectory, dbPath, importColumns());
    const auto first = port.rescan({ssa::ports::RescanMode::Full});
    INFO(first.message);
    INFO(first.diagnostic);
    REQUIRE(first.ok());
    REQUIRE(std::filesystem::exists(inputDirectory / "processadas" / "first.xlsx"));
    REQUIRE_FALSE(std::filesystem::exists(workbook));
    const auto second = port.rescan({ssa::ports::RescanMode::Full});
    INFO(second.message);
    INFO(second.diagnostic);
    REQUIRE(second.ok());

    sqlite3* db = openDatabase(dbPath);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600011'") == 0);
    // Like the Python app's new database: the second full rescan restarts ids and sequence.
    REQUIRE(scalarInt(db, "SELECT id FROM ssa_table") == 1);
    REQUIRE(scalarInt(db, "SELECT seq FROM sqlite_sequence WHERE name='ssa_table'") == 1);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

// P175 (2026-12-16): the ssa_* counts of a full rescan in the message had no test before their
// code moved out of rescanInternal. They match the summary and come before " ignored=".
TEST_CASE("a full rescan reports the SSA changes in its message before the file classification") {
    const Workspace workspace;
    const auto& [tempDir, root, inputDirectory, dbPath] = workspace;
    const auto header =
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")});
    writeWorkbook(inputDirectory / "first.xlsx",
                  header +
                      row(2, {inlineCell("A2", "202600030"), inlineCell("B2", "ASE"),
                              inlineCell("C2", "Ja no banco"), inlineCell("D2", "2026-07-01")}));
    Port port(inputDirectory, dbPath, importColumns());
    REQUIRE(port.rescan({ssa::ports::RescanMode::Full}).ok());
    writeWorkbook(inputDirectory / "second.xlsx",
                  header + row(2, {inlineCell("A2", "202600031"), inlineCell("B2", "ASE"),
                                   inlineCell("C2", "Nova"), inlineCell("D2", "2026-07-02")}));

    const auto result = port.rescan({ssa::ports::RescanMode::Full});

    INFO(result.message);
    REQUIRE(result.ok());
    REQUIRE(result.importSummary);
    const auto& summary = *result.importSummary;
    REQUIRE(summary.inserts == 1);
    const auto counts = " ssa_inserted=" + std::to_string(summary.inserts) +
                        " ssa_updated=" + std::to_string(summary.updates) +
                        " ssa_verified=" + std::to_string(summary.verified) +
                        " ssa_unchanged=" + std::to_string(summary.unchangedRows);
    const auto countsAt = result.message.find(counts);
    REQUIRE(countsAt != std::string::npos);
    const auto ignoredAt = result.message.rfind(" ignored=");
    REQUIRE(ignoredAt != std::string::npos);
    REQUIRE(countsAt < ignoredAt);
    std::size_t newFileInserts = 0;
    for (const auto& file : summary.files) {
        newFileInserts += file.source.ends_with("second.xlsx") ? file.inserts : 0;
    }
    REQUIRE(newFileInserts == 1);
    // Validation review: the rebuilt table writes every row as new, so only the
    // exact values show that the classification replaced the totals, per file and in the message.
    REQUIRE(summary.updates == 0);
    REQUIRE(summary.verified == 0);
    REQUIRE(summary.unchangedRows == 1);
    REQUIRE(countsAt + counts.size() == ignoredAt);
    REQUIRE(counts == " ssa_inserted=1 ssa_updated=0 ssa_verified=0 ssa_unchanged=1");
    REQUIRE(summary.files.size() == 2);
    for (const auto& file : summary.files) {
        INFO(file.source);
        const bool isNew = file.source.ends_with("second.xlsx");
        REQUIRE(file.inserts == (isNew ? 1U : 0U));
        REQUIRE(file.unchangedRows == (isNew ? 0U : 1U));
    }
}

TEST_CASE("spreadsheet workflow skips a cover sheet and imports the following data sheet") {
    const Workspace workspace;
    const auto& [tempDir, root, inputDirectory, dbPath] = workspace;
    const auto workbook = inputDirectory / "two-sheets.xlsx";
    const auto header = row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                                inlineCell("C1", "Data Cadastro")});
    const auto firstData =
        row(2, {inlineCell("A2", "202600321"), inlineCell("B2", "Imported from sheet two"),
                inlineCell("C2", "2026-07-14")});
    const auto secondData =
        row(2, {inlineCell("A2", "202600322"), inlineCell("B2", "Imported from sheet three"),
                inlineCell("C2", "2026-07-14")});
    writeWorkbookSheets(workbook, {row(1, {inlineCell("A1", "SAM report cover")}),
                                   header + firstData, header + secondData});
    Port port(inputDirectory, dbPath, importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->validRows == 2);
    REQUIRE(result.importSummary->inserts == 2);
    sqlite3* db = openDatabase(dbPath);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 2);
    REQUIRE(scalarText(db, "SELECT descricao_ssa FROM ssa_table WHERE numero_ssa='202600321'") ==
            "Imported from sheet two");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("deviation report row label does not overwrite the deviation count") {
    const Workspace workspace;
    const auto& [tempDir, root, inputDirectory, dbPath] = workspace;
    // An older "SSAs em Desvio" export stored the count ("Numero de Desvios").
    ssa::infra::importing::ResolvedSsaImportRows seedRows;
    seedRows.rows.push_back(
        {{"numero_ssa", "202208334"},
         {"descricao_ssa", "Deviated"},
         {"data_cadastro", "2026-07-14"},
         {"numero_desvios", "3"},
         {"arquivo_origem", "SSAs em Desvio na Programacao_19-10-2026_0900AM.xlsx"}});
    const ssa::infra::sqlite::SqliteSsaImportWriter seedWriter(sqliteWriterAccess(), dbPath,
                                                               importColumns());
    REQUIRE(seedWriter.write(seedRows, 1, 0, false).rowsWritten == 1);
    // "SSAs com Desvio" lists one row per deviation; "Desvio #1" is the row label.
    writeWorkbook(inputDirectory / "SSAs com Desvio na Programacao_20-10-2026_1153AM.xlsx",
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                          inlineCell("C1", "Data Cadastro"), inlineCell("D1", "Desvio")}) +
                      row(2, {inlineCell("A2", "202208334"), inlineCell("B2", "Deviated"),
                              inlineCell("C2", "2026-07-14"), inlineCell("D2", "Desvio #1")}));
    Port port(inputDirectory, dbPath, importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    sqlite3* db = openDatabase(dbPath);
    REQUIRE(scalarText(db, "SELECT numero_desvios FROM ssa_table WHERE numero_ssa='202208334'") ==
            "3");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

// Real case: a UTR points list in the input folder rejected a 2,119-workbook full rescan and
// left the database empty, because its generic headers (description...) looked like an SSA sheet.
namespace {

    void writeSsaWorkbook(const std::filesystem::path& path, const std::string& number,
                          const std::string& situacao, const std::string& description) {
        writeWorkbook(
            path,
            row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                    inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
                row(2, {inlineCell("A2", number), inlineCell("B2", situacao),
                        inlineCell("C2", description), inlineCell("D2", "2026-07-01")}));
    }

    // One workbook with a row for each of `count` SSAs from `firstNumber`, all in one situation.
    void writeSsasWorkbook(const std::filesystem::path& path, const int firstNumber,
                           const int count, const std::string& situacao) {
        auto rows =
            row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                    inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")});
        for (int index = 0; index < count; ++index) {
            const auto line = std::to_string(index + 2);
            rows += row(index + 2,
                        {inlineCell(("A" + line).c_str(), std::to_string(firstNumber + index)),
                         inlineCell(("B" + line).c_str(), situacao),
                         inlineCell(("C" + line).c_str(), "Row"),
                         inlineCell(("D" + line).c_str(), "2026-07-01")});
        }
        writeWorkbook(path, rows);
    }

} // namespace

// Slice 4 (L1): two files with the same date and time and different content must be settled
// together, by the content of the whole row, not one in each batch of 64 where the second would
// be merged field by field into the first.
TEST_CASE("selection above 64 files never splits files of the same date between two batches") {
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto writeTwoFields = [](const std::filesystem::path& path, const std::string& number,
                                   const std::string& description, const std::string& requester) {
        writeWorkbook(
            path, row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                          inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao"),
                          inlineCell("E1", "Solicitante")}) +
                      row(2, {inlineCell("A2", number), inlineCell("B2", "ADM"),
                              inlineCell("C2", description), inlineCell("D2", "2026-07-01"),
                              inlineCell("E2", requester)}));
    };
    // The same date and time in the name: they sort next to each other, after the 63 fillers.
    const auto first = root / "SSA_10-07-2026_0900AM.xlsx";
    const auto second = root / "SSA_10-07-2026_0900AM (1).xlsx";
    writeTwoFields(first, "202600941", "Zeta", "Ana");
    writeTwoFields(second, "202600941", "Alfa", "Zeca");
    std::vector<std::filesystem::path> selection;
    for (int index = 0; index < 63; ++index) {
        selection.push_back(root / ("SSA_05-07-2026_0900AM (" + std::to_string(index) + ").xlsx"));
        writeSsaWorkbook(selection.back(), std::to_string(202601100 + index), "ADM", "Filler");
    }
    selection.push_back(first);
    selection.push_back(second);

    const auto dbPath = root / "split" / "ssas.db";
    std::filesystem::create_directories(dbPath.parent_path());
    Port port(dbPath.parent_path() / "docs_entrada", dbPath, importColumns(), false);
    const auto result = port.importExternalFiles({.files = selection});
    INFO(result.message);
    REQUIRE(result.ok());
    REQUIRE(result.message.find("batches=") != std::string::npos);

    // The same two files imported alone, in one batch: the row whose content wins is taken whole.
    writeTwoFields(first, "202600941", "Zeta", "Ana");
    writeTwoFields(second, "202600941", "Alfa", "Zeca");
    const auto aloneDb = root / "alone" / "ssas.db";
    std::filesystem::create_directories(aloneDb.parent_path());
    ssa::infra::importing::SpreadsheetImportWorkflowPort alone(
        aloneDb.parent_path() / "docs_entrada", aloneDb, importColumns(), false);
    REQUIRE(alone.importExternalFiles({.files = {first, second}}).ok());

    const auto sql = "SELECT descricao_ssa || '|' || solicitante FROM ssa_table "
                     "WHERE numero_ssa='202600941'";
    sqlite3* db = openDatabase(dbPath);
    const auto split = scalarText(db, sql);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
    REQUIRE(sqlite3_open(aloneDb.string().c_str(), &db) == SQLITE_OK);
    const auto together = scalarText(db, sql);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
    REQUIRE(together == "Zeta|Ana");
    REQUIRE(split == together);
}

TEST_CASE("P204 the import summary names the SSA and the files of an open row newer than a "
          "terminal one") {
    // One run: the resolver sees both rows. Two runs: the writer sees the stored terminal row.
    const bool oneRun = GENERATE(true, false);
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto terminal = root / "SSA_05-07-2026_0900AM.xlsx";
    const auto open = root / "SSA_10-07-2026_0900AM.xlsx";
    writeSsaWorkbook(terminal, "202600951", "STE", "Done");
    writeSsaWorkbook(open, "202600951", "ADM", "Open again");
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(dbPath.parent_path());
    Port port(dbPath.parent_path() / "docs_entrada", dbPath, importColumns(), false);
    std::vector<std::filesystem::path> files{open};
    if (oneRun) {
        files.insert(files.begin(), terminal);
    } else {
        REQUIRE(port.importExternalFiles({.files = {terminal}}).ok());
    }

    const auto result = port.importExternalFiles({.files = files});

    INFO(result.message);
    REQUIRE(result.ok());
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->openAfterTerminalRows == 1);
    REQUIRE(result.importSummary->openAfterTerminalExamples.size() == 1);
    const auto& example = result.importSummary->openAfterTerminalExamples.front();
    CHECK(example.ssa == "202600951");
    CHECK(example.openSituation == "ADM");
    CHECK(example.openFile == "SSA_10-07-2026_0900AM.xlsx");
    CHECK(example.terminalSituation == "STE");
    CHECK(example.terminalFile == "SSA_05-07-2026_0900AM.xlsx");
}

// Review 2026-12-24 of P204: the example had only the situation of the terminal row it
// names, and the report said the SSA stayed in it; the newest terminal row decides.
TEST_CASE("P204 the import summary tells the situation the SSA ends with when a newer terminal "
          "row decides it") {
    // One run: the three rows are folded together. Two runs: the oldest terminal row is stored.
    const bool oneRun = GENERATE(true, false);
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto finished = root / "SSA_05-07-2026_0900AM.xlsx";
    const auto open = root / "SSA_10-07-2026_0900AM.xlsx";
    const auto canceled = root / "SSA_15-07-2026_0900AM.xlsx";
    writeSsaWorkbook(finished, "202600953", "STE", "Done");
    writeSsaWorkbook(open, "202600953", "ADM", "Open again");
    writeSsaWorkbook(canceled, "202600953", "SCA", "Canceled");
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(dbPath.parent_path());
    Port port(dbPath.parent_path() / "docs_entrada", dbPath, importColumns(), false);
    std::vector<std::filesystem::path> files{open, canceled};
    if (oneRun) {
        files.insert(files.begin(), finished);
    } else {
        REQUIRE(port.importExternalFiles({.files = {finished}}).ok());
    }

    const auto result = port.importExternalFiles({.files = files});

    INFO(result.message);
    REQUIRE(result.ok());
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->openAfterTerminalRows == 1);
    REQUIRE(result.importSummary->openAfterTerminalExamples.size() == 1);
    const auto& example = result.importSummary->openAfterTerminalExamples.front();
    CHECK(example.openFile == "SSA_10-07-2026_0900AM.xlsx");
    CHECK(example.terminalSituation == "STE");
    CHECK(example.terminalFile == "SSA_05-07-2026_0900AM.xlsx");
    CHECK(example.finalSituation == "SCA");
}

// Review 2026-12-24 of P204: the rows of the run and the stored row each counted the SSA.
TEST_CASE("P204 an SSA with an open row newer than a terminal one is counted and named once "
          "when the database already has a row of it") {
    // Stored before the run: a terminal row older than the open row of the run, or an open row
    // newer than the terminal row of the run. Each is a second warning of the same SSA.
    const bool storedOpen = GENERATE(false, true);
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto stored =
        root / (storedOpen ? "SSA_12-07-2026_0900AM.xlsx" : "SSA_04-07-2026_0900AM.xlsx");
    const auto terminal = root / "SSA_05-07-2026_0900AM.xlsx";
    const auto open = root / "SSA_10-07-2026_0900AM.xlsx";
    writeSsaWorkbook(stored, "202600954", storedOpen ? "ADM" : "STE", "Stored");
    writeSsaWorkbook(terminal, "202600954", "STE", "Done");
    writeSsaWorkbook(open, "202600954", "ADM", "Open again");
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(dbPath.parent_path());
    Port port(dbPath.parent_path() / "docs_entrada", dbPath, importColumns(), false);
    REQUIRE(port.importExternalFiles({.files = {stored}}).ok());

    const auto result = port.importExternalFiles({.files = {terminal, open}});

    INFO(result.message);
    REQUIRE(result.ok());
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->openAfterTerminalRows == 1);
    REQUIRE(result.importSummary->openAfterTerminalExamples.size() == 1);
    const auto& example = result.importSummary->openAfterTerminalExamples.front();
    CHECK(example.openFile == "SSA_10-07-2026_0900AM.xlsx");
    CHECK(example.terminalFile == "SSA_05-07-2026_0900AM.xlsx");
    CHECK(example.finalSituation == "STE");
}

// Second review of P204, 2026-12-24: a selection above 64 files is written in batches, and each
// batch counted the SSA again and named the situation it left, not the one the run ends with.
TEST_CASE("P204 an import in batches counts an SSA once and tells the situation the last batch "
          "leaves") {
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const std::string number = "202600955";
    // The first batch of 64: the terminal row, the open row after it and 62 other SSAs.
    constexpr int kOtherSsas = 62;
    std::vector<std::filesystem::path> selection{root / "SSA_01-07-2026_0900AM.xlsx",
                                                 root / "SSA_02-07-2026_0900AM.xlsx"};
    writeSsaWorkbook(selection[0], number, "STE", "Done");
    writeSsaWorkbook(selection[1], number, "ADM", "Open again");
    for (int index = 0; index < kOtherSsas; ++index) {
        selection.push_back(root / ("SSA_03-07-2026_0900AM (" + std::to_string(index) + ").xlsx"));
        writeSsaWorkbook(selection.back(), std::to_string(202601200 + index), "ADM", "Filler");
    }
    // The second batch: one more open row after the stored terminal one, then a newer terminal row.
    selection.push_back(root / "SSA_10-07-2026_0900AM.xlsx");
    writeSsaWorkbook(selection.back(), number, "ADM", "Still open");
    selection.push_back(root / "SSA_15-07-2026_0900AM.xlsx");
    writeSsaWorkbook(selection.back(), number, "SCA", "Canceled");
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(dbPath.parent_path());
    Port port(dbPath.parent_path() / "docs_entrada", dbPath, importColumns(), false);

    const auto result = port.importExternalFiles({.files = selection});

    INFO(result.message);
    REQUIRE(result.ok());
    REQUIRE(result.message.find("batches=2 ") != std::string::npos);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->openAfterTerminalRows == 1);
    REQUIRE(result.importSummary->openAfterTerminalExamples.size() == 1);
    const auto& example = result.importSummary->openAfterTerminalExamples.front();
    CHECK(example.openFile == "SSA_02-07-2026_0900AM.xlsx");
    CHECK(example.terminalFile == "SSA_01-07-2026_0900AM.xlsx");
    CHECK(example.finalSituation == "SCA");
}

// Second review of P204, 2026-12-24: the pair inside one run was logged by the writer, after it
// read the stored row; a stored row the writer refuses left the pair out of the log.
TEST_CASE("P204 an open row newer than a terminal one of the same run is logged before the "
          "database is written") {
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto stored = root / "SSA_04-07-2026_0900AM.xlsx";
    const auto terminal = root / "SSA_05-07-2026_0900AM.xlsx";
    const auto open = root / "SSA_10-07-2026_0900AM.xlsx";
    writeSsaWorkbook(stored, "202600956", "ADM", "Stored");
    writeSsaWorkbook(terminal, "202600956", "STE", "Done");
    writeSsaWorkbook(open, "202600956", "ADM", "Open again");
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(dbPath.parent_path());
    Port port(dbPath.parent_path() / "docs_entrada", dbPath, importColumns(), false);
    REQUIRE(port.importExternalFiles({.files = {stored}}).ok());
    // A stored field order the writer cannot read: it refuses the run when it reaches this SSA.
    sqlite3* db = openDatabase(dbPath);
    // The search index rebuild started by the import reads concurrently, as any reader may.
    constexpr int kReaderWaitMs = 5000;
    REQUIRE(sqlite3_busy_timeout(db, kReaderWaitMs) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db, "UPDATE ssa_table SET campos_rank = 'v9'", nullptr, nullptr,
                         nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
    static QStringList logged;
    logged.clear();
    const auto previous =
        qInstallMessageHandler([](QtMsgType, const QMessageLogContext&, const QString& text) {
            if (text.startsWith("Import open row newer than terminal")) {
                logged << text;
            }
        });
    const auto restore = qScopeGuard([previous] { qInstallMessageHandler(previous); });

    const auto result = port.importExternalFiles({.files = {terminal, open}});

    INFO(result.message);
    REQUIRE_FALSE(result.ok());
    REQUIRE(logged.size() == 1);
    CHECK(logged.front().contains("202600956"));
}

// Third review of P204, 2026-12-24: no test held the writer to the single line of a pair the
// resolver logs, and the writer logged the pair again when the stored row was the terminal row
// of the run (its file imported once more).
TEST_CASE("P204 a pair of an open row and a terminal row is logged once") {
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto terminal = root / "SSA_05-07-2026_0900AM.xlsx";
    const auto open = root / "SSA_10-07-2026_0900AM.xlsx";
    const auto writeBoth = [&] {
        writeSsaWorkbook(terminal, "202600957", "STE", "Done");
        writeSsaWorkbook(open, "202600957", "ADM", "Open again");
    };
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(dbPath.parent_path());
    // The sources are consolidated, as in the program: with the consolidation left pending the
    // second import of the same files would only resume it, and read no row.
    Port port(dbPath.parent_path() / "docs_entrada", dbPath, importColumns());
    static QStringList logged;
    logged.clear();
    const auto previous =
        qInstallMessageHandler([](QtMsgType, const QMessageLogContext&, const QString& text) {
            if (text.startsWith("Import open row newer than terminal")) {
                logged << text;
            }
        });
    const auto restore = qScopeGuard([previous] { qInstallMessageHandler(previous); });

    // The rows of one run: the resolver logs the pair and the writer does not repeat it.
    writeBoth();
    const auto first = port.importExternalFiles({.files = {terminal, open}});
    INFO(first.message);
    REQUIRE(first.ok());
    INFO("first import: " << logged.join(" || ").toStdString());
    CHECK(logged.size() == 1);

    // The same two files again: the stored row is the terminal row of the run, the same pair.
    logged.clear();
    writeBoth();
    const auto again = port.importExternalFiles({.files = {terminal, open}});
    INFO(again.message);
    REQUIRE(again.importSummary.has_value());
    CHECK(again.importSummary->openAfterTerminalRows == 1);
    INFO("second import: " << logged.join(" || ").toStdString());
    CHECK(logged.size() == 1);
}

// Third review of P204, 2026-12-24: the report lists the first 20 SSAs, and a run in batches has
// to know every SSA a batch counted, listed or not, to count each of them once.
TEST_CASE("P204 an import in batches counts once each SSA beyond the ones the report lists") {
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    constexpr auto kListed = ssa::ports::ImportSummary::kMaxExamples;
    constexpr auto kSsas = static_cast<int>(kListed) + 1;
    constexpr int kFirstSsa = 202601300;
    // The first batch of 64: the terminal rows, the open rows after them and 62 other SSAs.
    constexpr int kOtherSsas = 62;
    std::vector<std::filesystem::path> selection{root / "SSA_01-07-2026_0900AM.xlsx",
                                                 root / "SSA_02-07-2026_0900AM.xlsx"};
    writeSsasWorkbook(selection[0], kFirstSsa, kSsas, "STE");
    writeSsasWorkbook(selection[1], kFirstSsa, kSsas, "ADM");
    for (int index = 0; index < kOtherSsas; ++index) {
        selection.push_back(root / ("SSA_03-07-2026_0900AM (" + std::to_string(index) + ").xlsx"));
        writeSsaWorkbook(selection.back(), std::to_string(202601400 + index), "ADM", "Filler");
    }
    // The second batch: one more open row of each SSA after its stored terminal row.
    selection.push_back(root / "SSA_10-07-2026_0900AM.xlsx");
    writeSsasWorkbook(selection.back(), kFirstSsa, kSsas, "ADM");
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(dbPath.parent_path());
    Port port(dbPath.parent_path() / "docs_entrada", dbPath, importColumns(), false);

    const auto result = port.importExternalFiles({.files = selection});

    INFO(result.message);
    REQUIRE(result.ok());
    REQUIRE(result.message.find("batches=2 ") != std::string::npos);
    REQUIRE(result.importSummary.has_value());
    CHECK(result.importSummary->openAfterTerminalRows == static_cast<std::size_t>(kSsas));
    CHECK(result.importSummary->openAfterTerminalExamples.size() == kListed);
}

// Fourth reading of P204, 2026-12-24: the test in batches above cannot see the list of one write
// lose its limit, because the sum of the batches cuts the list too.
TEST_CASE("P204 one import counts every SSA and lists the first of them") {
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    constexpr auto kListed = ssa::ports::ImportSummary::kMaxExamples;
    constexpr auto kSsas = static_cast<int>(kListed) + 1;
    constexpr int kFirstSsa = 202601500;
    const auto terminal = root / "SSA_01-07-2026_0900AM.xlsx";
    const auto open = root / "SSA_02-07-2026_0900AM.xlsx";
    writeSsasWorkbook(terminal, kFirstSsa, kSsas, "STE");
    writeSsasWorkbook(open, kFirstSsa, kSsas, "ADM");
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(dbPath.parent_path());
    Port port(dbPath.parent_path() / "docs_entrada", dbPath, importColumns(), false);

    const auto result = port.importExternalFiles({.files = {terminal, open}});

    INFO(result.message);
    REQUIRE(result.ok());
    REQUIRE(result.importSummary.has_value());
    CHECK(result.importSummary->openAfterTerminalRows == static_cast<std::size_t>(kSsas));
    CHECK(result.importSummary->openAfterTerminalExamples.size() == kListed);
}

// Third review of P204, 2026-12-24: the port put an SSA in the set of the run inside the batch,
// before the summary of the batch was safe. A batch that committed and then lost its summary (an
// exception after the commit) left the SSA in the set, and no later batch counted it.
TEST_CASE("P204 the SSAs of a batch enter the count of the run only with the summary of the "
          "batch") {
    using ssa::infra::importing::dropRepeatedOpenAfterTerminal;
    std::unordered_set<std::string> runSsas{"202600961"};

    // The summary of a batch that ended by an exception counts none; its write had counted one.
    ssa::ports::ImportSummary lost;
    dropRepeatedOpenAfterTerminal(lost, {"202600962"}, runSsas);
    CHECK(runSsas == std::unordered_set<std::string>{"202600961"});

    // The next batch warns of both SSAs: the run already has the first, the second is new.
    ssa::ports::ImportSummary batch;
    batch.openAfterTerminalRows = 2;
    batch.openAfterTerminalExamples = {{.ssa = "202600961"}, {.ssa = "202600962"}};
    dropRepeatedOpenAfterTerminal(batch, {"202600961", "202600962"}, runSsas);
    CHECK(batch.openAfterTerminalRows == 1);
    REQUIRE(batch.openAfterTerminalExamples.size() == 1);
    CHECK(batch.openAfterTerminalExamples.front().ssa == "202600962");
    CHECK(runSsas == std::unordered_set<std::string>{"202600961", "202600962"});
}

TEST_CASE("P13 sqlite import lets dash overwrite and clears its obsolete original") {
    TempDir tempDir;
    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const Writer writer(sqliteWriterAccess(), dbPath, ssa::domain::ColumnCatalog::storageColumns());
    ssa::infra::importing::ResolvedSsaImportRows rows;
    rows.rows.push_back({{"numero_ssa", "202216182"},
                         {"justificativa", "Previous"},
                         {"data_planilha", "2026-07-01"},
                         {"valores_originais", R"({"justificativa":"-"})"}});
    REQUIRE(writer.write(rows, 1, 0, false).rowsWritten == 1);
    rows.rows.front().erase("valores_originais");
    rows.rows.front()["justificativa"] = "-";
    rows.rows.front()["data_planilha"] = "2026-07-02";
    REQUIRE(writer.write(rows, 1, 0, false).rowsWritten == 1);
    sqlite3* db = openDatabase(dbPath);
    REQUIRE(scalarText(db, "SELECT justificativa FROM ssa_table") == "-");
    REQUIRE(scalarInt(db, "SELECT valores_originais IS NULL FROM ssa_table") == 1);
    REQUIRE(writer.write(rows, 1, 0, false).rowsWritten == 0);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("workbook source dates overwrite sheet cells with the filename date or local mtime") {
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto dbPath = root / "ssas.db";
    std::string filename;
    std::string expectedSheet;
    std::string expectedSource;
    SECTION("filename wins over modification time") {
        filename = "Consulta 14-07-2025_0343PM.xlsx";
        expectedSheet = "2025-07-14T15:43:00";
        expectedSource = "2025-07-14 15:43:00";
    }
    SECTION("undated filename uses local modification time") {
        filename = "Consulta.xlsx";
        expectedSheet = "2026-10-30T09:08:00";
        expectedSource = "2026-10-30 09:08:00";
    }
    SECTION("date without time uses local modification time") {
        filename = "Consulta 14-07-2025.xlsx";
        expectedSheet = "2026-10-30T09:08:00";
        expectedSource = "2026-10-30 09:08:00";
    }
    const auto workbook = root / filename;
    writeWorkbook(
        workbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao"),
                inlineCell("E1", "data_planilha"), inlineCell("F1", "data_arquivo_origem"),
                inlineCell("G1", "arquivo_origem")}) +
            row(2, {inlineCell("A2", "202601401"), inlineCell("B2", "APV"),
                    inlineCell("C2", "Metadata"), inlineCell("D2", "2025-07-01"),
                    inlineCell("E2", "2000-01-01"), inlineCell("F2", "invalid"),
                    inlineCell("G2", "wrong.xlsx")}) +
            row(3, {inlineCell("A3", "202601402"), inlineCell("B3", "APV"),
                    inlineCell("C3", "Second row"), inlineCell("D3", "2025-07-01"),
                    inlineCell("E3", "invalid"), inlineCell("F3", "2000-01-01"),
                    inlineCell("G3", "wrong.xlsx")}));
    setLocalModificationTime(workbook, 2026, 10, 30, 9, 8);
    Port port(root / "docs_entrada", dbPath, importColumns());
    const auto result = port.importExternalFiles({.files = {workbook}});
    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->inserts == 2);
    sqlite3* db = openDatabase(dbPath);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 2);
    for (const auto* number : {"202601401", "202601402"}) {
        const auto where = std::string{" FROM ssa_table WHERE numero_ssa='"} + number + "'";
        REQUIRE(scalarText(db, ("SELECT arquivo_origem" + where).c_str()) == filename);
        REQUIRE(scalarText(db, ("SELECT data_planilha" + where).c_str()) == expectedSheet);
        REQUIRE(scalarText(db, ("SELECT data_arquivo_origem" + where).c_str()) == expectedSource);
    }
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("P88 spreadsheet invalid count is stored empty with its original and shown") {
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto workbook = root / "counts.xlsx";
    writeWorkbook(workbook,
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                          inlineCell("C1", "Data Cadastro"), inlineCell("D1", "Reprogramacoes"),
                          inlineCell("E1", "Total de Reprogramacoes")}) +
                      row(2, {inlineCell("A2", "202600002"), inlineCell("B2", "Fraction"),
                              inlineCell("C2", "2026-07-14"), inlineCell("D2", "2.5"),
                              inlineCell("E2", "7")}));
    const auto dbPath = root / "ssas.db";
    Port port(root / "docs_entrada", dbPath, importColumns(), false);
    std::vector<std::string> warnings;
    const auto result = port.importExternalFiles(
        {.files = {workbook}, .progress = [&](const auto& update) {
             if (update.level == ssa::ports::WorkflowProgressLevel::Warning) {
                 warnings.push_back(update.status);
             }
         }});
    INFO(result.message);
    REQUIRE(result.ok());
    REQUIRE(std::ranges::any_of(warnings, [](const std::string& warning) {
        return warning.find("num_reprogramacoes='2.5'") != std::string::npos;
    }));
    // Empty, not backfilled with the total of 7; the sheet text stays in valores_originais.
    ssa::infra::sqlite::SqliteConnection db(dbPath);
    REQUIRE(scalarInt(db.handle(), "SELECT num_reprogramacoes IS NULL FROM ssa_table") == 1);
    REQUIRE(scalarText(db.handle(), "SELECT valores_originais FROM ssa_table")
                .find(R"("num_reprogramacoes":"2.5")") != std::string::npos);
}

TEST_CASE("spreadsheet workflow stores exact Python originals and ignores spelling-only replay") {
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto workbook = root / "Consulta SSA - 01-09-2026_0800AM.xlsx";
    const auto replayWorkbook = root / "again" / workbook.filename();
    std::filesystem::create_directories(replayWorkbook.parent_path());
    const auto header =
        row(1, {inlineCell("A1", "numero_ssa"), inlineCell("B1", "situacao"),
                inlineCell("C1", "descricao_ssa"), inlineCell("D1", "data_cadastro"),
                inlineCell("E1", "semana_programada"), inlineCell("F1", "solicitante"),
                inlineCell("G1", "tempo_excedido"), inlineCell("H1", "data_criacao_arquivo")});
    for (const auto& path : {workbook, replayWorkbook}) {
        writeWorkbook(
            path, header + row(2, {inlineCell("A2", "202660001"), inlineCell("B2", "ADM"),
                                   inlineCell("C2", " texto "),
                                   inlineCell("D2", path == workbook ? "13/07/2026" : "2026-07-13"),
                                   inlineCell("E2", "001"), inlineCell("F2", "N/A"),
                                   inlineCell("G2", "25d 1h : 9mi"),
                                   inlineCell("H2", "2026-09-01 08:00:00")}));
        setLocalModificationTime(path, 2026, 9, 1, 8, 0);
    }
    const auto dbPath = root / "ssas.db";
    Port port(root / "docs_entrada", dbPath, ssa::domain::ColumnCatalog::storageColumns());
    const auto first = port.importExternalFiles({.files = {workbook}});
    INFO(first.message);
    REQUIRE(first.ok());
    REQUIRE(first.importSummary.has_value());
    REQUIRE(first.importSummary->inserts == 1);
    sqlite3* db = openDatabase(dbPath);
    const std::string expected = "{\"data_cadastro\":\"13/07/2026\",\"descricao_ssa\":\" texto \","
                                 "\"semana_programada\":\"001\","
                                 "\"tempo_excedido\":\"25d 1h : 9mi\"}";
    REQUIRE(scalarText(db, "SELECT valores_originais FROM ssa_table") == expected);
    REQUIRE(scalarText(db, "SELECT data_cadastro FROM ssa_table") == "2026-07-13 00:00:00");
    REQUIRE(scalarText(db, "SELECT descricao_ssa FROM ssa_table") == "texto");
    REQUIRE(scalarInt(db, "SELECT semana_programada FROM ssa_table") == 1);
    REQUIRE(scalarText(db, "SELECT solicitante FROM ssa_table") == "N/A");
    REQUIRE(scalarText(db, "SELECT tempo_excedido FROM ssa_table") == "P25DT1H9M");
    REQUIRE(scalarText(db, "SELECT type FROM pragma_table_info('ssa_table') "
                           "WHERE name='valores_originais'") == "TEXT");
    const auto replay = port.importExternalFiles({.files = {replayWorkbook}});
    INFO(replay.message);
    REQUIRE(replay.ok());
    REQUIRE(replay.importSummary.has_value());
    REQUIRE(replay.importSummary->unchangedRows == 1);
    REQUIRE(replay.importSummary->inserts + replay.importSummary->updates +
                replay.importSummary->verified ==
            0);
    REQUIRE(scalarText(db, "SELECT valores_originais FROM ssa_table") == expected);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("xlsx registration dates never use another column for empty or sparse cells") {
    const auto layout = GENERATE("absent", "empty", "sparse", "trailing", "missing-canonical");
    INFO(layout);
    TempDir tempDir;
    const auto path = std::filesystem::path{tempDir.path().toStdString()} / "fallback.xlsx";
    if (std::string_view{layout} == "missing-canonical") {
        // Mirror test_regressao_nan_de_aba_sem_coluna_produz_json_valido in Python.
        writeWorkbookSheets(
            path, {row(1, {inlineCell("A1", "numero_ssa"), inlineCell("B1", "descricao_ssa"),
                           inlineCell("C1", "data_cadastro")}) +
                       row(2, {inlineCell("A2", "202660001"), inlineCell("B2", " a "),
                               inlineCell("C2", "2026-01-01")}),
                   row(1, {inlineCell("A1", "numero_ssa"), inlineCell("B1", "descricao_ssa"),
                           inlineCell("C1", "desde")}) +
                       row(2, {inlineCell("A2", "202660002"), inlineCell("B2", " b "),
                               inlineCell("C2", "2026-01-02")})});
        const auto sheets = ssa::infra::importing::XlsxWorkbookReader::readSheets(path);
        REQUIRE(sheets.size() == 2);
        const auto mapped = ssa::infra::importing::SsaSpreadsheetMapper::map(sheets[1]);
        REQUIRE(mapped.mappingStatus ==
                ssa::infra::importing::SpreadsheetMappingStatus::RequiredColumnsMissing);
        REQUIRE(mapped.rows.empty());
        return;
    }
    const bool absent = std::string_view{layout} == "absent";
    const bool trailing = std::string_view{layout} == "trailing";
    const auto header = row(1, {inlineCell("A1", "numero_ssa"), inlineCell("B1", "descricao_ssa"),
                                inlineCell("C1", trailing ? "Data Cadastro" : "Data de emissao"),
                                inlineCell("D1", trailing ? "Data de emissao" : "Data Cadastro")});
    writeWorkbook(
        path, (absent ? row(1, {inlineCell("A1", "numero_ssa"), inlineCell("B1", "descricao_ssa"),
                                inlineCell("D1", "Data Cadastro")})
                      : header) +
                  row(2, {inlineCell("A2", "202660001"), inlineCell("B2", "Description"),
                          std::string_view{layout} == "empty" ? inlineCell("C2", "") : "",
                          inlineCell(trailing ? "C2" : "D2", "2026-07-13 08:00:00")}));
    const auto table = ssa::infra::importing::XlsxWorkbookReader::readFirstSheet(path);
    const auto mapped = ssa::infra::importing::SsaSpreadsheetMapper::map(table);
    REQUIRE(mapped.rows.size() == 1);
    if (absent) {
        // Python canonicalizes Data Cadastro itself to data_cadastro: it is not missing.
        REQUIRE(mapped.rows.front().at("data_cadastro") == "2026-07-13 08:00:00");
        REQUIRE_FALSE(mapped.rows.front().contains("valores_originais"));
    } else {
        REQUIRE_FALSE(mapped.rows.front().contains("data_cadastro"));
        REQUIRE_FALSE(mapped.rows.front().contains("valores_originais"));
    }
}

TEST_CASE("C1 initial setup accepts informational sector warnings across batches", "[C1]") {
    QTemporaryDir temporary;
    REQUIRE(temporary.isValid());
    const auto root = ssa::qt::toFileSystemPath(temporary.path());
    const auto project = root / "project";
    const auto count = GENERATE(1, 65);
    std::vector<std::filesystem::path> files;
    for (int index = 0; index < count; ++index) {
        const auto file = root / ("SSA_" + std::to_string(index) + ".xlsx");
        writeWorkbook(
            file, row(1, {inlineCell("A1", "numero_ssa"), inlineCell("B1", "descricao_ssa"),
                          inlineCell("C1", "data_cadastro"), inlineCell("D1", "setor_executor")}) +
                      row(2, {inlineCell("A2", std::to_string(202690100 + index)),
                              inlineCell("B2", "New sector"), inlineCell("C2", "2026-11-03"),
                              inlineCell("D2", "IEE5")}));
        files.push_back(file);
    }
    ssa::infra::importing::DataSetupPort port(ssa::platform::publishFileExclusively);
    const auto result = port.execute({.action = ssa::ports::DataSetupAction::ImportXlsx,
                                      .projectRoot = project,
                                      .xlsxFiles = files});
    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.ok);
    ssa::infra::sqlite::SqliteConnection database(project / "data" / "ssas.db",
                                                  ssa::infra::sqlite::SqliteOpenMode::ReadOnly);
    REQUIRE(scalarInt(database.handle(),
                      "SELECT COUNT(*) FROM ssa_table WHERE setor_executor='IEE5'") == count);
    for (const auto& file : files) {
        REQUIRE(std::filesystem::exists(file));
        REQUIRE(
            std::filesystem::exists(project / "docs_entrada" / "processadas" / file.filename()));
    }
}

TEST_CASE("C1 initial setup still rejects data loss with a new sector", "[C1]") {
    QTemporaryDir temporary;
    REQUIRE(temporary.isValid());
    const auto root = ssa::qt::toFileSystemPath(temporary.path());
    const auto file = root / "SSA_03-11-2026_0800AM.xlsx";
    const auto invalidNumber = GENERATE("invalid", "202690100");
    writeWorkbook(file,
                  row(1, {inlineCell("A1", "numero_ssa"), inlineCell("B1", "descricao_ssa"),
                          inlineCell("C1", "data_cadastro"), inlineCell("D1", "setor_executor")}) +
                      row(2, {inlineCell("A2", "202690100"), inlineCell("B2", "New sector"),
                              inlineCell("C2", "2026-11-03"), inlineCell("D2", "IEE5")}) +
                      row(3, {inlineCell("A3", invalidNumber), inlineCell("B3", "Lost row"),
                              inlineCell("C3", "2026-11-03"), inlineCell("D3", "IEE5")}));
    ssa::infra::importing::DataSetupPort port(ssa::platform::publishFileExclusively);
    const auto project = root / "project";
    const auto result = port.execute({.action = ssa::ports::DataSetupAction::ImportXlsx,
                                      .projectRoot = project,
                                      .xlsxFiles = {file}});
    REQUIRE_FALSE(result.ok);
    REQUIRE_FALSE(std::filesystem::exists(project / "data" / "ssas.db"));
    REQUIRE_FALSE(
        std::filesystem::exists(project / "docs_entrada" / "processadas" / file.filename()));
    REQUIRE(std::filesystem::exists(file));
}

TEST_CASE("P46 import warns once for an unknown SAM sector and keeps the row") {
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto workbook = root / "SSA_03-11-2026_0800AM.xlsx";
    writeWorkbook(workbook,
                  row(1, {inlineCell("A1", "numero_ssa"), inlineCell("B1", "descricao_ssa"),
                          inlineCell("C1", "data_cadastro"), inlineCell("D1", "setor_emissor"),
                          inlineCell("E1", "setor_executor")}) +
                      row(2, {inlineCell("A2", "202690020"), inlineCell("B2", "New SAM sector"),
                              inlineCell("C2", "2026-11-03 08:00:00"), inlineCell("D2", "IEE5"),
                              inlineCell("E2", "IEE5")}) +
                      row(3, {inlineCell("A3", "202690021"), inlineCell("B3", "Known SAM sector"),
                              inlineCell("C3", "2026-11-03 08:01:00"), inlineCell("D3", "MEL0"),
                              inlineCell("E3", "MEL0")}));
    auto table = ssa::infra::importing::XlsxWorkbookReader::readFirstSheet(workbook);
    const auto metadata = ssa::infra::importing::SsaSpreadsheetMapper::fileMetadata(table);
    ssa::domain::SsaEventCapture events;
    const auto mapped = ssa::infra::importing::SsaSpreadsheetMapper::map(std::move(table), metadata,
                                                                         {}, {}, &events);
    REQUIRE(mapped.rows.at(0).at("setor_emissor") == "IEE5");
    REQUIRE(mapped.rows.at(1).at("setor_emissor") == "MEL0");
    REQUIRE(mapped.newSamSectors == std::vector<std::string>{"IEE5"});
    Port port(root / "input", root / "ssas.db", importColumns(), false);
    std::vector<ssa::ports::WorkflowProgress> warnings;
    ssa::ports::ImportExternalFilesRequest request;
    request.files = {workbook};
    request.progress = [&warnings](const ssa::ports::WorkflowProgress& progress) {
        if (progress.level == ssa::ports::WorkflowProgressLevel::Warning &&
            progress.status.starts_with("Setor novo fora do cadastro SAM:")) {
            warnings.push_back(progress);
        }
    };

    const auto result = port.importExternalFiles(request);

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.ok());
    REQUIRE(result.warning);
    REQUIRE(warnings.size() == 1);
    REQUIRE(warnings.front().status == "Setor novo fora do cadastro SAM: IEE5");
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open((root / "ssas.db").string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 2);
    REQUIRE(scalarText(db, "SELECT setor_emissor || '|' || setor_executor FROM ssa_table "
                           "WHERE numero_ssa='202690020'") == "IEE5|IEE5");
    REQUIRE(scalarText(db, "SELECT setor_emissor FROM ssa_table "
                           "WHERE numero_ssa='202690021'") == "MEL0");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("P31 an event-capturing sheet also logs a row without SSA number and description") {
    TempDir tempDir;
    const auto workbook =
        std::filesystem::path{tempDir.path().toStdString()} / "SSA_03-11-2026_0900AM.xlsx";
    writeWorkbook(workbook,
                  row(1, {inlineCell("A1", "numero_ssa"), inlineCell("B1", "descricao_ssa"),
                          inlineCell("C1", "data_cadastro"), inlineCell("D1", "setor_executor")}) +
                      row(2, {inlineCell("A2", "202690030"), inlineCell("B2", "Kept"),
                              inlineCell("C2", "2026-11-03 09:00:00"), inlineCell("D2", "IEE3")}) +
                      row(3, {inlineCell("D3", "IEE3")}));
    auto table = ssa::infra::importing::XlsxWorkbookReader::readFirstSheet(workbook);
    const auto metadata = ssa::infra::importing::SsaSpreadsheetMapper::fileMetadata(table);
    ssa::domain::SsaEventCapture events;

    const auto mapped = ssa::infra::importing::SsaSpreadsheetMapper::map(std::move(table), metadata,
                                                                         {}, {}, &events);

    // Same row, same message as a sheet without event capture; ssa_table still skips it.
    REQUIRE(mapped.rows.size() == 1);
    REQUIRE(mapped.skippedRows == 1);
    REQUIRE(mapped.skippedPayloadWarnings.size() == 1);
    const auto& warning = mapped.skippedPayloadWarnings.front();
    INFO(warning);
    REQUIRE(warning.starts_with("aba "));
    REQUIRE(warning.find(" linha 3: numero_ssa=") != std::string::npos);
    REQUIRE(warning.ends_with(" (numero invalido)"));
}

TEST_CASE("spreadsheet import keeps edge rows with null invalid fields and exact warnings") {
    const auto mode = GENERATE("external", "incremental", "full");
    INFO(mode);
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto input = root / "docs_entrada";
    std::filesystem::create_directories(input);
    const auto workbook = (std::string_view{mode} == "external" ? root : input) /
                          "Em Execucao_01-11-2026_1000AM.xlsx";
    writeWorkbook(
        workbook,
        row(1, {inlineCell("A1", "numero_ssa"), inlineCell("B1", "descricao_ssa"),
                inlineCell("C1", "data_cadastro"), inlineCell("D1", "semana_cadastro"),
                inlineCell("E1", "desde")}) +
            row(2, {inlineCell("A2", "202690001"), inlineCell("B2", "Valid"),
                    inlineCell("C2", "02/01/2026 10:00:00"), inlineCell("D2", "202601")}) +
            row(3, {inlineCell("A3", "202690002"), inlineCell("B3", "Invalid date"),
                    inlineCell("C3", "nao e data"), inlineCell("E3", "05/01/2026 08:00:00")}) +
            row(4, {inlineCell("A4", "202690003"), inlineCell("B4", "Empty date"),
                    inlineCell("C4", ""), inlineCell("E4", "06/01/2026 08:00:00")}) +
            row(5, {inlineCell("B5", "No number")}) +
            row(6, {inlineCell("A6", "202690004"), inlineCell("B6", "Invalid week"),
                    inlineCell("C6", "02/01/2026 10:00:00"), inlineCell("D6", "abc")}) +
            row(7, {inlineCell("A7", "202690005"), "<c r=\"B7\" t=\"e\"><v>#N/A</v></c>",
                    inlineCell("C7", "2026-01-02 10:00:00")}) +
            row(8, {inlineCell("A8", "202690006"), inlineCell("B8", "Excel date error"),
                    "<c r=\"C8\" t=\"e\"><v>#VALUE!</v></c>"}));
    const auto dbPath = root / "ssas.db";
    Port port(input, dbPath, importColumns(), false);
    struct WarningCapture final {
        static QStringList& lines() {
            static QStringList captured;
            return captured;
        }
        QtMessageHandler previous =
            qInstallMessageHandler([](QtMsgType, const QMessageLogContext&, const QString& text) {
                if (text.startsWith("Importacao: ")) {
                    lines() << text;
                }
            });
        ~WarningCapture() {
            qInstallMessageHandler(previous);
            lines().clear();
        }
    } capture;
    ssa::ports::WorkflowResult result;
    if (std::string_view{mode} == "external") {
        ssa::ports::ImportExternalFilesRequest request;
        request.files = {workbook};
        request.execution.rowsPerChunk = 2;
        result = port.importExternalFiles(request);
    } else {
        ssa::ports::RescanRequest request;
        request.mode = std::string_view{mode} == "full" ? ssa::ports::RescanMode::Full
                                                        : ssa::ports::RescanMode::Incremental;
        request.execution.rowsPerChunk = 2;
        result = port.rescan(request);
    }
    INFO(result.message);
    REQUIRE(result.ok());
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->validRows == 6);
    REQUIRE(result.importSummary->invalidRows == 1);
    REQUIRE(result.importSummary->invalidNumberRows == 1);
    REQUIRE(result.importSummary->invalidDateRows == 3);
    const QStringList expected{
        "Importacao: 1 linha(s) descartada(s) em Em Execucao_01-11-2026_1000AM.xlsx: "
        "aba Consulta SSA linha 5: numero_ssa='' (numero invalido)",
        "Importacao: 3 SSA(s) sem data_cadastro em Em Execucao_01-11-2026_1000AM.xlsx: "
        "202690002='nao e data'; 202690003=''; 202690006='#VALUE!'",
        "Importacao: 1 campo(s) invalido(s) em Em Execucao_01-11-2026_1000AM.xlsx: "
        "aba Consulta SSA linha 6 semana_cadastro='abc'"};
    REQUIRE(WarningCapture::lines() == expected);
    sqlite3* db = openDatabase(dbPath);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 6);
    REQUIRE(scalarText(db, "SELECT data_cadastro FROM ssa_table WHERE numero_ssa='202690001'") ==
            "2026-01-02 10:00:00");
    REQUIRE(scalarInt(db, "SELECT semana_cadastro FROM ssa_table WHERE numero_ssa='202690001'") ==
            202601);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE data_cadastro IS NULL") == 3);
    REQUIRE(
        scalarText(db, "SELECT valores_originais FROM ssa_table WHERE numero_ssa='202690002'") ==
        R"({"data_cadastro":"nao e data","desde":"05/01/2026 08:00:00"})");
    REQUIRE(
        scalarText(db, "SELECT valores_originais FROM ssa_table WHERE numero_ssa='202690003'") ==
        R"({"desde":"06/01/2026 08:00:00"})");
    REQUIRE(scalarInt(
                db, "SELECT semana_cadastro IS NULL FROM ssa_table WHERE numero_ssa='202690004'") ==
            1);
    REQUIRE(
        scalarText(db, "SELECT valores_originais FROM ssa_table WHERE numero_ssa='202690004'") ==
        R"({"data_cadastro":"02/01/2026 10:00:00","semana_cadastro":"abc"})");
    REQUIRE(scalarText(db, "SELECT descricao_ssa FROM ssa_table WHERE numero_ssa='202690005'") ==
            "#N/A");
    REQUIRE(
        scalarText(db, "SELECT valores_originais FROM ssa_table WHERE numero_ssa='202690006'") ==
        R"({"data_cadastro":"#VALUE!"})");
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

// Owner 2026-11-25 (log of the import): the real total, at most 20 examples, "e mais N" for the
// rest; a row whose date cell is absent counts in the total without an example.
TEST_CASE("import warning log keeps the real total and at most 20 examples") {
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto workbook = root / "Em Execucao_01-11-2026_1000AM.xlsx";
    std::string rows = row(1, {inlineCell("A1", "numero_ssa"), inlineCell("B1", "descricao_ssa"),
                               inlineCell("C1", "data_cadastro")});
    std::vector<std::string> examples;
    for (int index = 0; index < 22; ++index) {
        const auto number = std::to_string(202691000 + index);
        const auto line = std::to_string(index + 2);
        rows += row(index + 2, {inlineCell(("A" + line).c_str(), number),
                                inlineCell(("B" + line).c_str(), "Bad"),
                                inlineCell(("C" + line).c_str(), "x")});
        examples.push_back(number + "='x'");
    }
    // No date cell at all: counted, nothing to show.
    rows += row(24, {inlineCell("A24", "202691100"), inlineCell("B24", "No cell")});
    rows += row(25, {inlineCell("A25", "202691101"), inlineCell("B25", "No cell")});
    writeWorkbook(workbook, rows);
    Port port(root / "docs_entrada", root / "ssas.db", importColumns(), false);
    struct WarningCapture final {
        static QStringList& lines() {
            static QStringList captured;
            return captured;
        }
        QtMessageHandler previous =
            qInstallMessageHandler([](QtMsgType, const QMessageLogContext&, const QString& text) {
                if (text.startsWith("Importacao: ")) {
                    lines() << text;
                }
            });
        ~WarningCapture() {
            qInstallMessageHandler(previous);
            lines().clear();
        }
    } capture;
    ssa::ports::ImportExternalFilesRequest request;
    request.files = {workbook};
    const auto result = port.importExternalFiles(request);

    INFO(result.message);
    REQUIRE(result.ok());
    REQUIRE(result.importSummary->invalidDateRows == 24);
    std::string expected =
        "Importacao: 24 SSA(s) sem data_cadastro em " + workbook.filename().string() + ": ";
    for (std::size_t index = 0; index < 20; ++index) {
        expected += (index == 0 ? "" : "; ") + examples[index];
    }
    expected += "; e mais 4";
    REQUIRE(WarningCapture::lines() == QStringList{QString::fromStdString(expected)});
}

TEST_CASE("P7 import captures Unicode and structural markers through workbook mapping") {
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto dbPath = root / "ssas.db";
    const auto workbook = root / "SSA_16-07-2026_0849AM.xlsx";
    writeWorkbook(
        workbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                inlineCell("C1", "Data Cadastro"), inlineCell("D1", "Reprogramacoes"),
                inlineCell("E1", "Justificativa")}) +
            row(2, {inlineCell("A2", "202600001"), inlineCell("B2", "Unicode"),
                    inlineCell("C2", "2026-07-14"), inlineCell("D2", "\xc3\xa9")}) +
            row(3, {inlineCell("D3", "\xc3\xb8"), "<c r=\"E3\" t=\"e\"><v>#VALUE!</v></c>"}) +
            row(4, {inlineCell("A4", "202600002"), inlineCell("B4", "Structural"),
                    inlineCell("C4", "2026-07-14"), inlineCell("E4", "Stage #1")}) +
            row(5, {inlineCell("E5", "STAGE #2")}));
    Port port(root / "input", dbPath, importColumns(), false);
    const auto result = port.importExternalFiles({.files = {workbook}});
    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.ok());
    sqlite3* db = openDatabase(dbPath);
    REQUIRE(scalarInt(db, "SELECT count(*) FROM ssa_event_records") == 4);
    REQUIRE(scalarText(db, "SELECT payload_json FROM ssa_event_records WHERE id=2") ==
            R"({"justificativa":"#VALUE!","num_reprogramacoes":"\u00f8"})");
    REQUIRE(
        scalarText(db,
                   "SELECT record_type || '|' || payload_json FROM ssa_event_records WHERE id=4") ==
        R"(justificativa|{"justificativa":"STAGE #2"})");
    REQUIRE(scalarInt(db, "SELECT seq FROM sqlite_sequence WHERE name='ssa_event_records'") == 4);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

// P59 keeps Qt casefolding for non-ASCII text only: "Ação #1" and "AÇÃO #2" are one structural
// label only under the Unicode fold (an A-Z fold leaves "aÇÃo").
TEST_CASE("import groups an accented structural label across case like the Python casefold") {
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto dbPath = root / "ssas.db";
    const auto workbook = root / "SSA_16-07-2026_0849AM.xlsx";
    writeWorkbook(
        workbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                inlineCell("C1", "Data Cadastro"), inlineCell("D1", "Justificativa")}) +
            row(2, {inlineCell("A2", "202600003"), inlineCell("B2", "Accented"),
                    inlineCell("C2", "2026-07-14"), inlineCell("D2", "A\xc3\xa7\xc3\xa3o #1")}) +
            row(3, {inlineCell("D3", "A\xc3\x87\xc3\x83O #2")}));
    Port port(root / "input", dbPath, importColumns(), false);
    const auto result = port.importExternalFiles({.files = {workbook}});
    INFO(result.message);
    REQUIRE(result.ok());
    sqlite3* db = openDatabase(dbPath);
    REQUIRE(scalarInt(db, "SELECT count(*) FROM ssa_event_records") == 2);
    REQUIRE(scalarText(db, "SELECT record_type || '|' || payload_json FROM ssa_event_records "
                           "WHERE id=2") ==
            "justificativa|{\"justificativa\":\"A\\u00c7\\u00c3O #2\"}");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("P7 import rejects fractional SSA without canonical marker columns") {
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto workbook = root / "SSA_16-07-2026.xlsx";
    writeWorkbook(workbook,
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                          inlineCell("C1", "Data Cadastro")}) +
                      row(2, {inlineCell("A2", "202600001.5"), inlineCell("B2", "Fraction"),
                              inlineCell("C2", "2026-07-14")}) +
                      row(3, {inlineCell("A3", "202600002"), inlineCell("B3", "Valid"),
                              inlineCell("C3", "2026-07-14")}));
    Port port(root / "input", root / "ssas.db", importColumns(), false);
    const auto result = port.importExternalFiles({.files = {workbook}});
    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE_FALSE(result.ok());
}

TEST_CASE("P7 repeated workbook event updates metadata and preserves legacy payload and sequence") {
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto dbPath = root / "ssas.db";
    std::filesystem::create_directories(root / "input" / "processadas" / "nosurvivor");
    Port port(root / "input", dbPath, importColumns());
    for (const auto* filename : {"SSA_15-07-2026_0800AM.xlsx", "SSA_16-07-2026_0849AM.xlsx"}) {
        const auto workbook = root / filename;
        writeWorkbook(
            workbook,
            row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                    inlineCell("C1", "Data Cadastro"), inlineCell("D1", "Reprogramacoes")}) +
                row(2, {inlineCell("A2", "202600001"), inlineCell("B2", "Parent"),
                        inlineCell("C2", "2026-07-14"), inlineCell("D2", "Re #1")}));
        const auto result = port.importExternalFiles({.files = {workbook}});
        INFO(result.message);
        INFO(result.diagnostic);
        REQUIRE(result.ok());
        sqlite3* db = nullptr;
        REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
        // The search index rebuild started by the import reads concurrently, as any reader may.
        REQUIRE(sqlite3_busy_timeout(db, 5000) == SQLITE_OK);
        if (std::string_view{filename}.find("15-07") != std::string_view::npos) {
            // Python event_key canonicalizes for comparison, but UPDATE preserves raw JSON.
            REQUIRE(
                sqlite3_exec(
                    db,
                    R"(UPDATE ssa_event_records SET payload_json='{"num_reprogramacoes": "Re #1"}';
INSERT INTO ssa_event_records SELECT 2,numero_ssa,record_type,2,record_label,
'{"number":1,"object":{"nested":true}}',arquivo_origem,data_planilha,data_arquivo_origem,source_sheet,source_row
FROM ssa_event_records WHERE id=1)",
                    nullptr, nullptr, nullptr) == SQLITE_OK);
        } else {
            // extractor.py source_datetime + event_rank's newest date + UPDATE's six fields.
            REQUIRE(
                scalarText(db,
                           "SELECT id || '|' || numero_ssa || '|' || record_type || '|' || "
                           "record_order || '|' || record_label || '|' || payload_json || '|' || "
                           "arquivo_origem || '|' || data_planilha || '|' || data_arquivo_origem "
                           "|| '|' || "
                           "source_sheet || '|' || source_row FROM ssa_event_records WHERE id=1") ==
                "1|202600001|num_reprogramacoes|1|Re #1|{\"num_reprogramacoes\": \"Re #1\"}|"
                "SSA_16-07-2026_0849AM.xlsx|2026-07-16T08:49:00|2026-07-16 08:49:00|Consulta "
                "SSA|2");
            REQUIRE(scalarText(db, "SELECT payload_json FROM ssa_event_records WHERE id=2") ==
                    R"({"number":1,"object":{"nested":true}})");
            REQUIRE(scalarInt(db, "SELECT count(*) FROM ssa_event_records") == 2);
            REQUIRE(scalarInt(
                        db, "SELECT seq FROM sqlite_sequence WHERE name='ssa_event_records'") == 2);
        }
        REQUIRE(sqlite3_close(db) == SQLITE_OK);
    }
}

TEST_CASE("full rescan writes the hierarchical events of a report in key order") {
    const Workspace workspace;
    const auto& [tempDir, root, inputDirectory, dbPath] = workspace;
    // The report layout: a title row, the header on row 2, a child row under its SSA.
    writeWorkbook(
        inputDirectory / "SSAscomReprogramacoes_16-07-2026_0849AM.xlsx",
        row(1, {inlineCell("D1", "Relatorio")}) +
            row(2, {inlineCell("A2", "Numero SSA"), inlineCell("B2", "Descricao"),
                    inlineCell("C2", "Data Cadastro"), inlineCell("D2", "Reprogramacoes"),
                    inlineCell("E2", "Situacao de Reprogramacao")}) +
            row(3, {inlineCell("A3", "202600002"), inlineCell("B3", "Two"),
                    inlineCell("C3", "2026-07-14"), inlineCell("D3", "Reprogramacao #1"),
                    inlineCell("E3", "(SPG)")}) +
            row(4, {inlineCell("D4", "Reprogramacao #2"), inlineCell("E4", "(APV)")}) +
            row(5, {inlineCell("A5", "202600001"), inlineCell("B5", "One"),
                    inlineCell("C5", "2026-07-14"), inlineCell("D5", "Reprogramacao #1")}) +
            row(6, {inlineCell("A6", "202600003"), inlineCell("B6", "Three"),
                    inlineCell("C6", "2026-07-14")}));
    Port port(inputDirectory, dbPath, importColumns());
    ssa::ports::RescanRequest request;
    request.mode = ssa::ports::RescanMode::Full;
    request.execution.rowsPerChunk = 3; // the SSA of row 3 has its child in the next chunk

    const auto result = port.rescan(request);

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.ok());
    sqlite3* db = openDatabase(dbPath);
    REQUIRE(scalarText(db, "SELECT group_concat(line, char(10)) FROM (SELECT id || '|' || "
                           "numero_ssa || '|' || record_type || '|' || record_order || '|' || "
                           "record_label || '|' || payload_json || '|' || arquivo_origem || '|' "
                           "|| data_planilha || '|' || data_arquivo_origem || '|' || "
                           "source_sheet || '|' || source_row AS line FROM ssa_event_records "
                           "ORDER BY id)") ==
            "1|202600001|num_reprogramacoes|1|Reprogramacao #1|"
            R"j({"num_reprogramacoes":"Reprogramacao #1","situacao_reprogramacao":null}|)j"
            "SSAscomReprogramacoes_16-07-2026_0849AM.xlsx|2026-07-16T08:49:00|"
            "2026-07-16 08:49:00|Consulta SSA|5\n"
            "2|202600002|num_reprogramacoes|1|Reprogramacao #1|"
            R"j({"num_reprogramacoes":"Reprogramacao #1","situacao_reprogramacao":"(SPG)"}|)j"
            "SSAscomReprogramacoes_16-07-2026_0849AM.xlsx|2026-07-16T08:49:00|"
            "2026-07-16 08:49:00|Consulta SSA|3\n"
            "3|202600002|num_reprogramacoes|2|Reprogramacao #2|"
            R"j({"num_reprogramacoes":"Reprogramacao #2","situacao_reprogramacao":"(APV)"}|)j"
            "SSAscomReprogramacoes_16-07-2026_0849AM.xlsx|2026-07-16T08:49:00|"
            "2026-07-16 08:49:00|Consulta SSA|4");
    REQUIRE(scalarInt(db, "SELECT seq FROM sqlite_sequence WHERE name='ssa_event_records'") == 3);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

// Slice 1 of the import correction plan of 2026-11-05: source values as they arrived.
namespace {
    // Real case 202607918: STE with week 202623 in Executadas (11/06), SCA in Consulta (01/07).
    std::string executadasSourceRows() {
        return row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                       inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Semana Executada"),
                       inlineCell("E1", "Coluna Nova"), inlineCell("F1", "Tempo Excedido"),
                       inlineCell("G1", "Desde"), inlineCell("H1", "Tempo Total"),
                       inlineCell("I1", "Desde"), inlineCell("J1", "Emitida Em")}) +
               row(2, {inlineCell("A2", "202607918"), inlineCell("B2", "STE"),
                       inlineCell("C2", "Coleta de oleo"), inlineCell("D2", "202623"),
                       inlineCell("E2", "x"), inlineCell("G2", "01/06/2026 10:00:00"),
                       inlineCell("H2", "1d"), inlineCell("I2", "02/06/2026 10:00:00"),
                       inlineCell("J2", "26/05/2026 09:00:00"), inlineCell("K2", "solta")});
    }

    std::string consultaSourceRows() {
        return row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                       inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Emitida Em")}) +
               row(2,
                   {inlineCell("A2", "202607918"), inlineCell("B2", "SCA"),
                    inlineCell("C2", "Coleta de oleo"), inlineCell("D2", "26/05/2026 09:00:00")});
    }

    struct SourceValuesFixture {
        QTemporaryDir tempDir;
        std::filesystem::path root{tempDir.path().toStdString()};
        std::filesystem::path sources{root / "sources"};
        std::filesystem::path executadas{sources / "SSAs Executadas_11-06-2026_0929AM.xlsx"};
        std::filesystem::path consulta{sources / "Consulta SSA - 01-07-2026_0900AM.xlsx"};

        SourceValuesFixture() {
            REQUIRE(tempDir.isValid());
            std::filesystem::create_directories(sources);
            writeWorkbook(executadas, executadasSourceRows());
            writeWorkbook(consulta, consultaSourceRows());
        }

        // Each call imports into a new database; returns its directory.
        std::filesystem::path
        importRuns(const std::string& name,
                   const std::vector<std::vector<std::filesystem::path>>& runs) {
            const auto base = root / name;
            const auto dbPath = base / "data" / "ssas.db";
            std::filesystem::create_directories(dbPath.parent_path());
            Port port(base / "docs_entrada", dbPath, importColumns());
            for (const auto& files : runs) {
                const auto result = port.importExternalFiles({.files = files});
                INFO(result.message);
                INFO(result.diagnostic);
                REQUIRE(result.ok());
            }
            return dbPath;
        }
    };

    std::vector<std::string> sourceTableRows(const std::filesystem::path& dbPath) {
        const ssa::infra::sqlite::SqliteConnection db(dbPath);
        ssa::infra::sqlite::SqliteImportRegistry::attach(db.handle(), nullptr);
        std::vector<std::string> rows;
        for (const auto& sql : {std::string{kSourceFilesAsBefore} + " ORDER BY 1, 2, 3",
                                std::string{"SELECT * FROM ("} + kSourceValuesAsBefore +
                                    ") ORDER BY 1, 2, 3, 4, 5, 6"}) {
            ssa::infra::sqlite::SqliteStatement select(db.handle(), sql);
            while (select.step()) {
                std::string text;
                for (int column = 0; column < select.columnCount(); ++column) {
                    text += select.columnText(column) + "|";
                }
                rows.push_back(std::move(text));
            }
        }
        return rows;
    }

    int sourceValueCount(const std::filesystem::path& dbPath, const std::string& where) {
        const ssa::infra::sqlite::SqliteConnection db(dbPath);
        ssa::infra::sqlite::SqliteImportRegistry::attach(db.handle(), nullptr);
        ssa::infra::sqlite::SqliteStatement count(db.handle(),
                                                  std::string{"SELECT COUNT(*) FROM ("} +
                                                      kSourceValuesAsBefore + ") WHERE " + where);
        REQUIRE(count.step());
        return static_cast<int>(count.columnInt64(0));
    }

} // namespace

TEST_CASE("source values keep what ssa_table cannot hold: terminal week, unknown header, "
          "blank cell, cell beyond the header") {
    SourceValuesFixture fixture;
    // Consulta (SCA) first freezes the terminal row; the later Executadas week does not reach
    // ssa_table (fixed in slice 4) but must be kept as it arrived.
    const auto dbPath = fixture.importRuns("ce", {{fixture.consulta}, {fixture.executadas}});
    CHECK(sourceValueCount(dbPath, "numero_ssa='202607918' AND column_key='semana_executada' "
                                   "AND value='202623'") == 1);
    CHECK(sourceValueCount(dbPath, "column_key='' AND source_header='Coluna Nova' AND "
                                   "value='x'") == 1);
    CHECK(sourceValueCount(dbPath, "source_header='Tempo Excedido' AND value=''") == 1);
    CHECK(sourceValueCount(dbPath, "source_header='' AND header_occurrence=11 AND "
                                   "value='solta'") == 1);
    CHECK(sourceValueCount(dbPath, "source_header='Desde' AND header_context='Tempo Excedido' "
                                   "AND header_occurrence=1 AND value='01/06/2026 10:00:00'") == 1);
    CHECK(sourceValueCount(dbPath, "source_header='Desde' AND header_context='Tempo Total' "
                                   "AND header_occurrence=1 AND value='02/06/2026 10:00:00'") == 1);
    CHECK(sourceValueCount(dbPath, "column_key='situacao' AND value IN ('STE','SCA')") == 2);
}

TEST_CASE("source values never come from a rejected workbook or a rolled back import") {
    SourceValuesFixture fixture;
    // A mapped sheet beside an unrecognized sheet with payload rejects the whole workbook.
    const auto rejected = fixture.sources / "rejeitada.xlsx";
    writeWorkbookSheets(
        rejected, {row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao da SSA"),
                           inlineCell("C1", "Emitida Em")}) +
                       row(2, {inlineCell("A2", "202699901"), inlineCell("B2", "Rejeitada"),
                               inlineCell("C2", "26/05/2026 09:00:00")}),
                   row(1, {inlineCell("A1", "Outra"), inlineCell("B1", "Coisa")}) +
                       row(2, {inlineCell("A2", "a"), inlineCell("B2", "b")}) +
                       row(3, {inlineCell("A3", "c"), inlineCell("B3", "d")})});
    const auto base = fixture.root / "rejected";
    const auto dbPath = base / "data" / "ssas.db";
    std::filesystem::create_directories(dbPath.parent_path());
    Port port(base / "docs_entrada", dbPath, importColumns());
    const auto result = port.importExternalFiles({.files = {fixture.executadas, rejected}});
    INFO(result.message);
    REQUIRE(sourceValueCount(dbPath, "numero_ssa='202607918'") > 0);
    CHECK(sourceValueCount(dbPath, "numero_ssa='202699901'") == 0);

    // SAM run whose second workbook cannot be read: the whole run rolls back.
    const auto samRoot = fixture.root / "sam";
    const auto samDb = samRoot / "data" / "ssas.db";
    std::filesystem::create_directories(samDb.parent_path());
    const auto valid = fixture.sources / "valid.xlsx";
    const auto corrupt = fixture.sources / "corrupt.xlsx";
    writeWorkbook(valid, samWorkbookRows("202600713", "IEE3", "First sector"));
    {
        std::ofstream output{corrupt, std::ios::binary};
        REQUIRE(output.is_open());
        output << "not an xlsx package";
    }
    ssa::infra::importing::SpreadsheetImportWorkflowPort samPort(samRoot / "docs_entrada", samDb,
                                                                 importColumns());
    // Values already stored must survive the failed run unchanged.
    REQUIRE(samPort.importExternalFiles({.files = {fixture.consulta}}).ok());
    const auto before = sourceTableRows(samDb);
    REQUIRE_FALSE(before.empty());
    const auto samResult =
        samPort.importSamArtifacts({{{valid, "IEE3", 1, 1, 0}, {corrupt, "MEL4", 1, 1, 0}}});
    REQUIRE(samResult.status == ssa::ports::WorkflowStatus::Failed);
    CHECK(sourceTableRows(samDb) == before);
    CHECK(sourceValueCount(samDb, "numero_ssa='202600713'") == 0);
}

// Slice 2A: column_key is the source meaning of a cell, not only an app column. None of these keys
// is a ColumnCatalog column; the SQLite writer stores them as they are.
TEST_CASE("a repeated Desde and Ate take their source key from the time header before them") {
    SourceValuesFixture fixture;
    const auto desvio = fixture.sources / "SSAs com Desvio na Programacao_05-11-2026_0910AM.xlsx";
    writeWorkbook(desvio,
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao da SSA"),
                          inlineCell("C1", "Emitida Em"), inlineCell("D1", "Tempo Disponivel"),
                          inlineCell("E1", "Desde"), inlineCell("F1", "Ate"),
                          inlineCell("G1", "Tempo Excedido"), inlineCell("H1", "Desde"),
                          inlineCell("I1", "Ate")}) +
                      row(2, {inlineCell("A2", "202607918"), inlineCell("B2", "Coleta"),
                              inlineCell("C2", "26/05/2026 09:00:00"), inlineCell("D2", "3d"),
                              inlineCell("E2", "01/06/2026 10:00:00"),
                              inlineCell("F2", "04/06/2026 10:00:00"), inlineCell("G2", "1d"),
                              inlineCell("H2", "10/06/2026 10:00:00"),
                              inlineCell("I2", "11/06/2026 10:00:00")}));
    const auto pendentes = fixture.sources / "Pendentes de Execucao_05-11-2026_0911AM.xlsx";
    writeWorkbook(pendentes,
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao da SSA"),
                          inlineCell("C1", "Emitida Em"), inlineCell("D1", "Tempo Excedido"),
                          inlineCell("E1", "Desde"), inlineCell("F1", "Tempo Total"),
                          inlineCell("G1", "Desde")}) +
                      row(2, {inlineCell("A2", "202607918"), inlineCell("B2", "Coleta"),
                              inlineCell("C2", "26/05/2026 09:00:00"), inlineCell("D2", "1d"),
                              inlineCell("E2", "10/06/2026 10:00:00"), inlineCell("F2", "2d"),
                              inlineCell("G2", "09/06/2026 10:00:00")}));
    // A repeated Desde under a header the app does not know has no source key.
    const auto other = fixture.sources / "Outro Relatorio_05-11-2026_0912AM.xlsx";
    writeWorkbook(other,
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao da SSA"),
                          inlineCell("C1", "Emitida Em"), inlineCell("D1", "Outro"),
                          inlineCell("E1", "Desde"), inlineCell("F1", "Desde")}) +
                      row(2, {inlineCell("A2", "202607919"), inlineCell("B2", "Coleta"),
                              inlineCell("C2", "26/05/2026 09:00:00"), inlineCell("D2", "x"),
                              inlineCell("E2", "07/06/2026 10:00:00"),
                              inlineCell("F2", "08/06/2026 10:00:00")}));
    const auto dbPath = fixture.importRuns("meaning", {{desvio, pendentes, other}});
    const auto keyed = [&](const std::string& key, const std::string& header,
                           const std::string& context, const std::string& value) {
        return sourceValueCount(dbPath, "column_key='" + key + "' AND source_header='" + header +
                                            "' AND header_context='" + context + "' AND value='" +
                                            value + "'");
    };
    CHECK(keyed("tempo_disponivel_desde", "Desde", "Tempo Disponivel", "01/06/2026 10:00:00") == 1);
    CHECK(keyed("tempo_disponivel_ate", "Ate", "Tempo Disponivel", "04/06/2026 10:00:00") == 1);
    // Desvio and Pendentes share the key and the value: one row, as before this slice.
    CHECK(keyed("tempo_excedido_desde", "Desde", "Tempo Excedido", "10/06/2026 10:00:00") == 1);
    CHECK(keyed("tempo_excedido_ate", "Ate", "Tempo Excedido", "11/06/2026 10:00:00") == 1);
    CHECK(keyed("tempo_total_desde", "Desde", "Tempo Total", "09/06/2026 10:00:00") == 1);
    CHECK(keyed("", "Desde", "Outro", "07/06/2026 10:00:00") == 1);
    CHECK(keyed("", "Desde", "Outro", "08/06/2026 10:00:00") == 1);
}

// Characterizes slice 1 (it passes before slice 2A): both timestamps are kept; only the winner of
// columnMapFromHeader carries the app key. Separate columns are not defined by any document.

// PR #19 review: at 4095 bytes the "; " separator passed the limit and the size
// subtraction wrapped, so the whole next diagnostic was appended.
TEST_CASE("joined import diagnostics stop at 4096 bytes when the separator reaches the limit") {
    constexpr std::size_t limit = 4'096;
    std::string joined(limit - 1, 'a');
    ssa::infra::importing::appendDiagnostic(joined, "second diagnostic");
    CHECK(joined.size() == limit);
    ssa::infra::importing::appendDiagnostic(joined, "third diagnostic");
    CHECK(joined.size() == limit);

    std::string shortText = "first";
    ssa::infra::importing::appendDiagnostic(shortText, "second");
    CHECK(shortText == "first; second");
}

// External review 2026-12-28: a path with accents cut at the limit left half a character.
TEST_CASE("joined import diagnostics never end inside a character") {
    std::string joined(4'091, 'a');
    // Three bytes are left after the separator: one whole two-byte character and no half of the
    // next.
    ssa::infra::importing::appendDiagnostic(joined, "\xC3\xA9\xC3\xA9");
    CHECK(joined.size() == 4'095);
    CHECK(joined.ends_with("; \xC3\xA9"));
}

namespace {

    // A workbook of rowCount SSAs of one date: the rows the write of a run goes through.
    void writeSsaRowsWorkbook(const std::filesystem::path& path, const int rowCount) {
        constexpr int kFirstNumber = 202618000;
        std::string rows =
            row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao da SSA"),
                    inlineCell("C1", "Data de emissao")});
        for (int index = 0; index < rowCount; ++index) {
            const auto line = std::to_string(index + 2);
            const auto number = std::to_string(kFirstNumber + index);
            rows += row(index + 2, {inlineCell(("A" + line).c_str(), number),
                                    inlineCell(("B" + line).c_str(), "SSA " + number),
                                    inlineCell(("C" + line).c_str(), "2026-07-01")});
        }
        writeWorkbook(path, rows);
    }

    bool isWriteReport(const ssa::ports::WorkflowProgress& update) {
        return update.status.starts_with("Gravando SSAs consolidadas: ");
    }

} // namespace

// P180 (d), owner 2026-12-16: the bar moves while the SSAs of a run are written, from where its
// files left it (80) to the end of the write (88), one report per step, and never goes back.
TEST_CASE("P180 the progress bar moves during the write of an import and of a rescan") {
    constexpr int kWriteStartPercent = 80; // kProgressFilesStart + kProgressFilesSpan
    constexpr int kWriteEndPercent = 88;   // plus kProgressWritingSpan
    constexpr int kRows = 6;
    const bool rescan = GENERATE(false, true);
    Workspace workspace;
    const auto workbook = (rescan ? workspace.inputDirectory : workspace.root) /
                          "Consulta SSA - 01-07-2026_0900AM.xlsx";
    writeSsaRowsWorkbook(workbook, kRows);
    std::vector<ssa::ports::WorkflowProgress> updates;
    const auto record = [&updates](const ssa::ports::WorkflowProgress& update) {
        updates.push_back(update);
    };
    const auto run = [&]() -> ssa::ports::WorkflowResult {
        if (rescan) {
            Writer::createEmpty(workspace.dbPath, importColumns());
            Port port(workspace.inputDirectory, workspace.dbPath, importColumns());
            return port.rescan({.mode = ssa::ports::RescanMode::Full, .progress = record});
        }
        Port port(workspace.inputDirectory, workspace.dbPath, importColumns(), false);
        return port.importExternalFiles({.files = {workbook}, .progress = record});
    };

    const auto result = run();

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.ok());
    const auto analytics = std::ranges::find_if(updates, [](const auto& update) {
        return update.stage == ssa::ports::WorkflowProgressStage::UpdatingAnalytics;
    });
    REQUIRE(analytics != updates.end());
    REQUIRE(std::none_of(analytics, updates.end(), isWriteReport));
    std::vector<int> writePercents;
    std::string lastWriteStatus;
    for (auto update = updates.begin(); update != analytics; ++update) {
        if (isWriteReport(*update)) {
            writePercents.push_back(update->percentage);
            lastWriteStatus = update->status;
        }
    }
    REQUIRE(writePercents.size() >= 2);
    CHECK(writePercents.front() > kWriteStartPercent);
    CHECK(writePercents.back() == kWriteEndPercent);
    for (std::size_t index = 1; index < writePercents.size(); ++index) {
        CHECK(writePercents[index - 1] < writePercents[index]);
    }
    CHECK(lastWriteStatus ==
          "Gravando SSAs consolidadas: " + std::to_string(kRows) + " de " + std::to_string(kRows));
    CHECK(analytics->percentage >= kWriteEndPercent);
    CHECK(std::ranges::is_sorted(updates, {}, &ssa::ports::WorkflowProgress::percentage));
}

// P180 (d): a progress callback that throws during the write is caught and logged by the
// workflow; the write goes on and the import keeps every row.
TEST_CASE("P180 a progress callback that throws during the write does not stop the import") {
    constexpr int kRows = 3;
    Workspace workspace;
    const auto workbook = workspace.root / "Consulta SSA - 01-07-2026_0900AM.xlsx";
    writeSsaRowsWorkbook(workbook, kRows);
    Port port(workspace.inputDirectory, workspace.dbPath, importColumns(), false);
    int thrown = 0;
    const auto result = port.importExternalFiles(
        {.files = {workbook}, .progress = [&thrown](const ssa::ports::WorkflowProgress& update) {
             if (isWriteReport(update)) {
                 ++thrown;
                 throw std::runtime_error("progress sink failed");
             }
         }});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.ok());
    CHECK(thrown >= 2);
    sqlite3* db = openDatabase(workspace.dbPath);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == kRows);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}
