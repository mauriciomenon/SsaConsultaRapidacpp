#include "SqliteSsaImportWriterTestAccess.h"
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
#include "infra/sqlite/SqliteDerivadasPort.h"
#include "infra/sqlite/SqliteMaintenancePort.h"
#include "infra/sqlite/SqliteSsaImportWriter.h"
#include "infra/sqlite/SqliteSsaRepository.h"
#include "platform/ExclusiveFilePublisher.h"
#include "ports/OperationError.h"
#include "qt/FilesystemPath.h"
#include "query/SqlQueryBuilder.h"

#include <QByteArray>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLockFile>
#include <QProcess>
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

    // Waits for a worker to reach a synchronization point. The bound only detects a hang:
    // a Windows CI runner took over 1 s to parse the workbook and lock the snapshot.
    constexpr std::chrono::seconds kWorkerEventTimeout{30};

    class StaticSamPort final : public ssa::ports::ISamRefreshPort {
      public:
        ssa::ports::SamFetchResult fetch(const ssa::ports::SamRefreshRequest&,
                                         std::stop_token = {}) override {
            return result;
        }

        bool discardArtifacts() override {
            ++discardCalls;
            return true;
        }

        ssa::ports::SamFetchResult result;
        int discardCalls = 0;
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

    std::filesystem::path databaseImportLockPathForTest(const std::filesystem::path& databasePath) {
        std::error_code error;
        auto normalized = std::filesystem::weakly_canonical(databasePath, error);
        if (error) {
            normalized = std::filesystem::absolute(databasePath).lexically_normal();
        }
        const auto digest =
            QCryptographicHash::hash(QString::fromStdString(normalized.string()).toUtf8(),
                                     QCryptographicHash::Sha256)
                .toHex()
                .toStdString();
        return std::filesystem::path{QDir::tempPath().toStdString()} /
               (".ssa_import_db_" + digest + ".lock");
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

    std::string queryPlanText(sqlite3* db, const char* sql) {
        sqlite3_stmt* statement = nullptr;
        REQUIRE(sqlite3_prepare_v2(db, sql, -1, &statement, nullptr) == SQLITE_OK);
        std::string plan;
        int result = SQLITE_OK;
        while ((result = sqlite3_step(statement)) == SQLITE_ROW) {
            const auto* detail = reinterpret_cast<const char*>(sqlite3_column_text(statement, 3));
            if (detail != nullptr) {
                plan.append(detail).push_back('\n');
            }
        }
        REQUIRE(result == SQLITE_DONE);
        REQUIRE(sqlite3_finalize(statement) == SQLITE_OK);
        return plan;
    }

    constexpr std::string_view kFullUniqueSsaIndexSql =
        "CREATE UNIQUE INDEX \"ux_ssa_table_numero_ssa\" ON \"ssa_table\" (\"numero_ssa\")";

    constexpr std::string_view kFullStatusLastNumeroSsaDescIndexSql =
        "CREATE INDEX \"idx_ssa_table_status_last_numero_ssa_desc\" ON \"ssa_table\" "
        "(CASE WHEN UPPER(COALESCE(\"situacao\", '')) <> 'STE' THEN 0 ELSE 1 END ASC, "
        "\"numero_ssa\" DESC)";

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

    constexpr std::string_view kCustomDirtyCanonicalLedgerSql =
        "CREATE INDEX \"idx_ssa_table_import_dirty_canonical\" ON \"ssa_table\" "
        "(\"numero_ssa\") WHERE (\"numero_ssa\" IS NULL OR TYPEOF(\"numero_ssa\") <> 'text' "
        "OR INSTR(\"numero_ssa\", CHAR(0)) <> 0 OR \"numero_ssa\" NOT GLOB "
        "'[0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9]') OR (\"derivada_de\" IS NOT "
        "NULL AND (TYPEOF(\"derivada_de\") <> 'text' OR INSTR(\"derivada_de\", CHAR(0)) <> 0 "
        "OR (\"derivada_de\" <> '' AND \"derivada_de\" NOT GLOB "
        "'[0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9][0-9]'))) OR "
        "(\"numero_ssa_relacionada_2\" IS NOT NULL AND (TYPEOF(\"numero_ssa_relacionada_2\") "
        "<> 'text' OR INSTR(\"numero_ssa_relacionada_2\", CHAR(0)) <> 0 OR "
        "(\"numero_ssa_relacionada_2\" <> '' AND \"numero_ssa_relacionada_2\" NOT GLOB "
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

    // For a test that mixes workbooks with a file written another way (an invalid package):
    // writeWorkbook stamps only the workbooks, so this puts every file of the list in its list
    // order, each in its own minute, as the batches go oldest first.
    void stampModificationTimesInOrder(const std::vector<std::filesystem::path>& files) {
        for (std::size_t index = 0; index < files.size(); ++index) {
            setLocalModificationTime(files[index], 2026, 7, 14, static_cast<int>(index / 60),
                                     static_cast<int>(index % 60));
        }
    }

#ifndef _WIN32
    struct FakeConversionPaths {
        std::filesystem::path source;
        std::filesystem::path output;
    };

    std::optional<FakeConversionPaths>
    fakeConversionPaths(const ssa::ports::ExternalProcessRequest& request) {
        std::filesystem::path outputDirectory;
        for (std::size_t index = 0; index + 1 < request.arguments.size(); ++index) {
            if (request.arguments[index] == "--outdir") {
                outputDirectory = request.arguments[index + 1];
                break;
            }
        }
        if (outputDirectory.empty() || request.arguments.empty()) {
            return std::nullopt;
        }
        const auto source = std::filesystem::path{request.arguments.back()};
        // Like soffice: only the last extension is replaced (a.v1.xls -> a.v1.xlsx).
        auto name = source.stem();
        name += ".xlsx";
        return FakeConversionPaths{source, outputDirectory / name};
    }

    class CopyingConversionRunner final : public ssa::ports::IExternalProcessRunner {
      public:
        ssa::ports::ExternalProcessResult run(const ssa::ports::ExternalProcessRequest& request,
                                              const std::stop_token& = {}) const override {
            const auto paths = fakeConversionPaths(request);
            std::error_code error;
            if (paths) {
                std::filesystem::copy_file(paths->source, paths->output, error);
            }
            return paths && !error
                       ? ssa::ports::
                             ExternalProcessResult{ssa::ports::ExternalProcessStatus::Succeeded,
                                                   0,
                                                   {}}
                       : ssa::ports::ExternalProcessResult{
                             ssa::ports::ExternalProcessStatus::Failed, -1, "copy failed"};
        }
    };

    class SuccessfulConversionThenCancelRunner final : public ssa::ports::IExternalProcessRunner {
      public:
        explicit SuccessfulConversionThenCancelRunner(std::stop_source& stopSource)
            : stopSource_(stopSource) {}

        ssa::ports::ExternalProcessResult run(const ssa::ports::ExternalProcessRequest& request,
                                              const std::stop_token& = {}) const override {
            const auto paths = fakeConversionPaths(request);
            if (!paths) {
                return {ssa::ports::ExternalProcessStatus::StartFailed, -1,
                        "fake conversion request is incomplete"};
            }

            std::error_code error;
            std::filesystem::copy_file(paths->source, paths->output,
                                       std::filesystem::copy_options::overwrite_existing, error);
            if (error) {
                return {ssa::ports::ExternalProcessStatus::Failed, -1,
                        "cannot create fake converted output: " + error.message()};
            }
            std::filesystem::permissions(paths->output.parent_path(),
                                         std::filesystem::perms::owner_read |
                                             std::filesystem::perms::owner_exec,
                                         std::filesystem::perm_options::replace, error);
            if (error) {
                return {ssa::ports::ExternalProcessStatus::Failed, -1,
                        "cannot restrict fake conversion directory: " + error.message()};
            }
            stopSource_.request_stop();
            return {ssa::ports::ExternalProcessStatus::Succeeded, 0, {}};
        }

      private:
        std::stop_source& stopSource_;
    };

    class BlockingConversionRunner final : public ssa::ports::IExternalProcessRunner {
      public:
        explicit BlockingConversionRunner(std::binary_semaphore& conversionEntered)
            : conversionEntered_(conversionEntered) {}

        ssa::ports::ExternalProcessResult
        run(const ssa::ports::ExternalProcessRequest& request,
            const std::stop_token& stopToken = {}) const override {
            const auto paths = fakeConversionPaths(request);
            if (!paths) {
                return {ssa::ports::ExternalProcessStatus::StartFailed, -1,
                        "fake conversion request is incomplete"};
            }
            std::ofstream output(paths->output, std::ios::binary);
            output << "partial";
            if (!output) {
                return {ssa::ports::ExternalProcessStatus::Failed, -1,
                        "cannot create fake partial converted output"};
            }
            conversionEntered_.release();
            std::binary_semaphore cancellationObserved{0};
            std::stop_callback stopCallback(
                stopToken, [&cancellationObserved] { cancellationObserved.release(); });
            cancellationObserved.acquire();
            return {ssa::ports::ExternalProcessStatus::Canceled, -1, {}};
        }

      private:
        std::binary_semaphore& conversionEntered_;
    };

    std::filesystem::path writeFakeSoffice(const std::filesystem::path& directory) {
        const auto executable = directory / "fake-soffice";
        std::ofstream script(executable);
        script << R"SH(#!/bin/sh
outdir=""
source=""
while [ "$#" -gt 0 ]; do
    case "$1" in
        --outdir)
            shift
            outdir="$1"
            ;;
        --convert-to)
            shift
            ;;
        --headless)
            ;;
        *)
            source="$1"
            ;;
    esac
    shift
done
base="$(basename "$source")"
stem="${base%.*}"
)SH";
        script << "cp \"$source\" \"$outdir/$stem.xlsx\"\n";
        script.close();
        std::filesystem::permissions(executable,
                                     std::filesystem::perms::owner_exec |
                                         std::filesystem::perms::owner_read |
                                         std::filesystem::perms::owner_write,
                                     std::filesystem::perm_options::add);
        return executable;
    }
#endif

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

#ifndef _WIN32
#endif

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

TEST_CASE("SAM import keeps numbered rows with out of policy weeks") {
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "sam";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto workbook = sourceDirectory / "mixed-policy-week.xlsx";
    writeWorkbook(workbook,
                  samWorkbookRows("202600715", "IEE3", "Valid row") +
                      row(3, {inlineCell("A3", "202600716"), inlineCell("B3", "LOC-SAM"),
                              inlineCell("C3", "Out of policy week"),
                              inlineCell("D3", "2026-07-15T08:00:00Z"),
                              inlineCell("E3", "2026-07-15T09:00:00Z"), inlineCell("F3", "IEE2"),
                              inlineCell("G3", "IEE3"), inlineCell("H3", "210001"),
                              inlineCell("I3", "STE - SERVICO TERMINADO"),
                              inlineCell("J3", "SSA Terminada"), inlineCell("K3", "true")}));
    Port port(inputDirectory, dbPath, importColumns());

    const auto result = port.importSamArtifacts({{{workbook, "IEE3", 2, 2, 0}}});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->validRows == 2);
    REQUIRE(result.importSummary->invalidRows == 0);
    REQUIRE(result.importSummary->invalidDateRows == 0);
    REQUIRE(result.importSummary->inserts == 2);
    REQUIRE(result.importSummary->files.size() == 1);
    REQUIRE(result.importSummary->files.front().validRows == 2);
    REQUIRE(result.importSummary->files.front().invalidRows == 0);
    REQUIRE(result.importSummary->files.front().invalidDateRows == 0);
    REQUIRE(result.importSummary->files.front().inserts == 2);
    sqlite3* db = openDatabase(dbPath);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 2);
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
    REQUIRE(std::filesystem::exists(workbook));
    REQUIRE(std::filesystem::exists(inputDirectory / "processadas" / workbook.filename()));
}

TEST_CASE("SAM import rolls back prior sectors when a later sector conflicts") {
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "sam";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    // Both sectors claim the same snapshot instant for SSA 202600717 with different values.
    const auto firstWorkbook = sourceDirectory / "A_SAM_15-07-2026_0900AM.xlsx";
    const auto conflictingWorkbook = sourceDirectory / "B_SAM_15-07-2026_0900AM.xlsx";
    writeWorkbook(firstWorkbook, samWorkbookRows("202600717", "IEE3", "First sector"));
    writeWorkbook(
        conflictingWorkbook,
        samWorkbookRows("202600718", "MEL4", "Conflict first") +
            row(3, {inlineCell("A3", "202600717"), inlineCell("B3", "LOC-SAM"),
                    inlineCell("C3", "Conflict second"), inlineCell("D3", "2026-07-15T08:00:00Z"),
                    inlineCell("E3", "2026-07-15T09:00:00Z"), inlineCell("F3", "IEE2"),
                    inlineCell("G3", "MEL4"), inlineCell("H3", "202629"),
                    inlineCell("I3", "STE - SERVICO TERMINADO"), inlineCell("J3", "SSA Terminada"),
                    inlineCell("K3", "true")}));
    setLocalModificationTime(firstWorkbook, 2026, 7, 15, 9, 0);
    setLocalModificationTime(conflictingWorkbook, 2026, 7, 15, 9, 0);
    Port port(inputDirectory, dbPath, importColumns());

    const bool reversed = GENERATE(false, true);
    const ssa::ports::SamArtifact first{firstWorkbook, "IEE3", 1, 1, 0};
    const ssa::ports::SamArtifact conflicting{conflictingWorkbook, "MEL4", 2, 2, 0};
    const auto result = port.importSamArtifacts(
        {reversed ? std::vector{conflicting, first} : std::vector{first, conflicting}});

    // Python parity: two terminal rows of the same instant are resolved by content, in any
    // order, never rejected: the canonical row of B_SAM (larger arquivo_origem) wins.
    INFO(result.message);
    REQUIRE(result.ok());
    REQUIRE(result.message.find("duplicate_conflict") == std::string::npos);
    sqlite3* db = openDatabase(dbPath);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 2);
    REQUIRE(scalarText(db, "SELECT descricao_ssa FROM ssa_table WHERE numero_ssa='202600717'") ==
            "Conflict second");
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("input preflight preserves XLSX inventory and pending XLS classification") {
    TempDir tempDir;

    const auto inputDirectory =
        std::filesystem::path{tempDir.path().toStdString()} / "docs_entrada";
    std::filesystem::create_directories(inputDirectory);
    const auto oversized = inputDirectory / "oversized.xlsx";
    const auto legacy = inputDirectory / "pending.xls";
    createSparseFile(oversized, 128ULL * 1024ULL * 1024ULL + 1ULL);
    createSparseFile(legacy, 1);
    const ssa::infra::importing::ImportFileStager stager(inputDirectory);

    const auto result = stager.stageInputFiles();

    REQUIRE(result.rejectionReason == "file_too_large max_bytes=134217728");
    REQUIRE(result.discovered == 2);
    REQUIRE(result.discoveredXlsxSources == std::vector<std::string>{"oversized.xlsx"});
    REQUIRE(result.legacyXls == 1);
    REQUIRE(result.unsupported == 0);
    REQUIRE(result.files.empty());
    REQUIRE(std::filesystem::exists(oversized));
    REQUIRE(std::filesystem::exists(legacy));
}

TEST_CASE("file copy rejects a source changed during the staged copy") {
#ifdef _WIN32
    SKIP("Windows denies writers while the capture handle is open");
#else
    TempDir tempDir;

    constexpr std::uintmax_t copyBytes = 2ULL * 1024ULL * 1024ULL;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto source = root / "changing-source.xlsx";
    const auto destination = root / "docs_entrada" / "staged.xlsx";
    createSparseFile(source, copyBytes);

    bool firstChunkWritten = false;
    std::error_code changeError;
    const auto originalTime = std::filesystem::last_write_time(source, changeError);
    REQUIRE_FALSE(changeError);
    const auto before = ssa::infra::importing::inspectSourceFileIdentity(source, changeError);
    REQUIRE(before.has_value());
    const auto result = ssa::infra::importing::copyFileAtomically(
        {source, destination, [&] {
             firstChunkWritten = true;
             std::fstream changed(source, std::ios::binary | std::ios::in | std::ios::out);
             changed.put('X');
             changed.close();
             REQUIRE(changed.good());
             std::filesystem::last_write_time(source, originalTime + std::chrono::seconds{1},
                                              changeError);
         }});

    REQUIRE(firstChunkWritten);
    REQUIRE_FALSE(changeError);
    REQUIRE(result.status == ssa::infra::importing::FileCopyStatus::Deferred);
    REQUIRE(result.reason == "source_changed_during_read");
    const auto after = ssa::infra::importing::inspectSourceFileIdentity(source, changeError);
    REQUIRE(after.has_value());
    REQUIRE(before->identity == after->identity);
    REQUIRE(before->modified != after->modified);
    REQUIRE(result.diagnostic.find("before={" + before->diagnostic() + "}") != std::string::npos);
    REQUIRE(result.diagnostic.find("after={" + after->diagnostic() + "}") != std::string::npos);
    REQUIRE_FALSE(std::filesystem::exists(destination));
    REQUIRE(std::filesystem::is_empty(destination.parent_path()));
#endif
}

TEST_CASE("external import reports one applied and one failed staging source") {
    TempDir tempDir;

    constexpr std::uintmax_t paddingBytes = 96ULL * 1024ULL * 1024ULL;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto firstSource = root / "first.xlsx";
    const auto missingSource = root / "second.xlsx";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(dbPath.parent_path());
    const auto header =
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao da SSA"),
                inlineCell("C1", "Data de emissao")});
    writeWorkbook(firstSource,
                  header +
                      row(2, {inlineCell("A2", "202600888"), inlineCell("B2", "Fonte aplicada"),
                              inlineCell("C2", "2026-07-14")}),
                  paddingBytes);
    writeWorkbook(missingSource, header + row(2, {inlineCell("A2", "202600889"),
                                                  inlineCell("B2", "Fonte removida"),
                                                  inlineCell("C2", "2026-07-14")}));
    bool firstChunkWritten = false;
    bool removed = false;
    std::error_code removeError;
    ssa::infra::importing::SpreadsheetImportWorkflowPort::SynchronizationSignals synchronization;
    synchronization.afterFirstChunkWritten = [&] {
        firstChunkWritten = true;
        removed = std::filesystem::remove(missingSource, removeError);
    };
    Port port(inputDirectory, dbPath, importColumns(), true, synchronization);
    ssa::ports::ImportExternalFilesRequest request;
    request.files = {firstSource, missingSource};

    const auto result = port.importExternalFiles(request);

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(firstChunkWritten);
    REQUIRE(removed);
    REQUIRE_FALSE(removeError);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(result.warning);
    REQUIRE(result.importSummary.has_value());
    const auto& summary = *result.importSummary;
    REQUIRE(summary.discovered == 2);
    REQUIRE(summary.accepted == 1);
    REQUIRE(summary.rejected == 0);
    REQUIRE(summary.ignored == 0);
    REQUIRE(summary.failed == 1);
    REQUIRE(summary.preserved == 1);
    REQUIRE(summary.files.size() == 2);
    REQUIRE(summary.files[0].status == ssa::ports::ImportFileStatus::Applied);
    REQUIRE(summary.files[1].status == ssa::ports::ImportFileStatus::Failed);
}

TEST_CASE("staging cancellation stays clean with a pending legacy workbook") {
    TempDir tempDir;

    constexpr std::uintmax_t copyBytes = 128ULL * 1024ULL * 1024ULL;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto legacy = root / "broken.xls";
    const auto largeSource = root / "large-source.xlsx";
    const auto inputDirectory = root / "docs_entrada";
    createSparseFile(legacy, 1);
    createSparseFile(largeSource, copyBytes);
    std::stop_source stopSource;
    bool firstChunkWritten = false;
    const ssa::infra::importing::ImportFileStager stager(inputDirectory, [&] {
        firstChunkWritten = true;
        stopSource.request_stop();
    });
    const auto result = stager.stageExternalFiles({legacy, largeSource}, stopSource.get_token());

    REQUIRE(firstChunkWritten);
    REQUIRE(result.rejectionReason == "canceled");
    REQUIRE(result.diagnostic.empty());
    REQUIRE(result.files.empty());
    REQUIRE(std::filesystem::exists(legacy));
    REQUIRE(std::filesystem::is_empty(inputDirectory));
}

TEST_CASE("workflow cancellation after staging removes the owned external copy") {
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "source";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto source = sourceDirectory / "selected.xlsx";
    writeWorkbook(source, row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                                  inlineCell("C1", "Descricao da SSA")}) +
                              row(2, {inlineCell("A2", "202600408"), inlineCell("B2", "ASE"),
                                      inlineCell("C2", "Cancelar apos staging")}));
    const Writer writer(sqliteWriterAccess(), dbPath, importColumns());
    ssa::infra::importing::ResolvedSsaImportRows previous;
    previous.rows.push_back({{"numero_ssa", "202600409"}, {"descricao_ssa", "Anterior"}});
    REQUIRE(writer.write(previous, 1, 0, false).rowsWritten == 1);
    ssa::infra::sqlite::SqliteConnection blocker(dbPath,
                                                 ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
    REQUIRE(sqlite3_exec(blocker.handle(), "BEGIN EXCLUSIVE", nullptr, nullptr, nullptr) ==
            SQLITE_OK);
    const auto writerBusyEntered = std::make_shared<Writer::SynchronizationSemaphore>(0);
    ssa::infra::importing::SpreadsheetImportWorkflowPort::SynchronizationSignals synchronization;
    synchronization.writerBusyEntered = writerBusyEntered;
    Port port(inputDirectory, dbPath, importColumns(), true, synchronization);
    std::stop_source stopSource;
    auto operation = std::async(std::launch::async, [&] {
        return port.importExternalFiles({.files = {source}}, stopSource.get_token());
    });
    REQUIRE(writerBusyEntered->try_acquire_for(kWorkerEventTimeout));
    REQUIRE(directWorkbookCount(inputDirectory) == 1);

    stopSource.request_stop();
    REQUIRE(operation.wait_for(std::chrono::seconds{2}) == std::future_status::ready);
    const auto result = operation.get();
    REQUIRE(sqlite3_exec(blocker.handle(), "ROLLBACK", nullptr, nullptr, nullptr) == SQLITE_OK);

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Canceled);
    REQUIRE(directWorkbookCount(inputDirectory) == 0);
    REQUIRE(std::filesystem::exists(source));
    sqlite3* db = openDatabase(dbPath);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600409'") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600408'") == 0);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

#ifndef _WIN32
#endif

#ifndef _WIN32
#endif

#ifdef _WIN32
#endif

TEST_CASE("consolidation rejects a source replaced after journal planning") {
    TempDir tempDir;

    const auto inputDirectory =
        std::filesystem::path{tempDir.path().toStdString()} / "docs_entrada";
    const auto source = inputDirectory / "source.xlsx";
    const auto original = inputDirectory / "original.xlsx";
    std::filesystem::create_directories(inputDirectory);
    createSparseFile(source, 1);

    const ssa::infra::importing::ImportFileConsolidator stager(inputDirectory);
    const auto plan = stager.plan({{{source}, true}});
    REQUIRE(plan.error.empty());
    REQUIRE(plan.entries.size() == 1);
    REQUIRE(plan.entries.front().moves.size() == 1);
    REQUIRE_FALSE(plan.entries.front().moves.front().sourceIdentity.empty());

    std::filesystem::rename(source, original);
    createSparseFile(source, 1);
    const auto result = stager.consolidate(plan);

    REQUIRE(result.failed == 1);
    REQUIRE(result.error == "consolidation source identity does not match journal");
    REQUIRE(std::filesystem::exists(source));
    REQUIRE_FALSE(std::filesystem::exists(plan.entries.front().moves.front().destination));
}

TEST_CASE("legacy converter rejects a stopped token before starting a process") {
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const ssa::infra::importing::LegacySpreadsheetConverter converter(root / "soffice", nullptr);
    std::stop_source stopSource;
    stopSource.request_stop();

    const auto result = converter.convertToXlsx({root / "source.xls", root / "output.xlsx"},
                                                stopSource.get_token());

    REQUIRE(result.status == ssa::infra::importing::LegacySpreadsheetConversionStatus::Canceled);
    REQUIRE(result.message.find("canceled") != std::string::npos);
    REQUIRE_FALSE(std::filesystem::exists(root / "output.xlsx"));
}

#ifndef _WIN32
TEST_CASE("legacy converter treats a configured directory as unavailable") {
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const ssa::infra::importing::LegacySpreadsheetConverter converter(root, nullptr);

    const auto result = converter.convertToXlsx({root / "source.xls", root / "output.xlsx"});

    REQUIRE(result.status ==
            ssa::infra::importing::LegacySpreadsheetConversionStatus::ToolUnavailable);
    REQUIRE(result.message == "xls converter unavailable");
}
#endif

#ifndef _WIN32
TEST_CASE("legacy converter keeps dotted source names") {
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto source = root / "relatorio.v1.xls";
    const auto destination = root / "output.xlsx";
    {
        std::ofstream input(source);
        input << "source";
    }
    const ssa::infra::importing::LegacySpreadsheetConverter converter(
        writeFakeSoffice(root), std::make_shared<CopyingConversionRunner>());

    const auto result = converter.convertToXlsx({source, destination});

    CAPTURE(result.message, result.diagnostic);
    REQUIRE(result.status == ssa::infra::importing::LegacySpreadsheetConversionStatus::Succeeded);
    REQUIRE(readFile(destination) == "source");
}

TEST_CASE("xlsx reader rejects an invalid shared string reference") {
    TempDir tempDir;
    const auto workbook = std::filesystem::path{tempDir.path().toStdString()} / "bad-shared.xlsx";
    writeWorkbook(workbook, row(1, {"<c r=\"A1\" t=\"s\"><v>99</v></c>"}), 0,
                  R"(<?xml version="1.0" encoding="UTF-8"?>
<sst xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main" uniqueCount="1">
<si><t>Numero SSA</t></si></sst>)");

    REQUIRE_THROWS_WITH(ssa::infra::importing::XlsxWorkbookReader::readFirstSheet(workbook),
                        "invalid xlsx shared string index");
}

TEST_CASE("legacy converter cancellation preserves destination and removes temporary output") {
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto source = root / "source.xls";
    const auto destination = root / "output.xlsx";
    {
        std::ofstream input(source);
        input << "source";
        std::ofstream previous(destination);
        previous << "previous";
    }
    std::binary_semaphore conversionEntered{0};
    const auto processRunner = std::make_shared<BlockingConversionRunner>(conversionEntered);
    const ssa::infra::importing::LegacySpreadsheetConverter converter(writeFakeSoffice(root),
                                                                      processRunner);
    std::stop_source stopSource;
    auto operation = std::async(std::launch::async, [&] {
        return converter.convertToXlsx({source, destination}, stopSource.get_token());
    });

    const bool conversionStarted = conversionEntered.try_acquire_for(kWorkerEventTimeout);
    stopSource.request_stop();
    REQUIRE(conversionStarted);
    REQUIRE(operation.wait_for(std::chrono::seconds{2}) == std::future_status::ready);
    const auto result = operation.get();

    CAPTURE(static_cast<int>(result.status), result.message, result.diagnostic);
    REQUIRE(result.status == ssa::infra::importing::LegacySpreadsheetConversionStatus::Canceled);
    REQUIRE(readFile(destination) == "previous");
    for (const auto& entry : std::filesystem::directory_iterator(root)) {
        REQUIRE_FALSE(entry.path().filename().string().starts_with("ssa_xls_conversion_"));
    }
}

TEST_CASE("legacy converter reports cleanup failure when output copy is canceled") {
    if (::geteuid() == 0) {
        SKIP("permission cleanup failure cannot be simulated as root");
    }
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto source = root / "source.xls";
    const auto destination = root / "output.xlsx";
    {
        std::ofstream input(source, std::ios::binary);
        input << "source";
        REQUIRE(input.good());
    }
    std::stop_source stopSource;
    const auto processRunner = std::make_shared<SuccessfulConversionThenCancelRunner>(stopSource);
    const ssa::infra::importing::LegacySpreadsheetConverter converter(writeFakeSoffice(root),
                                                                      processRunner);

    const auto result = converter.convertToXlsx({source, destination}, stopSource.get_token());

    std::size_t cleanupDirectoryCount = 0;
    for (const auto& entry : std::filesystem::directory_iterator(root)) {
        if (entry.is_directory() &&
            entry.path().filename().string().starts_with("ssa_xls_conversion_")) {
            ++cleanupDirectoryCount;
            std::filesystem::permissions(entry.path(), std::filesystem::perms::owner_all,
                                         std::filesystem::perm_options::replace);
            REQUIRE(std::filesystem::remove_all(entry.path()) > 0);
        }
    }
    REQUIRE(cleanupDirectoryCount == 1);
    REQUIRE(result.status ==
            ssa::infra::importing::LegacySpreadsheetConversionStatus::CleanupFailed);
    REQUIRE(result.message == "cannot clean canceled xls conversion");
    REQUIRE(result.diagnostic.find("cannot remove xls conversion temporary directory") !=
            std::string::npos);
    REQUIRE(result.diagnostic.find("path=") != std::string::npos);
    REQUIRE(result.diagnostic.find("error=temporary directory remains") != std::string::npos);
    REQUIRE_FALSE(std::filesystem::exists(destination));
}
#endif

TEST_CASE("xlsx extraction cancellation is prompt and a second read succeeds") {
    TempDir tempDir;

    constexpr std::size_t largeXmlBytes = std::size_t{24} * 1024 * 1024;
    const auto workbook =
        std::filesystem::path{tempDir.path().toStdString()} / "large-workbook.xlsx";
    const auto rowsXml = "<!--" + std::string(largeXmlBytes, 'x') + "-->" +
                         row(1, {inlineCell("A1", "Numero SSA")}) +
                         row(2, {inlineCell("A2", "202600300")});
    writeWorkbook(workbook, rowsXml);
    ssa::infra::importing::XlsxPackage package(workbook);
    std::stop_source stopSource;
    std::promise<void> firstChunkPromise;
    auto firstChunkFuture = firstChunkPromise.get_future();
    std::promise<void> continueExtractionPromise;
    auto continueExtractionFuture = continueExtractionPromise.get_future();
    auto operation = std::async(std::launch::async, [&] {
        try {
            bool firstChunkSignaled = false;
            package.streamTextEntry(
                "xl/worksheets/sheet1.xml", true,
                [&](const std::string_view) {
                    if (firstChunkSignaled) {
                        return;
                    }
                    firstChunkSignaled = true;
                    firstChunkPromise.set_value();
                    continueExtractionFuture.wait();
                },
                stopSource.get_token());
            return std::error_code{};
        } catch (const std::system_error& error) {
            return error.code();
        }
    });

    const bool firstChunkObserved =
        firstChunkFuture.wait_for(std::chrono::seconds{1}) == std::future_status::ready;
    stopSource.request_stop();
    continueExtractionPromise.set_value();
    REQUIRE(firstChunkObserved);

    REQUIRE(operation.wait_for(std::chrono::seconds{1}) == std::future_status::ready);
    REQUIRE(operation.get() == std::make_error_code(std::errc::operation_canceled));
    const auto secondRead = ssa::infra::importing::XlsxWorkbookReader::readFirstSheet(workbook);
    REQUIRE(secondRead.rows.size() == 2);
    REQUIRE(secondRead.rows.at(1).at(0) == "202600300");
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

TEST_CASE("sqlite import writer rejects a stopped token before creating the database") {
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto dbPath = root / "data" / "ssas.db";
    const Writer writer(sqliteWriterAccess(), dbPath, importColumns());
    std::stop_source stopSource;
    stopSource.request_stop();

    REQUIRE_THROWS_AS(writer.startSession(false, stopSource.get_token()), std::system_error);
    REQUIRE_FALSE(std::filesystem::exists(dbPath));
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

TEST_CASE("sqlite import stops promptly while locked and remains reusable") {
    TempDir tempDir;

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const auto busyEntered = std::make_shared<Writer::SynchronizationSemaphore>(0);
    const Writer::SynchronizationSignals synchronization{.busyEntered = busyEntered};
    const Writer writer(sqliteWriterAccess(), dbPath, importColumns(), "ssa_table",
                        synchronization);
    ssa::infra::importing::ResolvedSsaImportRows previous;
    previous.rows.push_back({{"numero_ssa", "202600205"}, {"descricao_ssa", "Anterior"}});
    REQUIRE(writer.write(previous, 1, 0, false).rowsWritten == 1);

    ssa::infra::sqlite::SqliteConnection blocker(dbPath,
                                                 ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
    REQUIRE(sqlite3_exec(blocker.handle(), "BEGIN EXCLUSIVE", nullptr, nullptr, nullptr) ==
            SQLITE_OK);

    ssa::infra::importing::ResolvedSsaImportRows replacement;
    replacement.rows.push_back({{"numero_ssa", "202600206"}, {"descricao_ssa", "Nova"}});
    std::stop_source stopSource;
    auto operation = std::async(std::launch::async, [&] {
        try {
            static_cast<void>(writer.write(replacement, 1, 0, true, stopSource.get_token()));
            return std::error_code{};
        } catch (const std::system_error& error) {
            return error.code();
        }
    });

    REQUIRE(busyEntered->try_acquire_for(kWorkerEventTimeout));
    stopSource.request_stop();
    REQUIRE(operation.wait_for(std::chrono::milliseconds{500}) == std::future_status::ready);
    REQUIRE(operation.get() == std::make_error_code(std::errc::operation_canceled));
    REQUIRE(sqlite3_exec(blocker.handle(), "ROLLBACK", nullptr, nullptr, nullptr) == SQLITE_OK);

    sqlite3* verification = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &verification) == SQLITE_OK);
    REQUIRE(scalarInt(verification,
                      "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600205'") == 1);
    REQUIRE(scalarInt(verification,
                      "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600206'") == 0);
    REQUIRE(sqlite3_close(verification) == SQLITE_OK);
    REQUIRE(writer.write(replacement, 1, 0, true).rowsWritten == 1);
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

TEST_CASE("sqlite import cancels a blocked commit and rolls back explicitly") {
    TempDir tempDir;

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const auto busyEntered = std::make_shared<Writer::SynchronizationSemaphore>(0);
    const Writer::SynchronizationSignals synchronization{.busyEntered = busyEntered};
    const Writer writer(sqliteWriterAccess(), dbPath, importColumns(), "ssa_table",
                        synchronization);
    ssa::infra::importing::ResolvedSsaImportRows previous;
    previous.rows.push_back({{"numero_ssa", "202600207"}, {"descricao_ssa", "Anterior"}});
    REQUIRE(writer.write(previous, 1, 0, false).rowsWritten == 1);

    sqlite3* reader = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &reader) == SQLITE_OK);
    REQUIRE(sqlite3_exec(reader, "PRAGMA journal_mode=DELETE", nullptr, nullptr, nullptr) ==
            SQLITE_OK);
    REQUIRE(sqlite3_exec(reader, "BEGIN", nullptr, nullptr, nullptr) == SQLITE_OK);
    sqlite3_stmt* readStatement = nullptr;
    REQUIRE(sqlite3_prepare_v2(reader, "SELECT COUNT(*) FROM ssa_table", -1, &readStatement,
                               nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_step(readStatement) == SQLITE_ROW);

    ssa::infra::importing::ResolvedSsaImportRows replacement;
    replacement.rows.push_back({{"numero_ssa", "202600208"}, {"descricao_ssa", "Nova"}});
    std::stop_source stopSource;
    auto operation = std::async(std::launch::async, [&] {
        try {
            static_cast<void>(writer.write(replacement, 1, 0, true, stopSource.get_token()));
            return std::error_code{};
        } catch (const std::system_error& error) {
            return error.code();
        }
    });

    REQUIRE(busyEntered->try_acquire_for(kWorkerEventTimeout));
    stopSource.request_stop();
    REQUIRE(operation.wait_for(std::chrono::milliseconds{500}) == std::future_status::ready);
    REQUIRE(operation.get() == std::make_error_code(std::errc::operation_canceled));
    REQUIRE(sqlite3_finalize(readStatement) == SQLITE_OK);
    REQUIRE(sqlite3_exec(reader, "ROLLBACK", nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(reader) == SQLITE_OK);

    sqlite3* verification = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &verification) == SQLITE_OK);
    REQUIRE(scalarText(verification, "PRAGMA integrity_check") == "ok");
    REQUIRE(scalarInt(verification,
                      "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600207'") == 1);
    REQUIRE(scalarInt(verification,
                      "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600208'") == 0);
    REQUIRE(sqlite3_close(verification) == SQLITE_OK);
    REQUIRE(writer.write(replacement, 1, 0, true).rowsWritten == 1);
}

TEST_CASE("sqlite import survives process death before and after commit") {
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    for (const bool commitBeforeKill : {false, true}) {
        const auto scenario = commitBeforeKill ? "after" : "before";
        const auto dbPath = root / scenario / "ssas.db";
        const auto readyPath = root / scenario / "ready";
        std::filesystem::create_directories(dbPath.parent_path());

        sqlite3* seed = nullptr;
        REQUIRE(sqlite3_open(dbPath.string().c_str(), &seed) == SQLITE_OK);
        REQUIRE(sqlite3_exec(seed,
                             "CREATE TABLE ssa_table(numero_ssa TEXT, descricao_ssa TEXT, "
                             "id INTEGER PRIMARY KEY);"
                             "INSERT INTO ssa_table(numero_ssa, descricao_ssa) "
                             "VALUES('202600210', 'Anterior');",
                             nullptr, nullptr, nullptr) == SQLITE_OK);
        REQUIRE(sqlite3_close(seed) == SQLITE_OK);

        QProcess child;
        child.start(QString::fromUtf8(SSA_SQLITE_CRASH_PROBE_PATH),
                    {ssa::qt::toQString(dbPath), ssa::qt::toQString(readyPath), scenario});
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
        REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600210'") ==
                (commitBeforeKill ? 0 : 1));
        REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600211'") ==
                (commitBeforeKill ? 1 : 0));
        REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM sqlite_schema WHERE type='index' AND "
                              "name='ux_ssa_table_numero_ssa'") == (commitBeforeKill ? 1 : 0));
        REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM sqlite_schema WHERE type='index' AND "
                              "name='idx_ssa_table_import_dirty_canonical'") ==
                (commitBeforeKill ? 1 : 0));
        REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM sqlite_schema WHERE type='index' AND "
                              "name='idx_ssa_table_numero_ssa'") == 0);
        REQUIRE(scalarInt(db, "PRAGMA user_version") == 0);
        if (commitBeforeKill) {
            REQUIRE(scalarText(db, "SELECT sql FROM sqlite_master WHERE "
                                   "name='ux_ssa_table_numero_ssa'") == kFullUniqueSsaIndexSql);
        }
        REQUIRE(sqlite3_close(db) == SQLITE_OK);

        const std::vector<ssa::domain::ColumnDef> columns{{.key = "numero_ssa"},
                                                          {.key = "descricao_ssa"}};
        const Writer writer(sqliteWriterAccess(), dbPath, columns);
        ssa::infra::importing::ResolvedSsaImportRows retry;
        retry.rows.push_back({{"numero_ssa", "202600212"}, {"descricao_ssa", "Retry"}});
        REQUIRE(writer.write(retry, 1, 0, true).rowsWritten == 1);
        REQUIRE_FALSE(std::filesystem::exists(dbPath.string() + "-journal"));
        REQUIRE_FALSE(std::filesystem::exists(dbPath.string() + "-wal"));
        REQUIRE_FALSE(std::filesystem::exists(dbPath.string() + "-shm"));
    }
}

TEST_CASE("consolidation journal cleanup is one bounded atomic batch") {
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto dbPath = root / "ssas.db";
    const auto busyEntered = std::make_shared<Writer::SynchronizationSemaphore>(0);
    const Writer::SynchronizationSignals synchronization{.busyEntered = busyEntered};
    const Writer writer(sqliteWriterAccess(), dbPath, importColumns(), "ssa_table",
                        synchronization);
    std::vector<ssa::infra::importing::ImportConsolidationMove> moves;
    std::filesystem::create_directories(root / "docs_entrada");
    for (std::size_t index = 0; index < 65; ++index) {
        const auto source = root / "docs_entrada" / ("source_" + std::to_string(index) + ".xlsx");
        const auto destination = root / "docs_entrada" / "processadas" / source.filename();
        createSparseFile(source, 1);
        moves.push_back({source, destination, true});
    }
    auto session = writer.startSession(false);
    session.recordConsolidation(moves);
    static_cast<void>(session.finish());
    const auto persistedMoves = writer.pendingConsolidation();
    ssa::infra::sqlite::SqliteConnection blocker(dbPath,
                                                 ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
    REQUIRE(sqlite3_exec(blocker.handle(), "BEGIN EXCLUSIVE", nullptr, nullptr, nullptr) ==
            SQLITE_OK);
    QElapsedTimer elapsed;
    elapsed.start();

    REQUIRE_THROWS(writer.completeConsolidation(persistedMoves));

    REQUIRE(busyEntered->try_acquire());
    REQUIRE(elapsed.elapsed() < 1'000);
    REQUIRE(sqlite3_exec(blocker.handle(), "ROLLBACK", nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(writer.pendingConsolidation().size() == 65);

    REQUIRE(sqlite3_exec(blocker.handle(), "BEGIN EXCLUSIVE", nullptr, nullptr, nullptr) ==
            SQLITE_OK);
    auto cleanup = std::async(std::launch::async, [&] {
        writer.completeConsolidation(persistedMoves, std::chrono::milliseconds{1'000});
    });
    REQUIRE(busyEntered->try_acquire_for(kWorkerEventTimeout));
    REQUIRE(sqlite3_exec(blocker.handle(), "ROLLBACK", nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(cleanup.wait_for(std::chrono::seconds{2}) == std::future_status::ready);
    cleanup.get();
    REQUIRE(writer.pendingConsolidation().empty());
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

TEST_CASE("rescan resumes completed journal moves and keeps partial failure resumable") {
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    const auto firstSource = inputDirectory / "first.xlsx";
    const auto secondSource = inputDirectory / "second.xlsx";
    const auto firstDestination = inputDirectory / "processadas" / "first.xlsx";
    const auto secondDestination = inputDirectory / "processadas" / "second.xlsx";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    createSparseFile(firstSource, 1);
    createSparseFile(secondSource, 1);

    ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath, importColumns());
    auto session = writer.startSession(false);
    session.recordConsolidation(
        {{{firstSource, firstDestination, true}, {secondSource, secondDestination, true}}});
    static_cast<void>(session.finish());
    const auto heldSecondSource = root / "held-second.xlsx";
    std::filesystem::rename(secondSource, heldSecondSource);

    Port port(inputDirectory, dbPath, importColumns());
    const auto partial = port.rescan({ssa::ports::RescanMode::Incremental});

    // The resume stopped short, so the rescan itself never ran: failed, but resumable.
    REQUIRE(partial.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(partial.warning);
    REQUIRE(std::filesystem::exists(firstDestination));
    REQUIRE_FALSE(std::filesystem::exists(firstSource));
    REQUIRE_FALSE(std::filesystem::exists(secondDestination));
    REQUIRE(writer.pendingConsolidation().size() == 1);

    std::filesystem::rename(heldSecondSource, secondSource);
    const auto resumed = port.rescan({ssa::ports::RescanMode::Incremental});

    REQUIRE(resumed.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE_FALSE(resumed.warning);
    REQUIRE(std::filesystem::exists(secondDestination));
    REQUIRE_FALSE(std::filesystem::exists(secondSource));
    REQUIRE(writer.pendingConsolidation().empty());
}

TEST_CASE("sqlite consolidation journal survives process death around cleanup commit") {
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    for (const auto scenario : {"journal-delete-before-commit", "journal-delete-after-commit"}) {
        const bool committed = std::string_view{scenario} == "journal-delete-after-commit";
        const auto scenarioRoot = root / scenario;
        const auto dbPath = scenarioRoot / "ssas.db";
        const auto readyPath = scenarioRoot / "ready";
        const auto source = scenarioRoot / "docs_entrada" / "pending.xlsx";
        const auto destination = scenarioRoot / "docs_entrada" / "processadas" / "pending.xlsx";
        std::filesystem::create_directories(source.parent_path());
        createSparseFile(source, 1);
        const std::vector<ssa::domain::ColumnDef> columns{{.key = "numero_ssa"},
                                                          {.key = "descricao_ssa"}};
        const Writer writer(sqliteWriterAccess(), dbPath, columns);
        auto session = writer.startSession(false);
        session.recordConsolidation({{{source, destination, true}}});
        static_cast<void>(session.finish());

        sqlite3* reader = nullptr;
        sqlite3_stmt* readStatement = nullptr;
        if (!committed) {
            REQUIRE(sqlite3_open(dbPath.string().c_str(), &reader) == SQLITE_OK);
            REQUIRE(sqlite3_exec(reader, "PRAGMA journal_mode=DELETE", nullptr, nullptr, nullptr) ==
                    SQLITE_OK);
            REQUIRE(sqlite3_exec(reader, "BEGIN", nullptr, nullptr, nullptr) == SQLITE_OK);
            REQUIRE(sqlite3_prepare_v2(reader,
                                       "SELECT COUNT(*) FROM ssa_import_consolidation_journal", -1,
                                       &readStatement, nullptr) == SQLITE_OK);
            REQUIRE(sqlite3_step(readStatement) == SQLITE_ROW);
        }

        QProcess child;
        child.start(QString::fromUtf8(SSA_SQLITE_CRASH_PROBE_PATH),
                    {ssa::qt::toQString(dbPath), ssa::qt::toQString(readyPath), scenario,
                     ssa::qt::toQString(source), ssa::qt::toQString(destination)});
        REQUIRE(child.waitForStarted(5000));
        const auto transactionJournal = std::filesystem::path{dbPath.string() + "-journal"};
        const auto readyOutput = waitForCrashProbeReady(child);
        INFO(readyOutput.toStdString());
        INFO(child.readAllStandardError().toStdString());
        REQUIRE(readyOutput.contains("READY"));
        REQUIRE(std::filesystem::exists(committed ? readyPath : transactionJournal));
        child.kill();
        REQUIRE(child.waitForFinished(5000));
        REQUIRE(child.exitStatus() == QProcess::CrashExit);
        if (!committed) {
            REQUIRE(sqlite3_finalize(readStatement) == SQLITE_OK);
            REQUIRE(sqlite3_exec(reader, "ROLLBACK", nullptr, nullptr, nullptr) == SQLITE_OK);
            REQUIRE(sqlite3_close(reader) == SQLITE_OK);
        }

        sqlite3* db = nullptr;
        REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
        REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
        // A committed cleanup leaves no journal; an interrupted one keeps its entry.
        REQUIRE(scalarInt(db, committed
                                  ? "SELECT COUNT(*) FROM sqlite_master WHERE "
                                    "name='ssa_import_consolidation_journal'"
                                  : "SELECT COUNT(*) FROM ssa_import_consolidation_journal") ==
                (committed ? 0 : 1));
        REQUIRE(sqlite3_close(db) == SQLITE_OK);

        if (!committed) {
            writer.completeConsolidation(writer.pendingConsolidation());
        }
        REQUIRE(writer.pendingConsolidation().empty());
        ssa::infra::importing::ResolvedSsaImportRows retry;
        retry.rows.push_back({{"numero_ssa", "202600215"}, {"descricao_ssa", "Retry"}});
        REQUIRE(writer.write(retry, 1, 0, false).rowsWritten == 1);
        REQUIRE_FALSE(std::filesystem::exists(dbPath.string() + "-journal"));
        REQUIRE_FALSE(std::filesystem::exists(dbPath.string() + "-wal"));
        REQUIRE_FALSE(std::filesystem::exists(dbPath.string() + "-shm"));
    }
}

TEST_CASE("external import does not repeat a selected source recovered from staged journal") {
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "external";
    const auto inputDirectory = root / "docs_entrada";
    const auto processedDirectory = inputDirectory / "processadas";
    const auto dbPath = root / "data" / "ssas.db";
    const auto source = sourceDirectory / "selected.xlsx";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    writeWorkbook(
        source,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600216"), inlineCell("B2", "ASE"),
                    inlineCell("C2", "Recovered staged source"), inlineCell("D2", "2026-07-18")}));

    const ssa::infra::importing::ImportFileStager stager(inputDirectory);
    const auto staged = stager.stageExternalFiles({source});
    REQUIRE(staged.files.size() == 1);
    const ssa::infra::importing::ImportFileConsolidator consolidator(inputDirectory);
    const auto plan = consolidator.plan({{staged.files.front().consolidationSources, true,
                                          staged.files.front().consolidationFilename}});
    REQUIRE(plan.error.empty());
    REQUIRE(plan.entries.size() == 1);

    const Writer writer(sqliteWriterAccess(), dbPath, importColumns());
    ssa::infra::importing::ResolvedSsaImportRows rows;
    rows.rows.push_back(
        {{"numero_ssa", "202600216"}, {"descricao_ssa", "Recovered staged source"}});
    auto session = writer.startSession(false);
    REQUIRE(session.write(rows, 1, 0).rowsWritten == 1);
    session.recordConsolidation(plan.entries.front().moves);
    static_cast<void>(session.finish());

    Port port(inputDirectory, dbPath, importColumns());
    const auto result = port.importExternalFiles({.files = {source}});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE_FALSE(result.warning);
    REQUIRE(std::filesystem::exists(source));
    REQUIRE(directWorkbookCount(inputDirectory) == 0);
    REQUIRE(directWorkbookCount(processedDirectory) == 1);
    REQUIRE(std::filesystem::exists(processedDirectory / source.filename()));
    REQUIRE(writer.pendingConsolidation().empty());
    ssa::infra::sqlite::SqliteConnection verification(dbPath,
                                                      ssa::infra::sqlite::SqliteOpenMode::ReadOnly);
    REQUIRE(scalarText(verification.handle(), "PRAGMA integrity_check") == "ok");
    REQUIRE(scalarInt(verification.handle(),
                      "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600216'") == 1);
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

#ifdef _WIN32
TEST_CASE("import defers a workbook locked exclusively and imports it next run") {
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
    writeWorkbook(source,
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao da SSA"),
                          inlineCell("C1", "Data de emissao")}) +
                      row(2, {inlineCell("A2", "202600502"), inlineCell("B2", "Locked"),
                              inlineCell("C2", "2026-07-01")}));
    const auto mode =
        scenario == 2 ? ssa::ports::RescanMode::Full : ssa::ports::RescanMode::Incremental;
    const auto run = [&] {
        Port port(inputDirectory, dbPath, importColumns());
        return scenario == 0 ? port.importExternalFiles({.files = {source}}) : port.rescan({mode});
    };
    {
        const auto closeWriter = [](void* handle) { CloseHandle(handle); };
        std::unique_ptr<void, decltype(closeWriter)> writer(
            CreateFileW(source.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                        FILE_ATTRIBUTE_NORMAL, nullptr),
            closeWriter);
        REQUIRE(writer.get() != INVALID_HANDLE_VALUE);
        const auto result = run();
        INFO(result.message);
        INFO(result.diagnostic);
        REQUIRE(result.status == ssa::ports::WorkflowStatus::Rejected);
        REQUIRE(result.importSummary.has_value());
        REQUIRE(result.importSummary->files.front().reason == "source_in_use");
        REQUIRE(result.diagnostic.find("win32_error=32") != std::string::npos);
    }
    REQUIRE(std::filesystem::exists(source));
    REQUIRE_FALSE(std::filesystem::exists(inputDirectory / "processadas" / "source.xlsx"));
    const auto retried = run();
    INFO(retried.message);
    INFO(retried.diagnostic);
    REQUIRE(retried.ok());
    ssa::infra::sqlite::SqliteConnection verification(dbPath);
    REQUIRE(scalarInt(verification.handle(),
                      "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600502'") == 1);
}

#endif
TEST_CASE("import uses the captured mtime when a workbook is replaced after discovery") {
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    // Processed files participate in a full rescan without root consolidation identity checks.
    const auto source = inputDirectory / "processadas" / "source.xlsx";
    const auto replacement = root / "replacement.xlsx";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(source.parent_path());
    std::filesystem::create_directories(dbPath.parent_path());
    Writer::createEmpty(dbPath, importColumns());
    const auto rows = row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao da SSA"),
                              inlineCell("C1", "Data de emissao")}) +
                      row(2, {inlineCell("A2", "202600502"), inlineCell("B2", "Replacement"),
                              inlineCell("C2", "2026-07-01")});
    writeWorkbook(source, rows);
    writeWorkbook(replacement, rows);
    setLocalModificationTime(source, 2026, 7, 12, 9, 45);
    setLocalModificationTime(replacement, 2026, 7, 14, 13, 30);
    bool replaced = false;
    ssa::ports::RescanRequest request{ssa::ports::RescanMode::Full};
    request.progress = [&](const auto& update) {
        if (update.stage == ssa::ports::WorkflowProgressStage::ProcessingFile && !replaced) {
            std::filesystem::rename(source, root / "discovered.xlsx");
            std::filesystem::rename(replacement, source);
            replaced = true;
        }
    };
    Port port(inputDirectory, dbPath, importColumns(), false);
    const auto result = port.rescan(request);
    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(replaced);
    REQUIRE(result.ok());
    ssa::infra::sqlite::SqliteConnection verification(dbPath);
    REQUIRE(scalarText(verification.handle(),
                       "SELECT data_arquivo_origem FROM ssa_table "
                       "WHERE numero_ssa='202600502'") == "2026-07-14 13:30:00");
    REQUIRE(scalarText(verification.handle(),
                       "SELECT data_planilha FROM ssa_table "
                       "WHERE numero_ssa='202600502'") == "2026-07-14T13:30:00");
    const auto captured = ssa::infra::importing::XlsxWorkbookReader::readFirstSheet(source);
    // Read after the swap: NTFS gives a file renamed onto a just-freed name the old creation
    // time (tunneling), so the replacement's own earlier birth time can be a second off (P101).
    const auto created = QFileInfo{ssa::qt::toQString(source)}.birthTime();
    REQUIRE(captured.sourceCreatedTimestamp ==
            (created.isValid() ? created.toLocalTime().toString("yyyy-MM-dd HH:mm:ss").toStdString()
                               : std::string{}));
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

TEST_CASE("derivadas sync failures report failed files in every import mode") {
    const auto mode = GENERATE(0, 1, 2);
    CAPTURE(mode);
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto input = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(input);
    std::filesystem::create_directories(dbPath.parent_path());
    Writer::createEmpty(dbPath, importColumns());
    const auto source = input / "SSAs Derivadas e Relacionadas_bad.xlsx";
    writeWorkbook(source, row(1, {inlineCell("A1", "other"), inlineCell("B1", "value")}) +
                              row(2, {inlineCell("A2", "a"), inlineCell("B2", "b")}));
    const auto regular = input / "Consulta SSA.xlsx";
    writeWorkbook(regular,
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao da SSA"),
                          inlineCell("C1", "Data de emissao")}) +
                      row(2, {inlineCell("A2", "202600601"), inlineCell("B2", "Parent"),
                              inlineCell("C2", "2026-07-01")}));
    Port port(input, dbPath, importColumns());
    const auto result = mode == 1 ? port.importExternalFiles({{regular, source}})
                                  : port.rescan({mode == 2 ? ssa::ports::RescanMode::Full
                                                           : ssa::ports::RescanMode::Incremental});
    REQUIRE(result.importSummary);
    CHECK(result.importSummary->ignored == 0);
    const auto file = std::ranges::find(result.importSummary->files, source.filename().string(),
                                        &ssa::ports::ImportFileResult::source);
    REQUIRE(file != result.importSummary->files.end());
    CHECK(file->status == ssa::ports::ImportFileStatus::Failed);
    CHECK_FALSE(file->derivadas);
    CHECK(result.status ==
          (mode == 2 ? ssa::ports::WorkflowStatus::Failed : ssa::ports::WorkflowStatus::Succeeded));
    CHECK(result.importSummary->accepted == (mode == 2 ? 0 : 1));
    CHECK(result.diagnostic.find("derivadas_sync_failed") != std::string::npos);
    CHECK(std::filesystem::exists(source));
}

TEST_CASE("incremental rescan without files runs the DB-only derivadas sync after a failed run") {
    const Workspace workspace;
    const auto& [tempDir, root, inputDirectory, dbPath] = workspace;
    Writer::createEmpty(dbPath, importColumns());
    writeWorkbook(inputDirectory / "Consulta SSA.xlsx",
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao da SSA"),
                          inlineCell("C1", "Data de emissao")}) +
                      row(2, {inlineCell("A2", "202600801"), inlineCell("B2", "Parent"),
                              inlineCell("C2", "2026-07-01")}));
    Port port(inputDirectory, dbPath, importColumns(), false);
    REQUIRE(port.rescan({ssa::ports::RescanMode::Incremental}).ok());
    {
        ssa::infra::sqlite::SqliteConnection connection(
            dbPath, ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
        REQUIRE(sqlite3_exec(connection.handle(),
                             "UPDATE ssa_table SET derivada_de = '202600802';"
                             "UPDATE ssa_derivada_sync_run SET status = 'error'",
                             nullptr, nullptr, nullptr) == SQLITE_OK);
    }

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.ok());
    ssa::infra::sqlite::SqliteConnection verification(dbPath);
    REQUIRE(scalarText(verification.handle(),
                       "SELECT COUNT(*) || ':' || MAX(sync_run_id) FROM ssa_derivada_sync_run "
                       "WHERE status = 'ok'") == "1:2");
    REQUIRE(scalarText(verification.handle(),
                       "SELECT parent_ssa || '>' || child_ssa FROM ssa_derivada_matrix "
                       "WHERE active = 1") == "202600802>202600801");
}

namespace {
    // Day D and day D+1 exports of the same SSAs; `changedDescription` rewrites the second
    // row of the newer workbook so one business value differs.
    struct DailyWorkbookPair {
        std::filesystem::path root;
        std::filesystem::path older;
        std::filesystem::path newer;
    };

    DailyWorkbookPair writeDailyWorkbooks(const QTemporaryDir& tempDir,
                                          const std::string& changedDescription = {}) {
        DailyWorkbookPair pair;
        pair.root = std::filesystem::path{tempDir.path().toStdString()};
        const auto sourceDirectory = pair.root / "external";
        std::filesystem::create_directories(sourceDirectory);
        std::filesystem::create_directories(pair.root / "data");
        pair.older = sourceDirectory / "SSA_19-10-2026_0841AM.xlsx";
        pair.newer = sourceDirectory / "SSA_20-10-2026_1131AM.xlsx";
        const auto rows = [](const std::string& secondDescription) {
            return row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                           inlineCell("C1", "Descricao da SSA"),
                           inlineCell("D1", "Data de emissao")}) +
                   row(2, {inlineCell("A2", "202600601"), inlineCell("B2", "APV"),
                           inlineCell("C2", "First"), inlineCell("D2", "2026-10-01")}) +
                   row(3, {inlineCell("A3", "202600602"), inlineCell("B3", "APV"),
                           inlineCell("C3", secondDescription), inlineCell("D3", "2026-10-01")}) +
                   row(4, {inlineCell("A4", "202600603"), inlineCell("B4", "APV"),
                           inlineCell("C4", "Third"), inlineCell("D4", "2026-10-01")});
        };
        writeWorkbook(pair.older, rows("Second"));
        writeWorkbook(pair.newer, rows(changedDescription.empty() ? "Second" : changedDescription));
        setLocalModificationTime(pair.older, 2026, 10, 19, 8, 41);
        setLocalModificationTime(pair.newer, 2026, 10, 20, 11, 31);
        return pair;
    }
} // namespace

TEST_CASE("full rescan reports changes against the database it replaces") {
    TempDir tempDir;
    const auto pair = writeDailyWorkbooks(tempDir, "Second edited");
    const auto inputDirectory = pair.root / "docs_entrada";
    const auto dbPath = pair.root / "data" / "ssas.db";
    Port port(inputDirectory, dbPath, importColumns());
    REQUIRE(port.importExternalFiles({.files = {pair.older}}).importSummary->inserts == 3);

    // The rebuilt table writes every row again; the report counts what the user would see.
    const auto unchanged = port.rescan({ssa::ports::RescanMode::Full});
    INFO(unchanged.message);
    INFO(unchanged.diagnostic);
    REQUIRE(unchanged.status == ssa::ports::WorkflowStatus::Succeeded);
    CHECK(unchanged.importSummary->inserts == 0);
    CHECK(unchanged.importSummary->updates == 0);
    CHECK(unchanged.importSummary->verified == 0);
    CHECK(unchanged.importSummary->unchangedRows == 3);
    CHECK(unchanged.message.find(" ssa_inserted=0 ssa_updated=0 ssa_verified=0 ssa_unchanged=3") !=
          std::string::npos);

    // Newer export: 202600602 edited, the other two only change source; plus one new SSA.
    std::filesystem::copy_file(pair.newer, inputDirectory / pair.newer.filename());
    writeWorkbook(
        inputDirectory / "SSA_21-10-2026_0900AM.xlsx",
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600604"), inlineCell("B2", "APV"),
                    inlineCell("C2", "Fourth"), inlineCell("D2", "2026-10-02")}));
    const auto changed = port.rescan({ssa::ports::RescanMode::Full});
    INFO(changed.message);
    INFO(changed.diagnostic);
    REQUIRE(changed.status == ssa::ports::WorkflowStatus::Succeeded);
    CHECK(changed.importSummary->inserts == 1);
    CHECK(changed.importSummary->updates == 1);
    CHECK(changed.importSummary->verified == 2);
    CHECK(changed.importSummary->unchangedRows == 0);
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

TEST_CASE("external import counts metadata-only changes as verified rows") {
    TempDir tempDir;
    const auto pair = writeDailyWorkbooks(tempDir);
    const auto dbPath = pair.root / "data" / "ssas.db";
    Port port(pair.root / "docs_entrada", dbPath, importColumns());

    const auto first = port.importExternalFiles({.files = {pair.older}});
    REQUIRE(first.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(first.importSummary->inserts == 3);
    REQUIRE(first.importSummary->verified == 0);

    const auto second = port.importExternalFiles({.files = {pair.newer}});
    INFO(second.message);
    REQUIRE(second.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(second.importSummary->inserts == 0);
    REQUIRE(second.importSummary->updates == 0);
    REQUIRE(second.importSummary->verified == 3);
    REQUIRE(second.importSummary->unchangedRows == 0);
    REQUIRE(second.importSummary->files.size() == 1);
    REQUIRE(second.importSummary->files.front().status == ssa::ports::ImportFileStatus::Applied);
    // Report metadata: local "yyyy-MM-dd HH:mm:ss" modification time and the workbook size.
    const auto& reported = second.importSummary->files.front();
    INFO(reported.sourceModified);
    REQUIRE(reported.sourceModified.size() == 19);
    REQUIRE(reported.sourceModified[4] == '-');
    REQUIRE(reported.sourceModified[10] == ' ');
    REQUIRE(reported.sourceModified[13] == ':');
    REQUIRE(reported.sizeBytes > 0);
    REQUIRE(second.importSummary->files.front().updates == 0);
    REQUIRE(second.importSummary->files.front().verified == 3);
    REQUIRE(second.message.find(" updated=0 verified=3 ") != std::string::npos);

    sqlite3* db = openDatabase(dbPath);
    REQUIRE(scalarInt(db, ("SELECT COUNT(*) FROM ssa_table WHERE arquivo_origem='" +
                           pair.newer.filename().string() + "'")
                              .c_str()) == 3);
    REQUIRE(scalarText(db, "SELECT data_arquivo_origem FROM ssa_table "
                           "WHERE numero_ssa='202600601'") == "2026-10-20 11:31:00");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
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

TEST_CASE("external import leaves no staged copy of an ignored or unapplied workbook") {
    TempDir tempDir;

    const auto root = ssa::qt::toFileSystemPath(tempDir.path());
    const auto sourceDirectory = root / "external";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto stagedCopies = [&inputDirectory] {
        std::vector<std::string> names;
        for (const auto& entry : std::filesystem::directory_iterator(inputDirectory)) {
            if (entry.path().filename().string().starts_with(".ssa-staged")) {
                names.push_back(entry.path().filename().string());
            }
        }
        return names;
    };
    const auto header =
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")});
    const auto valid = sourceDirectory / "valid.xlsx";
    const auto unknown = sourceDirectory / "unknown-header.xlsx";
    const auto noValidRows = sourceDirectory / "no-valid-rows.xlsx";
    const auto missingColumns = sourceDirectory / "missing-columns.xlsx";
    writeWorkbook(valid,
                  header + row(2, {inlineCell("A2", "202600801"), inlineCell("B2", "APV"),
                                   inlineCell("C2", "Valid"), inlineCell("D2", "2026-07-01")}));
    writeWorkbook(unknown, row(1, {inlineCell("A1", "Unknown A"), inlineCell("B1", "Unknown B")}));
    // Only a row without a valid number is dropped (R8): the workbook keeps no row.
    writeWorkbook(noValidRows,
                  header + row(2, {inlineCell("A2", "not-a-number"), inlineCell("B2", "APV"),
                                   inlineCell("C2", "No number"), inlineCell("D2", "2026-07-01")}));
    // Recognized headers without the required date: rejected, not ignored.
    writeWorkbook(missingColumns,
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                          inlineCell("C1", "Descricao da SSA")}) +
                      row(2, {inlineCell("A2", "202600803"), inlineCell("B2", "APV"),
                              inlineCell("C2", "No date")}));
    Port port(inputDirectory, dbPath, importColumns());

    SECTION("an ignored workbook beside an applied one") {
        const auto result = port.importExternalFiles({.files = {valid, unknown}});

        INFO(result.message);
        REQUIRE(result.ok());
        REQUIRE(result.importSummary->ignored == 1);
        REQUIRE(stagedCopies().empty());
    }

    SECTION("a batch rolled back with a no-valid-rows and a rejected workbook") {
        const auto result = port.importExternalFiles({.files = {noValidRows, missingColumns}});

        INFO(result.message);
        REQUIRE_FALSE(result.ok());
        REQUIRE(result.importSummary->rejected == 1);
        REQUIRE(result.importSummary->ignored == 0);
        REQUIRE(stagedCopies().empty());
    }
}

namespace {

    std::atomic_bool scannerHoldsFile{false};
    std::jthread scanner;

    // A scanner or indexer opening the private copy just as the setup cleans up: Qt opens
    // without share-delete, so the file (and its folder) cannot be removed until it is closed,
    // as in the 1-in-8 failure "The process cannot access the file because it is being used by
    // another process". The publish itself fails so that the cleanup runs at once.
    ssa::ports::ExclusiveFilePublishResult
    publishWhileAScannerHoldsTheSource(const std::filesystem::path& source,
                                       const std::filesystem::path&) {
        scannerHoldsFile = false;
        scanner = std::jthread([path = source] {
            QFile held{ssa::qt::toQString(path)};
            if (held.open(QIODeviceBase::ReadOnly)) {
                scannerHoldsFile = true;
                std::this_thread::sleep_for(std::chrono::milliseconds{300});
            }
        });
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds{5};
        while (!scannerHoldsFile && std::chrono::steady_clock::now() < deadline) {
            std::this_thread::yield();
        }
        return {ssa::ports::ExclusiveFilePublishStatus::Failed, "injected failure"};
    }

} // namespace

TEST_CASE("initial data setup cleans its private folders although a scanner holds a file") {
    TempDir tempDir;
    const auto root = ssa::qt::toFileSystemPath(tempDir.path());
    const auto source = root / "external" / "A_SSA_06-07-2026_0922AM.xlsx";
    const auto projectRoot = root / "project";
    std::filesystem::create_directories(source.parent_path());
    writeWorkbook(source, row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                                  inlineCell("C1", "Descricao da SSA"),
                                  inlineCell("D1", "Data de emissao")}) +
                              row(2, {inlineCell("A2", "202600801"), inlineCell("B2", "APV"),
                                      inlineCell("C2", "First"), inlineCell("D2", "2026-07-01")}));
    ssa::infra::importing::DataSetupPort port(publishWhileAScannerHoldsTheSource);

    const auto result = port.execute({.action = ssa::ports::DataSetupAction::ImportXlsx,
                                      .projectRoot = projectRoot,
                                      .xlsxFiles = {source}});
    scanner.join();

    REQUIRE(scannerHoldsFile);
    REQUIRE_FALSE(result.ok);
    INFO(result.diagnostic);
    REQUIRE(result.diagnostic.find("cannot remove") == std::string::npos);
    for (const auto& entry : std::filesystem::recursive_directory_iterator(projectRoot)) {
        INFO(entry.path().string());
        REQUIRE(entry.path().filename().string().find(".ssa-data-setup-") == std::string::npos);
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
        // The analytics the import built travel with the database, as in a rescan.
        std::ranges::sort(dataFiles);
        REQUIRE(dataFiles == std::vector<std::filesystem::path>{"ssas.analytics.db", "ssas.db"});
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

TEST_CASE("sqlite import counts one category per distinct SSA per session") {
    TempDir tempDir;
    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const Writer writer(sqliteWriterAccess(), dbPath, importColumns());
    const auto rowAt = [](const std::string& day, const std::string& description) {
        return ssa::infra::importing::SsaImportRow{{"numero_ssa", "202600141"},
                                                   {"descricao_ssa", description},
                                                   {"situacao", "APV"},
                                                   {"data_planilha", day}};
    };
    ssa::infra::importing::ResolvedSsaImportRows v1;
    v1.rows.push_back(rowAt("2026-05-01", "v1"));
    ssa::infra::importing::ResolvedSsaImportRows v2;
    v2.rows.push_back(rowAt("2026-05-02", "v2"));

    // Empty database: a new SSA followed by its newer version is one insert, no update.
    {
        auto session = writer.startSession(false);
        REQUIRE(session.write(v1, 1, 0).rowsInserted == 1);
        const auto second = session.write(v2, 1, 0);
        REQUIRE(second.rowsWritten == 1);
        REQUIRE(second.rowsUpdated == 0);
        REQUIRE(second.duplicateRows == 1);
        const auto total = session.finish();
        REQUIRE(total.rowsInserted == 1);
        REQUIRE(total.rowsUpdated == 0);
        REQUIRE(total.rowsUnchanged == 0);
    }
    // Database at v2: replaying v1 then v2 writes nothing and counts one unchanged SSA.
    {
        auto session = writer.startSession(false);
        REQUIRE(session.write(v1, 1, 0).rowsWritten == 0);
        REQUIRE(session.write(v2, 1, 0).rowsWritten == 0);
        const auto total = session.finish();
        REQUIRE(total.rowsUnchanged == 1);
        REQUIRE(total.rowsUpdated == 0);
    }
    // Database at v2: an unchanged repeat followed by a newer version upgrades to updated.
    {
        ssa::infra::importing::ResolvedSsaImportRows v3;
        v3.rows.push_back(rowAt("2026-05-03", "v3"));
        auto session = writer.startSession(false);
        REQUIRE(session.write(v2, 1, 0).rowsUnchanged == 1);
        REQUIRE(session.write(v3, 1, 0).rowsUpdated == 1);
        const auto total = session.finish();
        REQUIRE(total.rowsUpdated == 1);
        REQUIRE(total.rowsUnchanged == 0);
    }
    // Database at v3: a rolled-back file restores the category it upgraded, so a later
    // upgrade in another file counts once and never underflows.
    {
        ssa::infra::importing::ResolvedSsaImportRows v3;
        v3.rows.push_back(rowAt("2026-05-03", "v3"));
        ssa::infra::importing::ResolvedSsaImportRows v4;
        v4.rows.push_back(rowAt("2026-05-04", "v4"));
        ssa::infra::importing::ResolvedSsaImportRows v5;
        v5.rows.push_back(rowAt("2026-05-05", "v5"));
        auto session = writer.startSession(false);
        session.beginFile();
        REQUIRE(session.write(v3, 1, 0).rowsUnchanged == 1);
        session.commitFile();
        session.beginFile();
        REQUIRE(session.write(v4, 1, 0).rowsUpdated == 1);
        session.rollbackFile();
        session.beginFile();
        REQUIRE(session.write(v5, 1, 0).rowsUpdated == 1);
        session.commitFile();
        const auto total = session.finish();
        REQUIRE(total.rowsUpdated == 1);
        REQUIRE(total.rowsUnchanged == 0);
        REQUIRE(total.rowsVerified == 0);
    }
}

TEST_CASE("sqlite incremental import never overwrites a terminal row") {
    TempDir tempDir;

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const Writer writer(sqliteWriterAccess(), dbPath, importColumns());
    ssa::infra::importing::ResolvedSsaImportRows previous;
    previous.rows.push_back({{"numero_ssa", "202600131"},
                             {"descricao_ssa", "Existing"},
                             {"setor_executor", "MEL1"},
                             {"situacao", "STE"},
                             {"data_planilha", "2026-05-01"}});
    REQUIRE(writer.write(previous, 1, 0, false).rowsWritten == 1);

    ssa::infra::importing::ResolvedSsaImportRows incoming;
    incoming.rows.push_back({{"numero_ssa", "202600131"},
                             {"descricao_ssa", "Regressed"},
                             {"setor_executor", ""},
                             {"situacao", "APV"},
                             {"prazo_limite", "2026-05-30"},
                             {"data_planilha", "2026-05-02"}});

    const auto summary = writer.write(incoming, 1, 0, false);

    // Slice 4 (owner decision D8/D9): a terminal row (STE/SCA) never reopens, but every other
    // field keeps following the newest row that has it; an empty cell never erases. Was
    // "Python parity: never overwritten, not even its indicators" (rowsWritten 0, unchanged 1,
    // the old description and no deadline). The newer open row is still reported: it points at
    // a stale file or a wrong file date.
    REQUIRE(summary.rowsWritten == 1);
    REQUIRE(summary.rowsUpdated == 1);
    REQUIRE(summary.openAfterTerminalRows == 1);
    sqlite3* db = openDatabase(dbPath);
    REQUIRE(scalarText(db, "SELECT descricao_ssa FROM ssa_table WHERE numero_ssa='202600131'") ==
            "Regressed");
    REQUIRE(scalarText(db, "SELECT setor_executor FROM ssa_table WHERE numero_ssa='202600131'") ==
            "MEL1");
    REQUIRE(scalarText(db, "SELECT situacao FROM ssa_table WHERE numero_ssa='202600131'") == "STE");
    REQUIRE(scalarText(db, "SELECT substr(prazo_limite, 1, 10) FROM ssa_table "
                           "WHERE numero_ssa='202600131'") == "2026-05-30");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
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

TEST_CASE("incremental no-op reports a successful non-mutating outcome") {
    const Workspace workspace;
    const auto& [tempDir, root, inputDirectory, dbPath] = workspace;
    const auto workbook = inputDirectory / "same.xlsx";
    writeWorkbook(
        workbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600132"), inlineCell("B2", "ASE"),
                    inlineCell("C2", "Unchanged"), inlineCell("D2", "2026-07-01")}));
    setLocalModificationTime(workbook, 2026, 7, 14, 12, 0);

    const Writer writer(sqliteWriterAccess(), dbPath, importColumns());
    ssa::infra::importing::ResolvedSsaImportRows previous;
    previous.rows.push_back({{"numero_ssa", "202600132"},
                             {"situacao", "ASE"},
                             {"descricao_ssa", "Unchanged"},
                             {"data_cadastro", "2026-07-01"},
                             {"arquivo_origem", "same.xlsx"},
                             {"data_arquivo_origem", "2026-07-14 12:00:00"},
                             {"data_planilha", "2026-07-14T12:00:00"}});
    REQUIRE(writer.write(previous, 1, 0, false).rowsWritten == 1);
    Port port(inputDirectory, dbPath, importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    REQUIRE(result.ok());
    REQUIRE(result.status != ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(result.message.find("inserted=0") != std::string::npos);
    REQUIRE(result.message.find("updated=0") != std::string::npos);
    REQUIRE(result.message.find("unchanged=1") != std::string::npos);
    REQUIRE(std::filesystem::exists(inputDirectory / "processadas" / "same.xlsx"));
}

TEST_CASE("sqlite writer maintains an indexed derived count summary") {
    TempDir tempDir;

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "summary.db";
    const Writer writer(sqliteWriterAccess(), dbPath, importColumns());
    ssa::infra::importing::ResolvedSsaImportRows rows;
    rows.rows = {
        {{"numero_ssa", "202600600"},
         {"situacao", "APV"},
         {"descricao_ssa", "Parent"},
         {"data_cadastro", "2026-07-14"}},
        {{"numero_ssa", "202600601"},
         {"situacao", "APV"},
         {"descricao_ssa", "Child one"},
         {"data_cadastro", "2026-07-14"},
         {"derivada_de", "202600600"}},
        {{"numero_ssa", "202600602"},
         {"situacao", "APV"},
         {"descricao_ssa", "Child two"},
         {"data_cadastro", "2026-07-14"},
         {"derivada_de", "202600600"}},
    };
    REQUIRE(writer.write(rows, 1, 0, false).rowsWritten == 3);

    sqlite3* db = openDatabase(dbPath);
    REQUIRE(scalarInt(db, "SELECT qtd_derivadas FROM ssa_table_derived_counts WHERE "
                          "parent_ssa='202600600'") == 2);
    REQUIRE(sqlite3_exec(db,
                         "UPDATE ssa_table SET derivada_de='202600999' WHERE "
                         "numero_ssa='202600602'",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT qtd_derivadas FROM ssa_table_derived_counts WHERE "
                          "parent_ssa='202600600'") == 1);
    REQUIRE(scalarInt(db, "SELECT qtd_derivadas FROM ssa_table_derived_counts WHERE "
                          "parent_ssa='202600999'") == 1);
    REQUIRE(sqlite3_exec(db,
                         "UPDATE ssa_table SET derivada_de='' WHERE "
                         "numero_ssa='202600602'",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table_derived_counts WHERE parent_ssa=''") ==
            0);
    REQUIRE(sqlite3_exec(db, "DELETE FROM ssa_table WHERE numero_ssa='202600601'", nullptr, nullptr,
                         nullptr) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COALESCE((SELECT qtd_derivadas FROM "
                          "ssa_table_derived_counts WHERE parent_ssa='202600600'), 0)") == 0);
    REQUIRE(sqlite3_exec(db,
                         "INSERT OR REPLACE INTO ssa_table_derived_counts(parent_ssa, "
                         "qtd_derivadas) VALUES('202600600', 7)",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM sqlite_schema WHERE type='table' AND "
                          "name='ssa_table_derived_counts'") == 1);
    REQUIRE(scalarInt(db, "SELECT COALESCE(d.qtd_derivadas, 0) FROM ssa_table AS s LEFT JOIN "
                          "ssa_table_derived_counts AS d ON d.parent_ssa=TRIM(COALESCE("
                          "s.numero_ssa, '')) WHERE s.numero_ssa='202600600'") == 7);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    ssa::infra::sqlite::SqliteSsaRepository repository(dbPath);
    ssa::domain::SsaPageRequest request;
    request.visibleColumns = {"numero_ssa", "qtd_derivadas"};
    request.pageSize = 10;
    request.excludeScaSesSte = false;
    const auto page = repository.page(request);
    const auto parent = std::ranges::find_if(
        page.rows, [](const auto& row) { return row.valueOf("numero_ssa") == "202600600"; });
    REQUIRE(parent != page.rows.end());
    REQUIRE(parent->valueOf("qtd_derivadas") == "7");
}

TEST_CASE("sqlite upsert dates normalize mapper direct and legacy values with zero-write replay") {
    using namespace ssa::infra::importing;
    TempDir tempDir;
    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const Writer writer(sqliteWriterAccess(), dbPath, importColumns());
    SpreadsheetTable table;
    table.sourcePath = "dates.xlsx";
    table.rows = {{"numero_ssa", "descricao_ssa", "data_cadastro", "executado",
                   "instalacao_estimada", "concluido"},
                  {"202600001", "Dates", "2025-07-14T15:43:12", "11/02/2022 14:57:56", "2025-07-14",
                   "bad-date"}};
    const auto batch = SsaSpreadsheetMapper::map(table);
    REQUIRE(batch.rows.size() == 1);
    ResolvedSsaImportRows incoming;
    incoming.rows = batch.rows;
    REQUIRE(writer.write(incoming, 1, 0, false).rowsWritten == 1);
    REQUIRE(writer.write(incoming, 1, 0, false).rowsWritten == 0);

    sqlite3* db = openDatabase(dbPath);
    REQUIRE(scalarText(db, "SELECT data_cadastro FROM ssa_table") == "2025-07-14 15:43:12");
    REQUIRE(scalarText(db, "SELECT executado FROM ssa_table") == "2022-02-11 14:57:56");
    REQUIRE(scalarText(db, "SELECT instalacao_estimada FROM ssa_table") == "2025-07-14 00:00:00");
    REQUIRE(scalarInt(db, "SELECT concluido IS NULL FROM ssa_table") == 1);
    REQUIRE(sqlite3_exec(db,
                         "UPDATE ssa_table SET executado='11/02/2022 14:57:56', "
                         "instalacao_estimada='2025-07-14', concluido='bad-date'",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    // A touched legacy row is repaired once; equivalent direct input never rewrites it again.
    REQUIRE(writer.write(incoming, 1, 0, false).rowsWritten == 1);
    incoming.rows.front()["executado"] = "11/02/2022 14:57:56";
    incoming.rows.front()["data_cadastro"] = "2025-07-14T15:43:12.999";
    incoming.rows.front()["concluido"] = "bad-date";
    REQUIRE(writer.write(incoming, 1, 0, false).rowsWritten == 0);
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "SELECT executado FROM ssa_table") == "2022-02-11 14:57:56");
    REQUIRE(scalarInt(db, "SELECT concluido IS NULL FROM ssa_table") == 1);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    incoming.rows.front()["numero_ssa"] = "202600002";
    REQUIRE(writer.write(incoming, 1, 0, false).rowsWritten == 1);
    REQUIRE(writer.write(incoming, 1, 0, false).rowsWritten == 0);
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "SELECT data_cadastro FROM ssa_table WHERE numero_ssa='202600002'") ==
            "2025-07-14 15:43:12");
    REQUIRE(scalarText(db, "SELECT executado FROM ssa_table WHERE numero_ssa='202600002'") ==
            "2022-02-11 14:57:56");
    REQUIRE(scalarInt(db, "SELECT concluido IS NULL FROM ssa_table WHERE numero_ssa='202600002'") ==
            1);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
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

TEST_CASE("sqlite import coalesces identity indexes for a custom table name") {
    TempDir tempDir;

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const std::vector<ssa::domain::ColumnDef> columns{{.key = "numero_ssa"},
                                                      {.key = "descricao_ssa"}};
    const Writer writer(sqliteWriterAccess(), dbPath, columns, "ssa_custom");
    ssa::infra::importing::ResolvedSsaImportRows seed;
    seed.rows.push_back({{"numero_ssa", "202600642"}, {"descricao_ssa", "Custom"}});
    REQUIRE(writer.write(seed, 1, 0, false).rowsWritten == 1);

    sqlite3* db = openDatabase(dbPath);
    REQUIRE(scalarText(db, "SELECT sql FROM sqlite_master WHERE "
                           "name='ux_ssa_custom_numero_ssa'") ==
            "CREATE UNIQUE INDEX \"ux_ssa_custom_numero_ssa\" ON \"ssa_custom\" "
            "(\"numero_ssa\")");
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM sqlite_master WHERE "
                          "name='idx_ssa_custom_numero_ssa'") == 0);
    const auto lookupPlan = queryPlanText(db, "EXPLAIN QUERY PLAN SELECT * FROM ssa_custom "
                                              "WHERE numero_ssa='202600642'");
    REQUIRE(lookupPlan.find("ux_ssa_custom_numero_ssa") != std::string::npos);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("sqlite import upgrades partial unique and redundant legacy indexes") {
    TempDir tempDir;

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const Writer writer(sqliteWriterAccess(), dbPath, importColumns());
    ssa::infra::importing::ResolvedSsaImportRows seed;
    seed.rows.push_back({{"numero_ssa", "202600640"}, {"descricao_ssa", "Canonical"}});
    REQUIRE(writer.write(seed, 1, 0, false).rowsWritten == 1);

    sqlite3* db = openDatabase(dbPath);
    REQUIRE(sqlite3_exec(db, "DROP INDEX idx_ssa_table_import_dirty_canonical", nullptr, nullptr,
                         nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db, "DROP INDEX ux_ssa_table_numero_ssa", nullptr, nullptr, nullptr) ==
            SQLITE_OK);
    REQUIRE(sqlite3_exec(db,
                         "CREATE UNIQUE INDEX ux_ssa_table_numero_ssa ON "
                         "ssa_table(numero_ssa) WHERE TRIM(COALESCE(numero_ssa, '')) <> ''",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db, "CREATE INDEX idx_ssa_table_numero_ssa ON ssa_table(numero_ssa)",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db,
                         "CREATE INDEX idx_ssa_table_import_dirty_numero_ssa ON "
                         "ssa_table(numero_ssa) WHERE numero_ssa IS NULL",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db,
                         "CREATE INDEX idx_ssa_table_import_dirty_derivada_de ON "
                         "ssa_table(derivada_de) WHERE derivada_de <> ''",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    ssa::infra::importing::ResolvedSsaImportRows incoming;
    incoming.rows.push_back({{"numero_ssa", "202600641"}, {"descricao_ssa", "Incoming"}});
    const auto summary = writer.write(incoming, 1, 0, false);

    REQUIRE(summary.rowsUpdated == 0);
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "SELECT sql FROM sqlite_master WHERE "
                           "name='ux_ssa_table_numero_ssa'") == kFullUniqueSsaIndexSql);
    REQUIRE(scalarInt(db, "SELECT partial FROM pragma_index_list('ssa_table') WHERE "
                          "name='ux_ssa_table_numero_ssa'") == 0);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM sqlite_master WHERE "
                          "name='idx_ssa_table_numero_ssa'") == 0);
    REQUIRE(scalarText(db, "SELECT sql FROM sqlite_master WHERE "
                           "name='idx_ssa_table_import_dirty_canonical'") ==
            kFullDirtyCanonicalLedgerSql);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM sqlite_master WHERE name IN ("
                          "'idx_ssa_table_import_dirty_numero_ssa', "
                          "'idx_ssa_table_import_dirty_derivada_de')") == 0);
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

TEST_CASE("full rescan honors configured busy wait while database preflight is locked") {
    const Workspace workspace;
    const auto& [tempDir, root, inputDirectory, dbPath] = workspace;
    ssa::infra::importing::ResolvedSsaImportRows seedRows;
    seedRows.rows.push_back({{"numero_ssa", "202600129"}, {"descricao_ssa", "Original"}});
    const ssa::infra::sqlite::SqliteSsaImportWriter seedWriter(sqliteWriterAccess(), dbPath,
                                                               importColumns());
    REQUIRE(seedWriter.write(seedRows, 1, 0, false).rowsWritten == 1);

    ssa::infra::sqlite::SqliteConnection blocker(dbPath,
                                                 ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
    REQUIRE(sqlite3_exec(blocker.handle(), "PRAGMA journal_mode=DELETE", nullptr, nullptr,
                         nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_exec(blocker.handle(), "BEGIN EXCLUSIVE", nullptr, nullptr, nullptr) ==
            SQLITE_OK);

    const auto workbook = inputDirectory / "busy-source.xlsx";
    writeWorkbook(workbook, row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                                    inlineCell("C1", "Descricao da SSA"),
                                    inlineCell("D1", "Data de emissao")}) +
                                row(2, {inlineCell("A2", "202600130"), inlineCell("B2", "ASE"),
                                        inlineCell("C2", "Published after source retry"),
                                        inlineCell("D2", "2026-07-01")}));
    Port port(inputDirectory, dbPath, importColumns());
    ssa::ports::RescanRequest request;
    request.mode = ssa::ports::RescanMode::Full;
    request.execution.sqliteBusyWait = std::chrono::milliseconds{0};

    auto immediateFuture = std::async(std::launch::async, [&] { return port.rescan(request); });
    const auto immediateStatus = immediateFuture.wait_for(std::chrono::seconds{1});
    REQUIRE(sqlite3_exec(blocker.handle(), "ROLLBACK", nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(immediateStatus == std::future_status::ready);
    const auto immediateResult = immediateFuture.get();

    INFO(immediateResult.message);
    INFO(immediateResult.diagnostic);
    REQUIRE(immediateResult.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(immediateResult.message == "import_consolidation_resume_failed");
    REQUIRE(immediateResult.diagnostic.find("rc=5") != std::string::npos);
    REQUIRE(std::filesystem::exists(workbook));
    REQUIRE(scalarText(blocker.handle(), "PRAGMA integrity_check") == "ok");
    REQUIRE(scalarInt(blocker.handle(),
                      "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600129'") == 1);
    REQUIRE(scalarInt(blocker.handle(),
                      "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600130'") == 0);

    REQUIRE(sqlite3_exec(blocker.handle(), "BEGIN EXCLUSIVE", nullptr, nullptr, nullptr) ==
            SQLITE_OK);
    request.execution.sqliteBusyWait = std::chrono::milliseconds{3'000};
    const auto writerBusyEntered = std::make_shared<Writer::SynchronizationSemaphore>(0);
    ssa::infra::importing::SpreadsheetImportWorkflowPort::SynchronizationSignals synchronization;
    synchronization.writerBusyEntered = writerBusyEntered;
    ssa::infra::importing::SpreadsheetImportWorkflowPort retryPort(
        inputDirectory, dbPath, importColumns(), true, synchronization);
    auto retryFuture = std::async(std::launch::async, [&] { return retryPort.rescan(request); });
    REQUIRE(writerBusyEntered->try_acquire_for(kWorkerEventTimeout));
    REQUIRE(sqlite3_exec(blocker.handle(), "ROLLBACK", nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(retryFuture.wait_for(std::chrono::seconds{4}) == std::future_status::ready);
    const auto result = retryFuture.get();

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE_FALSE(result.warning);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->consolidated == 1);
    REQUIRE_FALSE(std::filesystem::exists(workbook));
    REQUIRE(std::filesystem::exists(inputDirectory / "processadas" / workbook.filename()));
    sqlite3* verification = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &verification) == SQLITE_OK);
    REQUIRE(scalarText(verification, "PRAGMA integrity_check") == "ok");
    REQUIRE(scalarInt(verification,
                      "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600129'") == 0);
    REQUIRE(scalarInt(verification,
                      "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600130'") == 1);
    REQUIRE(sqlite3_close(verification) == SQLITE_OK);
}

TEST_CASE("spreadsheet import workflow preserves unicode paths") {
    TempDir tempDir;

    const auto asciiWorkbook =
        std::filesystem::path{tempDir.path().toStdString()} / "unicode-source.xlsx";
    writeWorkbook(
        asciiWorkbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600099"), inlineCell("B2", "ASE"),
                    inlineCell("C2", "Caminho unicode"), inlineCell("D2", "2026-07-01")}));

    const QString unicodeRootText =
        tempDir.filePath(QString::fromUtf8("importacao-unicode-\xE6\xBC\xA2"));
    const auto unicodeRoot = ssa::qt::toFileSystemPath(unicodeRootText);
    const auto workbook = ssa::qt::toFileSystemPath(
        QDir(unicodeRootText).filePath(QString::fromUtf8("entrada-\xE6\xBC\xA2.xlsx")));
    const auto inputDirectory = ssa::qt::toFileSystemPath(
        QDir(unicodeRootText).filePath(QString::fromUtf8("documentos-\xE6\xBC\xA2")));
    const auto dbPath = ssa::qt::toFileSystemPath(
        QDir(unicodeRootText).filePath(QString::fromUtf8("dados-\xE6\xBC\xA2/ssas.db")));
    std::filesystem::create_directories(unicodeRoot);
    std::filesystem::create_directories(dbPath.parent_path());
    std::filesystem::rename(asciiWorkbook, workbook);

    Port port(inputDirectory, dbPath, importColumns());
    ssa::ports::ImportExternalFilesRequest request;
    request.files = {workbook};

    const auto result = port.importExternalFiles(request);

    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(result.message.find("rows=1") != std::string::npos);
    ssa::infra::sqlite::SqliteConnection connection(dbPath);
    REQUIRE(scalarInt(connection.handle(), "SELECT COUNT(*) FROM ssa_table") == 1);
    REQUIRE(scalarText(connection.handle(), "SELECT numero_ssa FROM ssa_table LIMIT 1") ==
            "202600099");
}

TEST_CASE("full rescan progress follows processing order across root and processed files") {
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto processedDirectory = inputDirectory / "processadas";
    const auto dbPath = root / "data" / "ssas.db";
    const auto rootWorkbook = inputDirectory / "z.xlsx";
    const auto processedWorkbook = processedDirectory / "a.xlsx";
    std::filesystem::create_directories(processedDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    writeWorkbook(rootWorkbook,
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                          inlineCell("C1", "Data Cadastro")}) +
                      row(2, {inlineCell("A2", "202603101"), inlineCell("B2", "Root workbook"),
                              inlineCell("C2", "2026-07-19")}));
    writeWorkbook(processedWorkbook,
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                          inlineCell("C1", "Data Cadastro")}) +
                      row(2, {inlineCell("A2", "202603102"), inlineCell("B2", "Processed workbook"),
                              inlineCell("C2", "2026-07-19")}));

    Port port(inputDirectory, dbPath, importColumns());
    std::vector<ssa::ports::WorkflowProgress> progress;
    ssa::ports::RescanRequest request{ssa::ports::RescanMode::Full};
    request.progress = [&](const auto& update) { progress.push_back(update); };

    const auto result = port.rescan(request);

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->discovered == 2);
    REQUIRE(result.importSummary->inserts == 2);

    std::vector<ssa::ports::WorkflowProgress> processing;
    std::ranges::copy_if(progress, std::back_inserter(processing), [](const auto& update) {
        return update.stage == ssa::ports::WorkflowProgressStage::ProcessingFile;
    });
    REQUIRE(processing.size() == 2);
    CHECK(processing[0].currentFile == 1);
    CHECK(processing[0].totalFiles == 2);
    CHECK(processing[0].fileName == "a.xlsx");
    CHECK(processing[1].currentFile == 2);
    CHECK(processing[1].totalFiles == 2);
    CHECK(processing[1].fileName == "z.xlsx");
    for (std::size_t index = 1; index < progress.size(); ++index) {
        CHECK(progress[index - 1].percentage <= progress[index].percentage);
    }
    CHECK(std::ranges::count_if(progress, [](const auto& update) {
              return update.stage == ssa::ports::WorkflowProgressStage::Completed &&
                     update.percentage == 100;
          }) == 1);
    REQUIRE(progress.back().stage == ssa::ports::WorkflowProgressStage::Completed);
    CHECK(progress.back().percentage == 100);
    const auto publishing = std::ranges::find_if(progress, [](const auto& update) {
        return update.stage == ssa::ports::WorkflowProgressStage::PublishingDatabase;
    });
    const auto consolidating = std::ranges::find_if(progress, [](const auto& update) {
        return update.stage == ssa::ports::WorkflowProgressStage::Consolidating;
    });
    REQUIRE(publishing != progress.end());
    REQUIRE(consolidating != progress.end());
    CHECK(publishing < consolidating);
    CHECK(consolidating < progress.end() - 1);

    REQUIRE(directWorkbookCount(processedDirectory) == 2);
    sqlite3* db = openDatabase(dbPath);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 2);
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("external import processes selected files in blocks of 64") {
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "external";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    std::vector<std::filesystem::path> files;
    files.reserve(65);
    for (std::size_t index = 0; index < 65; ++index) {
        const auto workbook = sourceDirectory / ("external_" + std::to_string(index) + ".xlsx");
        writeWorkbook(workbook,
                      row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                              inlineCell("C1", "Data Cadastro")}) +
                          row(2, {inlineCell("A2", std::to_string(202601000 + index)),
                                  inlineCell("B2", "External windowed import"),
                                  inlineCell("C2", "2026-07-14")}));
        files.push_back(workbook);
    }

    Port port(inputDirectory, dbPath, importColumns());
    std::vector<ssa::ports::WorkflowProgress> progress;
    std::vector<int> callbackSequence;
    ssa::ports::ImportExternalFilesRequest request{.files = files};
    request.progress = [calls = 0, &progress, &callbackSequence](const auto& update) mutable {
        progress.push_back(update);
        callbackSequence.push_back(++calls);
    };
    const auto result = port.importExternalFiles(request);

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(result.message.find("batches=2") != std::string::npos);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->discovered == 65);
    REQUIRE(result.importSummary->inserts == 65);
    REQUIRE(directWorkbookCount(inputDirectory / "processadas") == 65);
    const auto processingFile = [&](const std::size_t currentFile) {
        return std::ranges::find_if(progress, [&](const auto& update) {
                   return update.stage == ssa::ports::WorkflowProgressStage::ProcessingFile &&
                          update.currentFile == currentFile && update.totalFiles == 65;
               }) != progress.end();
    };
    CHECK(processingFile(1));
    CHECK(processingFile(64));
    CHECK(processingFile(65));
    REQUIRE(callbackSequence.size() == progress.size());
    for (std::size_t index = 0; index < progress.size(); ++index) {
        CHECK(callbackSequence[index] == static_cast<int>(index + 1));
        if (index > 0) {
            CHECK(progress[index - 1].percentage <= progress[index].percentage);
        }
    }
    CHECK(std::ranges::count_if(progress, [](const auto& update) {
              return update.stage == ssa::ports::WorkflowProgressStage::Completed &&
                     update.percentage == 100;
          }) == 1);
    REQUIRE(progress.back().stage == ssa::ports::WorkflowProgressStage::Completed);
    CHECK(progress.back().percentage == 100);
    sqlite3* db = openDatabase(dbPath);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 65);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("external import continues after a failed middle block") {
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "external";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    std::vector<std::filesystem::path> files;
    files.reserve(129);
    const auto writeValidWorkbook = [&](const std::string& name, const int number,
                                        const std::string& description) {
        const auto workbook = sourceDirectory / name;
        writeWorkbook(workbook,
                      row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                              inlineCell("C1", "Data Cadastro")}) +
                          row(2, {inlineCell("A2", std::to_string(number)),
                                  inlineCell("B2", description), inlineCell("C2", "2026-07-14")}));
        files.push_back(workbook);
    };
    for (int index = 0; index < 64; ++index) {
        writeValidWorkbook("first_" + std::to_string(index) + ".xlsx", 202602000 + index,
                           "First block");
    }
    const auto invalid = sourceDirectory / "invalid_middle_block.xlsx";
    std::ofstream invalidOutput(invalid);
    REQUIRE(invalidOutput.is_open());
    invalidOutput << "not a zip package";
    invalidOutput.close();
    files.push_back(invalid);
    for (int index = 0; index < 64; ++index) {
        writeValidWorkbook("third_" + std::to_string(index) + ".xlsx", 202602100 + index,
                           "Third block");
    }
    stampModificationTimesInOrder(files);

    Port port(inputDirectory, dbPath, importColumns());
    std::vector<ssa::ports::WorkflowProgress> progress;
    const auto result = port.importExternalFiles(
        {.files = files, .progress = [&](const auto& update) { progress.push_back(update); }});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->discovered == 129);
    REQUIRE(result.importSummary->inserts == 128);
    REQUIRE(result.message.find("batches=3") != std::string::npos);
    REQUIRE(result.diagnostic.find("batch=2 file=invalid_middle_block.xlsx") != std::string::npos);
    REQUIRE(directWorkbookCount(inputDirectory / "processadas") == 128);
    REQUIRE(std::filesystem::exists(invalid));
    const auto processingCount = [&](const std::size_t currentFile) {
        return std::ranges::count_if(progress, [&](const auto& update) {
            return update.stage == ssa::ports::WorkflowProgressStage::ProcessingFile &&
                   update.currentFile == currentFile && update.totalFiles == 129;
        });
    };
    CHECK(processingCount(1) == 1);
    CHECK(processingCount(65) == 1);
    CHECK(processingCount(129) == 1);
    for (std::size_t index = 1; index < progress.size(); ++index) {
        CHECK(progress[index - 1].percentage <= progress[index].percentage);
    }
    CHECK(std::ranges::count_if(progress, [](const auto& update) {
              return update.stage == ssa::ports::WorkflowProgressStage::Completed &&
                     update.percentage == 100;
          }) == 1);
    REQUIRE(progress.back().stage == ssa::ports::WorkflowProgressStage::Completed);
    CHECK(progress.back().percentage == 100);

    sqlite3* db = openDatabase(dbPath);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 128);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa LIKE '2026021%'") == 64);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202602163'") == 1);
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("input file stager treats an interrupted staging copy as a staging artifact") {
    TempDir tempDir;

    const auto inputDirectory = ssa::qt::toFileSystemPath(tempDir.path()) / "docs_entrada";
    std::filesystem::create_directories(inputDirectory);
    // CancelableFileCopy writes <staged name>.XXXXXX.part; a crash leaves it behind.
    const auto own = inputDirectory / ".ssa-staged@aaaaaaaaaaaa-mine_123_0.xlsx.AbC123.part";
    const auto foreign = inputDirectory / ".ssa-staged@bbbbbbbbbbbb-theirs_123_0.xlsx.XyZ789.part";
    const auto untagged = inputDirectory / ".ssa-staged-old_123_0.xlsx.Qw1234.part";
    createSparseFile(own, 1);
    createSparseFile(foreign, 1);
    createSparseFile(untagged, 1);
    createSparseFile(inputDirectory / "pending.xlsx", 1);

    const ssa::infra::importing::ImportFileStager stager(inputDirectory, {}, "aaaaaaaaaaaa");
    const auto result = stager.stageInputFiles();

    REQUIRE(result.rejectionReason.empty());
    REQUIRE(result.discovered == 1);
    REQUIRE(result.unsupported == 0);
    REQUIRE(result.files.size() == 1);
    REQUIRE_FALSE(std::filesystem::exists(own));
    REQUIRE_FALSE(std::filesystem::exists(untagged));
    // Another database may be copying right now.
    REQUIRE(std::filesystem::exists(foreign));
}

TEST_CASE("a second database rescan leaves the first database's journaled staging copy") {
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto firstDb = root / "data" / "first.db";
    const auto secondDb = root / "data" / "second.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(firstDb.parent_path());
    // Same tag the port derives for the first database.
    const auto owner =
        QCryptographicHash::hash(QByteArray::fromStdString(ssa::qt::toUtf8(
                                     std::filesystem::absolute(firstDb).lexically_normal())),
                                 QCryptographicHash::Sha256)
            .toHex()
            .left(12)
            .toStdString();
    const auto stagedCopy = inputDirectory / (".ssa-staged@" + owner + "-selected_1_0_0.xlsx");
    const auto destination = inputDirectory / "processadas" / "selected.xlsx";
    createSparseFile(stagedCopy, 1);
    const Writer writer(sqliteWriterAccess(), firstDb, importColumns());
    auto session = writer.startSession(false);
    session.recordConsolidation({{{stagedCopy, destination, true}}});
    static_cast<void>(session.finish());

    // "Trocar banco": the second database rescans the shared input folder.
    ssa::infra::importing::SpreadsheetImportWorkflowPort second(inputDirectory, secondDb,
                                                                importColumns());
    static_cast<void>(second.rescan({ssa::ports::RescanMode::Incremental}));
    REQUIRE(std::filesystem::exists(stagedCopy));

    // Back on the first database, the pending move completes instead of blocking imports.
    ssa::infra::importing::SpreadsheetImportWorkflowPort first(inputDirectory, firstDb,
                                                               importColumns());
    const auto firstResult = first.rescan({ssa::ports::RescanMode::Incremental});
    INFO(firstResult.message);
    INFO(firstResult.diagnostic);
    REQUIRE(firstResult.ok());
    REQUIRE(writer.pendingConsolidation().empty());
    REQUIRE(std::filesystem::exists(destination));
}

TEST_CASE("external import tags its staging copies with the importing database") {
    TempDir tempDir;

    const ssa::infra::importing::ImportFileStager stager(
        std::filesystem::path{tempDir.path().toStdString()}, {}, "aaaaaaaaaaaa");
    const auto source = std::filesystem::path{tempDir.path().toStdString()} / "external.xlsx";
    createSparseFile(source, 1);

    const auto staging = stager.stageExternalFiles({source});

    REQUIRE(staging.files.size() == 1);
    const auto stagedName = staging.files.front().workbookPath.filename().string();
    REQUIRE(stagedName.starts_with(".ssa-staged@aaaaaaaaaaaa-external_"));
    REQUIRE(ssa::infra::importing::isStagedCopyOf(staging.files.front().workbookPath, source));
    static_cast<void>(stager.discardOwnedArtifacts(staging));
}

#ifndef _WIN32
#endif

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

#ifdef _WIN32
TEST_CASE("Windows UNC same-machine share import contract", "[windows-unc]") {
    const QString shareRootText = qEnvironmentVariable("SSA_WINDOWS_UNC_TEST_ROOT");
    REQUIRE_FALSE(shareRootText.isEmpty());
    const QString normalizedShareRoot = QDir::fromNativeSeparators(shareRootText);
    const auto uncSegments = normalizedShareRoot.split(QStringLiteral("/"), Qt::SkipEmptyParts);
    REQUIRE(normalizedShareRoot.startsWith(QStringLiteral("//")));
    REQUIRE(uncSegments.size() >= 2);
    REQUIRE(uncSegments.front() != QStringLiteral("?"));
    REQUIRE(uncSegments.front() != QStringLiteral("."));

    const QString temporarySegment = QString::fromUtf8("ssa_windows_unc_\xC3\xA7_XXXXXX");
    QTemporaryDir tempDir(normalizedShareRoot + QStringLiteral("/") + temporarySegment);
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdWString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto processedDirectory = inputDirectory / "processadas";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());

    const auto firstWorkbook = inputDirectory / "unc-first.xlsx";
    writeWorkbook(
        firstWorkbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600801"), inlineCell("B2", "ASE"),
                    inlineCell("C2", "UNC first import"), inlineCell("D2", "2026-07-19")}));
    Port port(inputDirectory, dbPath, importColumns());

    const auto first = port.rescan({ssa::ports::RescanMode::Full});

    INFO(first.message);
    INFO(first.diagnostic);
    REQUIRE(first.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE_FALSE(std::filesystem::exists(firstWorkbook));
    REQUIRE(std::filesystem::exists(processedDirectory / firstWorkbook.filename()));
    {
        ssa::infra::sqlite::SqliteConnection verification(
            dbPath, ssa::infra::sqlite::SqliteOpenMode::ReadOnly);
        REQUIRE(scalarText(verification.handle(), "PRAGMA integrity_check") == "ok");
        REQUIRE(scalarInt(verification.handle(), "SELECT COUNT(*) FROM ssa_table") == 1);
        REQUIRE(scalarInt(verification.handle(),
                          "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600801'") == 1);
    }

    const auto secondWorkbook = inputDirectory / "unc-second.xlsx";
    writeWorkbook(
        secondWorkbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600802"), inlineCell("B2", "ASE"),
                    inlineCell("C2", "UNC lock contention"), inlineCell("D2", "2026-07-19")}));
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

    const auto resumed = port.rescan({ssa::ports::RescanMode::Full});

    INFO(resumed.message);
    INFO(resumed.diagnostic);
    REQUIRE(resumed.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE_FALSE(std::filesystem::exists(secondWorkbook));
    REQUIRE(std::filesystem::exists(processedDirectory / secondWorkbook.filename()));
    {
        ssa::infra::sqlite::SqliteConnection verification(
            dbPath, ssa::infra::sqlite::SqliteOpenMode::ReadOnly);
        REQUIRE(scalarText(verification.handle(), "PRAGMA integrity_check") == "ok");
        REQUIRE(scalarInt(verification.handle(), "SELECT COUNT(*) FROM ssa_table") == 1);
        REQUIRE(scalarInt(verification.handle(),
                          "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600802'") == 1);
    }
}
#endif

TEST_CASE("spreadsheet import freezes the canonical corpus behind a parent symlink") {
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto firstParent = root / "first";
    const auto secondParent = root / "second";
    const auto firstInput = firstParent / "docs_entrada";
    const auto secondInput = secondParent / "docs_entrada";
    const auto parentAlias = root / "input_alias";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(firstInput);
    std::filesystem::create_directories(secondInput);
    std::filesystem::create_directories(dbPath.parent_path());
    writeWorkbook(firstInput / "first.xlsx",
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                          inlineCell("C1", "Data Cadastro")}) +
                      row(2, {inlineCell("A2", "202600911"), inlineCell("B2", "First corpus"),
                              inlineCell("C2", "2026-07-16")}));
    writeWorkbook(secondInput / "second.xlsx",
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                          inlineCell("C1", "Data Cadastro")}) +
                      row(2, {inlineCell("A2", "202600912"), inlineCell("B2", "Second corpus"),
                              inlineCell("C2", "2026-07-16")}));
    std::error_code error;
    std::filesystem::create_directory_symlink(firstParent, parentAlias, error);
    if (error) {
        SKIP("symbolic links are unavailable in this environment");
    }
    Port port(parentAlias / "docs_entrada", dbPath, importColumns());
    std::filesystem::remove(parentAlias, error);
    REQUIRE_FALSE(error);
    std::filesystem::create_directory_symlink(secondParent, parentAlias, error);
    REQUIRE_FALSE(error);

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    ssa::infra::sqlite::SqliteConnection connection(dbPath);
    REQUIRE(scalarInt(connection.handle(),
                      "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600911'") == 1);
    REQUIRE(scalarInt(connection.handle(),
                      "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600912'") == 0);
    REQUIRE(std::filesystem::exists(secondInput / "second.xlsx"));
}

TEST_CASE("sqlite mutators fail closed while the import database lock is held") {
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto dbPath = root / "ssas.db";
    {
        ssa::infra::sqlite::SqliteConnection connection(
            dbPath, ssa::infra::sqlite::SqliteOpenMode::ReadWriteCreate);
        REQUIRE(sqlite3_exec(connection.handle(),
                             "CREATE TABLE ssa_table(numero_ssa TEXT, derivada_de TEXT);"
                             "INSERT INTO ssa_table VALUES('', '202600001');",
                             nullptr, nullptr, nullptr) == SQLITE_OK);
    }

    QLockFile heldLock(ssa::qt::toQString(databaseImportLockPathForTest(dbPath)));
    heldLock.setStaleLockTime(0);
    REQUIRE(heldLock.tryLock(0));

    ssa::infra::sqlite::SqliteMaintenancePort maintenance(dbPath);
    const auto maintenanceResult = maintenance.cleanData();
    auto converter = std::make_shared<ssa::infra::importing::LegacySpreadsheetConverter>(
        std::filesystem::path{}, nullptr);
    ssa::infra::sqlite::SqliteDerivadasPort derivadas(dbPath, std::move(converter));
    const auto derivadasResult = derivadas.cleanOrphanDerivations();

    REQUIRE(maintenanceResult.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(derivadasResult.status == ssa::ports::WorkflowStatus::Failed);
    ssa::infra::sqlite::SqliteConnection connection(dbPath);
    REQUIRE(scalarInt(connection.handle(), "SELECT COUNT(*) FROM ssa_table") == 1);
}

TEST_CASE("spreadsheet import recreates a renamed database without deleting the backup") {
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    const auto backupPath = root / "data" / "ssas.db.before-recreate";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    writeWorkbook(inputDirectory / "first.xlsx",
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                          inlineCell("C1", "Data Cadastro")}) +
                      row(2, {inlineCell("A2", "202600701"), inlineCell("B2", "First"),
                              inlineCell("C2", "2026-07-15")}));

    Port port(inputDirectory, dbPath, importColumns());
    const auto first = port.rescan({ssa::ports::RescanMode::Incremental});
    REQUIRE(first.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(std::filesystem::exists(dbPath));

    std::filesystem::rename(dbPath, backupPath);
    REQUIRE(std::filesystem::exists(backupPath));
    writeWorkbook(inputDirectory / "second.xlsx",
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                          inlineCell("C1", "Data Cadastro")}) +
                      row(2, {inlineCell("A2", "202600702"), inlineCell("B2", "Second"),
                              inlineCell("C2", "2026-07-15")}));

    const auto second = port.rescan({ssa::ports::RescanMode::Incremental});
    REQUIRE(second.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(std::filesystem::exists(dbPath));

    const ssa::infra::sqlite::SqliteDatabaseValidator validator;
    REQUIRE(validator.validate(backupPath).status == ssa::ports::DatabaseValidationStatus::Valid);
    REQUIRE(validator.validate(dbPath).status == ssa::ports::DatabaseValidationStatus::Valid);

    sqlite3* backup = nullptr;
    sqlite3* recreated = nullptr;
    REQUIRE(sqlite3_open(backupPath.string().c_str(), &backup) == SQLITE_OK);
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &recreated) == SQLITE_OK);
    REQUIRE(scalarInt(backup, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600701'") == 1);
    REQUIRE(scalarInt(recreated, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600701'") ==
            0);
    REQUIRE(scalarInt(recreated, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600702'") ==
            1);
    REQUIRE(sqlite3_close(backup) == SQLITE_OK);
    REQUIRE(sqlite3_close(recreated) == SQLITE_OK);
}

#ifndef _WIN32
#endif

TEST_CASE("spreadsheet import workflow holds the corpus lock until an alternate database import "
          "finishes") {
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "alternate.sqlite";
    const auto importLockPath = root / ".ssa_import.lock";
    std::filesystem::create_directories(inputDirectory);
    const auto workbook = inputDirectory / "pending.xlsx";
    writeWorkbook(workbook,
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                          inlineCell("C1", "Data Cadastro")}) +
                      row(2, {inlineCell("A2", "202600901"), inlineCell("B2", "Lock lifetime"),
                              inlineCell("C2", "2026-07-14")}));
    const Writer writer(sqliteWriterAccess(), dbPath, importColumns());
    REQUIRE(writer.write({}, 0, 0, false).rowsWritten == 0);
    ssa::infra::sqlite::SqliteConnection blocker(dbPath,
                                                 ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
    REQUIRE(sqlite3_exec(blocker.handle(), "BEGIN EXCLUSIVE", nullptr, nullptr, nullptr) ==
            SQLITE_OK);
    const auto writerBusyEntered = std::make_shared<Writer::SynchronizationSemaphore>(0);
    ssa::infra::importing::SpreadsheetImportWorkflowPort::SynchronizationSignals synchronization;
    synchronization.writerBusyEntered = writerBusyEntered;
    Port port(inputDirectory, dbPath, importColumns(), true, synchronization);

    auto operation = std::async(std::launch::async,
                                [&] { return port.rescan({ssa::ports::RescanMode::Incremental}); });
    REQUIRE(writerBusyEntered->try_acquire_for(kWorkerEventTimeout));
    QLockFile contender(ssa::qt::toQString(importLockPath));
    contender.setStaleLockTime(0);
    REQUIRE_FALSE(contender.tryLock(0));

    REQUIRE(sqlite3_exec(blocker.handle(), "ROLLBACK", nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(operation.wait_for(std::chrono::seconds{2}) == std::future_status::ready);
    const auto result = operation.get();

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE_FALSE(writerBusyEntered->try_acquire());
    REQUIRE(contender.tryLock(0));
    contender.unlock();
}

// The real report of 12-06-2026 has a 40 MB sharedStrings.xml and a 80 MB sheet (120 MB of XML
// in a 21 MB zip). The limits were 32 MB per held entry, 96 MB per streamed entry and 96 MB in
// total, so it was rejected with "xlsx entry too large". Same profile here.
TEST_CASE("spreadsheet import reads a report with 40 MB of shared strings and a 100 MB sheet") {
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto path = root / "Consulta SSA - 12-06-2026_1049AM.xlsx";
    // Many 1 KB strings (a cell is capped at 32767 characters, so one 40 MB string is not real).
    std::string sharedStrings =
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?><sst "
        "xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" count=\"1\" "
        "uniqueCount=\"40960\">";
    const std::string entry = "<si><t>" + std::string(1024U, 'a') + "</t></si>";
    for (int i = 0; i < 40 * 1024; ++i) {
        sharedStrings += entry;
    }
    sharedStrings += "</sst>";
    const auto rows =
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
        row(2, {inlineCell("A2", "202600777"), inlineCell("B2", "ADM"),
                inlineCell("C2", "Large report"), inlineCell("D2", "2026-06-12")}) +
        std::string(100U * 1024U * 1024U, ' ');
    writeWorkbook(path, rows, 0, sharedStrings);
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(dbPath.parent_path());
    Port port(root / "docs_entrada", dbPath, importColumns(), false);

    const auto result = port.importExternalFiles({.files = {path}});

    INFO(result.message << " | " << result.diagnostic);
    REQUIRE(result.ok());
    REQUIRE(result.message.find("too large") == std::string::npos);
    sqlite3* db = openDatabase(dbPath);
    REQUIRE(scalarText(db, "SELECT descricao_ssa FROM ssa_table WHERE numero_ssa='202600777'") ==
            "Large report");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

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

TEST_CASE("full rescan leaves legacy XLS pending and imports valid XLSX") {
    const Workspace workspace;
    const auto& [tempDir, root, inputDirectory, dbPath] = workspace;
    ssa::infra::importing::ResolvedSsaImportRows previous;
    previous.rows.push_back(
        {{"numero_ssa", "202600399"}, {"situacao", "ASE"}, {"descricao_ssa", "Anterior"}});
    const Writer writer(sqliteWriterAccess(), dbPath, importColumns());
    REQUIRE(writer.write(previous, 1, 0, false).rowsWritten == 1);
    const auto legacy = inputDirectory / "pending.xls";
    {
        std::ofstream stream(legacy);
        stream << "legacy workbook";
    }
    const auto workbook = inputDirectory / "valid.xlsx";
    writeWorkbook(workbook, row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                                    inlineCell("C1", "Descricao da SSA"),
                                    inlineCell("D1", "Data de emissao")}) +
                                row(2, {inlineCell("A2", "202600400"), inlineCell("B2", "ASE"),
                                        inlineCell("C2", "Nova"), inlineCell("D2", "2026-07-01")}));
    Port port(inputDirectory, dbPath, importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Full});

    REQUIRE(result.ok());
    REQUIRE(std::filesystem::exists(legacy));
    REQUIRE(std::filesystem::exists(inputDirectory / "processadas" / "valid.xlsx"));
    sqlite3* db = openDatabase(dbPath);
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600399'") == 0);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600400'") == 1);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}
#ifndef _WIN32
#endif

TEST_CASE("incremental import exposes truthful per-file and aggregate summary") {
    const Workspace workspace;
    const auto& [tempDir, root, inputDirectory, dbPath] = workspace;
    const auto appliedWorkbook = inputDirectory / "a-applied.xlsx";
    writeWorkbook(
        appliedWorkbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600601"), inlineCell("B2", "ASE"),
                    inlineCell("C2", "Applied"), inlineCell("D2", "2026-07-01")}) +
            row(3, {inlineCell("A3", "invalid"), inlineCell("B3", "ASE"),
                    inlineCell("C3", "Invalid"), inlineCell("D3", "2026-07-01")}));
    const auto emptyWorkbook = inputDirectory / "b-empty.xlsx";
    writeWorkbook(
        emptyWorkbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}));

    Port port(inputDirectory, dbPath, importColumns());
    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(result.importSummary.has_value());
    const auto& summary = *result.importSummary;
    REQUIRE(summary.discovered == 2);
    REQUIRE(summary.accepted == 2);
    REQUIRE(summary.rejected == 0);
    REQUIRE(summary.pending == 0);
    REQUIRE(summary.preserved == 0);
    REQUIRE(summary.validRows == 1);
    REQUIRE(summary.invalidRows == 1);
    REQUIRE(summary.inserts == 1);
    REQUIRE(summary.updates == 0);
    REQUIRE(summary.unchangedRows == 0);
    REQUIRE(summary.conflicts == 0);
    REQUIRE(summary.consolidated == 1);
    REQUIRE(summary.noSurvivor == 1);
    REQUIRE(summary.files.size() == 2);
    REQUIRE(summary.files[0].source == "a-applied.xlsx");
    REQUIRE(summary.files[0].status == ssa::ports::ImportFileStatus::Applied);
    REQUIRE(summary.files[0].validRows == 1);
    REQUIRE(summary.files[0].invalidRows == 1);
    REQUIRE(summary.files[0].inserts == 1);
    REQUIRE(summary.files[0].consolidated);
    REQUIRE_FALSE(summary.files[0].noSurvivor);
    REQUIRE(summary.files[1].source == "b-empty.xlsx");
    REQUIRE(summary.files[1].status == ssa::ports::ImportFileStatus::NoValidRows);
    REQUIRE(summary.files[1].validRows == 0);
    REQUIRE(summary.files[1].invalidRows == 0);
    REQUIRE(summary.files[1].noSurvivor);
}

TEST_CASE("ignored workbook summary preserves source and current global status") {
    const Workspace workspace;
    const auto& [tempDir, root, inputDirectory, dbPath] = workspace;
    const auto workbook = inputDirectory / "unknown-header.xlsx";
    writeWorkbook(workbook, row(1, {inlineCell("A1", "Unknown A"), inlineCell("B1", "Unknown B")}));

    Port port(inputDirectory, dbPath, importColumns());
    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Rejected);
    REQUIRE(result.importSummary.has_value());
    const auto& summary = *result.importSummary;
    REQUIRE(summary.discovered == 1);
    REQUIRE(summary.accepted == 0);
    REQUIRE(summary.rejected == 0);
    REQUIRE(summary.ignored == 1);
    REQUIRE(summary.failed == 0);
    REQUIRE(summary.preserved == 1);
    REQUIRE(summary.validRows == 0);
    REQUIRE(summary.inserts == 0);
    REQUIRE(summary.updates == 0);
    REQUIRE(summary.files.size() == 1);
    REQUIRE(summary.files.front().source == "unknown-header.xlsx");
    REQUIRE(summary.files.front().status == ssa::ports::ImportFileStatus::Ignored);
    REQUIRE(summary.files.front().reason == "header_not_recognized");
    REQUIRE_FALSE(summary.files.front().consolidated);
    REQUIRE(std::filesystem::exists(workbook));
    REQUIRE(result.message.find("ignored=1") != std::string::npos);
    REQUIRE(result.message.find("rejected=0") != std::string::npos);
    REQUIRE(result.message.find("failed_files=0") != std::string::npos);
    requireClassificationMessage(result);
}

TEST_CASE("incremental rescan ignores the SAM legacy SSA report") {
    const Workspace workspace;
    const auto& [tempDir, root, inputDirectory, dbPath] = workspace;
    // "SSAs Legadas": own layout with alphanumeric numbers, not imported yet (backlog).
    const auto workbook = inputDirectory / "SAAs_29-09-2026_1054AM.xlsx";
    writeWorkbook(
        workbook,
        row(1, {inlineCell("C1", "SSAs Legadas")}) +
            row(2, {inlineCell("A2", "Numero SSA"), inlineCell("B2", "Localizacao"),
                    inlineCell("C2", "Data de emissao"), inlineCell("D2", "Situacao"),
                    inlineCell("E2", "Descricao na emissao"), inlineCell("F2", "Hxh esperado"),
                    inlineCell("G2", "Descricao da execucao"), inlineCell("H2", "Hxh executada")}) +
            row(3, {inlineCell("A3", "199013350A"), inlineCell("B3", "Z99*00"),
                    inlineCell("C3", "27/09/1990 00:00:00"), inlineCell("D3", "STE"),
                    inlineCell("E3", "Legacy study"), inlineCell("F3", "1x1"),
                    inlineCell("G3", "Legacy execution"), inlineCell("H3", "10.00")}));
    Port port(inputDirectory, dbPath, importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    INFO(result.message);
    REQUIRE(result.importSummary.has_value());
    const auto& summary = *result.importSummary;
    REQUIRE(summary.ignored == 1);
    REQUIRE(summary.rejected == 0);
    REQUIRE(summary.files.size() == 1);
    REQUIRE(summary.files.front().status == ssa::ports::ImportFileStatus::Ignored);
    REQUIRE(summary.files.front().reason == "header_not_recognized");
    REQUIRE(std::filesystem::exists(workbook));
}

TEST_CASE("incremental rescan publishes valid files and preserves a later ignored workbook") {
    const Workspace workspace;
    const auto& [tempDir, root, inputDirectory, dbPath] = workspace;
    const auto validWorkbook = inputDirectory / "a-valid.xlsx";
    writeWorkbook(
        validWorkbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600602"), inlineCell("B2", "ASE"),
                    inlineCell("C2", "Committed first"), inlineCell("D2", "2026-07-01")}));
    const auto invalidWorkbook = inputDirectory / "b-invalid.xlsx";
    writeWorkbook(invalidWorkbook,
                  row(1, {inlineCell("A1", "Unknown A"), inlineCell("B1", "Unknown B")}));

    Port port(inputDirectory, dbPath, importColumns());
    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    REQUIRE(result.ok());
    REQUIRE(result.warning);
    REQUIRE(result.importSummary.has_value());
    const auto& summary = *result.importSummary;
    REQUIRE(summary.discovered == 2);
    REQUIRE(summary.accepted == 1);
    REQUIRE(summary.rejected == 0);
    REQUIRE(summary.ignored == 1);
    REQUIRE(summary.failed == 0);
    REQUIRE(summary.preserved == 1);
    REQUIRE(summary.inserts == 1);
    REQUIRE(summary.files.size() == 2);
    REQUIRE(summary.files[0].status == ssa::ports::ImportFileStatus::Applied);
    REQUIRE(summary.files[1].status == ssa::ports::ImportFileStatus::Ignored);
    REQUIRE_FALSE(summary.files[1].consolidated);
    REQUIRE(std::filesystem::exists(inputDirectory / "processadas" / validWorkbook.filename()));
    REQUIRE(std::filesystem::exists(invalidWorkbook));
    sqlite3* db = openDatabase(dbPath);
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600602'") == 1);
    REQUIRE(result.message.find("ignored=1") != std::string::npos);
    REQUIRE(result.message.find("failed_files=0") != std::string::npos);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("incremental rescan cancels promptly after SQLite busy is observed") {
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    const auto workbook = inputDirectory / "locked-snapshot.xlsx";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    writeWorkbook(
        workbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600608"), inlineCell("B2", "ASE"),
                    inlineCell("C2", "After snapshot cancel"), inlineCell("D2", "2026-07-01")}));

    const Writer writer(sqliteWriterAccess(), dbPath, importColumns());
    ssa::infra::importing::ResolvedSsaImportRows previous;
    previous.rows.push_back({{"numero_ssa", "202600609"}, {"descricao_ssa", "Original"}});
    REQUIRE(writer.write(previous, 1, 0, false).rowsWritten == 1);

    ssa::infra::sqlite::SqliteConnection blocker(dbPath,
                                                 ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
    REQUIRE(sqlite3_exec(blocker.handle(), "PRAGMA journal_mode=DELETE", nullptr, nullptr,
                         nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_exec(blocker.handle(), "BEGIN EXCLUSIVE", nullptr, nullptr, nullptr) ==
            SQLITE_OK);

    const auto writerBusyEntered = std::make_shared<Writer::SynchronizationSemaphore>(0);
    ssa::infra::importing::SpreadsheetImportWorkflowPort::SynchronizationSignals synchronization;
    synchronization.writerBusyEntered = writerBusyEntered;
    Port port(inputDirectory, dbPath, importColumns(), true, synchronization);
    std::stop_source stopSource;
    auto operation = std::async(std::launch::async, [&] {
        return port.rescan({ssa::ports::RescanMode::Incremental}, stopSource.get_token());
    });
    REQUIRE(writerBusyEntered->try_acquire_for(kWorkerEventTimeout));

    stopSource.request_stop();
    const bool canceledPromptly =
        operation.wait_for(std::chrono::milliseconds{500}) == std::future_status::ready;
    REQUIRE(sqlite3_exec(blocker.handle(), "ROLLBACK", nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(operation.wait_for(std::chrono::seconds{4}) == std::future_status::ready);
    const auto canceledResult = operation.get();

    CHECK(canceledPromptly);
    REQUIRE(canceledResult.status == ssa::ports::WorkflowStatus::Canceled);
    REQUIRE(std::filesystem::exists(workbook));
    sqlite3* verification = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &verification) == SQLITE_OK);
    REQUIRE(scalarText(verification, "PRAGMA integrity_check") == "ok");
    REQUIRE(scalarInt(verification,
                      "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600609'") == 1);
    REQUIRE(scalarInt(verification,
                      "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600608'") == 0);
    REQUIRE(sqlite3_close(verification) == SQLITE_OK);

    const auto retried = port.rescan({ssa::ports::RescanMode::Incremental});
    INFO(retried.message);
    INFO(retried.diagnostic);
    REQUIRE(retried.ok());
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

TEST_CASE("spreadsheet workflow keeps rows of an unknown trailing sheet out of a mixed batch") {
    const Workspace workspace;
    const auto& [tempDir, root, inputDirectory, dbPath] = workspace;
    const auto header = row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                                inlineCell("C1", "Data Cadastro")});
    const auto good = inputDirectory / "good.xlsx";
    writeWorkbook(good, header + row(2, {inlineCell("A2", "202600324"), inlineCell("B2", "Kept"),
                                         inlineCell("C2", "2026-07-14")}));
    const auto tail = inputDirectory / "tail.xlsx";
    writeWorkbookSheets(
        tail, {header + row(2, {inlineCell("A2", "202600323"), inlineCell("B2", "Must roll back"),
                                inlineCell("C2", "2026-07-14")}),
               row(1, {inlineCell("A1", "Unexpected trailing report")}) +
                   row(2, {inlineCell("A2", "free text without an SSA")})});
    Port port(inputDirectory, dbPath, importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    INFO(result.message);
    REQUIRE(result.importSummary.has_value());
    const auto tailResult = std::ranges::find(result.importSummary->files, std::string{"tail.xlsx"},
                                              &ssa::ports::ImportFileResult::source);
    REQUIRE(tailResult != result.importSummary->files.end());
    CHECK(tailResult->status == ssa::ports::ImportFileStatus::Rejected);
    CHECK(tailResult->reason == "header_not_recognized");
    CHECK(std::filesystem::exists(tail));
    sqlite3* db = openDatabase(dbPath);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600323'") == 0);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600324'") == 1);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("an unknown sheet blocks its workbook only when it has data, in any order") {
    const Workspace workspace;
    const auto& [tempDir, root, inputDirectory, dbPath] = workspace;
    const auto valid = row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                               inlineCell("C1", "Data Cadastro")}) +
                       row(2, {inlineCell("A2", "202600330"), inlineCell("B2", "Valid"),
                               inlineCell("C2", "2026-07-14")});
    const auto title = row(1, {inlineCell("A1", "Notes")});
    const auto notes = title + row(2, {inlineCell("A2", "free text without an SSA")});
    // As the Python import: a sheet with only a title is ignored, one with data rows blocks the
    // workbook, whether it comes before or after the SSA sheet.
    writeWorkbookSheets(inputDirectory / "title_first.xlsx", {title, valid});
    writeWorkbookSheets(inputDirectory / "notes_first.xlsx", {notes, valid});
    writeWorkbookSheets(inputDirectory / "notes_last.xlsx", {valid, notes});
    Port port(inputDirectory, dbPath, importColumns(), false);

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    INFO(result.message);
    REQUIRE(result.importSummary.has_value());
    const auto status = [&](const std::string& name) {
        return std::ranges::find(result.importSummary->files, name,
                                 &ssa::ports::ImportFileResult::source)
            ->status;
    };
    CHECK(status("title_first.xlsx") != ssa::ports::ImportFileStatus::Rejected);
    CHECK(status("notes_first.xlsx") == ssa::ports::ImportFileStatus::Rejected);
    CHECK(status("notes_last.xlsx") == ssa::ports::ImportFileStatus::Rejected);
}

TEST_CASE("reprogramming report row label does not overwrite the reprogramming count") {
    const Workspace workspace;
    const auto& [tempDir, root, inputDirectory, dbPath] = workspace;
    // An older "SSAs Executadas" export stored the real count.
    ssa::infra::importing::ResolvedSsaImportRows seedRows;
    seedRows.rows.push_back({{"numero_ssa", "202208352"},
                             {"descricao_ssa", "Rescheduled"},
                             {"data_cadastro", "2026-07-14"},
                             {"num_reprogramacoes", "3"},
                             {"arquivo_origem", "SSAs Executadas_19-10-2026_0900AM.xlsx"}});
    const ssa::infra::sqlite::SqliteSsaImportWriter seedWriter(sqliteWriterAccess(), dbPath,
                                                               importColumns());
    REQUIRE(seedWriter.write(seedRows, 1, 0, false).rowsWritten == 1);
    // The reprogramming report lists one row per event: "#1" carries the total, the
    // continuation rows have no SSA number.
    writeWorkbook(inputDirectory / "SSAscomReprogramacoes_20-10-2026_1131AM.xlsx",
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                          inlineCell("C1", "Data Cadastro"), inlineCell("D1", "Reprogramacoes"),
                          inlineCell("E1", "Total de Reprogramacoes")}) +
                      row(2, {inlineCell("A2", "202208352"), inlineCell("B2", "Rescheduled"),
                              inlineCell("C2", "2026-07-14"), inlineCell("D2", "Reprogramacao #1"),
                              inlineCell("E2", "3")}) +
                      row(3, {inlineCell("D3", "Reprogramacao #2"), inlineCell("E3", "0")}));
    Port port(inputDirectory, dbPath, importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    sqlite3* db = openDatabase(dbPath);
    REQUIRE(scalarText(db, "SELECT num_reprogramacoes FROM ssa_table "
                           "WHERE numero_ssa='202208352'") == "3");
    REQUIRE(scalarText(db, "SELECT total_de_reprogramacoes FROM ssa_table "
                           "WHERE numero_ssa='202208352'") == "3");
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

TEST_CASE("spreadsheet mapper observes cancellation during a large worksheet") {
    ssa::infra::importing::SpreadsheetTable table;
    table.rows.reserve(250'001);
    table.rows.push_back({"Numero SSA", "Descricao", "Data Cadastro"});
    for (std::size_t index = 0; index < 250'000; ++index) {
        table.rows.push_back({"202600321", "Large worksheet", "2026-07-14"});
    }
    std::stop_source stopSource;
    std::binary_semaphore mappingEntered{0};
    std::binary_semaphore resumeAfterMapping{0};
    const auto blockAfterFirstRowMapped = [&] {
        mappingEntered.release();
        std::stop_callback resumeOnStop(stopSource.get_token(),
                                        [&] { resumeAfterMapping.release(); });
        resumeAfterMapping.acquire();
    };
    auto operation = std::async(std::launch::async, [&] {
        try {
            static_cast<void>(ssa::infra::importing::SsaSpreadsheetMapper::map(
                table, stopSource.get_token(), blockAfterFirstRowMapped));
            return false;
        } catch (const std::system_error& error) {
            return error.code() == std::make_error_code(std::errc::operation_canceled);
        }
    });
    REQUIRE(mappingEntered.try_acquire_for(kWorkerEventTimeout));
    stopSource.request_stop();

    REQUIRE(operation.wait_for(std::chrono::seconds{1}) == std::future_status::ready);
    REQUIRE(operation.get());
}

// Real case: a UTR points list in the input folder rejected a 2,119-workbook full rescan and
// left the database empty, because its generic headers (description...) looked like an SSA sheet.
#ifndef _WIN32
TEST_CASE("spreadsheet import workflow reports an unreadable input directory as failed") {
    if (::geteuid() == 0) {
        SKIP("permission scan failure cannot be simulated as root");
    }
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::permissions(inputDirectory, std::filesystem::perms::none,
                                 std::filesystem::perm_options::replace);
    Port port(inputDirectory, dbPath, importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    std::filesystem::permissions(inputDirectory, std::filesystem::perms::owner_all,
                                 std::filesystem::perm_options::replace);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(result.message.find("input_directory_unreadable") != std::string::npos);
    REQUIRE_FALSE(result.diagnostic.empty());
    REQUIRE_FALSE(std::filesystem::exists(dbPath));
}

#endif

#ifndef _WIN32
TEST_CASE("SAM import honors zero SQLite busy wait while writing") {
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "sam";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    ssa::infra::importing::ResolvedSsaImportRows seedRows;
    seedRows.rows.push_back({{"numero_ssa", "202600709"}, {"descricao_ssa", "Original"}});
    const ssa::infra::sqlite::SqliteSsaImportWriter seedWriter(sqliteWriterAccess(), dbPath,
                                                               importColumns());
    REQUIRE(seedWriter.write(seedRows, 1, 0, false).rowsWritten == 1);

    sqlite3* blocker = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &blocker) == SQLITE_OK);
    REQUIRE(sqlite3_exec(blocker, "PRAGMA journal_mode=DELETE", nullptr, nullptr, nullptr) ==
            SQLITE_OK);
    REQUIRE(sqlite3_exec(blocker, "BEGIN", nullptr, nullptr, nullptr) == SQLITE_OK);
    sqlite3_stmt* statement = nullptr;
    REQUIRE(sqlite3_prepare_v2(blocker, "SELECT COUNT(*) FROM ssa_table", -1, &statement,
                               nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_step(statement) == SQLITE_ROW);

    const auto workbook = sourceDirectory / "zero-busy-wait.xlsx";
    writeWorkbook(workbook, samWorkbookRows("202600710", "IEE3", "Zero busy wait"));
    const auto writerBusyEntered = std::make_shared<Writer::SynchronizationSemaphore>(0);
    ssa::infra::importing::SpreadsheetImportWorkflowPort::SynchronizationSignals synchronization;
    synchronization.writerBusyEntered = writerBusyEntered;
    Port port(inputDirectory, dbPath, importColumns(), true, synchronization);
    ssa::ports::SamImportRequest request;
    request.artifacts = {{workbook, "IEE3", 1, 1, 0}};
    request.sqliteBusyWait = std::chrono::milliseconds{0};

    auto operation =
        std::async(std::launch::async, [&] { return port.importSamArtifacts(request); });
    REQUIRE(writerBusyEntered->try_acquire_for(kWorkerEventTimeout));
    const auto immediateStatus = operation.wait_for(std::chrono::milliseconds{500});
    REQUIRE(sqlite3_finalize(statement) == SQLITE_OK);
    REQUIRE(sqlite3_exec(blocker, "ROLLBACK", nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(operation.wait_for(std::chrono::seconds{4}) == std::future_status::ready);
    const auto result = operation.get();

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(immediateStatus == std::future_status::ready);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(std::filesystem::exists(workbook));
    REQUIRE_FALSE(std::filesystem::exists(inputDirectory / "processadas" / workbook.filename()));
    REQUIRE(scalarText(blocker, "PRAGMA integrity_check") == "ok");
    REQUIRE(scalarInt(blocker, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600709'") == 1);
    REQUIRE(scalarInt(blocker, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600710'") == 0);

    const auto retry = port.importSamArtifacts(request);

    INFO(retry.message);
    INFO(retry.diagnostic);
    REQUIRE(retry.ok());
    REQUIRE(std::filesystem::exists(workbook));
    REQUIRE(std::filesystem::exists(inputDirectory / "processadas" / workbook.filename()));
    REQUIRE(scalarText(blocker, "PRAGMA integrity_check") == "ok");
    REQUIRE(scalarInt(blocker, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600709'") == 1);
    REQUIRE(scalarInt(blocker, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600710'") == 1);
    REQUIRE(sqlite3_close(blocker) == SQLITE_OK);
}

TEST_CASE("SAM import resumes prior consolidation and still imports the current batch") {
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "sam";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    const auto pendingSource = inputDirectory / "pending.xlsx";
    const auto pendingDestination = inputDirectory / "processadas" / "pending.xlsx";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    createSparseFile(pendingSource, 1);
    const Writer writer(sqliteWriterAccess(), dbPath, importColumns());
    auto session = writer.startSession(false);
    session.recordConsolidation({{{pendingSource, pendingDestination, true}}});
    static_cast<void>(session.finish());
    const auto workbook = sourceDirectory / "current.xlsx";
    writeWorkbook(workbook, samWorkbookRows("202600705", "IEE3", "Current SAM batch"));
    Port port(inputDirectory, dbPath, importColumns());

    const auto result = port.importSamArtifacts({{{workbook, "IEE3", 1, 1, 0}}});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.ok());
    REQUIRE_FALSE(std::filesystem::exists(pendingSource));
    REQUIRE(std::filesystem::exists(pendingDestination));
    REQUIRE(writer.pendingConsolidation().empty());
    sqlite3* db = openDatabase(dbPath);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600705'") == 1);
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("rescan reports a partial journal resume as failed, not as completed") {
    TempDir tempDir;

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    const auto movable = inputDirectory / "movable.xlsx";
    const auto missing = inputDirectory / "missing.xlsx";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    createSparseFile(movable, 1);
    createSparseFile(missing, 1);
    const Writer writer(sqliteWriterAccess(), dbPath, importColumns());
    auto session = writer.startSession(false);
    session.recordConsolidation(
        {{{movable, inputDirectory / "processadas" / "movable.xlsx", true},
          {missing, inputDirectory / "processadas" / "missing.xlsx", true}}});
    static_cast<void>(session.finish());
    // Another process removed it: the second move can never finish.
    std::filesystem::remove(missing);
    const auto fresh = inputDirectory / "fresh.xlsx";
    writeWorkbook(fresh, row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                                 inlineCell("C1", "Data Cadastro")}) +
                             row(2, {inlineCell("A2", "202600831"), inlineCell("B2", "Fresh"),
                                     inlineCell("C2", "2026-07-14")}));
    Port port(inputDirectory, dbPath, importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    // The resume stopped short and the rescan never ran: "completed with warnings" (CLI exit
    // 0) was wrong while fresh.xlsx was left unimported.
    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(std::filesystem::exists(fresh));
    REQUIRE(writer.pendingConsolidation().size() == 1);
}

#endif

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

    std::string ssaTableDump(sqlite3* db) {
        return scalarText(db, "SELECT group_concat(numero_ssa || '|' || situacao || '|' || "
                              "descricao_ssa || '|' || arquivo_origem, ';') FROM "
                              "(SELECT * FROM ssa_table ORDER BY numero_ssa)");
    }

    const ssa::ports::ImportFileResult& fileResultNamed(const ssa::ports::ImportSummary& summary,
                                                        const std::string& name) {
        const auto found = std::ranges::find_if(summary.files, [&](const auto& file) {
            return std::filesystem::path{file.source}.filename() == name;
        });
        REQUIRE(found != summary.files.end());
        return *found;
    }

} // namespace

TEST_CASE("import run writes each SSA once and gives one result in any file order") {
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto older = root / "SSA_14-07-2026_0900AM.xlsx";
    const auto newer = root / "SSA_15-07-2026_0900AM.xlsx";
    writeSsaWorkbook(older, "202600901", "ADM", "Old version");
    writeSsaWorkbook(newer, "202600901", "APV", "New version");
    const bool reversed = GENERATE(false, true);
    const auto dbPath = root / (reversed ? "reversed" : "forward") / "ssas.db";
    std::filesystem::create_directories(dbPath.parent_path());
    Port port(dbPath.parent_path() / "docs_entrada", dbPath, importColumns(), false);

    const auto result = port.importExternalFiles(
        {.files = reversed ? std::vector{newer, older} : std::vector{older, newer}});

    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->inserts == 1);
    REQUIRE(result.importSummary->updates == 0);
    // The newer file won the SSA: it carries the insert, the older one changed nothing.
    const auto& winner = fileResultNamed(*result.importSummary, newer.filename().string());
    const auto& loser = fileResultNamed(*result.importSummary, older.filename().string());
    REQUIRE(winner.inserts == 1);
    REQUIRE(winner.status == ssa::ports::ImportFileStatus::Applied);
    REQUIRE(loser.inserts + loser.updates + loser.verified == 0);
    REQUIRE(loser.status == ssa::ports::ImportFileStatus::NoChanges);
    REQUIRE(result.message.find(" rows=1 ") != std::string::npos);
    sqlite3* db = openDatabase(dbPath);
    REQUIRE(ssaTableDump(db) == "202600901|APV|New version|SSA_15-07-2026_0900AM.xlsx");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("import run warns about an open row newer than a stored terminal row") {
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(dbPath.parent_path());
    const auto stored = root / "SSA_01-07-2026_0900AM.xlsx";
    const auto reopened = root / "SSA_02-07-2026_0900AM.xlsx";
    const auto closedAgain = root / "SSA_03-07-2026_0900AM.xlsx";
    writeSsaWorkbook(stored, "202600903", "STE", "Closed");
    writeSsaWorkbook(reopened, "202600903", "APV", "Stale reopen");
    writeSsaWorkbook(closedAgain, "202600903", "STE", "Closed later");
    Port port(root / "docs_entrada", dbPath, importColumns(), false);
    REQUIRE(port.importExternalFiles({.files = {stored}}).status ==
            ssa::ports::WorkflowStatus::Succeeded);

    // The run's terminal row wins the run, but its open row is still newer than the stored
    // terminal row: the warning must survive the consolidation.
    const auto result = port.importExternalFiles({.files = {reopened, closedAgain}});

    INFO(result.message);
    REQUIRE(result.warning);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->openAfterTerminalRows == 1);
    REQUIRE(result.message.find("open_after_terminal=1") != std::string::npos);
    sqlite3* db = openDatabase(dbPath);
    // Slice 4 (D8): was "STE|Closed|SSA_01-07-2026..." (the stored terminal row frozen against
    // the newer terminal row of the run). The newest terminal row now decides the state and,
    // having the newest value of the description, also that field.
    REQUIRE(ssaTableDump(db) == "202600903|STE|Closed later|SSA_03-07-2026_0900AM.xlsx");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("import run keeps a file with an invalid related SSA in the run as Python") {
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto broken = root / "SSA_14-07-2026_0900AM.xlsx";
    const auto valid = root / "SSA_15-07-2026_0900AM.xlsx";
    writeWorkbook(
        broken,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Numero SSA"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600911"), inlineCell("B2", "INVALID-REF"),
                    inlineCell("C2", "Broken relation"), inlineCell("D2", "2026-07-01")}) +
            row(3, {inlineCell("A3", "202600912"), inlineCell("B3", ""),
                    inlineCell("C3", "Valid but in the broken file"),
                    inlineCell("D3", "2026-07-01")}));
    // The newer file fixes SSA 202600911: the broken row must still reject its own file.
    writeSsaWorkbook(valid, "202600911", "ADM", "Fixed");
    const bool reversed = GENERATE(false, true);
    const auto dbPath = root / (reversed ? "reversed" : "forward") / "ssas.db";
    std::filesystem::create_directories(dbPath.parent_path());
    Port port(dbPath.parent_path() / "docs_entrada", dbPath, importColumns(), false);

    const auto result = port.importExternalFiles(
        {.files = reversed ? std::vector{valid, broken} : std::vector{broken, valid}});

    INFO(result.message);
    REQUIRE(result.ok());
    sqlite3* db = openDatabase(dbPath);
    // The newer file wins 202600911; the other row of the older file is imported too.
    REQUIRE(scalarText(db, "SELECT group_concat(numero_ssa || '|' || descricao_ssa || '|' || "
                           "arquivo_origem, ';') FROM (SELECT * FROM ssa_table "
                           "ORDER BY numero_ssa)") ==
            "202600911|Fixed|SSA_15-07-2026_0900AM.xlsx;"
            "202600912|Valid but in the broken file|SSA_14-07-2026_0900AM.xlsx");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("import run keeps files with invalid weeks and their valid sibling rows") {
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto broken = root / "SSA_14-07-2026_0900AM.xlsx";
    const auto valid = root / "SSA_15-07-2026_0900AM.xlsx";
    writeWorkbook(
        broken,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Semana Programada"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600921"), inlineCell("B2", "ABC"),
                    inlineCell("C2", "Broken week"), inlineCell("D2", "2026-07-01")}) +
            row(3, {inlineCell("A3", "202600922"), inlineCell("B3", ""),
                    inlineCell("C3", "Valid but in the broken file"),
                    inlineCell("D3", "2026-07-01")}));
    writeSsaWorkbook(valid, "202600921", "ADM", "Fixed");
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(dbPath.parent_path());
    Port port(root / "docs_entrada", dbPath, importColumns(), false);

    const auto result = port.importExternalFiles({.files = {broken, valid}});

    INFO(result.message);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(fileResultNamed(*result.importSummary, broken.filename().string()).status ==
            ssa::ports::ImportFileStatus::Applied);
    REQUIRE(fileResultNamed(*result.importSummary, valid.filename().string()).status ==
            ssa::ports::ImportFileStatus::Applied);
    REQUIRE(result.diagnostic.find("invalid integer value in import batch") == std::string::npos);
    sqlite3* db = openDatabase(dbPath);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 2);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE semana_programada IS NULL") == 2);
    REQUIRE(scalarText(db, "SELECT descricao_ssa FROM ssa_table WHERE numero_ssa='202600921'") ==
            "Fixed");
    REQUIRE(scalarText(db, "SELECT descricao_ssa FROM ssa_table WHERE numero_ssa='202600922'") ==
            "Valid but in the broken file");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("selection above 64 files is imported oldest file first, whatever its order") {
    TempDir tempDir;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto older = root / "SSA_10-07-2026_0900AM.xlsx";
    const auto newer = root / "SSA_20-07-2026_0900AM.xlsx";
    writeSsaWorkbook(older, "202600931", "SCA", "Canceled first");
    writeSsaWorkbook(newer, "202600931", "STE", "Executed later");
    std::vector<std::filesystem::path> fillers;
    for (int index = 0; index < 64; ++index) {
        fillers.push_back(root / ("SSA_15-07-2026_0900AM (" + std::to_string(index) + ").xlsx"));
        writeSsaWorkbook(fillers.back(), std::to_string(202601000 + index), "ADM", "Filler");
    }
    const bool newerFirst = GENERATE(false, true);
    // The two versions of SSA 202600931 land in different batches of 64 files.
    std::vector<std::filesystem::path> selection{newerFirst ? newer : older};
    selection.insert(selection.end(), fillers.begin(), fillers.end());
    selection.push_back(newerFirst ? older : newer);
    const auto dbPath = root / (newerFirst ? "newer" : "older") / "ssas.db";
    std::filesystem::create_directories(dbPath.parent_path());
    Port port(dbPath.parent_path() / "docs_entrada", dbPath, importColumns(), false);

    const auto result = port.importExternalFiles({.files = selection});

    INFO(result.message);
    REQUIRE(result.ok());
    sqlite3* db = openDatabase(dbPath);
    // Slice 4 (D8): was "SCA|Canceled first" (the oldest terminal row, committed by the first
    // batch, stayed frozen). Between two terminal rows the newest decides, in either order of
    // the two batches.
    REQUIRE(scalarText(db, "SELECT situacao || '|' || descricao_ssa FROM ssa_table "
                           "WHERE numero_ssa='202600931'") == "STE|Executed later");
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 65);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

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

TEST_CASE("sqlite import normalizes direct rows and retained merged business values") {
    TempDir tempDir;
    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const Writer writer(sqliteWriterAccess(), dbPath, importColumns());
    ssa::infra::importing::ResolvedSsaImportRows rows;
    rows.rows.push_back({{"numero_ssa", "202601301"},
                         {"descricao_ssa", "  Original  "},
                         {"setor_emissor", " NULL "},
                         {"arquivo_origem", "  source.xlsx  "},
                         {"data_planilha", "2026-07-01"}});
    REQUIRE(writer.write(rows, 1, 0, false).rowsWritten == 1);
    sqlite3* db = openDatabase(dbPath);
    REQUIRE(scalarText(db, "SELECT descricao_ssa || '|' || arquivo_origem FROM ssa_table") ==
            "Original|source.xlsx");
    REQUIRE(scalarText(db, "SELECT setor_emissor FROM ssa_table") == "NULL");
    // A legacy value retained by merge must also be normalized at the storage boundary.
    REQUIRE(sqlite3_exec(db, "UPDATE ssa_table SET setor_executor='  Equipe A  '", nullptr, nullptr,
                         nullptr) == SQLITE_OK);

    ssa::infra::importing::SsaImportBatch batch;
    batch.sourcePath = "  operational path.xlsx  ";
    // sourcePath only breaks ties between sources; resolve() retains the source index,
    // not the path. This single-batch direct write creates no consolidation journal and
    // does not copy sourcePath into arquivo_origem, so path trimming is not observable here.
    batch.rows.push_back({{"numero_ssa", " 202601301 "},
                          {"descricao_ssa", "  Updated  "},
                          {"setor_executor", " <NA> "},
                          {"data_planilha", "2026-07-02"}});
    ssa::infra::importing::SsaImportRunRows run;
    run.add(std::move(batch), 0);
    const auto resolved = run.resolve();
    REQUIRE(resolved.rows.front().at("descricao_ssa") == "Updated");
    REQUIRE(resolved.rows.front().at("setor_executor") == "<NA>");
    REQUIRE(writer.write(resolved, 1, 0, false).rowsWritten == 1);
    REQUIRE(scalarText(db, "SELECT descricao_ssa || '|' || setor_executor FROM ssa_table") ==
            "Updated|<NA>");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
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

TEST_CASE("spreadsheet mapper falls back to creation time or removes stale source dates") {
    ssa::infra::importing::SpreadsheetTable table;
    table.sourcePath = "staged.xlsx";
    table.originalFilename = "original.xlsx";
    table.rows = {
        {"Numero SSA", "Situacao", "Descricao da SSA", "Data de emissao", "data_planilha",
         "data_arquivo_origem", "arquivo_origem"},
        {"202601403", "APV", "Metadata", "2025-07-01", "invalid", "2000-01-01", "wrong.xlsx"}};
    std::string expectedSource;
    std::string expectedSheet;
    SECTION("mtime keeps seconds and drops fractions before creation fallback") {
        table.sourceModifiedTimestamp = "2026-10-30 09:08:07.123456";
        table.sourceCreatedTimestamp = "2024-01-02 03:04:05";
        expectedSource = "2026-10-30 09:08:07";
        expectedSheet = "2026-10-30T09:08:07";
    }
    SECTION("creation fallback") {
        table.sourceCreatedTimestamp = "2024-01-02 03:04:05";
        expectedSource = "2024-01-02 03:04:05";
        expectedSheet = "2024-01-02T03:04:05";
    }
    SECTION("missing timestamps erase both sheet dates") {}
    SECTION("source basename when original filename is unavailable") {
        table.originalFilename.clear();
        table.sourcePath = std::filesystem::path{"folder"} / "original.xlsx";
    }
    const auto result = ssa::infra::importing::SsaSpreadsheetMapper::map(table);
    REQUIRE(result.invalidRows == 0);
    REQUIRE(result.rows.size() == 1);
    const auto& mapped = result.rows.front();
    REQUIRE(mapped.at("arquivo_origem") == "original.xlsx");
    if (expectedSource.empty()) {
        REQUIRE_FALSE(mapped.contains("data_planilha"));
        REQUIRE_FALSE(mapped.contains("data_arquivo_origem"));
    } else {
        REQUIRE(mapped.at("data_planilha") == expectedSheet);
        REQUIRE(mapped.at("data_arquivo_origem") == expectedSource);
    }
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

TEST_CASE("sqlite legacy deviation counts use the same numeric coercion") {
    for (const auto* text : {"Desvio: 2", "sem desvio", "2,0", "Desvio #2", "3.0", "2.5"}) {
        INFO(text);
        QTemporaryDir tempDir;
        REQUIRE(tempDir.isValid());
        const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
        const Writer writer(sqliteWriterAccess(), dbPath, importColumns());
        ssa::infra::importing::ResolvedSsaImportRows rows;
        rows.rows.push_back({{"numero_ssa", "202600001"},
                             {"descricao_ssa", "Existing"},
                             {"data_cadastro", "2026-07-14"}});
        REQUIRE(writer.write(rows, 1, 0, false).rowsWritten == 1);
        sqlite3* db = nullptr;
        REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
        const auto sql = std::string{"UPDATE ssa_table SET numero_desvios='"} + text + "'";
        REQUIRE(sqlite3_exec(db, sql.c_str(), nullptr, nullptr, nullptr) == SQLITE_OK);
        REQUIRE(sqlite3_close(db) == SQLITE_OK);
        rows.rows.front()["descricao_ssa"] = "Updated";
        rows.rows.front()["data_cadastro"] = "2026-07-15";
        if (text == std::string_view{"2.5"}) {
            REQUIRE_THROWS(writer.write(rows, 1, 0, false));
        } else {
            REQUIRE(writer.write(rows, 1, 0, false).rowsWritten == 1);
        }
        REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
        if (text == std::string_view{"2.5"}) {
            REQUIRE(scalarText(db, "SELECT numero_desvios FROM ssa_table") == "2.5");
            REQUIRE(scalarText(db, "SELECT descricao_ssa FROM ssa_table") == "Existing");
        } else if (text == std::string_view{"3.0"}) {
            REQUIRE(scalarInt(db, "SELECT numero_desvios FROM ssa_table") == 3);
        } else {
            REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_desvios IS NULL") ==
                    1);
        }
        REQUIRE(sqlite3_close(db) == SQLITE_OK);
    }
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

TEST_CASE("sqlite replay creates originals column only on a real write") {
    TempDir tempDir;
    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const Writer writer(sqliteWriterAccess(), dbPath, importColumns());
    ssa::infra::importing::ResolvedSsaImportRows rows;
    rows.rows.push_back({{"numero_ssa", "202660001"},
                         {"descricao_ssa", "text"},
                         {"data_cadastro", "2026-07-13 00:00:00"},
                         {"data_planilha", "2026-09-01T08:00:00"}});
    REQUIRE(writer.write(rows, 1, 0, false).rowsInserted == 1);
    sqlite3* db = openDatabase(dbPath);
    const std::string columnCount =
        "SELECT COUNT(*) FROM pragma_table_info('ssa_table') WHERE name='valores_originais'";
    REQUIRE(scalarInt(db, columnCount.c_str()) == 0);
    const auto version = scalarInt(db, "PRAGMA data_version");
    rows.rows.front()["valores_originais"] = R"({"descricao_ssa":" text "})";
    const auto repeated = writer.write(rows, 1, 0, false);
    REQUIRE(repeated.rowsWritten == 0);
    REQUIRE(repeated.rowsUnchanged == 1);
    REQUIRE(scalarInt(db, columnCount.c_str()) == 0);
    REQUIRE(scalarInt(db, "PRAGMA data_version") == version);

    // Reprepare after ALTER and after the savepoint rolls that ALTER back.
    auto session = writer.startSession(false);
    session.beginFile();
    rows.rows.front()["numero_ssa"] = "202660002";
    REQUIRE(session.write(rows, 1, 0).rowsWritten == 1);
    session.rollbackFile();
    rows.rows.front()["numero_ssa"] = "202660001";
    REQUIRE(session.write(rows, 1, 0).rowsWritten == 0);
    rows.rows.front()["data_planilha"] = "2026-09-02T08:00:00";
    REQUIRE(session.write(rows, 1, 0).rowsWritten == 1);
    REQUIRE(session.finish().rowsWritten == 1);
    REQUIRE(scalarInt(db, columnCount.c_str()) == 1);
    REQUIRE(scalarText(db, "SELECT valores_originais FROM ssa_table") ==
            R"({"descricao_ssa":" text "})");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("spreadsheet originals compare typed raw cells with prepared values") {
    using ssa::infra::importing::RawCell;
    using Kind = RawCell::Kind;
    struct OriginalCase {
        RawCell raw;
        std::string saved;
        std::string json;
    };
    const auto sample = GENERATE(
        OriginalCase{{Kind::String, "001"}, "001", ""},
        OriginalCase{{Kind::Number, "1"}, "1.0", ""},
        OriginalCase{{Kind::Number, "1.0"}, "001", ""},
        OriginalCase{{Kind::Boolean, "True"}, "1", "true"},
        OriginalCase{{Kind::Boolean, "False"}, "0", "false"},
        OriginalCase{{Kind::Number, "2"}, "text", "2"},
        OriginalCase{{Kind::Number, "2.5"}, "3", "2.5"},
        OriginalCase{{Kind::DateTime, "2026-07-13 00:00:00"}, "2026-07-13 00:00:00", ""},
        OriginalCase{{Kind::Date, "2026-07-13"}, "2026-07-13 00:00:00", ""},
        OriginalCase{{Kind::DateTime, "2026-07-13 08:00:00"}, "other", "\"2026-07-13 08:00:00\""},
        OriginalCase{{Kind::Date, "2026-07-13"}, "other", "\"2026-07-13\""},
        OriginalCase{{Kind::Time, "08:15:00"}, "other", "\"08:15:00\""},
        OriginalCase{{Kind::Missing, ""}, "filled", "null"},
        OriginalCase{{Kind::String, ""}, "filled", "\"\""},
        OriginalCase{{Kind::Missing, ""}, "", ""},
        // P13: typed "N/A" is stored as text, equal to the cell: no original.
        OriginalCase{{Kind::String, "N/A"}, "N/A", ""},
        OriginalCase{{Kind::String, " a\xc3\xa7"
                                    "ao "},
                     "a\xc3\xa7"
                     "ao",
                     "\" a\xc3\xa7"
                     "ao \""});
    ssa::infra::importing::SpreadsheetTable table;
    table.rows = {{"numero_ssa", "descricao_ssa", "data_cadastro", "solicitante"},
                  {"202660001", "Description", "2026-07-13 00:00:00", sample.saved}};
    table.rawRows = {{},
                     {{Kind::String, "202660001"},
                      {Kind::String, "Description"},
                      {Kind::String, "2026-07-13 00:00:00"},
                      sample.raw}};
    const auto mapped = ssa::infra::importing::SsaSpreadsheetMapper::map(table);
    REQUIRE(mapped.rows.size() == 1);
    const auto& values = mapped.rows.front();
    if (sample.json.empty()) {
        REQUIRE_FALSE(values.contains("valores_originais"));
    } else {
        REQUIRE(values.at("valores_originais") == "{\"solicitante\":" + sample.json + "}");
    }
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

TEST_CASE(
    "spreadsheet mapper coerces invalid fields and keeps a numbered row without description") {
    ssa::infra::importing::SpreadsheetTable table;
    table.sourcePath = "fields.xlsx";
    table.sheetName = "Fields";
    table.rows = {{"numero_ssa", "descricao_ssa", "data_cadastro", "desde", "semana_cadastro",
                   "num_reprobaciones", "semana_programada"},
                  {"202690010", "", "#VALUE!", "can't parse", "abc\n\t", "#N/A", "202601.0"},
                  {"", "", "", "payload", "", "", ""},
                  {"202690011", "Valid", "2026-01-01", "a'\"b\\\r\x01", "", "", ""}};
    const auto batch = ssa::infra::importing::SsaSpreadsheetMapper::map(table);
    REQUIRE(batch.rows.size() == 2);
    REQUIRE(batch.invalidRows == 0);
    REQUIRE(batch.invalidNumberRows == 0);
    REQUIRE(batch.invalidDescriptionRows == 1);
    REQUIRE(batch.invalidDateRows == 1);
    const auto& values = batch.rows.front();
    for (const auto* key :
         {"descricao_ssa", "data_cadastro", "desde", "semana_cadastro", "num_reprobaciones"}) {
        REQUIRE_FALSE(values.contains(key));
    }
    REQUIRE(values.at("semana_programada") == "202601");
    REQUIRE(
        values.at("valores_originais") ==
        R"({"data_cadastro":"#VALUE!","desde":"can't parse","num_reprobaciones":"#N/A","semana_cadastro":"abc\n\t","semana_programada":"202601.0"})");
    REQUIRE(batch.skippedPayloadWarnings ==
            std::vector<std::string>{"aba Fields linha 3: numero_ssa='' (numero invalido)"});
    REQUIRE(batch.invalidFieldWarnings[3].second ==
            std::vector<std::string>{"aba Fields linha 2 desde=\"can't parse\"",
                                     "aba Fields linha 4 desde='a\\'\"b\\\\\\r\\x01'"});
    REQUIRE(batch.invalidFieldWarnings[4].second ==
            std::vector<std::string>{"aba Fields linha 2 semana_cadastro='abc\\n\\t'"});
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

// Slice 1 of docs/plans/2026-11-05-import-correction-plan.md: source values as they arrived.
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
        std::vector<std::string> rows;
        for (const auto* sql : {"SELECT * FROM ssa_source_files ORDER BY 1, 2, 3",
                                "SELECT * FROM ssa_source_values ORDER BY 1, 2, 3, 4, 5, 6"}) {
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
        ssa::infra::sqlite::SqliteStatement count(
            db.handle(), "SELECT COUNT(*) FROM ssa_source_values WHERE " + where);
        REQUIRE(count.step());
        return static_cast<int>(count.columnInt64(0));
    }

} // namespace

TEST_CASE("source values are the same in any import order, grouping or repetition") {
    SourceValuesFixture fixture;
    const auto expected =
        sourceTableRows(fixture.importRuns("ec", {{fixture.executadas}, {fixture.consulta}}));
    REQUIRE_FALSE(expected.empty());
    CHECK(sourceTableRows(fixture.importRuns("ce", {{fixture.consulta}, {fixture.executadas}})) ==
          expected);
    CHECK(sourceTableRows(fixture.importRuns(
              "together", {{fixture.consulta, fixture.executadas}})) == expected);
    CHECK(sourceTableRows(fixture.importRuns(
              "twice", {{fixture.executadas}, {fixture.consulta}, {fixture.executadas}})) ==
          expected);
}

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
