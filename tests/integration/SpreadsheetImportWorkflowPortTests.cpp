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

TEST_CASE("spreadsheet import workflow rejects a stopped token before staging") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(dbPath.parent_path());
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    ssa::ports::ImportExternalFilesRequest request;
    request.files = {root / "source.xlsx"};
    std::stop_source stopSource;
    stopSource.request_stop();

    const auto result = port.importExternalFiles(request, stopSource.get_token());

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Canceled);
    REQUIRE(result.message.find("canceled") != std::string::npos);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->discovered == 1);
    REQUIRE(result.importSummary->preserved == 1);
    REQUIRE(result.importSummary->files.size() == 1);
    REQUIRE(result.importSummary->files.front().source == "source.xlsx");
    REQUIRE(result.importSummary->files.front().status == ssa::ports::ImportFileStatus::Canceled);
    REQUIRE_FALSE(std::filesystem::exists(inputDirectory));
    REQUIRE_FALSE(std::filesystem::exists(dbPath));
}

TEST_CASE("spreadsheet import workflow rejects invalid execution options before staging") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    ssa::ports::ImportExternalFilesRequest request;
    request.files = {root / "source.xlsx"};
    request.execution.rowsPerChunk = 0;

    const auto result = port.importExternalFiles(request);

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Rejected);
    CHECK(result.message.find("invalid_import_execution_options") != std::string::npos);
    CHECK(result.message.find("rows_per_chunk") != std::string::npos);
    requireClassificationMessage(result);
    REQUIRE_FALSE(std::filesystem::exists(inputDirectory));
    REQUIRE_FALSE(std::filesystem::exists(dbPath));
}

TEST_CASE("external import preflight preserves the failed XLSX source in its summary") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto missingWorkbook = root / "missing.xlsx";
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(
        inputDirectory, root / "data" / "ssas.db", importColumns());

    const auto result = port.importExternalFiles({{missingWorkbook}});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->discovered == 1);
    REQUIRE(result.importSummary->rejected == 0);
    REQUIRE(result.importSummary->ignored == 0);
    REQUIRE(result.importSummary->failed == 1);
    REQUIRE(result.importSummary->preserved == 1);
    REQUIRE(result.importSummary->files.size() == 1);
    REQUIRE(result.importSummary->files.front().source == "missing.xlsx");
    REQUIRE(result.importSummary->files.front().status == ssa::ports::ImportFileStatus::Failed);
    REQUIRE_FALSE(std::filesystem::exists(inputDirectory));
}

TEST_CASE("external import rejects a symlink source before copying") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(
        root / "docs_entrada", root / "data" / "ssas.db", importColumns());
    const auto workflow = port.importExternalFiles({.files = {link}});

    REQUIRE(workflow.status == ssa::ports::WorkflowStatus::Rejected);
    REQUIRE(workflow.message.find("source_symlink") != std::string::npos);
    REQUIRE(workflow.importSummary.has_value());
    REQUIRE(workflow.importSummary->rejected == 1);
    REQUIRE(workflow.importSummary->ignored == 0);
    REQUIRE(workflow.importSummary->failed == 0);
    REQUIRE(workflow.importSummary->files.front().status == ssa::ports::ImportFileStatus::Rejected);
}

TEST_CASE("external import rejects a directory source as not regular") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto source = root / "selected.xlsx";
    std::filesystem::create_directory(source);
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(
        root / "docs_entrada", root / "data" / "ssas.db", importColumns());

    const auto result = port.importExternalFiles({.files = {source}});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Rejected);
    REQUIRE(result.message.find("source_not_regular") != std::string::npos);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->rejected == 1);
    REQUIRE(result.importSummary->ignored == 0);
    REQUIRE(result.importSummary->failed == 0);
    REQUIRE(result.importSummary->files.front().reason == "batch_rejected");
    REQUIRE(result.importSummary->preserved == 1);
    REQUIRE(result.importSummary->files.front().status == ssa::ports::ImportFileStatus::Rejected);
    REQUIRE(std::filesystem::is_directory(source));
}

#ifndef _WIN32
TEST_CASE("external import classifies unavailable source status as operational failure") {
    if (::geteuid() == 0) {
        SKIP("source status permission failure cannot be simulated as root");
    }
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "blocked";
    const auto source = sourceDirectory / "selected.xlsx";
    std::filesystem::create_directory(sourceDirectory);
    createSparseFile(source, 1);
    std::error_code permissionError;
    std::filesystem::permissions(sourceDirectory, std::filesystem::perms::none,
                                 std::filesystem::perm_options::replace, permissionError);
    REQUIRE_FALSE(permissionError);
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(
        root / "docs_entrada", root / "data" / "ssas.db", importColumns());

    const auto result = port.importExternalFiles({.files = {source}});

    std::filesystem::permissions(sourceDirectory, std::filesystem::perms::owner_all,
                                 std::filesystem::perm_options::replace, permissionError);
    REQUIRE_FALSE(permissionError);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(result.message.find("source_status_unavailable") != std::string::npos);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->failed == 1);
    REQUIRE(result.importSummary->rejected == 0);
    requireClassificationMessage(result);
}
#endif

TEST_CASE("SAM import rolls back every sector when a later workbook cannot be read") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.importSamArtifacts(
        {{{validWorkbook, "IEE3", 1, 1, 0}, {corruptWorkbook, "MEL4", 1, 1, 0}}});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600713'") == 0);
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
    REQUIRE(std::filesystem::exists(validWorkbook));
    REQUIRE(std::filesystem::exists(corruptWorkbook));
    REQUIRE_FALSE(std::filesystem::exists(inputDirectory / "processadas"));
}

TEST_CASE("SAM import rejects an impossible ISO week") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "sam";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto workbook = sourceDirectory / "invalid-week.xlsx";
    writeWorkbook(workbook, samWorkbookRows("202600714", "IEE3", "Impossible ISO week", "202153"));
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.importSamArtifacts({{{workbook, "IEE3", 1, 1, 0}}});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Rejected);
    REQUIRE(result.message.find("sam_row_contract_invalid") != std::string::npos);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM sqlite_master WHERE type='table' AND "
                          "name='ssa_table'") == 0);
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
    REQUIRE(std::filesystem::exists(workbook));
}

TEST_CASE("SAM import accepts a valid ISO week 53") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "sam";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto workbook = sourceDirectory / "valid-week-53.xlsx";
    writeWorkbook(workbook, samWorkbookRows("202000714", "IEE3", "Valid ISO week", "202053"));
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.importSamArtifacts({{{workbook, "IEE3", 1, 1, 0}}});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "SELECT semana_cadastro FROM ssa_table WHERE "
                           "numero_ssa='202000714'") == "202053");
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("SAM import keeps numbered rows with out of policy weeks") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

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
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 2);
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
    REQUIRE(std::filesystem::exists(workbook));
    REQUIRE(std::filesystem::exists(inputDirectory / "processadas" / workbook.filename()));
}

TEST_CASE("SAM import rolls back prior sectors when a later sector conflicts") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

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
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 2);
    REQUIRE(scalarText(db, "SELECT descricao_ssa FROM ssa_table WHERE numero_ssa='202600717'") ==
            "Conflict second");
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("import file stager rejects a stopped token before copying") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const ssa::infra::importing::ImportFileStager stager(inputDirectory);
    std::stop_source stopSource;
    stopSource.request_stop();

    const auto result = stager.stageExternalFiles({root / "source.xlsx"}, stopSource.get_token());

    REQUIRE(result.rejectionReason == "canceled");
    REQUIRE_FALSE(std::filesystem::exists(inputDirectory));
}

TEST_CASE("input preflight preserves XLSX inventory and pending XLS classification") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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

TEST_CASE("import file stager cancels a copy without publishing partial files") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    constexpr std::uintmax_t copyBytes = 128ULL * 1024ULL * 1024ULL;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto source = root / "large-source.xlsx";
    const auto inputDirectory = root / "docs_entrada";
    createSparseFile(source, copyBytes);
    std::stop_source stopSource;
    bool firstChunkWritten = false;
    const ssa::infra::importing::ImportFileStager stager(inputDirectory, [&] {
        firstChunkWritten = true;
        stopSource.request_stop();
    });
    const auto result = stager.stageExternalFiles({source}, stopSource.get_token());

    REQUIRE(firstChunkWritten);
    REQUIRE(result.rejectionReason == "canceled");
    REQUIRE(result.files.empty());
    REQUIRE(std::filesystem::exists(source));
    REQUIRE(std::filesystem::is_empty(inputDirectory));
}

TEST_CASE("file copy keeps the source modification time") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto source = root / "source.xlsx";
    const auto destination = root / "docs_entrada" / "staged.xlsx";
    createSparseFile(source, 1);
    const auto sourceTime = std::filesystem::last_write_time(source) - std::chrono::hours{48};
    std::filesystem::last_write_time(source, sourceTime);

    const auto result = ssa::infra::importing::copyFileAtomically({source, destination});

    REQUIRE(result.status == ssa::infra::importing::FileCopyStatus::Succeeded);
    // libc++ file_time_type has an __int128 rep that Catch2 cannot print: no decomposition.
    REQUIRE((std::filesystem::last_write_time(destination) == sourceTime));
}

TEST_CASE("file copy reports a first chunk callback failure and removes the temporary output") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto source = root / "source.xlsx";
    const auto destination = root / "docs_entrada" / "staged.xlsx";
    createSparseFile(source, 1);

    const auto result = ssa::infra::importing::copyFileAtomically(
        {source, destination, [] { throw std::runtime_error{"test callback"}; }});

    REQUIRE(result.status == ssa::infra::importing::FileCopyStatus::Failed);
    REQUIRE(result.diagnostic == "staged file copy callback failed: test callback");
    REQUIRE(std::filesystem::exists(source));
    REQUIRE_FALSE(std::filesystem::exists(destination));
    REQUIRE(std::filesystem::is_empty(destination.parent_path()));
}

TEST_CASE("external import reports a total staged copy failure causally") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto source = root / "selected.xlsx";
    createSparseFile(source, 1);
    ssa::infra::importing::SpreadsheetImportWorkflowPort::SynchronizationSignals synchronization;
    synchronization.afterFirstChunkWritten = [] { throw std::runtime_error{"copy hook failed"}; };
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(
        root / "docs_entrada", root / "data" / "ssas.db", importColumns(), true, synchronization);

    const auto result = port.importExternalFiles({.files = {source}});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(result.message.find("staging_failed") != std::string::npos);
    REQUIRE(result.diagnostic.find("staged file copy callback failed: copy hook failed") !=
            std::string::npos);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->failed == 1);
    REQUIRE(result.importSummary->preserved == 1);
    REQUIRE(std::filesystem::exists(source));
    requireClassificationMessage(result);
}

TEST_CASE("file copy rejects a source changed during the staged copy") {
#ifdef _WIN32
    SKIP("Windows denies writers while the capture handle is open");
#else
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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

TEST_CASE("file copy keeps the opened source when its path is replaced") {
#ifdef _WIN32
    SKIP("replacing an open source is not supported by this Windows fixture");
#else
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    constexpr std::uintmax_t copyBytes = 2ULL * 1024ULL * 1024ULL;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto source = root / "identity-source.xlsx";
    const auto replacement = root / "identity-replacement.xlsx";
    const auto backup = root / "identity-original.xlsx";
    const auto destination = root / "docs_entrada" / "staged.xlsx";
    createSparseFile(source, copyBytes);
    std::error_code error;
    const auto originalTime = std::filesystem::last_write_time(source, error);
    REQUIRE_FALSE(error);
    createSparseFile(replacement, copyBytes);
    {
        std::fstream changed(replacement, std::ios::binary | std::ios::in | std::ios::out);
        changed.seekp(static_cast<std::streamoff>(copyBytes - 1));
        changed.put('X');
        REQUIRE(changed.good());
    }
    std::filesystem::last_write_time(replacement, originalTime, error);
    REQUIRE_FALSE(error);

    bool firstChunkWritten = false;
    bool replaced = false;
    std::error_code replaceError;
    const auto result = ssa::infra::importing::copyFileAtomically(
        {source, destination, [&] {
             firstChunkWritten = true;
             std::filesystem::rename(source, backup, replaceError);
             if (replaceError) {
                 return;
             }
             std::filesystem::rename(replacement, source, replaceError);
             replaced = !replaceError;
         }});

    REQUIRE(firstChunkWritten);
    REQUIRE_FALSE(replaceError);
    REQUIRE(replaced);
    REQUIRE(result.status == ssa::infra::importing::FileCopyStatus::Succeeded);
    REQUIRE(std::filesystem::file_size(destination) == copyBytes);
    std::ifstream copied(destination, std::ios::binary);
    copied.seekg(static_cast<std::streamoff>(copyBytes - 1));
    REQUIRE(copied.get() == 0);
    std::ifstream replacedSource(source, std::ios::binary);
    replacedSource.seekg(static_cast<std::streamoff>(copyBytes - 1));
    REQUIRE(replacedSource.get() == 'X');
#endif
}

TEST_CASE("import file stager preserves inventory after a later source disappears") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    constexpr std::uintmax_t copyBytes = 128ULL * 1024ULL * 1024ULL;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto firstSource = root / "first.xlsx";
    const auto missingSource = root / "second.xlsx";
    const auto inputDirectory = root / "docs_entrada";
    createSparseFile(firstSource, copyBytes);
    createSparseFile(missingSource, 1);
    bool firstChunkWritten = false;
    bool removed = false;
    std::error_code removeError;
    const ssa::infra::importing::ImportFileStager stager(inputDirectory, [&] {
        firstChunkWritten = true;
        removed = std::filesystem::remove(missingSource, removeError);
    });
    const auto result = stager.stageExternalFiles({firstSource, missingSource});

    REQUIRE(firstChunkWritten);
    REQUIRE(removed);
    REQUIRE_FALSE(removeError);
    REQUIRE(result.discovered == 2);
    REQUIRE(result.discoveredXlsxSources == std::vector<std::string>{"first.xlsx", "second.xlsx"});
    REQUIRE(result.files.size() == 1);
    REQUIRE(result.files.front().summaryIndex == 0);
    REQUIRE(result.failedCopies == 1);
}

TEST_CASE("external import reports one applied and one failed staging source") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(
        inputDirectory, dbPath, importColumns(), true, synchronization);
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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows previous;
    previous.rows.push_back({{"numero_ssa", "202600409"}, {"descricao_ssa", "Anterior"}});
    REQUIRE(writer.write(previous, 1, 0, false).rowsWritten == 1);
    ssa::infra::sqlite::SqliteConnection blocker(dbPath,
                                                 ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
    REQUIRE(sqlite3_exec(blocker.handle(), "BEGIN EXCLUSIVE", nullptr, nullptr, nullptr) ==
            SQLITE_OK);
    const auto writerBusyEntered =
        std::make_shared<ssa::infra::sqlite::SqliteSsaImportWriter::SynchronizationSemaphore>(0);
    ssa::infra::importing::SpreadsheetImportWorkflowPort::SynchronizationSignals synchronization;
    synchronization.writerBusyEntered = writerBusyEntered;
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(
        inputDirectory, dbPath, importColumns(), true, synchronization);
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
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600409'") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600408'") == 0);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

#ifndef _WIN32
TEST_CASE("workflow preserves canceled status when owned staging cleanup cannot complete") {
    if (::geteuid() == 0) {
        SKIP("permission cleanup failure cannot be simulated as root");
    }
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "source";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto source = sourceDirectory / "selected.xlsx";
    constexpr std::size_t bufferedEntryLimit = 32ULL * 1024ULL * 1024ULL;
    writeWorkbook(source, std::string(bufferedEntryLimit + 1, ' ') +
                              row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                                      inlineCell("C1", "Descricao da SSA")}) +
                              row(2, {inlineCell("A2", "202600410"), inlineCell("B2", "ASE"),
                                      inlineCell("C2", "Cleanup bloqueado")}));
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    REQUIRE(writer.write({}, 0, 0, false).rowsWritten == 0);
    ssa::infra::sqlite::SqliteConnection blocker(dbPath,
                                                 ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
    REQUIRE(sqlite3_exec(blocker.handle(), "BEGIN EXCLUSIVE", nullptr, nullptr, nullptr) ==
            SQLITE_OK);
    const auto writerBusyEntered =
        std::make_shared<ssa::infra::sqlite::SqliteSsaImportWriter::SynchronizationSemaphore>(0);
    ssa::infra::importing::SpreadsheetImportWorkflowPort::SynchronizationSignals synchronization;
    synchronization.writerBusyEntered = writerBusyEntered;
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(
        inputDirectory, dbPath, importColumns(), true, synchronization);
    std::stop_source stopSource;
    auto operation = std::async(std::launch::async, [&] {
        return port.importExternalFiles({.files = {source}}, stopSource.get_token());
    });
    REQUIRE(writerBusyEntered->try_acquire_for(kWorkerEventTimeout));
    REQUIRE(directWorkbookCount(inputDirectory) == 1);
    std::filesystem::permissions(
        inputDirectory, std::filesystem::perms::owner_read | std::filesystem::perms::owner_exec,
        std::filesystem::perm_options::replace);

    stopSource.request_stop();
    REQUIRE(operation.wait_for(std::chrono::seconds{2}) == std::future_status::ready);
    const auto result = operation.get();
    std::filesystem::permissions(inputDirectory, std::filesystem::perms::owner_all,
                                 std::filesystem::perm_options::replace);
    REQUIRE(sqlite3_exec(blocker.handle(), "ROLLBACK", nullptr, nullptr, nullptr) == SQLITE_OK);

    CAPTURE(result.message, result.diagnostic);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Canceled);
    REQUIRE(result.message.find("canceled") != std::string::npos);
    REQUIRE(result.diagnostic.find("operation=remove_owned_staging") != std::string::npos);
    REQUIRE(result.diagnostic.find("path=" +
                                   std::filesystem::weakly_canonical(inputDirectory).string()) !=
            std::string::npos);
    REQUIRE(result.diagnostic.find("error=") != std::string::npos);
    REQUIRE(result.diagnostic.find("pending=true") != std::string::npos);
    REQUIRE(directWorkbookCount(inputDirectory) == 1);
    REQUIRE(std::filesystem::exists(source));
}

TEST_CASE("canceled staging reports any pending temporary artifact") {
    if (::geteuid() == 0) {
        SKIP("permission cleanup failure cannot be simulated as root");
    }
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    constexpr std::uintmax_t copyBytes = 128ULL * 1024ULL * 1024ULL;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto source = root / "large-source.xlsx";
    const auto inputDirectory = root / "docs_entrada";
    createSparseFile(source, copyBytes);
    std::stop_source stopSource;
    bool firstChunkWritten = false;
    std::error_code permissionError;
    const ssa::infra::importing::ImportFileStager stager(inputDirectory, [&] {
        firstChunkWritten = true;
        std::filesystem::permissions(
            inputDirectory, std::filesystem::perms::owner_read | std::filesystem::perms::owner_exec,
            std::filesystem::perm_options::replace, permissionError);
        stopSource.request_stop();
    });
    const auto result = stager.stageExternalFiles({source}, stopSource.get_token());
    std::error_code restoreError;
    std::filesystem::permissions(inputDirectory, std::filesystem::perms::owner_all,
                                 std::filesystem::perm_options::replace, restoreError);

    REQUIRE(firstChunkWritten);
    REQUIRE_FALSE(permissionError);
    REQUIRE_FALSE(restoreError);
    if (result.rejectionReason == "staging_cleanup_failed") {
        REQUIRE(result.diagnostic.find("operation=remove_copy_temporary") != std::string::npos);
        REQUIRE(result.diagnostic.find("path=" + inputDirectory.string()) != std::string::npos);
        REQUIRE(result.diagnostic.find("error=") != std::string::npos);
        REQUIRE(result.diagnostic.find("pending=true") != std::string::npos);
    } else {
        REQUIRE(result.rejectionReason == "canceled");
        REQUIRE(result.diagnostic.empty());
        REQUIRE(std::filesystem::is_empty(inputDirectory));
    }
}
#endif

#ifndef _WIN32
TEST_CASE("import file stager rejects a symlinked input directory") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto realInputDirectory = root / "real-input";
    const auto inputDirectory = root / "docs_entrada";
    const auto source = root / "source.xlsx";
    std::filesystem::create_directories(realInputDirectory);
    createSparseFile(source, 1);
    std::filesystem::create_directory_symlink(realInputDirectory, inputDirectory);
    const ssa::infra::importing::ImportFileStager stager(inputDirectory);

    SECTION("external staging preserves its source") {
        const auto result = stager.stageExternalFiles({source});

        REQUIRE(result.rejectionReason == "input_directory_symlink");
        REQUIRE(result.files.empty());
        REQUIRE(std::filesystem::exists(source));
        REQUIRE(std::filesystem::is_empty(realInputDirectory));
    }

    SECTION("input discovery does not traverse the target") {
        const auto workbook = realInputDirectory / "inside.xlsx";
        createSparseFile(workbook, 1);

        const auto result = stager.stageInputFiles();

        REQUIRE(result.rejectionReason == "input_directory_symlink");
        REQUIRE(result.files.empty());
        REQUIRE(std::filesystem::exists(workbook));
    }

    SECTION("consolidation preserves its source") {
        const std::vector<ssa::infra::importing::ImportManifestEntry> manifest{{{source}, true}};
        const ssa::infra::importing::ImportFileConsolidator consolidator(inputDirectory);

        const auto result = consolidator.consolidate(manifest);

        REQUIRE(result.failed == 1);
        REQUIRE(result.error == "input_directory_symlink");
        REQUIRE(std::filesystem::exists(source));
        REQUIRE(std::filesystem::is_empty(realInputDirectory));
    }
}
#endif

TEST_CASE("consolidation plan refuses a root file replaced after it was found") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto inputDirectory = ssa::qt::toFileSystemPath(tempDir.path()) / "docs_entrada";
    std::filesystem::create_directories(inputDirectory);
    const auto workbook = inputDirectory / "relatorio.xlsx";
    writeWorkbook(workbook, row(1, {inlineCell("A1", "Numero SSA")}));
    const ssa::infra::importing::ImportFileStager stager(inputDirectory);
    const auto staged = stager.stageInputFiles();
    REQUIRE(staged.files.size() == 1);
    REQUIRE(staged.files.front().sourceSnapshots.size() == 1);
    const ssa::infra::importing::ImportFileConsolidator consolidator(inputDirectory);
    const auto manifest = std::vector<ssa::infra::importing::ImportManifestEntry>{
        {staged.files.front().consolidationSources, true,
         staged.files.front().consolidationFilename, staged.files.front().sourceSnapshots}};

    REQUIRE(consolidator.plan(manifest).error.empty());

    // A sync client or a fixed-name export replaces the file between the read and the plan.
    const auto replacement = inputDirectory / "relatorio.xlsx.new";
    writeWorkbook(replacement, row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "v2")}));
    std::filesystem::rename(replacement, workbook);

    const auto plan = consolidator.plan(manifest);
    REQUIRE(plan.error == "consolidation source changed after it was read: relatorio.xlsx");
    REQUIRE(std::filesystem::exists(workbook));
}

TEST_CASE("import file consolidation observes cancellation with an empty source list") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto inputDirectory =
        std::filesystem::path{tempDir.path().toStdString()} / "docs_entrada";
    const ssa::infra::importing::ImportFileConsolidator stager(inputDirectory);
    const std::vector<ssa::infra::importing::ImportManifestEntry> manifest{{{}, true}};
    std::stop_source stopSource;
    stopSource.request_stop();

    const auto result = stager.consolidate(manifest, stopSource.get_token());

    REQUIRE(result.canceled);
    REQUIRE(result.error == "consolidation canceled");
    REQUIRE_FALSE(std::filesystem::exists(inputDirectory));
}

TEST_CASE("consolidation preflight counts failed sources rather than manifest entries") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto inputDirectory =
        std::filesystem::path{tempDir.path().toStdString()} / "docs_entrada";
    std::filesystem::create_directories(inputDirectory);
    {
        std::ofstream blocked(inputDirectory / "processadas");
        blocked << "not a directory";
    }
    const auto legacy = inputDirectory / "one.xls";
    const auto converted = inputDirectory / "one.xlsx";
    const auto workbook = inputDirectory / "two.xlsx";
    createSparseFile(legacy, 1);
    createSparseFile(converted, 1);
    createSparseFile(workbook, 1);
    const ssa::infra::importing::ImportFileConsolidator stager(inputDirectory);
    const std::vector<ssa::infra::importing::ImportManifestEntry> manifest{
        {{legacy, converted, workbook}, true}, {{}, false}};

    const auto result = stager.consolidate(manifest);

    REQUIRE(result.failed == 3);
    REQUIRE(result.moved == 0);
    REQUIRE(result.error.find("cannot create consolidation directory") != std::string::npos);
}

TEST_CASE("partial consolidation reports each manifest entry independently") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto inputDirectory =
        std::filesystem::path{tempDir.path().toStdString()} / "docs_entrada";
    std::filesystem::create_directories(inputDirectory);
    const auto first = inputDirectory / "first.xlsx";
    const auto missing = inputDirectory / "missing.xlsx";
    createSparseFile(first, 1);
    createSparseFile(missing, 1);
    const ssa::infra::importing::ImportFileConsolidator stager(inputDirectory);
    const std::vector<ssa::infra::importing::ImportManifestEntry> manifest{{{first}, true},
                                                                           {{missing}, true}};
    const auto plan = stager.plan(manifest);
    REQUIRE(plan.error.empty());
    REQUIRE(std::filesystem::remove(missing));

    const auto result = stager.consolidate(plan);

    REQUIRE(result.moved == 1);
    REQUIRE(result.failed == 1);
    REQUIRE(result.entries.size() == 2);
    REQUIRE(result.entries[0].moved == 1);
    REQUIRE(result.entries[0].failed == 0);
    REQUIRE(result.entries[0].noSurvivor == 0);
    REQUIRE(result.entries[1].moved == 0);
    REQUIRE(result.entries[1].failed == 1);
    REQUIRE(result.entries[1].noSurvivor == 0);
    REQUIRE(std::filesystem::exists(inputDirectory / "processadas" / "first.xlsx"));
    REQUIRE_FALSE(std::filesystem::exists(first));
}

TEST_CASE("consolidation journal rejects paths outside the input root") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto outsideSource = root / "outside.xlsx";
    const auto outsideDestination = root / "moved.xlsx";
    std::filesystem::create_directories(inputDirectory);
    createSparseFile(outsideSource, 1);
    const ssa::infra::importing::ImportFileConsolidator stager(inputDirectory);
    ssa::infra::importing::ImportConsolidationPlan plan;
    plan.entries.push_back({{{outsideSource, outsideDestination, true}}});

    const auto result = stager.consolidate(plan);

    REQUIRE(result.failed == 1);
    REQUIRE(result.error.find("outside the input root") != std::string::npos);
    REQUIRE(std::filesystem::exists(outsideSource));
    REQUIRE_FALSE(std::filesystem::exists(outsideDestination));
    REQUIRE_FALSE(std::filesystem::exists(inputDirectory / "processadas"));
}

#ifdef _WIN32
TEST_CASE("consolidation refuses a processadas junction that leaves the input root") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto outside = root / "outside";
    const auto source = inputDirectory / "source.xlsx";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(outside);
    createSparseFile(source, 1);
    const ssa::infra::importing::ImportFileConsolidator stager(inputDirectory);
    const auto plan = stager.plan({{{source}, true}});
    REQUIRE(plan.error.empty());
    // A real junction (mklink /J), not a symlink: is_symlink() is false for it on Windows.
    REQUIRE(QProcess::execute(
                QStringLiteral("cmd.exe"),
                {QStringLiteral("/c"), QStringLiteral("mklink"), QStringLiteral("/J"),
                 QDir::toNativeSeparators(ssa::qt::toQString(inputDirectory / "processadas")),
                 QDir::toNativeSeparators(ssa::qt::toQString(outside))}) == 0);

    const auto result = stager.consolidate(plan);

    INFO(result.error);
    REQUIRE(result.failed == 1);
    REQUIRE(result.moved == 0);
    REQUIRE(std::filesystem::exists(source));
    REQUIRE(std::filesystem::is_empty(outside));
}
#endif

TEST_CASE("consolidation rejects a source replaced after journal planning") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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

TEST_CASE("consolidation rejects a source rewritten in place after planning") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto inputDirectory =
        std::filesystem::path{tempDir.path().toStdString()} / "docs_entrada";
    const auto source = inputDirectory / "source.xlsx";
    std::filesystem::create_directories(inputDirectory);
    createSparseFile(source, 1);

    const ssa::infra::importing::ImportFileConsolidator stager(inputDirectory);
    const auto plan = stager.plan({{{source}, true}});
    REQUIRE(plan.error.empty());
    // Same file id and size, new content: only the mtime moves.
    std::filesystem::last_write_time(source, std::filesystem::last_write_time(source) +
                                                 std::chrono::seconds{5});
    const auto result = stager.consolidate(plan);

    REQUIRE(result.failed == 1);
    REQUIRE(result.error == "consolidation source identity does not match journal");
    REQUIRE(std::filesystem::exists(source));
    REQUIRE_FALSE(std::filesystem::exists(plan.entries.front().moves.front().destination));
}

TEST_CASE("consolidation journal rejects a source replaced after planning") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto source = inputDirectory / "source.xlsx";
    const auto original = inputDirectory / "original.xlsx";
    std::filesystem::create_directories(inputDirectory);
    createSparseFile(source, 1);

    const ssa::infra::importing::ImportFileConsolidator stager(inputDirectory);
    const auto plan = stager.plan({{{source}, true}});
    REQUIRE(plan.error.empty());
    std::filesystem::rename(source, original);
    createSparseFile(source, 1);

    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), root / "ssas.db",
                                                           importColumns());
    auto session = writer.startSession(false);
    try {
        session.recordConsolidation(plan.entries.front().moves);
        FAIL("journal accepted a replaced consolidation source");
    } catch (const std::runtime_error& error) {
        REQUIRE(std::string_view{error.what()} ==
                "consolidation source changed before journal commit");
    }
    session.rollback();
    REQUIRE(writer.pendingConsolidation().empty());
}

TEST_CASE("consolidation rejects an unrelated destination while resuming a moved source") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto inputDirectory =
        std::filesystem::path{tempDir.path().toStdString()} / "docs_entrada";
    const auto source = inputDirectory / "source.xlsx";
    const auto original = inputDirectory / "original.xlsx";
    std::filesystem::create_directories(inputDirectory);
    createSparseFile(source, 1);

    const ssa::infra::importing::ImportFileConsolidator stager(inputDirectory);
    const auto plan = stager.plan({{{source}, true}});
    REQUIRE(plan.error.empty());
    const auto destination = plan.entries.front().moves.front().destination;

    std::filesystem::rename(source, original);
    std::filesystem::create_directories(destination.parent_path());
    createSparseFile(destination, 1);
    const auto result = stager.consolidate(plan);

    REQUIRE(result.failed == 1);
    REQUIRE(result.error == "consolidation destination identity does not match journal");
    REQUIRE(std::filesystem::exists(destination));
    REQUIRE_FALSE(std::filesystem::exists(source));
}

TEST_CASE("legacy converter rejects a stopped token before starting a process") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto workbook = std::filesystem::path{tempDir.path().toStdString()} / "bad-shared.xlsx";
    writeWorkbook(workbook, row(1, {"<c r=\"A1\" t=\"s\"><v>99</v></c>"}), 0,
                  R"(<?xml version="1.0" encoding="UTF-8"?>
<sst xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main" uniqueCount="1">
<si><t>Numero SSA</t></si></sst>)");

    REQUIRE_THROWS_WITH(ssa::infra::importing::XlsxWorkbookReader::readFirstSheet(workbook),
                        "invalid xlsx shared string index");
}

TEST_CASE("legacy converter cancellation preserves destination and removes temporary output") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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

TEST_CASE("input staging leaves legacy workbooks pending") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto inputDirectory =
        std::filesystem::path{tempDir.path().toStdString()} / "docs_entrada";
    std::filesystem::create_directories(inputDirectory);
    const auto firstLegacy = inputDirectory / "a.xls";
    const auto secondLegacy = inputDirectory / "b.xls";
    const auto workbook = inputDirectory / "keep.xlsx";
    writeWorkbook(firstLegacy, row(1, {inlineCell("A1", "Numero SSA")}));
    writeWorkbook(secondLegacy, row(1, {inlineCell("A1", "Numero SSA")}));
    writeWorkbook(workbook, row(1, {inlineCell("A1", "Numero SSA")}));

    const ssa::infra::importing::ImportFileStager stager(inputDirectory);
    const auto result = stager.stageInputFiles();

    REQUIRE(result.rejectionReason.empty());
    REQUIRE_FALSE(result.operationalFailure);
    REQUIRE(result.legacyXls == 2);
    REQUIRE(result.files.size() == 1);
    REQUIRE(result.files.front().workbookPath == workbook);
    REQUIRE(std::filesystem::exists(firstLegacy));
    REQUIRE(std::filesystem::exists(secondLegacy));
    REQUIRE_FALSE(std::filesystem::exists(inputDirectory / "a.xlsx"));
    REQUIRE_FALSE(std::filesystem::exists(inputDirectory / "b.xlsx"));
}

TEST_CASE("xlsx reader rejects a stopped token before opening the package") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    std::stop_source stopSource;
    stopSource.request_stop();

    REQUIRE_THROWS_AS(ssa::infra::importing::XlsxWorkbookReader::readFirstSheet(
                          root / "missing.xlsx", stopSource.get_token()),
                      std::system_error);
}

TEST_CASE("xlsx reader enforces the shared string count limit") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto workbook = std::filesystem::path{tempDir.path().toStdString()} / "shared-limit.xlsx";
    writeWorkbook(workbook, row(1, {"<c r=\"A1\" t=\"s\"><v>0</v></c>"}), 0,
                  R"(<?xml version="1.0" encoding="UTF-8"?>
<sst xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main" uniqueCount="1000001">
</sst>)");

    REQUIRE_THROWS_WITH(ssa::infra::importing::XlsxWorkbookReader::readFirstSheet(workbook),
                        "xlsx shared strings exceed supported limit");
}

TEST_CASE("xlsx extraction cancellation is prompt and a second read succeeds") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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

TEST_CASE("spreadsheet workflow imports a worksheet larger than the buffered entry limit") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    constexpr std::size_t bufferedEntryLimit = 32ULL * 1024ULL * 1024ULL;
    const auto workbook = inputDirectory / "large-entry.xlsx";
    const auto rowsXml = std::string(bufferedEntryLimit + 1, ' ') +
                         row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                                 inlineCell("C1", "Data Cadastro")}) +
                         row(2, {inlineCell("A2", "202600301"), inlineCell("B2", "Streamed"),
                                 inlineCell("C2", "2026-07-14")});
    writeWorkbook(workbook, rowsXml);
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600301'") == 1);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("spreadsheet workflow counts equal duplicates across chunk boundaries") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto rowsXml = row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                                 inlineCell("C1", "Data Cadastro")}) +
                         row(2, {inlineCell("A2", "202600302"), inlineCell("B2", "Duplicate"),
                                 inlineCell("C2", "2026-07-14")}) +
                         row(3, {inlineCell("A3", "202600302"), inlineCell("B3", "Duplicate"),
                                 inlineCell("C3", "2026-07-14")});
    writeWorkbook(inputDirectory / "duplicates.xlsx", rowsXml);
    writeWorkbook(inputDirectory / "z-empty.xlsx",
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                          inlineCell("C1", "Data Cadastro")}));
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    ssa::ports::RescanRequest request;
    request.mode = ssa::ports::RescanMode::Incremental;
    request.execution.rowsPerChunk = 1;

    const auto result = port.rescan(request);

    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(result.warning);
    REQUIRE(result.message.find("duplicates=1") != std::string::npos);
}

TEST_CASE("spreadsheet workflow drops chunk counters when a later worksheet is damaged") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto header = row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                                inlineCell("C1", "Data Cadastro")});
    const auto workbook = inputDirectory / "B_SSA_14-07-2026_0145PM.xlsx";
    writeWorkbookSheets(
        workbook, {header + row(2, {inlineCell("A2", "202600303"), inlineCell("B2", "Written"),
                                    inlineCell("C2", "2026-07-14")}),
                   header + row(2, {inlineCell("A2", "202600304"), inlineCell("B2", "Conflict"),
                                    inlineCell("C2", "2026-07-14")}),
                   row(0, {inlineCell("A0", "bad")})});
    setLocalModificationTime(workbook, 2026, 7, 14, 13, 45);
    // A sibling workbook of the same instant already stored SSA 202600304 with another value.
    ssa::infra::importing::ResolvedSsaImportRows seedRows;
    seedRows.rows.push_back({{"numero_ssa", "202600304"},
                             {"descricao_ssa", "Sibling"},
                             {"data_cadastro", "2026-07-14"},
                             {"arquivo_origem", "A_SSA_14-07-2026_0145PM.xlsx"},
                             {"data_arquivo_origem", "2026-07-14T13:45:00"}});
    const ssa::infra::sqlite::SqliteSsaImportWriter seedWriter(sqliteWriterAccess(), dbPath,
                                                               importColumns());
    REQUIRE(seedWriter.write(seedRows, 1, 0, false).rowsWritten == 1);
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    INFO(result.message);
    // The malformed third worksheet makes the workbook damaged: since P99 the rescan sets it
    // aside (before: Failed) and, the only file, leaves no valid rows. The equal-instant
    // repeat of 304 is resolved by content (never a conflict), and every counter of the
    // already-read worksheets goes with the file.
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Rejected);
    REQUIRE(result.message.find("error=no_valid_rows") != std::string::npos);
    REQUIRE(result.message.find("conflicts=0") != std::string::npos);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->conflicts == 0);
    REQUIRE(result.importSummary->failed == 0);
    REQUIRE(result.importSummary->ignored == 1);
    REQUIRE(result.importSummary->inserts == 0);
    REQUIRE(result.importSummary->updates == 0);
    REQUIRE(result.importSummary->unchangedRows == 0);
    REQUIRE(result.importSummary->files.size() == 1);
    REQUIRE(result.importSummary->files.front().status == ssa::ports::ImportFileStatus::Ignored);
    REQUIRE(result.importSummary->files.front().reason == "damaged_workbook");
    REQUIRE(result.importSummary->files.front().inserts == 0);
    REQUIRE(result.importSummary->files.front().updates == 0);
    REQUIRE(result.importSummary->files.front().unchangedRows == 0);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 1);
    REQUIRE(scalarText(db, "SELECT descricao_ssa FROM ssa_table WHERE numero_ssa='202600304'") ==
            "Sibling");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("sqlite import writer rejects a future schema before mutation") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());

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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto dbPath = root / "data" / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    std::stop_source stopSource;
    stopSource.request_stop();

    REQUIRE_THROWS_AS(writer.startSession(false, stopSource.get_token()), std::system_error);
    REQUIRE_FALSE(std::filesystem::exists(dbPath));
}

TEST_CASE("sqlite import writer rolls back schema when a session is abandoned") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(dbPath.parent_path());
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());

    {
        auto session = writer.startSession(false);
        session.rollback();
        session.rollback();
        REQUIRE_THROWS_AS(session.write({}, 0, 0), std::logic_error);
        REQUIRE_THROWS_AS(session.finish(), std::logic_error);
    }

    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(scalarInt(
                db, "SELECT COUNT(*) FROM sqlite_master WHERE type='table' AND name='ssa_table'") ==
            0);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("sqlite import cancellation rolls back rows and permits a second write") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(dbPath.parent_path());
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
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

    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const auto busyEntered =
        std::make_shared<ssa::infra::sqlite::SqliteSsaImportWriter::SynchronizationSemaphore>(0);
    const ssa::infra::sqlite::SqliteSsaImportWriter::SynchronizationSignals synchronization{
        .busyEntered = busyEntered};
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(
        sqliteWriterAccess(), dbPath, importColumns(), "ssa_table", synchronization);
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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const auto busyEntered =
        std::make_shared<ssa::infra::sqlite::SqliteSsaImportWriter::SynchronizationSemaphore>(0);
    const ssa::infra::sqlite::SqliteSsaImportWriter::SynchronizationSignals synchronization{
        .busyEntered = busyEntered};
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(
        sqliteWriterAccess(), dbPath, importColumns(), "ssa_table", synchronization);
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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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
        const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                               columns);
        ssa::infra::importing::ResolvedSsaImportRows retry;
        retry.rows.push_back({{"numero_ssa", "202600212"}, {"descricao_ssa", "Retry"}});
        REQUIRE(writer.write(retry, 1, 0, true).rowsWritten == 1);
        REQUIRE_FALSE(std::filesystem::exists(dbPath.string() + "-journal"));
        REQUIRE_FALSE(std::filesystem::exists(dbPath.string() + "-wal"));
        REQUIRE_FALSE(std::filesystem::exists(dbPath.string() + "-shm"));
    }
}

TEST_CASE("sqlite import writer rejects columns outside the canonical schema dictionary") {
    auto columns = importColumns();
    columns.front().key = "Numero SSA";
    REQUIRE_THROWS_WITH(
        ssa::infra::sqlite::SqliteSsaImportWriter(sqliteWriterAccess(), "invalid.db", columns),
        "sqlite import writer received an unknown or non-canonical column");

    columns = importColumns();
    columns.front().key = "unknown_column";
    REQUIRE_THROWS_WITH(
        ssa::infra::sqlite::SqliteSsaImportWriter(sqliteWriterAccess(), "unknown.db", columns),
        "sqlite import writer received an unknown or non-canonical column");

    columns = importColumns();
    columns.push_back(columns.front());
    REQUIRE_THROWS_WITH(
        ssa::infra::sqlite::SqliteSsaImportWriter(sqliteWriterAccess(), "duplicate.db", columns),
        "sqlite import writer received duplicate columns");
}

TEST_CASE("sqlite consolidation journal rolls back and commits with the import session") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto dbPath = root / "ssas.db";
    const auto source = root / "docs_entrada" / "pending.xlsx";
    const auto destination = root / "docs_entrada" / "processadas" / "pending.xlsx";
    std::filesystem::create_directories(source.parent_path());
    createSparseFile(source, 1);
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows rows;
    rows.rows.push_back({{"numero_ssa", "202600213"}, {"descricao_ssa", "Journal"}});

    {
        auto session = writer.startSession(false);
        REQUIRE(session.write(rows, 1, 0).rowsWritten == 1);
        session.recordConsolidation({{{source}, {destination}, true}});
        session.rollback();
    }
    REQUIRE(writer.pendingConsolidation().empty());

    {
        auto session = writer.startSession(false);
        REQUIRE(session.write(rows, 1, 0).rowsWritten == 1);
        session.recordConsolidation({{{source}, {destination}, true}});
        static_cast<void>(session.finish());
    }
    const auto pending = writer.pendingConsolidation();
    REQUIRE(pending.size() == 1);
    REQUIRE(pending.front().source == std::filesystem::absolute(source).lexically_normal());
    REQUIRE(pending.front().destination ==
            std::filesystem::absolute(destination).lexically_normal());
    REQUIRE(pending.front().hasValidRows);
    REQUIRE_FALSE(pending.front().sourceIdentity.empty());
    REQUIRE(pending.front().sourceSize == 1);
}

TEST_CASE("sqlite consolidation journal migrates legacy identity columns during direct cleanup") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto dbPath = root / "ssas.db";
    const auto source = root / "docs_entrada" / "legacy.xlsx";
    const auto destination = root / "docs_entrada" / "processadas" / "legacy.xlsx";
    {
        ssa::infra::sqlite::SqliteConnection connection(
            dbPath, ssa::infra::sqlite::SqliteOpenMode::ReadWriteCreate);
        REQUIRE(sqlite3_exec(connection.handle(),
                             "CREATE TABLE ssa_import_consolidation_journal ("
                             "source TEXT PRIMARY KEY NOT NULL, destination TEXT NOT NULL, "
                             "has_valid_rows INTEGER NOT NULL)",
                             nullptr, nullptr, nullptr) == SQLITE_OK);
        ssa::infra::sqlite::SqliteStatement insert(
            connection.handle(), "INSERT INTO ssa_import_consolidation_journal VALUES(?, ?, 1)");
        insert.bindTextOneBased(1, source.string());
        insert.bindTextOneBased(2, destination.string());
        insert.executeAndReset();
        insert.bindTextOneBased(1, (root / "docs_entrada" / "other.xlsx").string());
        insert.bindTextOneBased(2, (root / "docs_entrada" / "processadas" / "other.xlsx").string());
        insert.executeAndReset();
    }

    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    const auto legacy = writer.pendingConsolidation();
    REQUIRE(legacy.size() == 2);
    REQUIRE(legacy.front().sourceIdentity.empty());
    REQUIRE_FALSE(legacy.front().sourceSize.has_value());

    writer.completeConsolidation({legacy.front()});
    {
        // A pending entry keeps the journal, now with the identity columns.
        ssa::infra::sqlite::SqliteConnection connection(dbPath);
        REQUIRE(scalarInt(connection.handle(), "SELECT COUNT(*) FROM pragma_table_info("
                                               "'ssa_import_consolidation_journal') WHERE name IN "
                                               "('source_identity', 'source_size')") == 2);
        REQUIRE(scalarInt(connection.handle(),
                          "SELECT COUNT(*) FROM ssa_import_consolidation_journal") == 1);
    }

    writer.completeConsolidation({legacy.back()});
    ssa::infra::sqlite::SqliteConnection connection(dbPath);
    // Nothing pending: the journal is gone, as in a database written by the Python app.
    REQUIRE(scalarInt(connection.handle(), "SELECT COUNT(*) FROM sqlite_master WHERE "
                                           "name='ssa_import_consolidation_journal'") == 0);
}

TEST_CASE("consolidation cleanup rejects a future schema after lookup") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto dbPath = root / "ssas.db";
    const auto source = root / "docs_entrada" / "pending.xlsx";
    const auto destination = root / "docs_entrada" / "processadas" / "pending.xlsx";
    std::filesystem::create_directories(source.parent_path());
    createSparseFile(source, 1);
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    auto session = writer.startSession(false);
    session.recordConsolidation({{{source, destination, true}}});
    static_cast<void>(session.finish());
    const auto pending = writer.pendingConsolidation();
    REQUIRE(pending.size() == 1);
    {
        ssa::infra::sqlite::SqliteConnection connection(
            dbPath, ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
        REQUIRE(sqlite3_exec(connection.handle(), "PRAGMA user_version=2", nullptr, nullptr,
                             nullptr) == SQLITE_OK);
    }

    REQUIRE_THROWS_AS(writer.completeConsolidation(pending), ssa::ports::OperationError);

    REQUIRE(std::filesystem::exists(source));
    REQUIRE_FALSE(std::filesystem::exists(destination));
    ssa::infra::sqlite::SqliteConnection verification(dbPath,
                                                      ssa::infra::sqlite::SqliteOpenMode::ReadOnly);
    REQUIRE(scalarInt(verification.handle(), "PRAGMA user_version") == 2);
    REQUIRE(scalarInt(verification.handle(),
                      "SELECT COUNT(*) FROM ssa_import_consolidation_journal") == 1);
}

TEST_CASE("pending consolidation rejects an already stopped token on an unlocked database") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto dbPath = root / "ssas.db";
    const auto source = root / "docs_entrada" / "pending.xlsx";
    const auto destination = root / "docs_entrada" / "processadas" / "pending.xlsx";
    std::filesystem::create_directories(source.parent_path());
    createSparseFile(source, 1);
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    auto session = writer.startSession(false);
    session.recordConsolidation({{{source, destination, true}}});
    static_cast<void>(session.finish());
    std::stop_source stopSource;
    stopSource.request_stop();

    try {
        static_cast<void>(writer.pendingConsolidation(stopSource.get_token()));
        FAIL("pending consolidation accepted an already stopped token");
    } catch (const std::system_error& error) {
        REQUIRE(error.code() == std::make_error_code(std::errc::operation_canceled));
    }
}

TEST_CASE("consolidation journal cleanup is one bounded atomic batch") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto dbPath = root / "ssas.db";
    const auto busyEntered =
        std::make_shared<ssa::infra::sqlite::SqliteSsaImportWriter::SynchronizationSemaphore>(0);
    const ssa::infra::sqlite::SqliteSsaImportWriter::SynchronizationSignals synchronization{
        .busyEntered = busyEntered};
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(
        sqliteWriterAccess(), dbPath, importColumns(), "ssa_table", synchronization);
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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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

        ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                                  importColumns());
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

TEST_CASE("consolidation recovery rejects a future schema before moving files") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    const auto source = inputDirectory / "pending.xlsx";
    const auto destination = inputDirectory / "processadas" / "pending.xlsx";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    createSparseFile(source, 1);

    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows rows;
    rows.rows.push_back({{"numero_ssa", "202600214"}, {"descricao_ssa", "Preserved"}});
    auto session = writer.startSession(false);
    REQUIRE(session.write(rows, 1, 0).rowsWritten == 1);
    session.recordConsolidation({{{source, destination, true}}});
    static_cast<void>(session.finish());
    {
        ssa::infra::sqlite::SqliteConnection connection(
            dbPath, ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
        REQUIRE(sqlite3_exec(connection.handle(), "PRAGMA user_version=2", nullptr, nullptr,
                             nullptr) == SQLITE_OK);
    }

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(result.message == "import_consolidation_resume_failed");
    REQUIRE(std::filesystem::exists(source));
    REQUIRE_FALSE(std::filesystem::exists(destination));
    ssa::infra::sqlite::SqliteConnection verification(dbPath,
                                                      ssa::infra::sqlite::SqliteOpenMode::ReadOnly);
    REQUIRE(scalarInt(verification.handle(), "PRAGMA user_version") == 2);
    REQUIRE(scalarInt(verification.handle(),
                      "SELECT COUNT(*) FROM ssa_import_consolidation_journal") == 1);
    REQUIRE(scalarInt(verification.handle(),
                      "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600214'") == 1);
}

TEST_CASE("rescan resumes completed journal moves and keeps partial failure resumable") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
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

TEST_CASE("rescan resumes a journal before importing the current input batch") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    const auto pendingSource = inputDirectory / "pending.xlsx";
    const auto pendingDestination = inputDirectory / "processadas" / "pending.xlsx";
    const auto currentSource = inputDirectory / "current.xlsx";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    createSparseFile(pendingSource, 1);

    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    auto session = writer.startSession(false);
    session.recordConsolidation({{{pendingSource, pendingDestination, true}}});
    static_cast<void>(session.finish());

    writeWorkbook(
        currentSource,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600911"), inlineCell("B2", "APV"),
                    inlineCell("C2", "Current input batch"), inlineCell("D2", "2026-07-16")}));

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE_FALSE(result.warning);
    REQUIRE(std::filesystem::exists(pendingDestination));
    REQUIRE_FALSE(std::filesystem::exists(pendingSource));
    REQUIRE_FALSE(std::filesystem::exists(currentSource));
    REQUIRE(writer.pendingConsolidation().empty());

    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600911'") == 1);
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("sqlite consolidation journal survives process death around cleanup commit") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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
        const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                               columns);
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

TEST_CASE("canceling committed consolidation reports success and remains resumable") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    const auto source = inputDirectory / "pending.xlsx";
    const auto destination = inputDirectory / "processadas" / "pending.xlsx";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    createSparseFile(source, 1);
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows rows;
    rows.rows.push_back({{"numero_ssa", "202600214"}, {"descricao_ssa", "Committed"}});
    auto session = writer.startSession(false);
    REQUIRE(session.write(rows, 1, 0).rowsWritten == 1);
    session.recordConsolidation({{{source, destination, true}}});
    static_cast<void>(session.finish());
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    std::stop_source stopSource;
    stopSource.request_stop();

    const auto canceled = port.importExternalFiles({.files = {source}}, stopSource.get_token());

    // The rows were committed by the earlier run; this run only had to move the file and was
    // canceled before that, so it reports a cancellation and stays resumable.
    REQUIRE(canceled.status == ssa::ports::WorkflowStatus::Canceled);
    REQUIRE(canceled.warning);
    REQUIRE(canceled.message.find("canceled") != std::string::npos);
    REQUIRE(std::filesystem::exists(source));
    REQUIRE_FALSE(std::filesystem::exists(destination));
    REQUIRE(writer.pendingConsolidation().size() == 1);

    const auto resumed = port.importExternalFiles({.files = {source}});
    REQUIRE(resumed.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE_FALSE(resumed.warning);
    REQUIRE_FALSE(std::filesystem::exists(source));
    REQUIRE(std::filesystem::exists(destination));
    REQUIRE(writer.pendingConsolidation().empty());
}

TEST_CASE("external import resumes a prior journal and imports distinct selected files") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto sourceDirectory = root / "external";
    const auto dbPath = root / "data" / "ssas.db";
    const auto pendingSource = inputDirectory / "pending.xlsx";
    const auto pendingDestination = inputDirectory / "processadas" / "pending.xlsx";
    const auto selectedSource = sourceDirectory / "selected.xlsx";
    const auto selectedDestination = inputDirectory / "processadas" / "selected.xlsx";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    createSparseFile(pendingSource, 1);

    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows pendingRows;
    pendingRows.rows.push_back(
        {{"numero_ssa", "202600214"}, {"descricao_ssa", "Recovered journal row"}});
    auto session = writer.startSession(false);
    REQUIRE(session.write(pendingRows, 1, 0).rowsWritten == 1);
    session.recordConsolidation({{{pendingSource, pendingDestination, true}}});
    static_cast<void>(session.finish());

    writeWorkbook(
        selectedSource,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600215"), inlineCell("B2", "ASE"),
                    inlineCell("C2", "Selected after recovery"), inlineCell("D2", "2026-07-18")}));

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    const auto result = port.importExternalFiles({.files = {pendingSource, selectedSource}});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE_FALSE(result.warning);
    REQUIRE(std::filesystem::exists(selectedSource));
    REQUIRE_FALSE(std::filesystem::exists(pendingSource));
    REQUIRE(std::filesystem::exists(pendingDestination));
    REQUIRE(std::filesystem::exists(selectedDestination));
    REQUIRE(writer.pendingConsolidation().empty());
    ssa::infra::sqlite::SqliteConnection verification(dbPath,
                                                      ssa::infra::sqlite::SqliteOpenMode::ReadOnly);
    REQUIRE(scalarText(verification.handle(), "PRAGMA integrity_check") == "ok");
    REQUIRE(scalarInt(verification.handle(),
                      "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600214'") == 1);
    REQUIRE(scalarInt(verification.handle(),
                      "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600215'") == 1);
}

TEST_CASE("full rescan stays blocked while a journaled staged copy is missing") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    const auto stagedCopy = inputDirectory / ".ssa-staged-selected_1_0_0.xlsx";
    const auto destination = inputDirectory / "processadas" / "selected.xlsx";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    createSparseFile(stagedCopy, 1);

    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    auto session = writer.startSession(false);
    session.recordConsolidation({{{stagedCopy, destination, true}}});
    static_cast<void>(session.finish());
    // Another database opened on the same input folder removed it as abandoned staging. Its
    // rows exist only in this database (the copy never reached processadas/), so a full rescan
    // rebuilt from the corpus would drop them: the pending move must keep blocking it.
    REQUIRE(std::filesystem::remove(stagedCopy));

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    const auto result = port.rescan({ssa::ports::RescanMode::Full});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(writer.pendingConsolidation().size() == 1);
    REQUIRE_FALSE(std::filesystem::exists(destination));
}

TEST_CASE("external import resume failure reports selected inventory and cleans staging") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto sourceDirectory = root / "external";
    const auto dbPath = root / "data" / "ssas.db";
    const auto pendingSource = inputDirectory / "pending.xlsx";
    const auto pendingDestination = inputDirectory / "processadas" / "pending.xlsx";
    const auto selectedSource = sourceDirectory / "selected.xlsx";
    const auto stagedSelection = inputDirectory / selectedSource.filename();
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    createSparseFile(pendingSource, 1);

    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    auto session = writer.startSession(false);
    session.recordConsolidation({{{pendingSource, pendingDestination, true}}});
    static_cast<void>(session.finish());
    REQUIRE(std::filesystem::remove(pendingSource));
    writeWorkbook(
        selectedSource,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202603007"), inlineCell("B2", "ASE"),
                    inlineCell("C2", "Selected inventory"), inlineCell("D2", "2026-07-01")}));

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    const auto result = port.importExternalFiles({.files = {selectedSource}});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->discovered == 1);
    REQUIRE(result.importSummary->files.size() == 1);
    REQUIRE(result.importSummary->preserved == 1);
    REQUIRE(result.importSummary->failed == 1);
    REQUIRE(result.importSummary->files.front().source == selectedSource.filename().string());
    REQUIRE(result.importSummary->files.front().status == ssa::ports::ImportFileStatus::Failed);
    requireClassificationMessage(result);
    REQUIRE(std::filesystem::exists(selectedSource));
    REQUIRE_FALSE(std::filesystem::exists(stagedSelection));
    REQUIRE_FALSE(std::filesystem::exists(pendingDestination));
    REQUIRE(writer.pendingConsolidation().size() == 1);
}

TEST_CASE("external import does not repeat a selected source recovered from staged journal") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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

    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows rows;
    rows.rows.push_back(
        {{"numero_ssa", "202600216"}, {"descricao_ssa", "Recovered staged source"}});
    auto session = writer.startSession(false);
    REQUIRE(session.write(rows, 1, 0).rowsWritten == 1);
    session.recordConsolidation(plan.entries.front().moves);
    static_cast<void>(session.finish());

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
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

TEST_CASE("external import reselects a file whose journal source was already moved") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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
            row(2, {inlineCell("A2", "202600219"), inlineCell("B2", "ASE"),
                    inlineCell("C2", "Moved before crash"), inlineCell("D2", "2026-07-18")}));

    const ssa::infra::importing::ImportFileStager stager(inputDirectory);
    const auto staged = stager.stageExternalFiles({source});
    REQUIRE(staged.files.size() == 1);
    const ssa::infra::importing::ImportFileConsolidator consolidator(inputDirectory);
    const auto plan = consolidator.plan({{staged.files.front().consolidationSources, true,
                                          staged.files.front().consolidationFilename}});
    REQUIRE(plan.error.empty());
    REQUIRE(plan.entries.size() == 1);
    REQUIRE(plan.entries.front().moves.size() == 1);

    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    auto session = writer.startSession(false);
    session.recordConsolidation(plan.entries.front().moves);
    static_cast<void>(session.finish());
    // Crash after the move but before the journal cleanup: source is gone.
    const auto& move = plan.entries.front().moves.front();
    std::filesystem::create_directories(move.destination.parent_path());
    std::filesystem::rename(move.source, move.destination);
    REQUIRE_FALSE(std::filesystem::exists(move.source));

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    const auto result = port.importExternalFiles({.files = {source}});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE_FALSE(result.warning);
    REQUIRE(std::filesystem::exists(source));
    REQUIRE(directWorkbookCount(inputDirectory) == 0);
    // The reselected copy holds the bytes already archived: removed, not kept as name__1.
    REQUIRE(directWorkbookCount(processedDirectory) == 1);
    REQUIRE(writer.pendingConsolidation().empty());
    ssa::infra::sqlite::SqliteConnection verification(dbPath,
                                                      ssa::infra::sqlite::SqliteOpenMode::ReadOnly);
    REQUIRE(scalarText(verification.handle(), "PRAGMA integrity_check") == "ok");
    REQUIRE(scalarInt(verification.handle(),
                      "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600219'") == 1);
}

TEST_CASE("external import continues a changed selected source after staged journal recovery") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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
            row(2, {inlineCell("A2", "202600217"), inlineCell("B2", "ASE"),
                    inlineCell("C2", "Recovered staged source"), inlineCell("D2", "2026-07-18")}));

    const ssa::infra::importing::ImportFileStager stager(inputDirectory);
    const auto staged = stager.stageExternalFiles({source});
    REQUIRE(staged.files.size() == 1);
    const ssa::infra::importing::ImportFileConsolidator consolidator(inputDirectory);
    const auto plan = consolidator.plan({{staged.files.front().consolidationSources, true,
                                          staged.files.front().consolidationFilename}});
    REQUIRE(plan.error.empty());
    REQUIRE(plan.entries.size() == 1);

    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows recoveredRows;
    recoveredRows.rows.push_back(
        {{"numero_ssa", "202600217"}, {"descricao_ssa", "Recovered staged source"}});
    auto session = writer.startSession(false);
    REQUIRE(session.write(recoveredRows, 1, 0).rowsWritten == 1);
    session.recordConsolidation(plan.entries.front().moves);
    static_cast<void>(session.finish());

    writeWorkbook(
        source,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600218"), inlineCell("B2", "ASE"),
                    inlineCell("C2", "Changed selected source"), inlineCell("D2", "2026-07-18")}));

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    const auto result = port.importExternalFiles({.files = {source}});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE_FALSE(result.warning);
    REQUIRE(std::filesystem::exists(source));
    REQUIRE(directWorkbookCount(inputDirectory) == 0);
    REQUIRE(directWorkbookCount(processedDirectory) == 2);
    REQUIRE(writer.pendingConsolidation().empty());
    ssa::infra::sqlite::SqliteConnection verification(dbPath,
                                                      ssa::infra::sqlite::SqliteOpenMode::ReadOnly);
    REQUIRE(scalarText(verification.handle(), "PRAGMA integrity_check") == "ok");
    REQUIRE(scalarInt(verification.handle(),
                      "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600217'") == 1);
    REQUIRE(scalarInt(verification.handle(),
                      "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600218'") == 1);
}

TEST_CASE("spreadsheet import workflow stages xlsx and writes sqlite rows") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "source";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());

    const auto workbook = sourceDirectory / "entrada.xlsx";
    writeWorkbook(workbook,
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                          inlineCell("C1", "Setor Executor"), inlineCell("D1", "Descricao da SSA"),
                          inlineCell("E1", "Data de emissao")}) +
                      row(2, {inlineCell("A2", "202600001"), inlineCell("B2", "ASE"),
                              inlineCell("C2", "MEL1"), inlineCell("D2", "Primeira importacao"),
                              inlineCell("E2", "2026-07-01")}));

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    ssa::ports::ImportExternalFilesRequest request;
    request.files = {workbook};

    const auto result = port.importExternalFiles(request);

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(result.message.find("rows=1") != std::string::npos);

    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 1);
    REQUIRE(scalarText(db, "SELECT setor_executor FROM ssa_table WHERE numero_ssa='202600001'") ==
            "MEL1");
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM sqlite_master "
                          "WHERE name LIKE '%activity_analytics%'") == 0);
    ssa::infra::sqlite::SqliteActivityAnalyticsProjection::attachSidecar(db);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM activity_analytics_snapshot") == 6);
    const auto analyticsRevision =
        scalarText(db, "SELECT active_source_revision FROM activity_analytics_meta");
    REQUIRE_FALSE(analyticsRevision.empty());
    REQUIRE(scalarText(db, "SELECT source_revision FROM activity_analytics_snapshot "
                           "WHERE metric='pending'") == analyticsRevision);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("spreadsheet import workflow rolls analytics failure back before commit") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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

    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), databasePath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows seed;
    seed.rows.push_back({{"numero_ssa", "202600900"}, {"descricao_ssa", "Existing"}});
    REQUIRE(writer.write(seed, 1, 0, false).rowsWritten == 1);

    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(databasePath.string().c_str(), &db) == SQLITE_OK);
    ssa::infra::sqlite::SqliteActivityAnalyticsProjection::attachSidecar(db);
    REQUIRE(sqlite3_exec(db, "CREATE TABLE analytics.activity_analytics_point(broken TEXT)",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, databasePath,
                                                              importColumns());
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

TEST_CASE("spreadsheet import normalizes real deviation formats into SQLite integers or null") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "source";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto workbook = sourceDirectory / "SSAs com Desvio.xlsx";
    writeWorkbook(workbook,
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                          inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao"),
                          inlineCell("E1", "Desvio")}) +
                      row(2, {inlineCell("A2", "202600136"), inlineCell("B2", "APV"),
                              inlineCell("C2", "Integer"), inlineCell("D2", "2026-07-14"),
                              inlineCell("E2", "2")}) +
                      row(3, {inlineCell("A3", "202600137"), inlineCell("B3", "APV"),
                              inlineCell("C3", "Decimal dot"), inlineCell("D3", "2026-07-14"),
                              inlineCell("E3", "2.0")}) +
                      row(4, {inlineCell("A4", "202600138"), inlineCell("B4", "APV"),
                              inlineCell("C4", "Decimal comma"), inlineCell("D4", "2026-07-14"),
                              inlineCell("E4", "2,0")}) +
                      row(5, {inlineCell("A5", "202600139"), inlineCell("B5", "APV"),
                              inlineCell("C5", "Deviation label"), inlineCell("D5", "2026-07-14"),
                              inlineCell("E5", "Desvio #4")}) +
                      row(6, {inlineCell("A6", "202600140"), inlineCell("B6", "APV"),
                              inlineCell("C6", "Deviation count"), inlineCell("D6", "2026-07-14"),
                              inlineCell("E6", "Desvios: 5")}) +
                      row(7, {inlineCell("A7", "202600141"), inlineCell("B7", "APV"),
                              inlineCell("C7", "No deviation"), inlineCell("D7", "2026-07-14"),
                              inlineCell("E7", "sem desvio")}) +
                      row(8, {inlineCell("A8", "202600142"), inlineCell("B8", "APV"),
                              inlineCell("C8", "Unknown optional deviation"),
                              inlineCell("D8", "2026-07-14"), inlineCell("E8", "N/A")}));

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    const auto result = port.importExternalFiles({.files = {workbook}});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT numero_desvios FROM ssa_table WHERE numero_ssa='202600136'") ==
            2);
    REQUIRE(scalarInt(db, "SELECT numero_desvios FROM ssa_table WHERE numero_ssa='202600137'") ==
            2);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600138' "
                          "AND numero_desvios IS NULL") == 1);
    // "Desvio #4" is the row label of the deviation report, not a count.
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600139' "
                          "AND numero_desvios IS NULL") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600140' "
                          "AND numero_desvios IS NULL") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600141' "
                          "AND numero_desvios IS NULL") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600142' "
                          "AND numero_desvios IS NULL") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE "
                          "typeof(numero_desvios) NOT IN ('integer', 'null')") == 0);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM pragma_foreign_key_check") == 0);
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("external import updates legacy deviation text and continues with the next file") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "external";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());

    ssa::infra::sqlite::SqliteSsaImportWriter seedWriter(sqliteWriterAccess(), dbPath,
                                                         importColumns());
    ssa::infra::importing::ResolvedSsaImportRows seed;
    seed.rows.push_back({{"numero_ssa", "202600146"},
                         {"descricao_ssa", "Legacy deviation"},
                         {"data_cadastro", "2026-07-14"},
                         {"numero_desvios", "1"}});
    REQUIRE(seedWriter.write(seed, 1, 0, false).rowsWritten == 1);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db,
                         "UPDATE ssa_table SET numero_desvios='Desvio #1' "
                         "WHERE numero_ssa='202600146'",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    const auto update = sourceDirectory / "legacy-update.xlsx";
    const auto addition = sourceDirectory / "next-file.xlsx";
    const auto headers = row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                                 inlineCell("C1", "Descricao da SSA"),
                                 inlineCell("D1", "Data de emissao"), inlineCell("E1", "Desvio")});
    writeWorkbook(update,
                  headers + row(2, {inlineCell("A2", "202600146"), inlineCell("B2", "APV"),
                                    inlineCell("C2", "Updated"), inlineCell("D2", "2026-07-14"),
                                    inlineCell("E2", "Desvio #2")}));
    writeWorkbook(addition,
                  headers + row(2, {inlineCell("A2", "202600147"), inlineCell("B2", "APV"),
                                    inlineCell("C2", "Added"), inlineCell("D2", "2026-07-14"),
                                    inlineCell("E2", "sem desvio")}));

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    const auto result = port.importExternalFiles({.files = {update, addition}});

    // Legacy "Desvio #1" text and the incoming "Desvio #2" label are row labels, not counts:
    // the update succeeds and leaves no count.
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600146' "
                          "AND numero_desvios IS NULL") == 1);
    REQUIRE(scalarText(db, "SELECT descricao_ssa FROM ssa_table WHERE numero_ssa='202600146'") ==
            "Updated");
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600147' "
                          "AND numero_desvios IS NULL") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 2);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("external import overwrites spreadsheet metadata with the original file timestamp") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "external";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto source = sourceDirectory / "SSA_13-07-2026_0130PM.xlsx";
    writeWorkbook(source,
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                          inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao"),
                          inlineCell("E1", "data_planilha")}) +
                      row(2, {inlineCell("A2", "202600501"), inlineCell("B2", "APV"),
                              inlineCell("C2", "Metadata"), inlineCell("D2", "2026-07-01"),
                              inlineCell("E2", "2026-07-13T13:20:00")}));
    setLocalModificationTime(source, 2026, 7, 13, 10, 15);
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.importExternalFiles({.files = {source}});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "SELECT arquivo_origem FROM ssa_table WHERE numero_ssa='202600501'") ==
            source.filename().string());
    REQUIRE(scalarText(db, "SELECT data_planilha FROM ssa_table WHERE numero_ssa='202600501'") ==
            "2026-07-13T13:30:00");
    REQUIRE(scalarText(db, "SELECT data_arquivo_origem FROM ssa_table "
                           "WHERE numero_ssa='202600501'") == "2026-07-13 13:30:00");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("import defers a source changed during capture and retries it next run") {
#ifdef _WIN32
    SKIP("Windows denies writers while the capture handle is open");
#else
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const int scenario = GENERATE(0, 1, 2);
    INFO("0=selected staging, 1=incremental capture, 2=full rescan capture: " << scenario);
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto source = (scenario == 0 ? root : inputDirectory) / "source.xlsx";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    ssa::infra::sqlite::SqliteSsaImportWriter::createEmpty(dbPath, importColumns());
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
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(
        inputDirectory, dbPath, importColumns(), true, synchronization);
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
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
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
TEST_CASE("import defers same-size writes through an already open Windows writer") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const bool selected = GENERATE(false, true);
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto source = (selected ? root : inputDirectory) / "source.xlsx";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    ssa::infra::sqlite::SqliteSsaImportWriter::createEmpty(dbPath, importColumns());
    writeWorkbook(source,
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao da SSA"),
                          inlineCell("C1", "Data de emissao")}) +
                      row(2, {inlineCell("A2", "202600502"), inlineCell("B2", "Changing"),
                              inlineCell("C2", "2026-07-01")}));
    const auto closeWriter = [](void* handle) { CloseHandle(handle); };
    std::unique_ptr<void, decltype(closeWriter)> writer(
        CreateFileW(source.c_str(), GENERIC_WRITE,
                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                    FILE_ATTRIBUTE_NORMAL, nullptr),
        closeWriter);
    REQUIRE(writer.get() != INVALID_HANDLE_VALUE);
    // Suppress write-time updates on this handle to exercise byte comparison alone.
    const FILETIME unchanged{MAXDWORD, MAXDWORD};
    REQUIRE(SetFileTime(writer.get(), nullptr, nullptr, &unchanged) != 0);
    std::error_code error;
    const auto before = ssa::infra::importing::inspectSourceFileIdentity(source, error);
    REQUIRE_FALSE(error);
    REQUIRE(before.has_value());
    std::size_t writes = 0;
    const auto overwrite = [&] {
        ++writes;
        DWORD written = 0;
        REQUIRE(WriteFile(writer.get(), "X", 1, &written, nullptr) != 0);
        REQUIRE(written == 1);
        REQUIRE(FlushFileBuffers(writer.get()) != 0);
        const auto after = ssa::infra::importing::inspectSourceFileIdentity(source, error);
        REQUIRE_FALSE(error);
        REQUIRE(after == before);
    };
    ssa::infra::importing::SpreadsheetImportWorkflowPort::SynchronizationSignals synchronization;
    if (selected) {
        synchronization.afterFirstChunkWritten = overwrite;
    } else {
        synchronization.afterFirstSourceChunkRead = overwrite;
    }
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(
        inputDirectory, dbPath, importColumns(), true, synchronization);
    const auto result = selected ? port.importExternalFiles({.files = {source}})
                                 : port.rescan({ssa::ports::RescanMode::Incremental});
    INFO(result.diagnostic);
    REQUIRE(writes == 1);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Rejected);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->files.front().reason == "source_changed_during_read");
    REQUIRE(result.diagnostic.find("copies_identical=false") != std::string::npos);
    for (const auto* field : {"before={", "after={", "size=", "mtime_seconds=", "identity="}) {
        REQUIRE(result.diagnostic.find(field) != std::string::npos);
    }
    REQUIRE(std::filesystem::exists(source));
    REQUIRE_FALSE(std::filesystem::exists(inputDirectory / "processadas" / "source.xlsx"));
    ssa::infra::sqlite::SqliteConnection verification(dbPath);
    REQUIRE(scalarInt(verification.handle(), "SELECT COUNT(*) FROM ssa_table") == 0);
}

TEST_CASE("import defers a workbook locked exclusively and imports it next run") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const int scenario = GENERATE(0, 1, 2);
    INFO("0=selected staging, 1=incremental capture, 2=full rescan capture: " << scenario);
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto source = (scenario == 0 ? root : inputDirectory) / "source.xlsx";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    ssa::infra::sqlite::SqliteSsaImportWriter::createEmpty(dbPath, importColumns());
    writeWorkbook(source,
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao da SSA"),
                          inlineCell("C1", "Data de emissao")}) +
                      row(2, {inlineCell("A2", "202600502"), inlineCell("B2", "Locked"),
                              inlineCell("C2", "2026-07-01")}));
    const auto mode =
        scenario == 2 ? ssa::ports::RescanMode::Full : ssa::ports::RescanMode::Incremental;
    const auto run = [&] {
        ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                                  importColumns());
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

TEST_CASE("import reads an unchanged workbook held open for writing by another process") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    // Excel keeps an open workbook with write access: the verified copy still reads it.
    const int scenario = GENERATE(0, 1);
    const bool selected = scenario != 0;
    INFO("0=rescan, 1=selected external: " << scenario);
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto source = (scenario == 1 ? root : inputDirectory) / "source.xlsx";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    ssa::infra::sqlite::SqliteSsaImportWriter::createEmpty(dbPath, importColumns());
    writeWorkbook(source,
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao da SSA"),
                          inlineCell("C1", "Data de emissao")}) +
                      row(2, {inlineCell("A2", "202600502"), inlineCell("B2", "In use"),
                              inlineCell("C2", "2026-07-01")}));
    const ssa::infra::sqlite::SqliteSsaImportWriter database(sqliteWriterAccess(), dbPath,
                                                             importColumns());
    const auto closeWriter = [](void* handle) { CloseHandle(handle); };
    std::unique_ptr<void, decltype(closeWriter)> writer(
        CreateFileW(source.c_str(), GENERIC_WRITE,
                    FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
                    FILE_ATTRIBUTE_NORMAL, nullptr),
        closeWriter);
    REQUIRE(writer.get() != INVALID_HANDLE_VALUE);
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = selected ? port.importExternalFiles({.files = {source}})
                                 : port.rescan({ssa::ports::RescanMode::Incremental});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.ok());
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->inserts == 1);
    ssa::infra::sqlite::SqliteConnection verification(dbPath);
    REQUIRE(scalarInt(verification.handle(), "SELECT COUNT(*) FROM ssa_table") == 1);
}
#endif
TEST_CASE("import uses the captured mtime when a workbook is replaced after discovery") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    // Processed files participate in a full rescan without root consolidation identity checks.
    const auto source = inputDirectory / "processadas" / "source.xlsx";
    const auto replacement = root / "replacement.xlsx";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(source.parent_path());
    std::filesystem::create_directories(dbPath.parent_path());
    ssa::infra::sqlite::SqliteSsaImportWriter::createEmpty(dbPath, importColumns());
    const auto rows = row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao da SSA"),
                              inlineCell("C1", "Data de emissao")}) +
                      row(2, {inlineCell("A2", "202600502"), inlineCell("B2", "Replacement"),
                              inlineCell("C2", "2026-07-01")});
    writeWorkbook(source, rows);
    writeWorkbook(replacement, rows);
    setLocalModificationTime(source, 2026, 7, 12, 9, 45);
    setLocalModificationTime(replacement, 2026, 7, 14, 13, 30);
    const auto created = QFileInfo{ssa::qt::toQString(replacement)}.birthTime();
    bool replaced = false;
    ssa::ports::RescanRequest request{ssa::ports::RescanMode::Full};
    request.progress = [&](const auto& update) {
        if (update.stage == ssa::ports::WorkflowProgressStage::ProcessingFile && !replaced) {
            std::filesystem::rename(source, root / "discovered.xlsx");
            std::filesystem::rename(replacement, source);
            replaced = true;
        }
    };
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns(), false);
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
    REQUIRE(captured.sourceCreatedTimestamp ==
            (created.isValid() ? created.toLocalTime().toString("yyyy-MM-dd HH:mm:ss").toStdString()
                               : std::string{}));
}

TEST_CASE("rescan materializes the derivadas sheets after the commit as the Python import") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    ssa::infra::sqlite::SqliteSsaImportWriter::createEmpty(dbPath, importColumns());
    writeWorkbook(inputDirectory / "Consulta SSA.xlsx",
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao da SSA"),
                          inlineCell("C1", "Data de emissao")}) +
                      row(2, {inlineCell("A2", "202600601"), inlineCell("B2", "Parent"),
                              inlineCell("C2", "2026-07-01")}) +
                      row(3, {inlineCell("A3", "202600602"), inlineCell("B3", "Child"),
                              inlineCell("C3", "2026-07-02")}));
    writeWorkbook(inputDirectory / "SSAs Derivadas e Relacionadas_01-07-2026.xlsx",
                  row(1, {inlineCell("A1", "SSAs Derivadas e Relacionadas")}) +
                      row(2, {inlineCell("A2", "N\xC3\xBAmero da SSA"),
                              inlineCell("B2", "Rela\xC3\xA7\xC3\xA3o"),
                              inlineCell("C2", "N\xC3\xBAmero da SSA")}) +
                      row(3, {inlineCell("A3", "202600602"), inlineCell("B3", "Derivada da"),
                              inlineCell("C3", "202600601")}));
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns(), false);

    const auto result = port.rescan({ssa::ports::RescanMode::Full});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.ok());
    ssa::infra::sqlite::SqliteConnection verification(dbPath);
    REQUIRE(scalarText(verification.handle(), "SELECT COALESCE(derivada_de, '') FROM ssa_table "
                                              "WHERE numero_ssa = '202600602'")
                .empty());
    REQUIRE(scalarText(verification.handle(),
                       "SELECT parent_ssa || '>' || child_ssa || ':' || source_flags || ':' || "
                       "relation_raw_label FROM ssa_derivada_matrix WHERE active = 1") ==
            "202600601>202600602:2:Derivada da");
    REQUIRE(scalarText(verification.handle(),
                       "SELECT managed_sources || ':' || status || ':' || sheet_edges "
                       "FROM ssa_derivada_sync_run") == "db_field,sheet_derivadas:ok:1");
}

TEST_CASE("derivadas reports accepted files and keeps sheets in place on first and repeat runs") {
    const auto mode = GENERATE(0, 1, 2);
    const auto onlySheets = mode == 2 ? false : GENERATE(false, true);
    CAPTURE(mode, onlySheets);
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto input = root / "docs_entrada";
    const auto external = root / "external";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(input / "processadas" / "nosurvivor");
    std::filesystem::create_directories(external);
    std::filesystem::create_directories(dbPath.parent_path());
    ssa::infra::sqlite::SqliteSsaImportWriter::createEmpty(dbPath, importColumns());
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
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(input, dbPath, importColumns());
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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto input = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(input);
    std::filesystem::create_directories(dbPath.parent_path());
    ssa::infra::sqlite::SqliteSsaImportWriter::createEmpty(dbPath, importColumns());
    const auto source = input / "SSAs Derivadas e Relacionadas_bad.xlsx";
    writeWorkbook(source, row(1, {inlineCell("A1", "other"), inlineCell("B1", "value")}) +
                              row(2, {inlineCell("A2", "a"), inlineCell("B2", "b")}));
    const auto regular = input / "Consulta SSA.xlsx";
    writeWorkbook(regular,
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao da SSA"),
                          inlineCell("C1", "Data de emissao")}) +
                      row(2, {inlineCell("A2", "202600601"), inlineCell("B2", "Parent"),
                              inlineCell("C2", "2026-07-01")}));
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(input, dbPath, importColumns());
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

TEST_CASE("full rescan does not publish when the derivadas sync fails") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    ssa::infra::sqlite::SqliteSsaImportWriter::createEmpty(dbPath, importColumns());
    writeWorkbook(inputDirectory / "Consulta SSA.xlsx",
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao da SSA"),
                          inlineCell("C1", "Data de emissao")}) +
                      row(2, {inlineCell("A2", "202600951"), inlineCell("B2", "Item"),
                              inlineCell("C2", "2026-07-01")}));
    // A derivadas sheet without parent/child columns makes the sync refuse to write.
    writeWorkbook(inputDirectory / "SSAs Derivadas e Relacionadas_01-07-2026.xlsx",
                  row(1, {inlineCell("A1", "other"), inlineCell("B1", "value")}) +
                      row(2, {inlineCell("A2", "a"), inlineCell("B2", "b")}));
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns(), false);

    const auto result = port.rescan({ssa::ports::RescanMode::Full});

    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(result.diagnostic.find("derivadas_sync_failed") != std::string::npos);
    ssa::infra::sqlite::SqliteConnection verification(dbPath);
    REQUIRE(scalarText(verification.handle(), "SELECT COUNT(*) FROM ssa_table") == "0");
}

TEST_CASE("an invalid derivada_de drops only that edge as the Python import") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    ssa::infra::sqlite::SqliteSsaImportWriter::createEmpty(dbPath, importColumns());
    const auto ssaRow = [](const int number, const std::string& ssa, const std::string& parent) {
        const auto n = std::to_string(number);
        const auto a = "A" + n;
        const auto b = "B" + n;
        const auto c = "C" + n;
        const auto d = "D" + n;
        return row(number, {inlineCell(a.c_str(), ssa), inlineCell(b.c_str(), "Item " + ssa),
                            inlineCell(c.c_str(), "2026-07-01"), inlineCell(d.c_str(), parent)});
    };
    writeWorkbook(inputDirectory / "Consulta SSA.xlsx",
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao da SSA"),
                          inlineCell("C1", "Data de emissao"), inlineCell("D1", "Derivada de")}) +
                      ssaRow(2, "202600901", "") + ssaRow(3, "202600902", "202600901") +
                      ssaRow(4, "202600903", "ABC") + ssaRow(5, "202600904", "197912345"));
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns(), false);

    const auto result = port.rescan({ssa::ports::RescanMode::Full});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.ok());
    ssa::infra::sqlite::SqliteConnection verification(dbPath);
    REQUIRE(scalarText(verification.handle(),
                       "SELECT group_concat(numero_ssa || ':' || COALESCE(derivada_de, '-'), ';') "
                       "FROM (SELECT * FROM ssa_table ORDER BY numero_ssa)") ==
            "202600901:-;202600902:202600901;202600903:-;202600904:-");
    REQUIRE(scalarText(verification.handle(),
                       "SELECT group_concat(parent_ssa || '>' || child_ssa) "
                       "FROM ssa_derivada_matrix WHERE active = 1") == "202600901>202600902");
}

TEST_CASE("mixed external import writes one derivadas sync run as the Python round") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto external = root / "external";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(external);
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    ssa::infra::sqlite::SqliteSsaImportWriter::createEmpty(dbPath, importColumns());
    const auto regular = external / "Consulta SSA.xlsx";
    const auto sheet = external / "SSAs Derivadas e Relacionadas_01-07-2026.xlsx";
    writeWorkbook(regular,
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao da SSA"),
                          inlineCell("C1", "Data de emissao")}) +
                      row(2, {inlineCell("A2", "202600701"), inlineCell("B2", "Parent"),
                              inlineCell("C2", "2026-07-01")}));
    writeWorkbook(sheet,
                  row(1, {inlineCell("A1", "parent_ssa"), inlineCell("B1", "child_ssa")}) +
                      row(2, {inlineCell("A2", "202600701"), inlineCell("B2", "202600702")}));
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns(), false);

    const auto result = port.importExternalFiles({{regular, sheet}});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.ok());
    ssa::infra::sqlite::SqliteConnection verification(dbPath);
    REQUIRE(scalarText(verification.handle(),
                       "SELECT COUNT(*) || ':' || MAX(managed_sources) || ':' || MAX(sheet_edges) "
                       "FROM ssa_derivada_sync_run") == "1:db_field,sheet_derivadas:1");
    REQUIRE(scalarText(verification.handle(),
                       "SELECT parent_ssa || '>' || child_ssa FROM ssa_derivada_source "
                       "WHERE source_name = 'sheet_derivadas'") == "202600701>202600702");
}

TEST_CASE("incremental rescan without files runs the DB-only derivadas sync after a failed run") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    ssa::infra::sqlite::SqliteSsaImportWriter::createEmpty(dbPath, importColumns());
    writeWorkbook(inputDirectory / "Consulta SSA.xlsx",
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao da SSA"),
                          inlineCell("C1", "Data de emissao")}) +
                      row(2, {inlineCell("A2", "202600801"), inlineCell("B2", "Parent"),
                              inlineCell("C2", "2026-07-01")}));
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns(), false);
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

TEST_CASE("external import falls back to the original source modification time") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "external";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto source = sourceDirectory / "sem-data-no-nome.xlsx";
    writeWorkbook(source, row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                                  inlineCell("C1", "Descricao da SSA"),
                                  inlineCell("D1", "Data de emissao")}) +
                              row(2, {inlineCell("A2", "202600502"), inlineCell("B2", "APV"),
                                      inlineCell("C2", "Mtime"), inlineCell("D2", "2026-07-01")}));
    setLocalModificationTime(source, 2026, 7, 12, 9, 45);
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.importExternalFiles({.files = {source}});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "SELECT arquivo_origem FROM ssa_table WHERE numero_ssa='202600502'") ==
            source.filename().string());
    REQUIRE(scalarText(db, "SELECT data_arquivo_origem FROM ssa_table "
                           "WHERE numero_ssa='202600502'") == "2026-07-12 09:45:00");
    REQUIRE(scalarText(db, "SELECT COALESCE(data_planilha, '') FROM ssa_table "
                           "WHERE numero_ssa='202600502'") == "2026-07-12T09:45:00");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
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

TEST_CASE("import report counts the database SSAs before and after the run") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto pair = writeDailyWorkbooks(tempDir, "");
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(
        pair.root / "docs_entrada", pair.root / "data" / "ssas.db", importColumns());

    // No database yet: it held zero SSAs.
    const auto first = port.importExternalFiles({.files = {pair.older}});
    REQUIRE(first.importSummary);
    CHECK(first.importSummary->databaseSsasBefore == std::optional<std::size_t>{0});
    CHECK(first.importSummary->databaseSsasAfter == std::optional<std::size_t>{3});

    // A full rescan replaces the database file; "after" reads the published one.
    const auto rescan = port.rescan({ssa::ports::RescanMode::Full});
    INFO(rescan.diagnostic);
    REQUIRE(rescan.importSummary);
    CHECK(rescan.importSummary->databaseSsasBefore == std::optional<std::size_t>{3});
    CHECK(rescan.importSummary->databaseSsasAfter == std::optional<std::size_t>{3});

    // An incremental rescan that brings one new SSA: 3 before, 4 after.
    writeWorkbook(
        pair.root / "docs_entrada" / "SSA_21-10-2026_0900AM.xlsx",
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600604"), inlineCell("B2", "APV"),
                    inlineCell("C2", "Fourth"), inlineCell("D2", "2026-10-02")}));
    const auto incremental = port.rescan({ssa::ports::RescanMode::Incremental});
    INFO(incremental.message);
    INFO(incremental.diagnostic);
    REQUIRE(incremental.importSummary);
    CHECK(incremental.importSummary->inserts == 1);
    CHECK(incremental.importSummary->databaseSsasBefore == std::optional<std::size_t>{3});
    CHECK(incremental.importSummary->databaseSsasAfter == std::optional<std::size_t>{4});
}

TEST_CASE("import report does not wait to count SSAs in a locked database") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto pair = writeDailyWorkbooks(tempDir, "");
    const auto dbPath = pair.root / "data" / "ssas.db";
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(pair.root / "docs_entrada", dbPath,
                                                              importColumns());
    REQUIRE(port.importExternalFiles({.files = {pair.older}}).ok());

    // A rollback-journal EXCLUSIVE lock blocks readers too, so the count cannot run.
    ssa::infra::sqlite::SqliteConnection blocker(dbPath,
                                                 ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
    REQUIRE(sqlite3_exec(blocker.handle(), "PRAGMA journal_mode=DELETE", nullptr, nullptr,
                         nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_exec(blocker.handle(), "BEGIN EXCLUSIVE", nullptr, nullptr, nullptr) ==
            SQLITE_OK);
    ssa::ports::ImportExternalFilesRequest request{.files = {pair.newer}};
    request.execution.sqliteBusyWait = std::chrono::milliseconds{0};
    const auto started = std::chrono::steady_clock::now();
    const auto result = port.importExternalFiles(request);
    const auto elapsed = std::chrono::steady_clock::now() - started;
    REQUIRE(sqlite3_exec(blocker.handle(), "ROLLBACK", nullptr, nullptr, nullptr) == SQLITE_OK);

    INFO(result.message);
    CHECK(elapsed < std::chrono::seconds{2});
    REQUIRE(result.importSummary);
    CHECK_FALSE(result.importSummary->databaseSsasBefore.has_value());
    CHECK_FALSE(result.importSummary->databaseSsasAfter.has_value());
}

TEST_CASE("full rescan reports changes against the database it replaces") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto pair = writeDailyWorkbooks(tempDir, "Second edited");
    const auto inputDirectory = pair.root / "docs_entrada";
    const auto dbPath = pair.root / "data" / "ssas.db";
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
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
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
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
    // Owner decision P99 (2026-11-08) replaces the P43 contract, where this unreadable file
    // failed the rescan and reverted the valid ones.
    const auto mode = GENERATE(ssa::ports::RescanMode::Full, ssa::ports::RescanMode::Incremental);
    const auto damage =
        GENERATE(as<std::string>{}, "not_zip", "empty", "truncated_zip", "no_workbook_part",
                 "broken_workbook_xml", "broken_sheet_xml", "broken_shared_strings",
                 "bad_shared_string_index", "missing_sheet_part");
    // processadas is read only by the full rescan, where one damaged old copy used to block it.
    const bool inProcessed = GENERATE(false, true);
    if (inProcessed && mode == ssa::ports::RescanMode::Incremental) {
        return;
    }
    INFO(damage);
    INFO(inProcessed);
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "ssas.db";
    std::filesystem::create_directories(inputDirectory / "processadas");
    ssa::infra::sqlite::SqliteSsaImportWriter::createEmpty(dbPath, importColumns());
    const auto header =
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao da SSA"),
                inlineCell("C1", "Data de emissao")});
    for (int index = 0; index < 2; ++index) {
        writeWorkbook(inputDirectory / ("a-valid-" + std::to_string(index) + ".xlsx"),
                      header +
                          row(2, {inlineCell("A2", std::to_string(202690200 + index)),
                                  inlineCell("B2", "Valid SSA"), inlineCell("C2", "2026-10-01")}));
    }
    const auto damaged =
        (inProcessed ? inputDirectory / "processadas" : inputDirectory) / "z-damaged.xlsx";
    const std::string contentTypes = R"(<?xml version="1.0" encoding="UTF-8"?>
<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">
<Default Extension="xml" ContentType="application/xml"/></Types>)";
    const std::string workbookXml = R"(<?xml version="1.0" encoding="UTF-8"?>
<workbook xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"
xmlns:r="http://schemas.openxmlformats.org/officeDocument/2006/relationships">
<sheets><sheet name="Consulta SSA" sheetId="1" r:id="rId1"/></sheets></workbook>)";
    const std::string relationships = R"(<?xml version="1.0" encoding="UTF-8"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">
<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet" Target="worksheets/sheet1.xml"/>
</Relationships>)";
    const std::string sheetStart = R"(<?xml version="1.0" encoding="UTF-8"?>
<worksheet xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main"><sheetData>)";
    const auto writeParts = [&](const std::vector<std::pair<const char*, std::string>>& parts) {
        mz_zip_archive zip{};
        const auto utf8Path = ssa::qt::toUtf8(damaged);
        REQUIRE(mz_zip_writer_init_file(&zip, utf8Path.c_str(), 0) != 0);
        for (const auto& [name, content] : parts) {
            addZipEntry(zip, name, content);
        }
        REQUIRE(mz_zip_writer_finalize_archive(&zip) != 0);
        REQUIRE(mz_zip_writer_end(&zip) != 0);
    };
    const auto sharedStringCell = [](const char* index) {
        return std::string{R"(<row r="1"><c r="A1" t="s"><v>)"} + index + "</v></c></row>";
    };
    if (damage == "not_zip") {
        std::ofstream{damaged, std::ios::binary} << "not an XLSX package";
    } else if (damage == "empty") {
        std::ofstream{damaged, std::ios::binary}.close();
    } else if (damage == "truncated_zip") {
        writeWorkbook(damaged, header);
        std::filesystem::resize_file(damaged, std::filesystem::file_size(damaged) / 2);
    } else if (damage == "no_workbook_part") {
        writeParts(
            {{"[Content_Types].xml", contentTypes},
             {"xl/worksheets/sheet1.xml", sheetStart + header + "</sheetData></worksheet>"}});
    } else if (damage == "broken_workbook_xml") {
        writeParts(
            {{"[Content_Types].xml", contentTypes},
             {"xl/workbook.xml", "<workbook><sheets><sheet name=\"Consulta"},
             {"xl/_rels/workbook.xml.rels", relationships},
             {"xl/worksheets/sheet1.xml", sheetStart + header + "</sheetData></worksheet>"}});
    } else if (damage == "broken_sheet_xml") {
        writeParts({{"[Content_Types].xml", contentTypes},
                    {"xl/workbook.xml", workbookXml},
                    {"xl/_rels/workbook.xml.rels", relationships},
                    {"xl/worksheets/sheet1.xml",
                     sheetStart + R"(<row r="1"><c r="A1" t="inlineStr"><is><t>Numero SSA)"}});
    } else if (damage == "broken_shared_strings") {
        writeWorkbook(damaged, sharedStringCell("0"), 0, "<sst><si><t>Numero SSA");
    } else if (damage == "bad_shared_string_index") {
        writeWorkbook(damaged, sharedStringCell("7"), 0,
                      R"(<sst xmlns="http://schemas.openxmlformats.org/spreadsheetml/2006/main">)"
                      "<si><t>Numero SSA</t></si></sst>");
    } else {
        writeParts({{"[Content_Types].xml", contentTypes},
                    {"xl/workbook.xml", workbookXml},
                    {"xl/_rels/workbook.xml.rels", relationships}});
    }
    std::string original;
    {
        std::ifstream input(damaged, std::ios::binary);
        original.assign(std::istreambuf_iterator<char>{input}, {});
    }
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.rescan({mode});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.ok());
    REQUIRE(result.warning);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->files.size() == 3);
    for (const auto& file : result.importSummary->files) {
        INFO(file.source);
        if (file.source == "z-damaged.xlsx") {
            CHECK(file.status == ssa::ports::ImportFileStatus::Ignored);
            CHECK(file.reason == "damaged_workbook");
            CHECK_FALSE(file.detail.empty());
            CHECK(file.inserts + file.updates + file.verified + file.unchangedRows == 0);
        } else {
            CHECK(file.status == ssa::ports::ImportFileStatus::Applied);
        }
    }
    CHECK(result.importSummary->ignored == 1);
    CHECK(result.importSummary->failed == 0);
    CHECK(result.importSummary->rejected == 0);
    // Kept where it was, byte for byte; one from the input folder never reaches processadas.
    REQUIRE(std::filesystem::exists(damaged));
    std::ifstream kept(damaged, std::ios::binary);
    CHECK(std::string{std::istreambuf_iterator<char>{kept}, {}} == original);
    CHECK(std::filesystem::exists(inputDirectory / "processadas" / "z-damaged.xlsx") ==
          inProcessed);
    ssa::infra::sqlite::SqliteConnection verification(dbPath);
    CHECK(scalarInt(verification.handle(), "SELECT COUNT(*) FROM ssa_table") == 2);
}

TEST_CASE("P99 external import still reports a damaged workbook as failed") {
    // The P99 decision is about the rescan; an explicit pick keeps reporting the failure.
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto damaged = root / "damaged.xlsx";
    std::ofstream{damaged, std::ios::binary} << "not an XLSX package";
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(
        root / "docs_entrada", root / "data" / "ssas.db", importColumns());

    const auto result = port.importExternalFiles({.files = {damaged}});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->files.front().status == ssa::ports::ImportFileStatus::Failed);
    REQUIRE(result.importSummary->files.front().reason == "operation_failed");
}

TEST_CASE("external import counts metadata-only changes as verified rows") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto pair = writeDailyWorkbooks(tempDir);
    const auto dbPath = pair.root / "data" / "ssas.db";
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(pair.root / "docs_entrada", dbPath,
                                                              importColumns());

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

    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, ("SELECT COUNT(*) FROM ssa_table WHERE arquivo_origem='" +
                           pair.newer.filename().string() + "'")
                              .c_str()) == 3);
    REQUIRE(scalarText(db, "SELECT data_arquivo_origem FROM ssa_table "
                           "WHERE numero_ssa='202600601'") == "2026-10-20 11:31:00");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("external import keeps a business change counted as updated beside verified rows") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto pair = writeDailyWorkbooks(tempDir, "Second revised");
    const auto dbPath = pair.root / "data" / "ssas.db";
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(pair.root / "docs_entrada", dbPath,
                                                              importColumns());

    REQUIRE(port.importExternalFiles({.files = {pair.older}}).status ==
            ssa::ports::WorkflowStatus::Succeeded);
    const auto second = port.importExternalFiles({.files = {pair.newer}});
    INFO(second.message);
    REQUIRE(second.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(second.importSummary->updates == 1);
    REQUIRE(second.importSummary->verified == 2);
    REQUIRE(second.importSummary->files.front().updates == 1);
    REQUIRE(second.importSummary->files.front().verified == 2);
    REQUIRE(second.message.find(" updated=1 verified=2 ") != std::string::npos);

    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "SELECT descricao_ssa FROM ssa_table WHERE numero_ssa='202600602'") ==
            "Second revised");
    REQUIRE(scalarInt(db, ("SELECT COUNT(*) FROM ssa_table WHERE arquivo_origem='" +
                           pair.newer.filename().string() + "'")
                              .c_str()) == 3);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("spreadsheet mapper uses file modification time for both source dates") {
    ssa::infra::importing::SpreadsheetTable table;
    table.sourcePath = "metadata.xlsx";
    table.originalFilename = "metadata.xlsx";
    table.sourceModifiedTimestamp = "2026-07-12 09:45:00";
    table.rows = {{"Numero SSA", "Situacao", "Descricao da SSA", "Data de emissao"},
                  {"202600506", "APV", "Metadata", "2026-07-01"}};

    const auto result = ssa::infra::importing::SsaSpreadsheetMapper::map(table);

    REQUIRE(result.rows.size() == 1);
    REQUIRE(ssa::infra::importing::rowValue(result.rows.front(), "data_planilha") ==
            "2026-07-12T09:45:00");
    REQUIRE(ssa::infra::importing::rowValue(result.rows.front(), "data_arquivo_origem") ==
            "2026-07-12 09:45:00");
}

TEST_CASE("external imports compare source times within the same day") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "external";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto older = sourceDirectory / "SSA_14-07-2026_0130PM.xlsx";
    const auto newer = sourceDirectory / "SSA_14-07-2026_0145PM.xlsx";
    const auto workbookRows = [](const std::string& description, const std::string& status) {
        return row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                       inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
               row(2, {inlineCell("A2", "202600507"), inlineCell("B2", status),
                       inlineCell("C2", description), inlineCell("D2", "2026-07-01")});
    };
    writeWorkbook(older, workbookRows("Older", "APV"));
    writeWorkbook(newer, workbookRows("Newer", "STE"));
    setLocalModificationTime(older, 2026, 7, 14, 13, 30);
    setLocalModificationTime(newer, 2026, 7, 14, 13, 45);
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    REQUIRE(port.importExternalFiles({.files = {older}}).status ==
            ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(port.importExternalFiles({.files = {newer}}).status ==
            ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(port.importExternalFiles({.files = {older}}).status ==
            ssa::ports::WorkflowStatus::NoChanges);

    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "SELECT descricao_ssa FROM ssa_table WHERE numero_ssa='202600507'") ==
            "Newer");
    REQUIRE(scalarText(db, "SELECT situacao FROM ssa_table WHERE numero_ssa='202600507'") == "STE");
    REQUIRE(scalarText(db, "SELECT COALESCE(data_planilha, '') FROM ssa_table "
                           "WHERE numero_ssa='202600507'") == "2026-07-14T13:45:00");
    REQUIRE(scalarText(db, "SELECT data_arquivo_origem FROM ssa_table "
                           "WHERE numero_ssa='202600507'") == "2026-07-14 13:45:00");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("input staging keeps filename and local modification time separate") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto sourceDirectory = root / "source";
    std::filesystem::create_directories(sourceDirectory);
    std::vector<std::string> cases{"SSA_14-07-2026_0343PM.xlsx", "SSA_2026_07_14T3.43.xlsx"};
#ifndef _WIN32
    cases.push_back("SSA_14-07-2026 3:43 PM.xlsx");
#endif
    for (const auto& filename : cases) {
        const auto source = sourceDirectory / filename;
        createSparseFile(source, 1);
        setLocalModificationTime(source, 2000, 7, 2, 3, 4);
        const auto staged =
            ssa::infra::importing::ImportFileStager{inputDirectory}.stageExternalFiles({source});
        REQUIRE(staged.files.size() == 1);
        REQUIRE(staged.files.front().originalFilename == filename);
        REQUIRE(staged.files.front().sourceModifiedTimestamp == "2000-07-02 03:04:00");
        const auto created = QFileInfo{ssa::qt::toQString(source)}.birthTime();
        REQUIRE(staged.files.front().sourceCreatedTimestamp ==
                (created.isValid()
                     ? created.toLocalTime().toString("yyyy-MM-dd HH:mm:ss").toStdString()
                     : std::string{}));
#ifdef __APPLE__
        REQUIRE_FALSE(staged.files.front().sourceCreatedTimestamp.empty());
#endif
    }

    const auto unsupported = sourceDirectory / "SSA_2026-07-14.xlsx";
    createSparseFile(unsupported, 1);
    setLocalModificationTime(unsupported, 2000, 7, 2, 3, 4);
    const auto staged =
        ssa::infra::importing::ImportFileStager{inputDirectory}.stageExternalFiles({unsupported});
    REQUIRE(staged.files.size() == 1);
    REQUIRE(staged.files.front().sourceModifiedTimestamp == "2000-07-02 03:04:00");
}

TEST_CASE("spreadsheet mapper carries optional source creation time") {
    ssa::infra::importing::SpreadsheetTable table;
    table.sourcePath = "created-time.xlsx";
    table.originalFilename = "created-time.xlsx";
    table.sourceCreatedTimestamp = "2026-07-14 13:45:00";
    table.rows = {{"Numero SSA", "Descricao da SSA", "Data de emissao"},
                  {"202600506", "Creation metadata", "2026-07-14 12:00:00"}};

    const auto result = ssa::infra::importing::SsaSpreadsheetMapper::map(table);

    REQUIRE(result.rows.size() == 1);
    REQUIRE(ssa::infra::importing::rowValue(result.rows.front(), "data_criacao_arquivo") ==
            "2026-07-14 13:45:00");
}

TEST_CASE("spreadsheet mapper accepts the real cadastro timestamp format") {
    ssa::infra::importing::SpreadsheetTable table;
    table.sourcePath = "real-date.xlsx";
    table.rows = {{"Numero SSA", "Situacao", "Descricao da SSA", "Data de emissao"},
                  {"202600505", "APV", "Real timestamp", "21/10/2025 11:10:36"}};

    const auto result = ssa::infra::importing::SsaSpreadsheetMapper::map(table);

    REQUIRE(result.mappingStatus == ssa::infra::importing::SpreadsheetMappingStatus::Mapped);
    REQUIRE(result.rows.size() == 1);
    REQUIRE(ssa::infra::importing::rowValue(result.rows.front(), "data_cadastro") ==
            "2025-10-21 11:10:36");
}

TEST_CASE("spreadsheet mapper prefers emission timestamp over issue timestamp") {
    ssa::infra::importing::SpreadsheetTable table;
    table.sourcePath = "emission-priority.xlsx";
    table.rows = {
        {"Numero SSA", "Descricao da SSA", "emission_datetime", "issue_datetime", "Situacao"},
        {"202600508", "Emission priority", "2026-07-15 10:00:00", "2026-07-01 10:00:00", "APV"},
        {"202600509", "Issue fallback", "", "02/07/2026 10:00:00.123", "APV"}};

    const auto result = ssa::infra::importing::SsaSpreadsheetMapper::map(table);

    REQUIRE(result.mappingStatus == ssa::infra::importing::SpreadsheetMappingStatus::Mapped);
    REQUIRE(result.rows.size() == 2);
    REQUIRE(ssa::infra::importing::rowValue(result.rows.front(), "data_cadastro") ==
            "2026-07-15 10:00:00");
    REQUIRE_FALSE(result.rows.back().contains("data_cadastro"));
}

TEST_CASE("spreadsheet mapper rejects exceptional rows without the date column") {
    ssa::infra::importing::SpreadsheetTable table;
    table.sourcePath = "week-only.xlsx";
    table.rows = {{"Numero SSA", "Descricao da SSA", "Situacao", "Year Week"},
                  {"202600507", "Week only", "ASE", "202631"}};

    const auto result = ssa::infra::importing::SsaSpreadsheetMapper::map(table);

    REQUIRE(result.mappingStatus ==
            ssa::infra::importing::SpreadsheetMappingStatus::RequiredColumnsMissing);
    REQUIRE(result.rows.empty());
}

TEST_CASE("external import rejects a workbook without the required date column") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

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
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM sqlite_master WHERE type='table' AND "
                          "name='ssa_table'") == 0);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("SSA duplicate resolution is temporal and independent of input order") {
    const ssa::infra::importing::SsaImportRow older{{"numero_ssa", "202600504"},
                                                    {"situacao", "APV"},
                                                    {"descricao_ssa", "Older"},
                                                    {"data_arquivo_origem", "2026-07-13 09:00:00"}};
    const ssa::infra::importing::SsaImportRow newer{{"numero_ssa", "202600504"},
                                                    {"situacao", "STE"},
                                                    {"descricao_ssa", "Newer"},
                                                    {"data_arquivo_origem", "2026-07-13 14:30:00"}};
    const auto resolve = [](const ssa::infra::importing::SsaImportRow& first,
                            const ssa::infra::importing::SsaImportRow& second) {
        ssa::infra::importing::SsaImportBatch firstBatch;
        firstBatch.rows = {first};
        ssa::infra::importing::SsaImportBatch secondBatch;
        secondBatch.rows = {second};
        return ssa::infra::importing::SsaImportConflictResolver{}
            .resolveBySsaNumberKeepingUnkeyedRows({firstBatch, secondBatch});
    };

    const auto oldThenNew = resolve(older, newer);
    const auto newThenOld = resolve(newer, older);

    REQUIRE(oldThenNew.rows.size() == 1);
    REQUIRE(newThenOld.rows.size() == 1);
    REQUIRE(oldThenNew.duplicateRows == 1);
    REQUIRE(newThenOld.duplicateRows == 1);
    REQUIRE(ssa::infra::importing::rowValue(oldThenNew.rows.front(), "situacao") == "STE");
    REQUIRE(ssa::infra::importing::rowValue(newThenOld.rows.front(), "situacao") == "STE");
    REQUIRE(ssa::infra::importing::rowValue(oldThenNew.rows.front(), "descricao_ssa") == "Newer");
    REQUIRE(oldThenNew.rows == newThenOld.rows);

    const auto equalDuplicate = resolve(newer, newer);
    REQUIRE(equalDuplicate.rows == std::vector<ssa::infra::importing::SsaImportRow>{newer});
    REQUIRE(equalDuplicate.duplicateRows == 1);
}

TEST_CASE("SSA duplicate resolution rejects conflicting values at the same snapshot") {
    const ssa::infra::importing::SsaImportRow first{{"numero_ssa", "202600508"},
                                                    {"descricao_ssa", "First"},
                                                    {"situacao", "APV"},
                                                    {"data_planilha", "2026-07-14T13:45:00"}};
    const ssa::infra::importing::SsaImportRow second{{"numero_ssa", "202600508"},
                                                     {"descricao_ssa", "Second"},
                                                     {"situacao", "APV"},
                                                     {"data_planilha", "2026-07-14T13:45:00"}};
    const auto resolve = [](const ssa::infra::importing::SsaImportRow& left,
                            const ssa::infra::importing::SsaImportRow& right) {
        ssa::infra::importing::SsaImportBatch batch;
        batch.rows = {left, right};
        return ssa::infra::importing::SsaImportConflictResolver{}
            .resolveBySsaNumberKeepingUnkeyedRows({batch});
    };

    const auto firstThenSecond = resolve(first, second);
    const auto secondThenFirst = resolve(second, first);

    // Resolved by content in either order: equal field count, larger serialization wins.
    REQUIRE(firstThenSecond.conflictRows == 0);
    REQUIRE(secondThenFirst.conflictRows == 0);
    REQUIRE(firstThenSecond.rows.size() == 1);
    REQUIRE(secondThenFirst.rows.size() == 1);
    REQUIRE(firstThenSecond.rows.front().at("descricao_ssa") == "Second");
    REQUIRE(secondThenFirst.rows.front().at("descricao_ssa") == "Second");
}

TEST_CASE("external import resolves an SSA repeated in one workbook by content") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "external";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto source = sourceDirectory / "SSA_14-07-2026_0145PM.xlsx";
    writeWorkbook(
        source,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600509"), inlineCell("B2", "APV"),
                    inlineCell("C2", "SECRET_FIRST"), inlineCell("D2", "2026-07-01")}) +
            row(3, {inlineCell("A3", "202600509"), inlineCell("B3", "APV"),
                    inlineCell("C3", "SECRET_SECOND"), inlineCell("D3", "2026-07-01")}));
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.importExternalFiles({.files = {source}});

    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(result.message.find("duplicate_conflict") == std::string::npos);
    REQUIRE(result.message.find("conflicts=0") != std::string::npos);
    REQUIRE(result.message.find("SECRET_") == std::string::npos);
    REQUIRE(result.diagnostic.find("SECRET_") == std::string::npos);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->accepted == 1);
    REQUIRE(result.importSummary->inserts == 1);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 1);
    REQUIRE(scalarText(db, "SELECT descricao_ssa FROM ssa_table WHERE numero_ssa='202600509'") ==
            "SECRET_SECOND");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("external import keeps a malformed related SSA as text as the Python import") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.importExternalFiles({.files = {source}});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    ssa::infra::sqlite::SqliteConnection verification(dbPath);
    REQUIRE(scalarText(verification.handle(), "SELECT numero_ssa_relacionada_1 FROM ssa_table "
                                              "WHERE numero_ssa = '202600719'") == "INVALID-REF");
}

TEST_CASE("full rescan removes the working copy a killed rescan left next to the database") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = ssa::qt::toFileSystemPath(tempDir.path());
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    ssa::infra::sqlite::SqliteSsaImportWriter::createEmpty(dbPath, importColumns());
    writeWorkbook(
        inputDirectory / "source.xlsx",
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600801"), inlineCell("B2", "APV"), inlineCell("C2", "Row"),
                    inlineCell("D2", "2026-07-01")}));
    const auto abandoned = dbPath.parent_path() / ".ssa-rescan-ssas.db-AbC123";
    const auto otherDatabase = dbPath.parent_path() / ".ssa-rescan-other.db-XyZ789";
    std::filesystem::create_directories(abandoned);
    std::filesystem::create_directories(otherDatabase);
    std::ofstream{abandoned / "ssas.db"} << "half copy";
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Full});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.ok());
    REQUIRE_FALSE(std::filesystem::exists(abandoned));
    REQUIRE(std::filesystem::exists(otherDatabase));
    for (const auto& entry : std::filesystem::directory_iterator(dbPath.parent_path())) {
        INFO(entry.path().filename().string());
        REQUIRE_FALSE(entry.path().filename().string().starts_with(".ssa-rescan-ssas.db-"));
    }
}

TEST_CASE("rescan recovers a database whose writer died with a hot journal") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = ssa::qt::toFileSystemPath(tempDir.path());
    const auto livePath = root / "live" / "ssas.db";
    const auto crashedPath = root / "data" / "ssas.db";
    const auto inputDirectory = root / "docs_entrada";
    std::filesystem::create_directories(livePath.parent_path());
    std::filesystem::create_directories(crashedPath.parent_path());
    std::filesystem::create_directories(inputDirectory);
    ssa::infra::sqlite::SqliteSsaImportWriter::createEmpty(livePath, importColumns());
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
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, crashedPath,
                                                              importColumns());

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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = ssa::qt::toFileSystemPath(tempDir.path());
    const auto sourceDirectory = root / "external";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    ssa::infra::sqlite::SqliteSsaImportWriter::createEmpty(dbPath, importColumns());
    // RAISE(ROLLBACK) ends the whole transaction, as SQLite does on a full disk, so the
    // file savepoint is gone when the import tries to roll the file back.
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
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
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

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

TEST_CASE("external import isolates a duplicate conflict and keeps the sibling workbooks") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "external";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto header =
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")});
    // The first two workbooks claim the same snapshot instant for SSA 202600801.
    const auto first = sourceDirectory / "A_SSA_06-07-2026_0922AM.xlsx";
    const auto conflicting = sourceDirectory / "B_SSA_06-07-2026_0922AM.xlsx";
    const auto sibling = sourceDirectory / "C_SSA_06-07-2026_0924AM.xlsx";
    writeWorkbook(first,
                  header + row(2, {inlineCell("A2", "202600801"), inlineCell("B2", "APV"),
                                   inlineCell("C2", "First"), inlineCell("D2", "2026-07-01")}));
    writeWorkbook(conflicting,
                  header +
                      row(2, {inlineCell("A2", "202600801"), inlineCell("B2", "APV"),
                              inlineCell("C2", "Second"), inlineCell("D2", "2026-07-01")}) +
                      row(3, {inlineCell("A3", "202600802"), inlineCell("B3", "APV"),
                              inlineCell("C3", "Same file"), inlineCell("D3", "2026-07-01")}));
    writeWorkbook(sibling,
                  header + row(2, {inlineCell("A2", "202600803"), inlineCell("B2", "APV"),
                                   inlineCell("C2", "Sibling"), inlineCell("D2", "2026-07-01")}));
    setLocalModificationTime(first, 2026, 7, 6, 9, 22);
    setLocalModificationTime(conflicting, 2026, 7, 6, 9, 22);
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.importExternalFiles({.files = {first, conflicting, sibling}});

    INFO(result.message);
    // Python parity: the equal-instant repeat is resolved by content; no workbook is rejected.
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(result.message.find("duplicate_conflict") == std::string::npos);
    requireClassificationMessage(result);
    REQUIRE(result.importSummary.has_value());
    const auto& summary = *result.importSummary;
    REQUIRE(summary.files.size() == 3);
    REQUIRE(summary.accepted == 3);
    REQUIRE(summary.rejected == 0);
    REQUIRE(summary.failed == 0);
    REQUIRE(summary.inserts == 3); // distinct SSAs: 801 counts once as new
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 3);
    REQUIRE(scalarText(db, "SELECT descricao_ssa FROM ssa_table WHERE numero_ssa = '202600801'") ==
            "Second");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("initial data setup publishes nothing when one selected workbook is rejected") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = ssa::qt::toFileSystemPath(tempDir.path());
    const auto sourceDirectory = root / "external";
    const auto projectRoot = root / "project";
    std::filesystem::create_directories(sourceDirectory);
    const auto header =
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")});
    // The second workbook holds an invalid SSA number, so the setup batch is rejected.
    const auto first = sourceDirectory / "A_SSA_06-07-2026_0922AM.xlsx";
    const auto conflicting = sourceDirectory / "B_SSA_06-07-2026_0922AM.xlsx";
    writeWorkbook(first,
                  header + row(2, {inlineCell("A2", "202600801"), inlineCell("B2", "APV"),
                                   inlineCell("C2", "First"), inlineCell("D2", "2026-07-01")}));
    writeWorkbook(conflicting,
                  header + row(2, {inlineCell("A2", "NAO_E_SSA"), inlineCell("B2", "APV"),
                                   inlineCell("C2", "Second"), inlineCell("D2", "2026-07-01")}));
    setLocalModificationTime(first, 2026, 7, 6, 9, 22);
    setLocalModificationTime(conflicting, 2026, 7, 6, 9, 22);
    ssa::infra::importing::DataSetupPort port(ssa::platform::publishFileExclusively);

    const auto result = port.execute({.action = ssa::ports::DataSetupAction::ImportXlsx,
                                      .projectRoot = projectRoot,
                                      .xlsxFiles = {first, conflicting}});

    INFO(result.message);
    INFO(result.diagnostic);
    std::vector<std::string> leftovers;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(projectRoot)) {
        if (entry.is_regular_file()) {
            leftovers.push_back(entry.path().lexically_relative(projectRoot).generic_string());
        }
    }
    for (const auto& leftover : leftovers) {
        UNSCOPED_INFO("left: " << leftover);
    }
    REQUIRE_FALSE(result.ok);
    REQUIRE((result.message + result.diagnostic).find("invalid_number=1") != std::string::npos);
    REQUIRE_FALSE(std::filesystem::exists(projectRoot / "data" / "ssas.db"));
    REQUIRE(leftovers.empty());
    REQUIRE(std::filesystem::exists(first));
    REQUIRE(std::filesystem::exists(conflicting));
}

TEST_CASE("initial data setup publishes nothing and reports a private folder it cannot remove") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto root = ssa::qt::toFileSystemPath(tempDir.path());
    const auto projectRoot = root / "project";
    const auto valid = root / "external" / "A_SSA_06-07-2026_0922AM.xlsx";
    const auto ignored = root / "external" / "B_points_06-07-2026_0922AM.xlsx";
    std::filesystem::create_directories(valid.parent_path());
    writeWorkbook(
        valid, row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                       inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
                   row(2, {inlineCell("A2", "202600801"), inlineCell("B2", "APV"),
                           inlineCell("C2", "First"), inlineCell("D2", "2026-07-01")}));
    // No SSA number column: not an SSA export, so it is ignored with a warning that fails the
    // setup after the valid workbook was already written into the private area.
    writeWorkbook(ignored, row(1, {inlineCell("A1", "Ponto"), inlineCell("B1", "Valor")}) +
                               row(2, {inlineCell("A2", "UTR 1"), inlineCell("B2", "10")}));
    ssa::infra::importing::DataSetupPort port(ssa::platform::publishFileExclusively);

    const auto result = port.execute({.action = ssa::ports::DataSetupAction::ImportXlsx,
                                      .projectRoot = projectRoot,
                                      .xlsxFiles = {valid, ignored}});

    REQUIRE_FALSE(result.ok);
    INFO(result.diagnostic);
    std::vector<std::string> published;
    bool privateFolderLeft = false;
    for (const auto& entry : std::filesystem::recursive_directory_iterator(projectRoot)) {
        const auto relative = entry.path().lexically_relative(projectRoot).generic_string();
        if (relative.find(".ssa-data-setup-") != std::string::npos) {
            privateFolderLeft = true;
        } else if (entry.is_regular_file()) {
            published.push_back(relative);
        }
    }
    for (const auto& file : published) {
        UNSCOPED_INFO("published: " << file);
    }
    REQUIRE(published.empty());
    // The setup retries the removal while another process holds a file (see the test with a
    // scanner above). If the folder still stays, that is never silent: the diagnostic says
    // so and the next setup clears the folder.
    if (privateFolderLeft) {
        REQUIRE(result.diagnostic.find("cannot remove private data setup directory") !=
                std::string::npos);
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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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

TEST_CASE("equal window timestamps in different formats are not a conflict") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    // Real case: two SAM families of the same minute wrote the same instant as ISO text and
    // as dd/mm/yyyy, which rejected the second workbook.
    const auto workbookWithSince = [](const std::string& since) {
        return row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                       inlineCell("C1", "Data Cadastro"), inlineCell("D1", "Desde")}) +
               row(2, {inlineCell("A2", "202208810"), inlineCell("B2", "Window"),
                       inlineCell("C2", "2026-07-14"), inlineCell("D2", since)});
    };
    const auto first = inputDirectory / "A_SSA_14-07-2026_0917AM.xlsx";
    const auto second = inputDirectory / "B_SSA_14-07-2026_0917AM.xlsx";
    writeWorkbook(first, workbookWithSince("2026-02-06 14:55:07"));
    writeWorkbook(second, workbookWithSince("06/02/2026 14:55:07"));
    setLocalModificationTime(first, 2026, 7, 14, 9, 17);
    setLocalModificationTime(second, 2026, 7, 14, 9, 17);
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(result.message.find("conflicts=0") != std::string::npos);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "SELECT desde FROM ssa_table WHERE numero_ssa='202208810'") ==
            "2026-02-06 14:55:07");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("incremental rescan applies the readable workbook and sets the broken one aside") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto good = inputDirectory / "A_ok.xlsx";
    writeWorkbook(good, row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                                inlineCell("C1", "Data Cadastro")}) +
                            row(2, {inlineCell("A2", "202600821"), inlineCell("B2", "Good"),
                                    inlineCell("C2", "2026-07-14")}));
    {
        std::ofstream broken(inputDirectory / "B_broken.xlsx", std::ios::binary | std::ios::trunc);
        broken << "not a zip package";
    }
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    // Since P99 the broken file is set aside and the readable one is applied and published
    // (before: the rescan failed and reported both as not applied, P43).
    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(result.warning);
    REQUIRE(result.importSummary.has_value());
    const auto& summary = *result.importSummary;
    REQUIRE(summary.files.size() == 2);
    REQUIRE(summary.inserts == 1);
    REQUIRE(summary.failed == 0);
    REQUIRE(summary.rejected == 0);
    REQUIRE(summary.ignored == 1);
    REQUIRE(summary.files[0].status == ssa::ports::ImportFileStatus::Applied);
    REQUIRE(summary.files[0].inserts == 1);
    REQUIRE(summary.files[1].status == ssa::ports::ImportFileStatus::Ignored);
    REQUIRE(summary.files[1].reason == "damaged_workbook");
    // The applied one is consolidated; the broken one stays in the input folder.
    REQUIRE_FALSE(std::filesystem::exists(good));
    REQUIRE(std::filesystem::exists(inputDirectory / "B_broken.xlsx"));
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600821'") == 1);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("incremental rescan isolates a rejected workbook and applies the remaining files") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto header = row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                                inlineCell("C1", "Data Cadastro")});
    // The first two workbooks claim the same snapshot instant for SSA 202600811.
    const auto first = inputDirectory / "A_SSA_14-07-2026_0145PM.xlsx";
    const auto conflicting = inputDirectory / "B_SSA_14-07-2026_0145PM.xlsx";
    writeWorkbook(first, header + row(2, {inlineCell("A2", "202600811"), inlineCell("B2", "First"),
                                          inlineCell("C2", "2026-07-14")}));
    writeWorkbook(conflicting,
                  header +
                      row(2, {inlineCell("A2", "202600811"), inlineCell("B2", "Second"),
                              inlineCell("C2", "2026-07-14")}) +
                      row(3, {inlineCell("A3", "202600812"), inlineCell("B3", "Same file"),
                              inlineCell("C3", "2026-07-14")}));
    writeWorkbook(inputDirectory / "C_ok.xlsx",
                  header + row(2, {inlineCell("A2", "202600813"), inlineCell("B2", "Sibling"),
                                   inlineCell("C2", "2026-07-14")}));
    setLocalModificationTime(first, 2026, 7, 14, 13, 45);
    setLocalModificationTime(conflicting, 2026, 7, 14, 13, 45);
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(result.message.find("duplicate_conflict") == std::string::npos);
    REQUIRE(result.importSummary.has_value());
    const auto& summary = *result.importSummary;
    REQUIRE(summary.files.size() == 3);
    REQUIRE(summary.rejected == 0);
    REQUIRE(summary.inserts == 3);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 3);
    REQUIRE(scalarText(db, "SELECT descricao_ssa FROM ssa_table WHERE numero_ssa = '202600811'") ==
            "Second");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("external import rejects only the sibling that repeats an equal snapshot") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "external";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto first = sourceDirectory / "A_SSA_14-07-2026_0145PM.xlsx";
    const auto second = sourceDirectory / "B_SSA_14-07-2026_0145PM.xlsx";
    const auto workbookRows = [](const std::string& description) {
        return row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                       inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
               row(2, {inlineCell("A2", "202600510"), inlineCell("B2", "APV"),
                       inlineCell("C2", description), inlineCell("D2", "2026-07-01")});
    };
    writeWorkbook(first, workbookRows("FIRST_FILE"));
    writeWorkbook(second, workbookRows("SECOND_FILE"));
    setLocalModificationTime(first, 2026, 7, 14, 13, 45);
    setLocalModificationTime(second, 2026, 7, 14, 13, 45);
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.importExternalFiles({.files = {first, second}});

    // Two workbooks claiming the same snapshot instant are resolved by content, never by
    // the order they were read: SECOND_FILE wins in either order and nothing is rejected.
    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(result.message.find("duplicate_conflict") == std::string::npos);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->accepted == 2);
    REQUIRE(result.importSummary->rejected == 0);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 1);
    REQUIRE(scalarText(db, "SELECT descricao_ssa FROM ssa_table WHERE numero_ssa = '202600510'") ==
            "SECOND_FILE");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("incremental rescan preserves an unrecognized workbook without moving it") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto workbook = inputDirectory / "unknown.xlsx";
    writeWorkbook(workbook, row(1, {inlineCell("A1", "Unknown A"), inlineCell("B1", "Unknown B"),
                                    inlineCell("C1", "Unknown C")}));

    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows previous;
    previous.rows.push_back({{"numero_ssa", "202600130"}, {"descricao_ssa", "Existing"}});
    REQUIRE(writer.write(previous, 1, 0, false).rowsWritten == 1);
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Rejected);
    REQUIRE(result.message.find("no_valid_rows") != std::string::npos);
    REQUIRE(std::filesystem::exists(workbook));
    REQUIRE_FALSE(std::filesystem::exists(inputDirectory / "processadas"));
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600130'") == 1);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("spreadsheet mapper drops only invalid numbers and keeps missing dates") {
    ssa::infra::importing::SpreadsheetTable table;
    table.sourcePath = "rows.xlsx";
    table.rows = {{"Numero SSA", "Situacao", "Descricao da SSA", "Data de emissao",
                   "Semana cadastro", "Data Limite"},
                  {"SSA 202600001", "APV", "Invalid number", "2026-01-01"},
                  {"2026-00002", "APV", "Missing date", ""},
                  {"2026-00003", "ASE", "Exempt date", "", "202601"},
                  {"2026-00005", "APV", "Invalid optional date", "2026-01-01", "", "not-a-date"},
                  {"", "", "", "", "", ""},
                  {"202600004.0", "APV", "Valid", "2026-01-01"}};

    const auto result = ssa::infra::importing::SsaSpreadsheetMapper{}.map(table);

    REQUIRE(result.mappingStatus == ssa::infra::importing::SpreadsheetMappingStatus::Mapped);
    REQUIRE(result.rows.size() == 4);
    REQUIRE(result.skippedRows == 1);
    REQUIRE(result.invalidRows == 1);
    REQUIRE(result.invalidDateRows == 2);
    REQUIRE(ssa::infra::importing::rowValue(result.rows[0], "numero_ssa") == "202600002");
    REQUIRE_FALSE(result.rows[0].contains("data_cadastro"));
    REQUIRE(ssa::infra::importing::rowValue(result.rows[1], "numero_ssa") == "202600003");
    REQUIRE(ssa::infra::importing::rowValue(result.rows[2], "numero_ssa") == "202600005");
    REQUIRE_FALSE(result.rows[2].contains("data_limite"));
    REQUIRE(ssa::infra::importing::rowValue(result.rows[3], "numero_ssa") == "202600004");
}

TEST_CASE("spreadsheet workflow keeps deadline status textual and updates existing SSA") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());

    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows previous;
    previous.rows.push_back({{"numero_ssa", "202600777"},
                             {"situacao", "APV"},
                             {"descricao_ssa", "Existing description"},
                             {"data_cadastro", "2026-07-01 00:00:00"},
                             {"prazo_limite", "2026-06-30 00:00:00"}});
    REQUIRE(writer.write(previous, 1, 0, false).rowsWritten == 1);

    const auto workbook = inputDirectory / "deadline-status.xlsx";
    writeWorkbook(
        workbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao"),
                inlineCell("E1", "Prazo Limite"), inlineCell("F1", "Data Limite")}) +
            row(2, {inlineCell("A2", "202600777"), inlineCell("B2", "APV"),
                    inlineCell("C2", "Updated description"), inlineCell("D2", "2026-07-02"),
                    inlineCell("E2", "Dentro do Prazo"), inlineCell("F2", "2026-07-31")}));

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    REQUIRE(result.ok());
    REQUIRE(result.message.find("invalid_rows=0") != std::string::npos);
    REQUIRE(result.message.find("invalid_number=0") != std::string::npos);

    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "SELECT status_execucao_prazo FROM ssa_table "
                           "WHERE numero_ssa='202600777'") == "Dentro do Prazo");
    REQUIRE(scalarText(db, "SELECT data_limite FROM ssa_table "
                           "WHERE numero_ssa='202600777'") == "2026-07-31 00:00:00");
    REQUIRE(scalarText(db, "SELECT prazo_limite FROM ssa_table "
                           "WHERE numero_ssa='202600777'") == "2026-06-30 00:00:00");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("spreadsheet mapper ignores continuation-only waiting rows") {
    ssa::infra::importing::SpreadsheetTable table;
    table.sourcePath = "waiting-continuation.xlsx";
    table.rows = {{"Numero SSA", "Situacao", "Descricao da SSA", "Data de emissao",
                   "Registros de Espera", "Situacao de Espera"},
                  {"202600004", "APV", "Primary record", "2026-01-01", "Espera #1", "AAT"},
                  {"", "", "", "", "Espera #2", "APV"}};

    const auto result = ssa::infra::importing::SsaSpreadsheetMapper{}.map(table);

    REQUIRE(result.mappingStatus == ssa::infra::importing::SpreadsheetMappingStatus::Mapped);
    REQUIRE(result.rows.size() == 1);
    // Not imported and not invalid, but visible in the summary as skipped.
    REQUIRE(result.skippedRows == 1);
    REQUIRE(result.invalidRows == 0);
    REQUIRE(ssa::infra::importing::rowValue(result.rows.front(), "numero_ssa") == "202600004");
}

TEST_CASE("spreadsheet workflow reports invalid row causes without cell content") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto workbook = inputDirectory / "rows.xlsx";
    writeWorkbook(
        workbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600510"), inlineCell("B2", "APV"),
                    inlineCell("C2", "SECRET_ROW_PAYLOAD"), inlineCell("D2", "not-a-date")}) +
            row(3, {inlineCell("A3", "202600511"), inlineCell("B3", "APV"),
                    inlineCell("C3", "Valid"), inlineCell("D3", "2026-07-01")}));
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(result.message.find("invalid_rows=0") != std::string::npos);
    REQUIRE(result.message.find("invalid_number=0") != std::string::npos);
    REQUIRE(result.message.find("invalid_description=0") != std::string::npos);
    REQUIRE(result.message.find("invalid_date=1") != std::string::npos);
    REQUIRE(result.message.find("skipped=0") != std::string::npos);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->skippedRows == 0);
    REQUIRE(result.message.find("SECRET_ROW_PAYLOAD") == std::string::npos);
    REQUIRE(result.diagnostic.find("SECRET_ROW_PAYLOAD") == std::string::npos);
    // A kept SSA without data_cadastro is logged, not a run warning (user decision U3).
    REQUIRE_FALSE(result.warning);
}

TEST_CASE("sqlite import counts one category per distinct SSA per session") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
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
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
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

TEST_CASE("slice 4 a stored terminal row receives the fields of a newer open row") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    REQUIRE(
        writer
            .write(fileRows(ssaRow("STE", "2026-05-01", {{"setor_executor", "MEL1"}}), "t.xlsx"), 1,
                   0, false)
            .rowsWritten == 1);

    const auto summary = writer.write(
        fileRows(ssaRow("APV", "2026-05-02",
                        {{"prazo_limite", "2026-05-30"}, {"semana_executada", "202620"}}),
                 "o.xlsx"),
        1, 0, false);

    REQUIRE(summary.rowsWritten == 1);
    REQUIRE(summary.rowsUpdated == 1);
    REQUIRE(summary.openAfterTerminalRows == 1);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "SELECT situacao FROM ssa_table") == "STE");
    REQUIRE(scalarText(db, "SELECT substr(data_planilha,1,10) FROM ssa_table") == "2026-05-01");
    REQUIRE(scalarText(db, "SELECT substr(prazo_limite,1,10) FROM ssa_table") == "2026-05-30");
    REQUIRE(scalarText(db, "SELECT semana_executada FROM ssa_table") == "202620");
    REQUIRE(scalarText(db, "SELECT setor_executor FROM ssa_table") == "MEL1");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("slice 4 three files with crossed dates give the same stored row in any order") {
    const std::array files{
        std::pair{ssaRow("ADM", "2026-07-03", {{"semana_executada", "202603"}}), "a.xlsx"},
        std::pair{ssaRow("STE", "2026-07-05"), "b.xlsx"},
        std::pair{ssaRow("ADM", "2026-07-04", {{"semana_executada", "202604"}}), "c.xlsx"},
    };
    std::array<std::size_t, 3> order{0, 1, 2};
    std::string first;
    do {
        QTemporaryDir tempDir;
        REQUIRE(tempDir.isValid());
        const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
        const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                               importColumns());
        for (const auto index : order) {
            writer.write(fileRows(files[index].first, files[index].second), 1, 0, false);
        }
        const auto stored = storedRow(dbPath);
        if (first.empty()) {
            first = stored;
            REQUIRE(stored.starts_with("STE|Description||202604|2026-07-05|"));
        }
        REQUIRE(stored == first);
    } while (std::ranges::next_permutation(order).found);
}

TEST_CASE("slice 4 a newer file with the same value keeps its rank for the next file") {
    // A(X, day 3), B(X, day 5), C(Y, day 4): B owns the value, so C must lose in any split.
    const std::array files{
        std::pair{ssaRow("ADM", "2026-07-03", {{"prazo_limite", "2026-08-01"}}), "a.xlsx"},
        std::pair{ssaRow("ADM", "2026-07-05", {{"prazo_limite", "2026-08-01"}}), "b.xlsx"},
        std::pair{ssaRow("ADM", "2026-07-04", {{"prazo_limite", "2026-09-01"}}), "c.xlsx"},
    };
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    for (const auto& [row, source] : files) {
        writer.write(fileRows(row, source), 1, 0, false);
    }
    REQUIRE(storedRow(dbPath).starts_with("ADM|Description|2026-08-01||2026-07-05|"));
}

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
        const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                               importColumns());
        std::vector<ssa::infra::importing::SsaImportBatch> batches;
        for (const auto index : order) {
            batches.push_back(batchOf(files[index]));
        }
        const ssa::infra::importing::SsaImportConflictResolver resolver;
        if (oneRun) {
            writer.write(resolver.resolveBySsaNumberKeepingUnkeyedRows(batches), 1, 0, false);
        } else {
            for (const auto& batch : batches) {
                writer.write(resolver.resolveBySsaNumberKeepingUnkeyedRows({batch}), 1, 0, false);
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

TEST_CASE("slice 4 a newer file that only moves the owner is counted as verified, then unchanged") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    REQUIRE(writer
                .write(fileRows(ssaRow("ADM", "2026-07-03", {{"prazo_limite", "2026-08-01"}}), "a"),
                       1, 0, false)
                .rowsInserted == 1);
    const auto newer = fileRows(ssaRow("ADM", "2026-07-05", {{"prazo_limite", "2026-08-01"}}), "b");

    const auto moved = writer.write(newer, 1, 0, false);
    const auto again = writer.write(newer, 1, 0, false);

    REQUIRE(moved.rowsWritten == 1);
    REQUIRE(moved.rowsVerified == 1);
    REQUIRE(moved.rowsUpdated == 0);
    REQUIRE(again.rowsWritten == 0);
    REQUIRE(again.rowsUnchanged == 1);
}

TEST_CASE("slice 4 the savepoint of a file takes the first campos_rank column back with it") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    const auto rows = fileRows(ssaRow("ADM", "2026-07-03"), "a");
    auto session = writer.startSession(false);
    session.beginFile();
    REQUIRE(session.write(rows, 1, 0).rowsWritten == 1);
    session.rollbackFile();
    session.beginFile();
    REQUIRE(session.write(rows, 1, 0).rowsWritten == 1);
    session.commitFile();
    REQUIRE(session.finish().rowsWritten == 1);

    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM pragma_table_info('ssa_table') "
                          "WHERE name='campos_rank'") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE campos_rank LIKE 'v1%'") == 1);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("slice 4 an incremental import refuses a damaged rank and takes a missing or stale one "
          "as a single observation") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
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

TEST_CASE("slice 4 a refused row rolls back the rows of the same run written before it") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    auto first = ssaRow("ADM", "2026-05-01");
    auto second = ssaRow("ADM", "2026-05-01");
    second["numero_ssa"] = "202600132";
    ssa::infra::importing::ResolvedSsaImportRows both;
    for (const auto* row : {&first, &second}) {
        both.rows.push_back(*row);
        both.fieldOwners.push_back(ssa::domain::SsaFieldRanks::ownersOfRow(*row));
    }
    REQUIRE(writer.write(both, 1, 0, false).rowsWritten == 2);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db, "UPDATE ssa_table SET campos_rank = 'v9' WHERE numero_ssa='202600132'",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
    const auto before = storedRow(dbPath);

    ssa::infra::importing::ResolvedSsaImportRows next;
    for (const auto* row : {&first, &second}) {
        auto changed = *row;
        changed["prazo_limite"] = "2026-06-01";
        next.rows.push_back(changed);
        next.fieldOwners.push_back(ssa::domain::SsaFieldRanks::ownersOfRow(changed));
    }
    REQUIRE_THROWS_AS(writer.write(next, 1, 0, false), ssa::ports::OperationError);

    REQUIRE(storedRow(dbPath) == before);
}

TEST_CASE("incremental no-op reports a successful non-mutating outcome") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto workbook = inputDirectory / "same.xlsx";
    writeWorkbook(
        workbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600132"), inlineCell("B2", "ASE"),
                    inlineCell("C2", "Unchanged"), inlineCell("D2", "2026-07-01")}));
    setLocalModificationTime(workbook, 2026, 7, 14, 12, 0);

    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows previous;
    previous.rows.push_back({{"numero_ssa", "202600132"},
                             {"situacao", "ASE"},
                             {"descricao_ssa", "Unchanged"},
                             {"data_cadastro", "2026-07-01"},
                             {"arquivo_origem", "same.xlsx"},
                             {"data_arquivo_origem", "2026-07-14 12:00:00"},
                             {"data_planilha", "2026-07-14T12:00:00"}});
    REQUIRE(writer.write(previous, 1, 0, false).rowsWritten == 1);
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    REQUIRE(result.ok());
    REQUIRE(result.status != ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(result.message.find("inserted=0") != std::string::npos);
    REQUIRE(result.message.find("updated=0") != std::string::npos);
    REQUIRE(result.message.find("unchanged=1") != std::string::npos);
    REQUIRE(std::filesystem::exists(inputDirectory / "processadas" / "same.xlsx"));
}

TEST_CASE("incremental rescan rejects an empty recognized workbook and preserves its source") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    const auto workbook = inputDirectory / "empty.xlsx";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    writeWorkbook(workbook,
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao da SSA"),
                          inlineCell("C1", "Data de emissao")}));

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Rejected);
    REQUIRE(result.message.find("no_valid_rows") != std::string::npos);
    REQUIRE(std::filesystem::exists(workbook));
    REQUIRE_FALSE(std::filesystem::exists(inputDirectory / "processadas" / "nosurvivor" /
                                          workbook.filename()));
}

TEST_CASE("incremental no-op reports success when post commit consolidation is interrupted") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto workbook = inputDirectory / "same.xlsx";
    writeWorkbook(
        workbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600216"), inlineCell("B2", "ASE"),
                    inlineCell("C2", "Unchanged"), inlineCell("D2", "2026-07-01")}));
    setLocalModificationTime(workbook, 2026, 7, 14, 12, 0);
    createSparseFile(inputDirectory / "processadas", 1);

    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows previous;
    previous.rows.push_back({{"numero_ssa", "202600216"},
                             {"situacao", "ASE"},
                             {"descricao_ssa", "Unchanged"},
                             {"data_cadastro", "2026-07-01"},
                             {"arquivo_origem", "same.xlsx"},
                             {"data_arquivo_origem", "2026-07-14 12:00:00"},
                             {"data_planilha", "2026-07-14T12:00:00"}});
    REQUIRE(writer.write(previous, 1, 0, false).rowsWritten == 1);
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(result.warning);
    REQUIRE(result.message.find("inserted=0") != std::string::npos);
    REQUIRE(result.message.find("updated=0") != std::string::npos);
    REQUIRE(result.message.find("unchanged=1") != std::string::npos);
    REQUIRE(result.message.find("error=consolidation_failed") != std::string::npos);
    REQUIRE(std::filesystem::exists(workbook));
    REQUIRE_FALSE(writer.pendingConsolidation().empty());
}

TEST_CASE("sqlite writer maintains an indexed derived count summary") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "summary.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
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

    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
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

TEST_CASE("incremental summary reports transactional legacy normalization separately from file") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto workbook = inputDirectory / "same-normalized.xlsx";
    writeWorkbook(
        workbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600526"), inlineCell("B2", "ASE"),
                    inlineCell("C2", "Unchanged"), inlineCell("D2", "2026-07-01")}));
    setLocalModificationTime(workbook, 2026, 7, 14, 12, 0);

    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows previous;
    previous.rows.push_back({{"numero_ssa", "202600526"},
                             {"situacao", "ASE"},
                             {"descricao_ssa", "Unchanged"},
                             {"data_cadastro", "2026-07-01"},
                             {"arquivo_origem", "same-normalized.xlsx"},
                             {"data_arquivo_origem", "2026-07-14 12:00:00"},
                             {"data_planilha", "2026-07-14T12:00:00"}});
    REQUIRE(writer.write(previous, 1, 0, false).rowsWritten == 1);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db,
                         "UPDATE ssa_table SET numero_ssa='2026-00526.0' WHERE "
                         "numero_ssa='202600526'",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->updates == 1);
    REQUIRE(result.importSummary->files.size() == 1);
    REQUIRE(result.importSummary->files.front().status == ssa::ports::ImportFileStatus::NoChanges);
    REQUIRE(result.importSummary->files.front().updates == 0);
    REQUIRE(result.message.find("updated=1") != std::string::npos);
}

TEST_CASE("sqlite import normalizes legacy dates only when the SSA row is touched") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows seed;
    seed.rows.push_back({{"numero_ssa", "202600527"},
                         {"situacao", "APV"},
                         {"descricao_ssa", "Existing"},
                         {"data_cadastro", "2025-10-21 11:10:36"},
                         {"data_planilha", "2026-07-15"}});
    REQUIRE(writer.write(seed, 1, 0, false).rowsWritten == 1);

    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db,
                         "UPDATE ssa_table SET data_cadastro='21/10/2025 11:10:36' "
                         "WHERE numero_ssa='202600527'",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    ssa::infra::importing::ResolvedSsaImportRows incoming;
    incoming.rows.push_back({{"numero_ssa", "202600527"},
                             {"situacao", "APV"},
                             {"descricao_ssa", "Newer"},
                             {"data_planilha", "2026-07-16"}});
    REQUIRE(writer.write(incoming, 1, 0, false).rowsUpdated == 1);

    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "SELECT data_cadastro FROM ssa_table WHERE numero_ssa='202600527'") ==
            "2025-10-21 11:10:36");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("sqlite upsert dates normalize mapper direct and legacy values with zero-write replay") {
    using namespace ssa::infra::importing;
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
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

    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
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

TEST_CASE("sqlite import rejects duplicate existing SSA numbers before mutation") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows legacyRow;
    legacyRow.rows.push_back({{"numero_ssa", "202600133"}, {"descricao_ssa", "First"}});
    REQUIRE(writer.write(legacyRow, 1, 0, false).rowsWritten == 1);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db, "DROP INDEX ux_ssa_table_numero_ssa", nullptr, nullptr, nullptr) ==
            SQLITE_OK);
    REQUIRE(sqlite3_exec(
                db,
                "INSERT INTO ssa_table(numero_ssa, descricao_ssa) VALUES('202600133', 'Second')",
                nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    ssa::infra::importing::ResolvedSsaImportRows incoming;
    incoming.rows.push_back({{"numero_ssa", "202600134"}, {"descricao_ssa", "Must not enter"}});

    REQUIRE_THROWS(writer.write(incoming, 1, 0, false));

    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600133'") == 2);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600134'") == 0);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("sqlite import rejects invalid integer values before mutation") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows seed;
    seed.rows.push_back({{"numero_ssa", "202600134"}, {"descricao_ssa", "Existing"}});
    REQUIRE(writer.write(seed, 1, 0, false).rowsWritten == 1);
    ssa::infra::importing::ResolvedSsaImportRows incoming;
    incoming.rows.push_back({{"numero_ssa", "202600135"},
                             {"descricao_ssa", "Invalid week"},
                             {"semana_cadastro", "not-an-integer"}});

    REQUIRE_THROWS(writer.write(incoming, 1, 0, false));
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 1);
    REQUIRE(scalarText(db, "SELECT descricao_ssa FROM ssa_table WHERE numero_ssa='202600134'") ==
            "Existing");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("sqlite import repairs invalid legacy optional integers while updating a valid row") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows seed;
    seed.rows.push_back({{"numero_ssa", "202600146"},
                         {"descricao_ssa", "Existing"},
                         {"data_cadastro", "2026-07-14"},
                         {"numero_desvios", "2"}});
    REQUIRE(writer.write(seed, 1, 0, false).rowsWritten == 1);

    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db,
                         "UPDATE ssa_table SET numero_desvios='Desvio #1' "
                         "WHERE numero_ssa='202600146'",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    ssa::infra::importing::ResolvedSsaImportRows incoming;
    incoming.rows.push_back({{"numero_ssa", "202600146"}, {"data_cadastro", "2026-07-14"}});

    const auto result = writer.write(incoming, 1, 0, false);

    REQUIRE(result.rowsUpdated == 1);
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    // The legacy row label is not a count: the repair stores NULL instead of the label text.
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600146' "
                          "AND numero_desvios IS NULL") == 1);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("sqlite import normalizes raw deviation values before binding") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows incoming;
    incoming.rows = {{{"numero_ssa", "202600149"},
                      {"descricao_ssa", "Excel numeric deviation"},
                      {"numero_desvios", "2.0"}},
                     {{"numero_ssa", "202600150"},
                      {"descricao_ssa", "Unknown optional deviation"},
                      {"numero_desvios", "N/A"}}};

    const auto result = writer.write(incoming, 1, 0, false);

    REQUIRE(result.rowsInserted == 2);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT numero_desvios FROM ssa_table WHERE numero_ssa='202600149'") ==
            2);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600150' "
                          "AND numero_desvios IS NULL") == 1);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("sqlite import keeps invalid legacy non-deviation integers fail-closed") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows seed;
    seed.rows.push_back({{"numero_ssa", "202600148"},
                         {"descricao_ssa", "Legacy week"},
                         {"data_cadastro", "2026-07-14"},
                         {"semana_programada", "202628"}});
    REQUIRE(writer.write(seed, 1, 0, false).rowsWritten == 1);

    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db,
                         "UPDATE ssa_table SET semana_programada='invalid' "
                         "WHERE numero_ssa='202600148'",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    ssa::infra::importing::ResolvedSsaImportRows incoming;
    incoming.rows.push_back(
        {{"numero_ssa", "202600148"}, {"data_cadastro", "2026-07-14"}, {"numero_desvios", "1"}});

    REQUIRE_THROWS(writer.write(incoming, 1, 0, false));
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "SELECT semana_programada FROM ssa_table "
                           "WHERE numero_ssa='202600148'") == "invalid");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("sqlite import rejects semantic SSA collisions before mutation") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows legacy;
    legacy.rows = {{{"numero_ssa", "202600512"}, {"descricao_ssa", "First"}},
                   {{"numero_ssa", "202600599"}, {"descricao_ssa", "Second"}}};
    REQUIRE(writer.write(legacy, 1, 0, false).rowsWritten == 2);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows legacy;
    legacy.rows = {{{"numero_ssa", "202600514"}, {"descricao_ssa", "Legacy"}},
                   {{"numero_ssa", "202600515"},
                    {"descricao_ssa", "Child"},
                    {"derivada_de", "202600514"},
                    {"numero_ssa_relacionada_1", "202600514"}}};
    REQUIRE(writer.write(legacy, 1, 0, false).rowsWritten == 2);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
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

TEST_CASE("sqlite import keeps a canonical second session on the dirty-index fast path") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows seed;
    seed.rows.push_back({{"numero_ssa", "202600610"}, {"descricao_ssa", "Canonical"}});
    REQUIRE(writer.write(seed, 1, 0, false).rowsWritten == 1);

    sqlite3* db = nullptr;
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
                          "'idx_ssa_table_import_dirty_derivada_de', "
                          "'idx_ssa_table_import_dirty_numero_ssa_relacionada_1', "
                          "'idx_ssa_table_import_dirty_numero_ssa_relacionada_2', "
                          "'idx_ssa_table_import_dirty_numero_ssa_relacionada_3')") == 0);
    const auto ledgerSql = std::string{kFullDirtyCanonicalLedgerSql};
    const auto predicate = ledgerSql.substr(ledgerSql.find(" WHERE ") + 7);
    const auto explainSql = "EXPLAIN QUERY PLAN SELECT 1 FROM ssa_table INDEXED BY "
                            "idx_ssa_table_import_dirty_canonical WHERE " +
                            predicate + " LIMIT 1";
    REQUIRE(scalarText(db, explainSql.c_str(), 3)
                .find("USING INDEX idx_ssa_table_import_dirty_canonical") != std::string::npos);
    const auto equalityPlan =
        queryPlanText(db, "EXPLAIN QUERY PLAN SELECT descricao_ssa FROM ssa_table "
                          "WHERE numero_ssa='202600610'");
    const auto updatePlan =
        queryPlanText(db, "EXPLAIN QUERY PLAN UPDATE ssa_table SET descricao_ssa='Plan only' "
                          "WHERE numero_ssa='202600610'");
    const auto orderPlan = queryPlanText(db, "EXPLAIN QUERY PLAN SELECT numero_ssa FROM ssa_table "
                                             "ORDER BY numero_ssa");
    const auto realLookupPlan =
        queryPlanText(db, "EXPLAIN QUERY PLAN SELECT * FROM ssa_table "
                          "WHERE numero_ssa='202600610' ORDER BY id LIMIT 1");
    REQUIRE(equalityPlan.find("ux_ssa_table_numero_ssa") != std::string::npos);
    REQUIRE(updatePlan.find("ux_ssa_table_numero_ssa") != std::string::npos);
    REQUIRE(orderPlan.find("ux_ssa_table_numero_ssa") != std::string::npos);
    REQUIRE(orderPlan.find("TEMP B-TREE") == std::string::npos);
    REQUIRE(realLookupPlan.find("ux_ssa_table_numero_ssa") != std::string::npos);
    REQUIRE(realLookupPlan.find("TEMP B-TREE") == std::string::npos);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    ssa::infra::importing::ResolvedSsaImportRows incoming;
    incoming.rows.push_back({{"numero_ssa", "202600611"}, {"descricao_ssa", "Next"}});
    const auto summary = writer.write(incoming, 1, 0, false);

    REQUIRE(summary.rowsWritten == 1);
    REQUIRE(summary.rowsUpdated == 0);
}

TEST_CASE("sqlite import writer keeps the status-last expression index across replacement") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows initial;
    initial.rows = {
        {{"numero_ssa", "202600710"}, {"descricao_ssa", "Approved"}, {"situacao", "APV"}},
        {{"numero_ssa", "202600711"}, {"descricao_ssa", "Finished"}, {"situacao", "STE"}}};
    REQUIRE(writer.write(initial, 1, 0, false).rowsWritten == 2);

    ssa::domain::SsaPageRequest request;
    request.visibleColumns = {"numero_ssa"};
    request.pageSize = 0;
    request.excludeScaSesSte = false;
    request.sort = {"numero_ssa", false, true};
    const auto built = ssa::query::SqlQueryBuilder{}.buildRows(request);
    const auto explainSql = "EXPLAIN QUERY PLAN " + built.sql;
    const auto verifyStatusLastIndex = [&] {
        sqlite3* db = nullptr;
        REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
        REQUIRE(scalarText(db, "SELECT sql FROM sqlite_master WHERE "
                               "name='idx_ssa_table_status_last_numero_ssa_desc'") ==
                kFullStatusLastNumeroSsaDescIndexSql);
        const auto plan = queryPlanText(db, explainSql.c_str());
        REQUIRE(plan.find("idx_ssa_table_status_last_numero_ssa_desc") != std::string::npos);
        REQUIRE(plan.find("TEMP B-TREE") == std::string::npos);
        REQUIRE(sqlite3_close(db) == SQLITE_OK);
    };
    verifyStatusLastIndex();

    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db, "DROP INDEX idx_ssa_table_status_last_numero_ssa_desc", nullptr,
                         nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    ssa::infra::importing::ResolvedSsaImportRows replacement;
    replacement.rows = {{{"numero_ssa", "202600712"},
                         {"descricao_ssa", "Replacement approved"},
                         {"situacao", "APV"}},
                        {{"numero_ssa", "202600713"},
                         {"descricao_ssa", "Replacement finished"},
                         {"situacao", "STE"}}};
    REQUIRE(writer.write(replacement, 1, 0, true).rowsWritten == 2);
    verifyStatusLastIndex();
}

TEST_CASE("sqlite import writer creates the status-last index for a legacy custom table") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db,
                         "CREATE TABLE ssa_custom (numero_ssa TEXT, descricao_ssa TEXT, "
                         "situacao TEXT)",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    const std::vector<ssa::domain::ColumnDef> columns{
        {.key = "numero_ssa"}, {.key = "descricao_ssa"}, {.key = "situacao"}};
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath, columns,
                                                           "ssa_custom");
    ssa::infra::importing::ResolvedSsaImportRows incoming;
    incoming.rows.push_back(
        {{"numero_ssa", "202600714"}, {"descricao_ssa", "Legacy custom"}, {"situacao", "APV"}});
    REQUIRE(writer.write(incoming, 1, 0, false).rowsWritten == 1);

    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "SELECT sql FROM sqlite_master WHERE "
                           "name='idx_ssa_custom_status_last_numero_ssa_desc'") ==
            "CREATE INDEX \"idx_ssa_custom_status_last_numero_ssa_desc\" ON \"ssa_custom\" "
            "(CASE WHEN UPPER(COALESCE(\"situacao\", '')) <> 'STE' THEN 0 ELSE 1 END ASC, "
            "\"numero_ssa\" DESC)");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("sqlite import writer preserves a status-last index owned by another table") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db,
                         "CREATE TABLE ssa_custom (numero_ssa TEXT, descricao_ssa TEXT, "
                         "situacao TEXT)",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db, "CREATE TABLE other_table (numero_ssa TEXT)", nullptr, nullptr,
                         nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db,
                         "CREATE INDEX idx_ssa_custom_status_last_numero_ssa_desc ON "
                         "other_table(numero_ssa)",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    const std::vector<ssa::domain::ColumnDef> columns{
        {.key = "numero_ssa"}, {.key = "descricao_ssa"}, {.key = "situacao"}};
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath, columns,
                                                           "ssa_custom");
    ssa::infra::importing::ResolvedSsaImportRows incoming;
    incoming.rows.push_back(
        {{"numero_ssa", "202600715"}, {"descricao_ssa", "Collision"}, {"situacao", "APV"}});
    REQUIRE_THROWS_AS(writer.write(incoming, 1, 0, false), ssa::ports::OperationError);

    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "SELECT tbl_name FROM sqlite_master WHERE "
                           "name='idx_ssa_custom_status_last_numero_ssa_desc'") == "other_table");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("sqlite import coalesces identity indexes for a custom table name") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const std::vector<ssa::domain::ColumnDef> columns{{.key = "numero_ssa"},
                                                      {.key = "descricao_ssa"}};
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath, columns,
                                                           "ssa_custom");
    ssa::infra::importing::ResolvedSsaImportRows seed;
    seed.rows.push_back({{"numero_ssa", "202600642"}, {"descricao_ssa", "Custom"}});
    REQUIRE(writer.write(seed, 1, 0, false).rowsWritten == 1);

    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows seed;
    seed.rows.push_back({{"numero_ssa", "202600640"}, {"descricao_ssa", "Canonical"}});
    REQUIRE(writer.write(seed, 1, 0, false).rowsWritten == 1);

    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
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

TEST_CASE("sqlite import detects external noncanonical identities through dirty indexes") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows seed;
    seed.rows.push_back({{"numero_ssa", "202600612"}, {"descricao_ssa", "Legacy"}});
    REQUIRE(writer.write(seed, 1, 0, false).rowsWritten == 1);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db,
                         "UPDATE ssa_table SET numero_ssa='2026-00612.0' WHERE "
                         "numero_ssa='202600612'",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    ssa::infra::importing::ResolvedSsaImportRows incoming;
    incoming.rows.push_back({{"numero_ssa", "202600613"}, {"descricao_ssa", "Incoming"}});
    const auto summary = writer.write(incoming, 1, 0, false);

    REQUIRE(summary.rowsUpdated == 1);
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600612'") == 1);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("sqlite import converts an external nine-digit BLOB identity to TEXT") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows seed;
    seed.rows.push_back({{"numero_ssa", "202600660"}, {"descricao_ssa", "External blob"}});
    REQUIRE(writer.write(seed, 1, 0, false).rowsWritten == 1);

    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    const std::string externalIdentity{"202600661"};
    executeBoundBytes(db, "UPDATE ssa_table SET numero_ssa=? WHERE descricao_ssa='External blob'",
                      externalIdentity, true);
    REQUIRE(scalarText(db, "SELECT typeof(numero_ssa) FROM ssa_table WHERE "
                           "descricao_ssa='External blob'") == "blob");
    REQUIRE(scalarInt(db, "SELECT length(CAST(numero_ssa AS BLOB)) FROM ssa_table WHERE "
                          "descricao_ssa='External blob'") == 9);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    ssa::infra::importing::ResolvedSsaImportRows incoming;
    incoming.rows.push_back({{"numero_ssa", "202600662"}, {"descricao_ssa", "Incoming"}});
    const auto summary = writer.write(incoming, 1, 0, false);

    CHECK(summary.rowsUpdated == 1);
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    CHECK(scalarText(db, "SELECT typeof(numero_ssa) FROM ssa_table WHERE "
                         "descricao_ssa='External blob'") == "text");
    CHECK(scalarText(db, "SELECT numero_ssa FROM ssa_table WHERE "
                         "descricao_ssa='External blob'") == externalIdentity);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600662'") == 1);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("sqlite import rejects an external BLOB identity duplicating TEXT") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows seed;
    seed.rows = {{{"numero_ssa", "202600670"}, {"descricao_ssa", "Text identity"}},
                 {{"numero_ssa", "202600671"}, {"descricao_ssa", "Blob identity"}}};
    REQUIRE(writer.write(seed, 1, 0, false).rowsWritten == 2);

    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    const std::string duplicateIdentity{"202600670"};
    executeBoundBytes(db, "UPDATE ssa_table SET numero_ssa=? WHERE descricao_ssa='Blob identity'",
                      duplicateIdentity, true);
    REQUIRE(scalarText(db, "SELECT typeof(numero_ssa) FROM ssa_table WHERE "
                           "descricao_ssa='Text identity'") == "text");
    REQUIRE(scalarText(db, "SELECT typeof(numero_ssa) FROM ssa_table WHERE "
                           "descricao_ssa='Blob identity'") == "blob");
    REQUIRE(scalarText(db, "SELECT hex(numero_ssa) FROM ssa_table WHERE "
                           "descricao_ssa='Text identity'") ==
            scalarText(db, "SELECT hex(numero_ssa) FROM ssa_table WHERE "
                           "descricao_ssa='Blob identity'"));
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    ssa::infra::importing::ResolvedSsaImportRows incoming;
    incoming.rows.push_back({{"numero_ssa", "202600672"}, {"descricao_ssa", "Must not enter"}});
    CHECK_THROWS(writer.write(incoming, 1, 0, false));

    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600672'") == 0);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE typeof(numero_ssa)='text' AND "
                        "hex(numero_ssa)=hex('202600670')") == 1);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE typeof(numero_ssa)='blob' AND "
                        "hex(numero_ssa)=hex('202600670')") == 1);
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
            const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                                   importColumns());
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

TEST_CASE("sqlite import fails closed for external null and empty identities") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows seed;
    seed.rows.push_back({{"numero_ssa", "202600650"}, {"descricao_ssa", "Existing"}});
    REQUIRE(writer.write(seed, 1, 0, false).rowsWritten == 1);

    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db, "UPDATE ssa_table SET numero_ssa=NULL", nullptr, nullptr, nullptr) ==
            SQLITE_OK);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    ssa::infra::importing::ResolvedSsaImportRows incoming;
    incoming.rows.push_back({{"numero_ssa", "202600651"}, {"descricao_ssa", "Must not enter"}});
    REQUIRE_THROWS(writer.write(incoming, 1, 0, false));

    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa IS NULL") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600651'") == 0);
    REQUIRE(sqlite3_exec(db, "UPDATE ssa_table SET numero_ssa='' WHERE numero_ssa IS NULL", nullptr,
                         nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    REQUIRE_THROWS(writer.write(incoming, 1, 0, false));
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa=''") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600651'") == 0);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("sqlite import detects external noncanonical references through dirty indexes") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const auto allColumns = importColumns();
    std::vector<ssa::domain::ColumnDef> customColumns;
    for (const std::string_view key :
         {"numero_ssa_relacionada_2", "derivada_de", "descricao_ssa", "numero_ssa"}) {
        for (const auto& column : allColumns) {
            if (column.key == key) {
                customColumns.push_back(column);
                break;
            }
        }
    }
    REQUIRE(customColumns.size() == 4);
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           std::move(customColumns));
    ssa::infra::importing::ResolvedSsaImportRows seed;
    seed.rows = {{{"numero_ssa", "202600614"}, {"descricao_ssa", "Parent"}},
                 {{"numero_ssa", "202600615"},
                  {"descricao_ssa", "Child"},
                  {"derivada_de", "202600614"},
                  {"numero_ssa_relacionada_2", "202600614"}}};
    REQUIRE(writer.write(seed, 1, 0, false).rowsWritten == 2);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db,
                         "UPDATE ssa_table SET numero_ssa='2026-00614.0', derivada_de='   ' "
                         "WHERE numero_ssa='202600614'",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    ssa::infra::importing::ResolvedSsaImportRows incoming;
    incoming.rows.push_back({{"numero_ssa", "202600616"}, {"descricao_ssa", "Incoming"}});
    const auto summary = writer.write(incoming, 1, 0, false);

    REQUIRE(summary.rowsUpdated == 1);
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "SELECT numero_ssa FROM ssa_table WHERE descricao_ssa='Parent'") ==
            "202600614");
    REQUIRE(scalarText(db, "SELECT derivada_de FROM ssa_table WHERE descricao_ssa='Parent'") == "");
    REQUIRE(scalarText(db, "SELECT sql FROM sqlite_master WHERE "
                           "name='idx_ssa_table_import_dirty_canonical'") ==
            kCustomDirtyCanonicalLedgerSql);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM sqlite_master WHERE "
                          "name LIKE 'idx_ssa_table_import_dirty_%' AND "
                          "name <> 'idx_ssa_table_import_dirty_canonical'") == 0);
    REQUIRE(sqlite3_exec(db,
                         "UPDATE ssa_table SET derivada_de=' 202600614 ' WHERE "
                         "numero_ssa='202600615'",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    incoming.rows.front()["numero_ssa"] = "202600617";
    const auto wrappedSummary = writer.write(incoming, 1, 0, false);

    REQUIRE(wrappedSummary.rowsUpdated == 1);
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "SELECT derivada_de FROM ssa_table WHERE numero_ssa='202600615'") ==
            "202600614");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("sqlite import normalizes an isolated whitespace-only reference") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows seed;
    seed.rows = {
        {{"numero_ssa", "202600630"}, {"descricao_ssa", "Parent"}},
        {{"numero_ssa", "202600631"}, {"descricao_ssa", "Child"}, {"derivada_de", "202600630"}}};
    REQUIRE(writer.write(seed, 1, 0, false).rowsWritten == 2);

    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db,
                         "UPDATE ssa_table SET derivada_de='   ' WHERE "
                         "numero_ssa='202600631'",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    ssa::infra::importing::ResolvedSsaImportRows incoming;
    incoming.rows.push_back({{"numero_ssa", "202600632"}, {"descricao_ssa", "Incoming"}});
    const auto summary = writer.write(incoming, 1, 0, false);

    REQUIRE(summary.rowsUpdated == 1);
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "SELECT derivada_de FROM ssa_table WHERE numero_ssa='202600631'") == "");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("sqlite import rejects a non-digit nine-character external reference") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows seed;
    seed.rows = {
        {{"numero_ssa", "202600633"}, {"descricao_ssa", "Parent"}},
        {{"numero_ssa", "202600634"}, {"descricao_ssa", "Child"}, {"derivada_de", "202600633"}}};
    REQUIRE(writer.write(seed, 1, 0, false).rowsWritten == 2);

    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db,
                         "UPDATE ssa_table SET derivada_de='20260063X' WHERE "
                         "numero_ssa='202600634'",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    ssa::infra::importing::ResolvedSsaImportRows incoming;
    incoming.rows.push_back({{"numero_ssa", "202600635"}, {"descricao_ssa", "Must not enter"}});
    REQUIRE_THROWS(writer.write(incoming, 1, 0, false));

    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "SELECT derivada_de FROM ssa_table WHERE numero_ssa='202600634'") ==
            "20260063X");
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600635'") == 0);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("sqlite import replaces an adulterated dirty ledger before trusting it") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows seed;
    seed.rows = {
        {{"numero_ssa", "202600617"}, {"descricao_ssa", "Parent"}},
        {{"numero_ssa", "202600618"}, {"descricao_ssa", "Child"}, {"derivada_de", "202600617"}}};
    REQUIRE(writer.write(seed, 1, 0, false).rowsWritten == 2);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db, "DROP INDEX idx_ssa_table_import_dirty_canonical", nullptr, nullptr,
                         nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db,
                         "CREATE INDEX idx_ssa_table_import_dirty_canonical "
                         "ON ssa_table(descricao_ssa)",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db,
                         "UPDATE ssa_table SET derivada_de='2026-00617.0' WHERE "
                         "numero_ssa='202600618'",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    ssa::infra::importing::ResolvedSsaImportRows incoming;
    incoming.rows.push_back({{"numero_ssa", "202600619"}, {"descricao_ssa", "Incoming"}});
    const auto summary = writer.write(incoming, 1, 0, false);

    REQUIRE(summary.rowsUpdated == 1);
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "SELECT sql FROM sqlite_master WHERE "
                           "name='idx_ssa_table_import_dirty_canonical'") ==
            kFullDirtyCanonicalLedgerSql);
    REQUIRE(scalarText(db, "SELECT derivada_de FROM ssa_table WHERE numero_ssa='202600618'") ==
            "202600617");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("sqlite import normalizes before replacing an incorrect unique index") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows seed;
    seed.rows = {{{"numero_ssa", "202600619"}, {"descricao_ssa", "First"}},
                 {{"numero_ssa", "202600620"}, {"descricao_ssa", "Second"}}};
    REQUIRE(writer.write(seed, 1, 0, false).rowsWritten == 2);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db, "DROP INDEX ux_ssa_table_numero_ssa", nullptr, nullptr, nullptr) ==
            SQLITE_OK);
    REQUIRE(sqlite3_exec(db,
                         "CREATE UNIQUE INDEX ux_ssa_table_numero_ssa "
                         "ON ssa_table(descricao_ssa)",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db, "CREATE INDEX idx_ssa_table_numero_ssa ON ssa_table(numero_ssa)",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db,
                         "CREATE INDEX idx_ssa_table_import_dirty_derivada_de ON "
                         "ssa_table(derivada_de) WHERE derivada_de <> ''",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db,
                         "UPDATE ssa_table SET numero_ssa='202600619' WHERE "
                         "numero_ssa='202600620'",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    ssa::infra::importing::ResolvedSsaImportRows incoming;
    incoming.rows.push_back({{"numero_ssa", "202600621"}, {"descricao_ssa", "Must not enter"}});
    REQUIRE_THROWS(writer.write(incoming, 1, 0, false));

    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600619'") == 2);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600621'") == 0);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM sqlite_master WHERE "
                          "name='idx_ssa_table_import_dirty_derivada_de'") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM sqlite_master WHERE "
                          "name='idx_ssa_table_numero_ssa'") == 1);
    REQUIRE(scalarText(db, "SELECT sql FROM sqlite_master WHERE "
                           "name='idx_ssa_table_import_dirty_canonical'") ==
            kFullDirtyCanonicalLedgerSql);
    REQUIRE(scalarText(db, "SELECT sql FROM sqlite_master WHERE "
                           "name='ux_ssa_table_numero_ssa'") ==
            "CREATE UNIQUE INDEX ux_ssa_table_numero_ssa ON ssa_table(descricao_ssa)");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("sqlite full import replaces exact duplicate legacy identities") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows legacy;
    legacy.rows.push_back({{"numero_ssa", "202600519"}, {"descricao_ssa", "First"}});
    REQUIRE(writer.write(legacy, 1, 0, false).rowsWritten == 1);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db, "DROP INDEX ux_ssa_table_numero_ssa", nullptr, nullptr, nullptr) ==
            SQLITE_OK);
    REQUIRE(sqlite3_exec(db, "CREATE INDEX idx_ssa_table_numero_ssa ON ssa_table(numero_ssa)",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_exec(
                db,
                "INSERT INTO ssa_table(numero_ssa, descricao_ssa) VALUES('202600519', 'Second')",
                nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    ssa::infra::importing::ResolvedSsaImportRows replacement;
    replacement.rows.push_back({{"numero_ssa", "202600520"}, {"descricao_ssa", "Replacement"}});
    const auto summary = writer.write(replacement, 1, 0, true);

    REQUIRE(summary.rowsWritten == 1);
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600520'") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM sqlite_master WHERE "
                          "name='idx_ssa_table_numero_ssa'") == 0);
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("sqlite import normalizes formatted references to canonical existing identities") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows legacy;
    legacy.rows = {{{"numero_ssa", "202600521"}, {"descricao_ssa", "Parent"}},
                   {{"numero_ssa", "202600522"},
                    {"descricao_ssa", "Child"},
                    {"derivada_de", "202600521"},
                    {"numero_ssa_relacionada_1", "202600521"}}};
    REQUIRE(writer.write(legacy, 1, 0, false).rowsWritten == 2);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db,
                         "UPDATE ssa_table SET derivada_de='2026-00521.0', "
                         "numero_ssa_relacionada_1='2026-00521.0' WHERE "
                         "numero_ssa='202600522'",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    ssa::infra::importing::ResolvedSsaImportRows incoming;
    incoming.rows.push_back({{"numero_ssa", "202600523"}, {"descricao_ssa", "Incoming"}});
    const auto summary = writer.write(incoming, 1, 0, false);

    REQUIRE(summary.rowsWritten == 2);
    REQUIRE(summary.rowsUpdated == 1);
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "SELECT derivada_de FROM ssa_table WHERE numero_ssa='202600522'") ==
            "202600521");
    REQUIRE(scalarText(db, "SELECT numero_ssa_relacionada_1 FROM ssa_table WHERE "
                           "numero_ssa='202600522'") == "202600521");
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("sqlite import normalizes formatted references before inserting rows") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows incoming;
    incoming.rows = {{{"numero_ssa", "202600524"}, {"descricao_ssa", "Parent"}},
                     {{"numero_ssa", "202600525"},
                      {"descricao_ssa", "Child"},
                      {"derivada_de", "2026-00524.0"},
                      {"numero_ssa_relacionada_1", "2026-00524.0"}}};

    const auto summary = writer.write(incoming, 1, 0, false);

    REQUIRE(summary.rowsWritten == 2);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    // Python normalize_strict: a dash before ".0" is not a decimal artifact, so no edge.
    REQUIRE(scalarText(db, "SELECT COALESCE(derivada_de, '<null>') FROM ssa_table "
                           "WHERE numero_ssa='202600525'") == "<null>");
    REQUIRE(scalarText(db, "SELECT numero_ssa_relacionada_1 FROM ssa_table WHERE "
                           "numero_ssa='202600525'") == "202600524");
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("sqlite full import replaces an invalid legacy database") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows legacy;
    legacy.rows.push_back({{"numero_ssa", "202600517"}, {"descricao_ssa", "Legacy"}});
    REQUIRE(writer.write(legacy, 1, 0, false).rowsWritten == 1);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db, "UPDATE ssa_table SET numero_ssa='invalid-legacy'", nullptr, nullptr,
                         nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    ssa::infra::importing::ResolvedSsaImportRows replacement;
    replacement.rows.push_back({{"numero_ssa", "202600518"}, {"descricao_ssa", "Replacement"}});
    const auto summary = writer.write(replacement, 1, 0, true);

    REQUIRE(summary.rowsWritten == 1);
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600518'") == 1);
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("sqlite import rolls back legacy SSA normalization when preflight fails") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows legacy;
    legacy.rows.push_back({{"numero_ssa", "202600516"}, {"descricao_ssa", "Legacy"}});
    REQUIRE(writer.write(legacy, 1, 0, false).rowsWritten == 1);

    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db,
                         "UPDATE ssa_table SET numero_ssa='2026-00516.0' WHERE "
                         "numero_ssa='202600516'",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db,
                         "CREATE TRIGGER reject_normalization BEFORE UPDATE OF numero_ssa ON "
                         "ssa_table WHEN NEW.numero_ssa='202600516' BEGIN SELECT "
                         "RAISE(ABORT, 'test normalization failure'); END",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);

    REQUIRE_THROWS(writer.startSession(false));

    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='2026-00516.0'") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600516'") == 0);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("incremental rescan consolidates only committed input workbooks") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto processedDirectory = inputDirectory / "processadas";
    const auto noSurvivorDirectory = processedDirectory / "nosurvivor";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    ssa::infra::importing::ResolvedSsaImportRows previous;
    previous.rows.push_back({{"numero_ssa", "202600119"}, {"descricao_ssa", "Anterior"}});
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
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

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE_FALSE(result.warning);
    REQUIRE(std::filesystem::exists(processedDirectory / "valid.xlsx"));
    REQUIRE(std::filesystem::exists(noSurvivorDirectory / "empty.xlsx"));
    REQUIRE(std::filesystem::exists(unknown));
    REQUIRE_FALSE(std::filesystem::exists(validWorkbook));
    REQUIRE_FALSE(std::filesystem::exists(emptyWorkbook));

    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 2);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600119'") == 1);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("incremental rescan preserves an existing destination with a unique name") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto processedDirectory = inputDirectory / "processadas";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(processedDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto existing = processedDirectory / "same.xlsx";
    {
        std::ofstream output(existing, std::ios::binary);
        output << "existing";
    }
    const auto workbook = inputDirectory / "same.xlsx";
    writeWorkbook(
        workbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600121"), inlineCell("B2", "ASE"),
                    inlineCell("C2", "Novo arquivo"), inlineCell("D2", "2026-07-01")}));

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(readFile(existing) == "existing");
    REQUIRE(std::filesystem::exists(processedDirectory / "same__1.xlsx"));
    REQUIRE_FALSE(std::filesystem::exists(workbook));
}

TEST_CASE("rescan removes a source whose bytes are already archived under its name") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto processedDirectory = inputDirectory / "processadas";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(processedDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto workbook = inputDirectory / "same.xlsx";
    writeWorkbook(
        workbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600122"), inlineCell("B2", "ASE"),
                    inlineCell("C2", "Ja arquivado"), inlineCell("D2", "2026-07-01")}));
    const auto archived = processedDirectory / "same.xlsx";
    std::filesystem::copy_file(workbook, archived);
    const auto archivedBytes = readFile(archived);

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE_FALSE(result.warning);
    REQUIRE_FALSE(std::filesystem::exists(workbook));
    REQUIRE_FALSE(std::filesystem::exists(processedDirectory / "same__1.xlsx"));
    REQUIRE(readFile(archived) == archivedBytes);
    REQUIRE(result.importSummary->files.size() == 1);
    REQUIRE(result.importSummary->files.front().consolidated);
    // Nothing waits for resume: the removal is never journaled.
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    REQUIRE(writer.pendingConsolidation().empty());
}

TEST_CASE("consolidation keeps the source when the archived copy changes after planning") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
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
    // The archived copy is rewritten before the removal: the source is the only copy left.
    std::ofstream{archived, std::ios::binary | std::ios::app} << " changed";
    std::filesystem::last_write_time(archived, std::filesystem::last_write_time(archived) +
                                                   std::chrono::seconds{5});

    const auto result = consolidator.consolidate(plan);

    INFO(result.error);
    REQUIRE(result.failed == 1);
    REQUIRE(result.error == "archived consolidation copy changed after planning");
    REQUIRE(readFile(source) == "same bytes");
}

TEST_CASE("post commit consolidation failure stays visible and preserves the input") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto processedPath = inputDirectory / "processadas";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    {
        std::ofstream blockedDestination(processedPath);
        blockedDestination << "not a directory";
    }
    const auto workbook = inputDirectory / "committed.xlsx";
    writeWorkbook(
        workbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600124"), inlineCell("B2", "ASE"),
                    inlineCell("C2", "Commit antes do move"), inlineCell("D2", "2026-07-01")}));

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(result.warning);
    REQUIRE(result.message.find("error=consolidation_failed") != std::string::npos);
    REQUIRE(result.diagnostic.find("cannot create consolidation directory") != std::string::npos);
    REQUIRE(std::filesystem::exists(workbook));
    REQUIRE(std::filesystem::exists(dbPath));
    const ssa::infra::sqlite::SqliteSsaImportWriter publishedWriter(sqliteWriterAccess(), dbPath,
                                                                    importColumns());
    REQUIRE_FALSE(publishedWriter.pendingConsolidation().empty());

    REQUIRE(std::filesystem::remove(processedPath));
    REQUIRE(std::filesystem::create_directory(processedPath));
    const auto resumed = port.rescan({ssa::ports::RescanMode::Incremental});
    REQUIRE(resumed.ok());
    REQUIRE_FALSE(resumed.warning);
    REQUIRE_FALSE(std::filesystem::exists(workbook));
    REQUIRE(std::filesystem::exists(processedPath / workbook.filename()));
    REQUIRE(publishedWriter.pendingConsolidation().empty());
}

TEST_CASE("rescan keeps an open reader attached to the published database") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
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
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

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

TEST_CASE("full rescan preserves a WAL reader snapshot across backup publication") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    ssa::infra::importing::ResolvedSsaImportRows seedRows;
    seedRows.rows.push_back({{"numero_ssa", "202600127"}, {"descricao_ssa", "Snapshot antigo"}});
    const ssa::infra::sqlite::SqliteSsaImportWriter seedWriter(sqliteWriterAccess(), dbPath,
                                                               importColumns());
    REQUIRE(seedWriter.write(seedRows, 1, 0, false).rowsWritten == 1);

    ssa::infra::sqlite::SqliteConnection reader(dbPath,
                                                ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
    REQUIRE(scalarText(reader.handle(), "PRAGMA journal_mode=WAL") == "wal");
    REQUIRE(sqlite3_exec(reader.handle(), "BEGIN", nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(scalarInt(reader.handle(),
                      "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600127'") == 1);
    REQUIRE(scalarInt(reader.handle(),
                      "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600128'") == 0);

    const auto workbook = inputDirectory / "wal-reader.xlsx";
    writeWorkbook(
        workbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600128"), inlineCell("B2", "ASE"),
                    inlineCell("C2", "Backup publication"), inlineCell("D2", "2026-07-01")}));
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Full});
    const auto oldReaderOldRows =
        scalarInt(reader.handle(), "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600127'");
    const auto oldReaderNewRows =
        scalarInt(reader.handle(), "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600128'");
    int publishedOldRows = 0;
    int publishedNewRows = 0;
    std::string publishedIntegrity;
    {
        ssa::infra::sqlite::SqliteConnection published(dbPath);
        publishedOldRows = scalarInt(published.handle(),
                                     "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600127'");
        publishedNewRows = scalarInt(published.handle(),
                                     "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600128'");
        publishedIntegrity = scalarText(published.handle(), "PRAGMA integrity_check");
    }
    const auto rollbackResult =
        sqlite3_exec(reader.handle(), "ROLLBACK", nullptr, nullptr, nullptr);
    const auto refreshedOldRows =
        scalarInt(reader.handle(), "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600127'");
    const auto refreshedNewRows =
        scalarInt(reader.handle(), "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600128'");
    const auto refreshedIntegrity = scalarText(reader.handle(), "PRAGMA integrity_check");
    const auto sourceExists = std::filesystem::exists(workbook);
    const auto processedExists =
        std::filesystem::exists(inputDirectory / "processadas" / workbook.filename());

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE_FALSE(result.warning);
    REQUIRE(oldReaderOldRows == 1);
    REQUIRE(oldReaderNewRows == 0);
    REQUIRE(publishedOldRows == 0);
    REQUIRE(publishedNewRows == 1);
    REQUIRE(publishedIntegrity == "ok");
    REQUIRE(rollbackResult == SQLITE_OK);
    REQUIRE(refreshedOldRows == 0);
    REQUIRE(refreshedNewRows == 1);
    REQUIRE(refreshedIntegrity == "ok");
    REQUIRE_FALSE(sourceExists);
    REQUIRE(processedExists);
}

TEST_CASE("full rescan honors configured busy wait while database preflight is locked") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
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
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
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
    const auto writerBusyEntered =
        std::make_shared<ssa::infra::sqlite::SqliteSsaImportWriter::SynchronizationSemaphore>(0);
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

TEST_CASE("full rescan honors busy wait when publication destination is locked") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    ssa::infra::importing::ResolvedSsaImportRows seedRows;
    seedRows.rows.push_back({{"numero_ssa", "202600127"}, {"descricao_ssa", "Original"}});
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

    const auto workbook = inputDirectory / "blocked-publication.xlsx";
    writeWorkbook(
        workbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600128"), inlineCell("B2", "ASE"),
                    inlineCell("C2", "Blocked publication"), inlineCell("D2", "2026-07-01")}));
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    ssa::ports::RescanRequest request;
    request.mode = ssa::ports::RescanMode::Full;
    request.execution.sqliteBusyWait = std::chrono::milliseconds{0};

    const auto result = port.rescan(request);

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(result.message ==
            "rescan database snapshot failed committed=0 ignored=0 rejected=0 failed_files=1");
    REQUIRE(result.diagnostic.find("rc=5") != std::string::npos);
    REQUIRE(std::filesystem::exists(workbook));
    REQUIRE_FALSE(std::filesystem::exists(inputDirectory / "processadas" / workbook.filename()));
    REQUIRE(sqlite3_finalize(statement) == SQLITE_OK);
    REQUIRE(sqlite3_exec(blocker, "ROLLBACK", nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(scalarText(blocker, "PRAGMA integrity_check") == "ok");
    REQUIRE(scalarInt(blocker, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600127'") == 1);
    REQUIRE(scalarInt(blocker, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600128'") == 0);

    REQUIRE(sqlite3_exec(blocker, "BEGIN", nullptr, nullptr, nullptr) == SQLITE_OK);
    statement = nullptr;
    REQUIRE(sqlite3_prepare_v2(blocker, "SELECT COUNT(*) FROM ssa_table", -1, &statement,
                               nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_step(statement) == SQLITE_ROW);
    request.execution.sqliteBusyWait = std::chrono::milliseconds{3'000};
    const auto snapshotLocked =
        std::make_shared<ssa::infra::sqlite::SqliteSsaImportWriter::SynchronizationSemaphore>(0);
    ssa::infra::importing::SpreadsheetImportWorkflowPort::SynchronizationSignals synchronization;
    synchronization.snapshotLocked = snapshotLocked;
    ssa::infra::importing::SpreadsheetImportWorkflowPort retryPort(
        inputDirectory, dbPath, importColumns(), true, synchronization);
    auto retryFuture = std::async(std::launch::async, [&] { return retryPort.rescan(request); });
    REQUIRE(snapshotLocked->try_acquire_for(kWorkerEventTimeout));
    REQUIRE(sqlite3_finalize(statement) == SQLITE_OK);
    REQUIRE(sqlite3_exec(blocker, "ROLLBACK", nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(retryFuture.wait_for(std::chrono::seconds{4}) == std::future_status::ready);
    const auto retryResult = retryFuture.get();
    REQUIRE_FALSE(snapshotLocked->try_acquire());

    INFO(retryResult.message);
    INFO(retryResult.diagnostic);
    REQUIRE(retryResult.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE_FALSE(retryResult.warning);
    REQUIRE(retryResult.importSummary.has_value());
    REQUIRE(retryResult.importSummary->consolidated == 1);
    REQUIRE_FALSE(std::filesystem::exists(workbook));
    REQUIRE(std::filesystem::exists(inputDirectory / "processadas" / workbook.filename()));
    REQUIRE(sqlite3_close(blocker) == SQLITE_OK);

    sqlite3* verification = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &verification) == SQLITE_OK);
    REQUIRE(scalarText(verification, "PRAGMA integrity_check") == "ok");
    REQUIRE(scalarInt(verification,
                      "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600127'") == 0);
    REQUIRE(scalarInt(verification,
                      "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600128'") == 1);
    REQUIRE(sqlite3_close(verification) == SQLITE_OK);
    REQUIRE_FALSE(std::filesystem::exists(dbPath.string() + "-journal"));
    REQUIRE_FALSE(std::filesystem::exists(dbPath.string() + "-wal"));
    REQUIRE_FALSE(std::filesystem::exists(dbPath.string() + "-shm"));
}

TEST_CASE("full rescan rejects a future schema before replacing database or source") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    ssa::infra::importing::ResolvedSsaImportRows seedRows;
    seedRows.rows.push_back({{"numero_ssa", "202600131"}, {"descricao_ssa", "Original"}});
    const ssa::infra::sqlite::SqliteSsaImportWriter seedWriter(sqliteWriterAccess(), dbPath,
                                                               importColumns());
    REQUIRE(seedWriter.write(seedRows, 1, 0, false).rowsWritten == 1);
    {
        ssa::infra::sqlite::SqliteConnection connection(
            dbPath, ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
        REQUIRE(sqlite3_exec(connection.handle(), "PRAGMA user_version=2", nullptr, nullptr,
                             nullptr) == SQLITE_OK);
    }

    const auto workbook = inputDirectory / "future-schema.xlsx";
    writeWorkbook(
        workbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600132"), inlineCell("B2", "ASE"),
                    inlineCell("C2", "Must not publish"), inlineCell("D2", "2026-07-01")}));
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Full});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(std::filesystem::exists(workbook));
    REQUIRE_FALSE(std::filesystem::exists(inputDirectory / "processadas" / workbook.filename()));
    ssa::infra::sqlite::SqliteConnection verification(dbPath,
                                                      ssa::infra::sqlite::SqliteOpenMode::ReadOnly);
    REQUIRE(scalarText(verification.handle(), "PRAGMA integrity_check") == "ok");
    REQUIRE(scalarInt(verification.handle(), "PRAGMA user_version") == 2);
    REQUIRE(scalarInt(verification.handle(),
                      "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600131'") == 1);
    REQUIRE(scalarInt(verification.handle(),
                      "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600132'") == 0);
}

TEST_CASE("external import consolidates its staged copy and preserves the selected source") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "external";
    const auto inputDirectory = root / "docs_entrada";
    const auto processedDirectory = inputDirectory / "processadas";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto source = sourceDirectory / "selected.xlsx";
    writeWorkbook(
        source,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600122"), inlineCell("B2", "ASE"),
                    inlineCell("C2", "Import externo"), inlineCell("D2", "2026-07-01")}));

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    ssa::ports::ImportExternalFilesRequest request;
    request.files = {source};
    const auto result = port.importExternalFiles(request);

    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(std::filesystem::exists(source));
    REQUIRE(directWorkbookCount(inputDirectory) == 0);
    REQUIRE(directWorkbookCount(processedDirectory) == 1);
    REQUIRE(std::filesystem::exists(processedDirectory / source.filename()));
}

TEST_CASE("spreadsheet import workflow preserves unicode paths") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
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

TEST_CASE("spreadsheet import workflow maps sparse xlsx cells by cell reference") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "source";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());

    const auto workbook = sourceDirectory / "sparse.xlsx";
    writeWorkbook(workbook,
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                          inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao"),
                          inlineCell("E1", "Setor Executor")}) +
                      row(2, {inlineCell("A2", "202600777"), inlineCell("B2", "ASE"),
                              inlineCell("C2", "Linha esparsa"), inlineCell("D2", "2026-07-01"),
                              inlineCell("E2", "MEL9")}));

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    ssa::ports::ImportExternalFilesRequest request;
    request.files = {workbook};

    const auto result = port.importExternalFiles(request);

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);

    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "SELECT setor_executor FROM ssa_table WHERE numero_ssa='202600777'") ==
            "MEL9");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("spreadsheet import workflow reports xlsx read failure cause") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "source";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());

    const auto workbook = sourceDirectory / "broken.xlsx";
    std::ofstream output(workbook);
    output << "not a zip package";
    output.close();

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    ssa::ports::ImportExternalFilesRequest request;
    request.files = {workbook};

    const auto result = port.importExternalFiles(request);

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(result.warning);
    REQUIRE(result.message.find("failed=1") != std::string::npos);
    REQUIRE(result.message.find("rejected=0") != std::string::npos);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->failed == 1);
    REQUIRE(result.importSummary->files.front().status == ssa::ports::ImportFileStatus::Failed);
    REQUIRE(result.importSummary->files.front().reason == "operation_failed");
    REQUIRE(result.message.find("file=broken.xlsx") != std::string::npos);
    REQUIRE(result.diagnostic.find("file=broken.xlsx") != std::string::npos);
    REQUIRE(result.diagnostic.find("cannot read xlsx zip package") != std::string::npos);
}

TEST_CASE("external import isolates a broken workbook and keeps sibling rows") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "Telegram Desktop";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto header =
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")});
    const auto goodWorkbook = sourceDirectory / "Em Execucao_ok.xlsx";
    const auto brokenWorkbook = sourceDirectory / "Em Execucao_broken.xlsx";
    writeWorkbook(goodWorkbook,
                  header +
                      row(2, {inlineCell("A2", "202600901"), inlineCell("B2", "APV"),
                              inlineCell("C2", "Sibling ok"), inlineCell("D2", "2026-07-01")}));
    std::ofstream brokenOutput(brokenWorkbook, std::ios::binary | std::ios::trunc);
    brokenOutput << "not a zip package";
    brokenOutput.close();

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    const auto result = port.importExternalFiles({.files = {goodWorkbook, brokenWorkbook}});

    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE_FALSE(result.warning);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->accepted == 1);
    REQUIRE(result.importSummary->rejected == 0);
    REQUIRE(result.importSummary->failed == 1);
    REQUIRE(result.importSummary->files[0].status == ssa::ports::ImportFileStatus::Applied);
    REQUIRE(result.importSummary->files[1].status == ssa::ports::ImportFileStatus::Failed);
    REQUIRE(result.importSummary->files[1].reason == "operation_failed");
    REQUIRE(std::ranges::none_of(
        result.importSummary->files,
        [](const ssa::ports::ImportFileResult& file) { return file.reason == "batch_rejected"; }));
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 1);
    REQUIRE(scalarText(db, "SELECT descricao_ssa FROM ssa_table WHERE numero_ssa = '202600901'") ==
            "Sibling ok");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("external import preserves partial batch for telegram desktop folder paths",
          "[telegram][.]") {
    const auto fixtureDirectory = qEnvironmentVariable("SSA_TELEGRAM_FIXTURE_DIR");
    if (fixtureDirectory.isEmpty()) {
        SKIP("SSA_TELEGRAM_FIXTURE_DIR is not configured");
    }
    const auto folder = ssa::qt::toFileSystemPath(fixtureDirectory);
    std::error_code error;
    if (!std::filesystem::is_directory(folder, error) || error) {
        SKIP("telegram fixture folder is unavailable on this machine");
    }

    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());

    std::vector<std::filesystem::path> workbooks;
    for (const auto& entry : std::filesystem::directory_iterator(folder, error)) {
        if (error) {
            SKIP("cannot enumerate telegram fixture folder");
        }
        if (entry.is_regular_file() && entry.path().extension() == ".xlsx") {
            workbooks.push_back(entry.path());
        }
    }
    if (workbooks.empty()) {
        SKIP("telegram fixture folder has no xlsx workbooks");
    }

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    const auto result = port.importExternalFiles({.files = workbooks});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.importSummary.has_value());
    const auto& summary = *result.importSummary;
    REQUIRE(summary.files.size() == workbooks.size());
    REQUIRE(std::ranges::none_of(summary.files, [](const ssa::ports::ImportFileResult& file) {
        return file.reason == "batch_rejected";
    }));
    if (summary.rejected > 0 && summary.accepted > 0) {
        REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
        REQUIRE(result.warning);
    }
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == static_cast<int>(summary.inserts));
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("classification message does not rewrite counter-like workbook names") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "source";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());

    const auto workbook = sourceDirectory / "x ignored=9 rejected=8 failed_files=7 error=tail.xlsx";
    writeWorkbook(workbook, row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                                    inlineCell("C1", "Descricao da SSA")}) +
                                row(2, {inlineCell("A2", "202600504"), inlineCell("B2", "ASE"),
                                        inlineCell("C2", "Sem coluna de data")}));

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    const auto result = port.importExternalFiles({.files = {workbook}});

    const std::string classification = " ignored=0 rejected=1 failed_files=0";
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Rejected);
    REQUIRE(result.message.find("file=x ignored=9 rejected=8 failed_files=7 error=tail.xlsx") !=
            std::string::npos);
    REQUIRE(result.message.ends_with(classification));
    requireClassificationMessage(result);
}

TEST_CASE("spreadsheet import workflow processes more than 64 discovered files") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    for (std::size_t index = 0; index < 65; ++index) {
        const auto workbook = inputDirectory / ("source_" + std::to_string(index) + ".xlsx");
        writeWorkbook(
            workbook,
            row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                    inlineCell("C1", "Data Cadastro")}) +
                row(2, {inlineCell("A2", std::to_string(202600000 + index)),
                        inlineCell("B2", "Windowed import"), inlineCell("C2", "2026-07-14")}));
    }
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    std::vector<ssa::ports::WorkflowProgress> progress;
    ssa::ports::RescanRequest request{ssa::ports::RescanMode::Incremental};
    request.progress = [&](const auto& update) { progress.push_back(update); };

    const auto result = port.rescan(request);

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->discovered == 65);
    REQUIRE(result.importSummary->inserts == 65);
    REQUIRE_FALSE(progress.empty());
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
        return update.stage == ssa::ports::WorkflowProgressStage::Consolidating &&
               update.percentage == 95;
    });
    REQUIRE(publishing != progress.end());
    REQUIRE(consolidating != progress.end());
    CHECK(publishing < consolidating);
    CHECK(consolidating < progress.end() - 1);
    REQUIRE(directWorkbookCount(inputDirectory / "processadas") == 65);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 65);
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("full rescan progress follows processing order across root and processed files") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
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
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 2);
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("external import of more than 64 unchanged files reports no changes") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "external";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    std::vector<std::filesystem::path> files;
    for (std::size_t index = 0; index < 65; ++index) {
        const auto workbook = sourceDirectory / ("unchanged_" + std::to_string(index) + ".xlsx");
        writeWorkbook(workbook,
                      row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                              inlineCell("C1", "Data Cadastro")}) +
                          row(2, {inlineCell("A2", std::to_string(202602000 + index)),
                                  inlineCell("B2", "Unchanged windowed import"),
                                  inlineCell("C2", "2026-07-14")}));
        files.push_back(workbook);
    }
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns(), false);
    REQUIRE(port.importExternalFiles({.files = files}).status ==
            ssa::ports::WorkflowStatus::Succeeded);

    const auto result = port.importExternalFiles({.files = files});

    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::NoChanges);
    REQUIRE(result.message.find("batches=2") != std::string::npos);
}

TEST_CASE("external import processes selected files in blocks of 64") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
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
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 65);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("external import preserves a failed second block after committing the first") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "external";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    std::vector<std::filesystem::path> files;
    files.reserve(65);
    for (std::size_t index = 0; index < 64; ++index) {
        const auto workbook = sourceDirectory / ("valid_" + std::to_string(index) + ".xlsx");
        writeWorkbook(workbook,
                      row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                              inlineCell("C1", "Data Cadastro")}) +
                          row(2, {inlineCell("A2", std::to_string(202601500 + index)),
                                  inlineCell("B2", "First block committed"),
                                  inlineCell("C2", "2026-07-14")}));
        setLocalModificationTime(workbook, 2026, 7, 14, 9, 0);
        files.push_back(workbook);
    }
    const auto invalid = sourceDirectory / "invalid_second_block.xlsx";
    std::ofstream invalidOutput(invalid);
    REQUIRE(invalidOutput.is_open());
    invalidOutput << "not a zip package";
    invalidOutput.close();
    // The newest file: the batches go oldest file first, so it lands in the second block.
    setLocalModificationTime(invalid, 2026, 7, 15, 9, 0);
    files.push_back(invalid);

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    const auto result = port.importExternalFiles({.files = files});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->discovered == 65);
    REQUIRE(result.importSummary->inserts == 64);
    REQUIRE(result.message.find("batches=2") != std::string::npos);
    REQUIRE(result.diagnostic.find("batch=2 file=invalid_second_block.xlsx") != std::string::npos);
    REQUIRE(directWorkbookCount(inputDirectory / "processadas") == 64);
    REQUIRE(std::filesystem::exists(invalid));

    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 64);
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("external import cancellation after the first block reports aggregate classification") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "external";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    std::vector<std::filesystem::path> files;
    files.reserve(65);
    for (std::size_t index = 0; index < 65; ++index) {
        const auto workbook = sourceDirectory / ("cancel_" + std::to_string(index) + ".xlsx");
        writeWorkbook(workbook,
                      row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                              inlineCell("C1", "Data Cadastro")}) +
                          row(2, {inlineCell("A2", std::to_string(202602000 + index)),
                                  inlineCell("B2", "Cancel after first block"),
                                  inlineCell("C2", "2026-07-14")}));
        files.push_back(workbook);
    }

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    std::stop_source stopSource;
    ssa::ports::ImportExternalFilesRequest request{.files = files};
    request.progress = [&](const auto& update) {
        if (update.stage == ssa::ports::WorkflowProgressStage::Consolidating &&
            update.currentFile == 64) {
            stopSource.request_stop();
        }
    };

    const auto result = port.importExternalFiles(request, stopSource.get_token());

    REQUIRE(stopSource.stop_requested());
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Canceled);
    REQUIRE(result.message.find("canceled batch=1") != std::string::npos);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->discovered == 65);
    REQUIRE(result.importSummary->accepted == 64);
    REQUIRE(result.importSummary->preserved == 65);
    REQUIRE(result.importSummary->files.size() == 65);
    REQUIRE(result.importSummary->files.back().status == ssa::ports::ImportFileStatus::Canceled);
    requireClassificationMessage(result);
}

TEST_CASE("external import continues after a failed middle block") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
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

    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 128);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa LIKE '2026021%'") == 64);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202602163'") == 1);
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("progress callback failure does not alter import commit or consolidation") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "external";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    const auto workbook = sourceDirectory / "callback_failure.xlsx";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    writeWorkbook(workbook, row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                                    inlineCell("C1", "Data Cadastro")}) +
                                row(2, {inlineCell("A2", "202603001"),
                                        inlineCell("B2", "Observer failure must not alter import"),
                                        inlineCell("C2", "2026-07-14")}));

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    ssa::ports::ImportExternalFilesRequest request{.files = {workbook}};
    request.progress = [calls = 0](const auto&) mutable {
        if (++calls == 1) {
            throw std::runtime_error("progress observer failed");
        }
    };

    const auto result = port.importExternalFiles(request);

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->inserts == 1);
    REQUIRE(directWorkbookCount(inputDirectory / "processadas") == 1);
    REQUIRE(std::filesystem::exists(workbook));
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 1);
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("spreadsheet import workflow reports missing selected file metadata as failed") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.importExternalFiles({.files = {root / "missing.xlsx"}});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(result.message.find("file_size_unavailable") != std::string::npos);
    REQUIRE_FALSE(result.diagnostic.empty());
    REQUIRE_FALSE(std::filesystem::exists(dbPath));
}

TEST_CASE("import file stager accepts exactly 64 files") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "source";
    const auto inputDirectory = root / "docs_entrada";
    std::filesystem::create_directories(sourceDirectory);
    std::vector<std::filesystem::path> files;
    for (std::size_t index = 0; index < 64; ++index) {
        const auto source = sourceDirectory / ("source_" + std::to_string(index) + ".xlsx");
        createSparseFile(source, 0);
        files.push_back(source);
    }

    const ssa::infra::importing::ImportFileStager stager(inputDirectory);
    const auto result = stager.stageExternalFiles(files);

    REQUIRE(result.rejectionReason.empty());
    REQUIRE(result.failedCopies == 0);
    REQUIRE(result.files.size() == 64);
}

TEST_CASE("import file stager processes externally selected files in blocks of 64") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "source";
    const auto inputDirectory = root / "docs_entrada";
    std::filesystem::create_directories(sourceDirectory);
    std::vector<std::filesystem::path> files;
    for (std::size_t index = 0; index < 65; ++index) {
        const auto source = sourceDirectory / ("source_" + std::to_string(index) + ".xlsx");
        createSparseFile(source, 0);
        files.push_back(source);
    }

    const ssa::infra::importing::ImportFileStager stager(inputDirectory);
    const auto result = stager.stageExternalFiles(files);

    REQUIRE(result.rejectionReason.empty());
    REQUIRE(result.files.size() == 65);
    REQUIRE(result.failedCopies == 0);
    REQUIRE(directWorkbookCount(inputDirectory) == 65);
}

TEST_CASE("input file stager inventories 1769 xlsx files without a quantity rejection") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto inputDirectory =
        std::filesystem::path{tempDir.path().toStdString()} / "docs_entrada";
    std::filesystem::create_directories(inputDirectory);
    for (std::size_t index = 0; index < 1'769; ++index) {
        createSparseFile(inputDirectory / ("source_" + std::to_string(index) + ".xlsx"), 0);
    }

    const ssa::infra::importing::ImportFileStager stager(inputDirectory);
    const auto result = stager.stageInputFiles();

    REQUIRE(result.rejectionReason.empty());
    REQUIRE(result.discoveredXlsxSources.size() == 1'769);
    REQUIRE(result.files.size() == 1'769);
}

TEST_CASE("input file stager removes abandoned owned staging artifacts") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto inputDirectory =
        std::filesystem::path{tempDir.path().toStdString()} / "docs_entrada";
    std::filesystem::create_directories(inputDirectory);
    createSparseFile(inputDirectory / ".ssa-staged-crashed_123_0.xlsx", 1);
    createSparseFile(inputDirectory / "pending.xlsx", 1);

    const ssa::infra::importing::ImportFileStager stager(inputDirectory);
    const auto result = stager.stageInputFiles();

    REQUIRE(result.rejectionReason.empty());
    REQUIRE(result.files.size() == 1);
    REQUIRE(result.files.front().workbookPath == inputDirectory / "pending.xlsx");
    REQUIRE_FALSE(std::filesystem::exists(inputDirectory / ".ssa-staged-crashed_123_0.xlsx"));
}

TEST_CASE("input file stager leaves a folder that carries a staging name") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto inputDirectory = ssa::qt::toFileSystemPath(tempDir.path()) / "docs_entrada";
    const auto folder = inputDirectory / ".ssa-staged-x_1_0.xlsx";
    std::filesystem::create_directories(folder / "inside");
    createSparseFile(inputDirectory / "pending.xlsx", 1);

    const ssa::infra::importing::ImportFileStager stager(inputDirectory);
    const auto result = stager.stageInputFiles();

    INFO(result.diagnostic);
    REQUIRE(result.rejectionReason.empty());
    REQUIRE(result.files.size() == 1);
    REQUIRE(std::filesystem::exists(folder / "inside"));
}

TEST_CASE("input file stager treats an interrupted staging copy as a staging artifact") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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

TEST_CASE("import extension check lowercases ASCII and keeps UTF-8 intact") {
    using ssa::infra::importing::lowercaseExtension;
    REQUIRE(lowercaseExtension("Relatorio.XLSX") == ".xlsx");
    REQUIRE(lowercaseExtension("relatorio.v1.Xls") == ".xls");
    REQUIRE(lowercaseExtension("sem_extensao").empty());
    // Outside the Windows ANSI code page: path::string() would throw there.
    const std::filesystem::path unusual{std::u8string{u8"planilha.x\u0141S"}};
    REQUIRE(lowercaseExtension(unusual) == ".x\xC5\x81s");
}

TEST_CASE("input file stager keeps the tagged staging copies of another database") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto inputDirectory =
        std::filesystem::path{tempDir.path().toStdString()} / "docs_entrada";
    std::filesystem::create_directories(inputDirectory);
    const auto own = inputDirectory / ".ssa-staged@aaaaaaaaaaaa-mine_123_0.xlsx";
    const auto foreign = inputDirectory / ".ssa-staged@bbbbbbbbbbbb-theirs_123_0.xlsx";
    const auto untagged = inputDirectory / ".ssa-staged-old_123_0.xlsx";
    createSparseFile(own, 1);
    createSparseFile(foreign, 1);
    createSparseFile(untagged, 1);
    createSparseFile(inputDirectory / "pending.xlsx", 1);

    const ssa::infra::importing::ImportFileStager stager(inputDirectory, {}, "aaaaaaaaaaaa");
    const auto result = stager.stageInputFiles();

    // Another database sharing docs_entrada may still have to consolidate its copy, and it is
    // not an input of this one either.
    REQUIRE(result.rejectionReason.empty());
    REQUIRE(result.files.size() == 1);
    REQUIRE(result.files.front().workbookPath == inputDirectory / "pending.xlsx");
    REQUIRE_FALSE(std::filesystem::exists(own));
    REQUIRE_FALSE(std::filesystem::exists(untagged));
    REQUIRE(std::filesystem::exists(foreign));
}

TEST_CASE("a second database rescan leaves the first database's journaled staging copy") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), firstDb,
                                                           importColumns());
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

TEST_CASE("the staging tag names a database file whatever path spelling opens it") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = ssa::qt::toFileSystemPath(tempDir.path());
    std::filesystem::create_directories(root / "real" / "data");
    const auto database = root / "real" / "data" / "ssas.db";
    createSparseFile(database, 1);
    using ssa::infra::importing::stagingOwnerFor;

    REQUIRE(stagingOwnerFor(database) == stagingOwnerFor(root / "real" / "." / "data" / "ssas.db"));
    REQUIRE(stagingOwnerFor(database) != stagingOwnerFor(root / "other" / "ssas.db"));
    std::error_code linkError;
    std::filesystem::create_directory_symlink(root / "real", root / "link", linkError);
    if (linkError) {
        SKIP("directory symlinks are unavailable: " << linkError.message());
    }
    REQUIRE(stagingOwnerFor(database) == stagingOwnerFor(root / "link" / "data" / "ssas.db"));
}

TEST_CASE("external import tags its staging copies with the importing database") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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
TEST_CASE("workflow reports an abandoned staging artifact that cannot be removed") {
    if (::geteuid() == 0) {
        SKIP("permission cleanup failure cannot be simulated as root");
    }
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto inputDirectory =
        std::filesystem::path{tempDir.path().toStdString()} / "docs_entrada";
    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "data" / "ssas.db";
    const auto abandoned = inputDirectory / ".ssa-staged-crashed_123_0.xlsx";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    createSparseFile(abandoned, 1);
    std::filesystem::permissions(
        inputDirectory, std::filesystem::perms::owner_read | std::filesystem::perms::owner_exec,
        std::filesystem::perm_options::replace);
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    std::filesystem::permissions(inputDirectory, std::filesystem::perms::owner_all,
                                 std::filesystem::perm_options::replace);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(result.message.find("staging_cleanup_failed") != std::string::npos);
    requireClassificationMessage(result);
    REQUIRE(result.diagnostic.find("operation=remove_abandoned_staging") != std::string::npos);
    REQUIRE(result.diagnostic.find(
                "path=" + (std::filesystem::weakly_canonical(inputDirectory) / abandoned.filename())
                              .string()) != std::string::npos);
    REQUIRE(result.diagnostic.find("error=") != std::string::npos);
    REQUIRE(result.diagnostic.find("pending=true") != std::string::npos);
    REQUIRE(std::filesystem::exists(abandoned));
}
#endif

TEST_CASE("spreadsheet import workflow rejects a second instance before discovery") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    QLockFile heldLock(ssa::qt::toQString(root / ".ssa_import.lock"));
    heldLock.setStaleLockTime(0);
    REQUIRE(heldLock.tryLock(0));
    const auto workbook = inputDirectory / "pending.xlsx";
    std::filesystem::create_directories(inputDirectory);
    createSparseFile(workbook, 0);
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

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
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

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

TEST_CASE("spreadsheet import corpus lock resolves input directory symlink aliases") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto realParent = root / "real";
    const auto inputDirectory = realParent / "docs_entrada";
    const auto parentAlias = root / "input_alias";
    const auto inputAlias = parentAlias / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::error_code error;
    std::filesystem::create_directory_symlink(realParent, parentAlias, error);
    if (error) {
        SKIP("symbolic links are unavailable in this environment");
    }
    createSparseFile(inputDirectory / "pending.xlsx", 0);
    QLockFile heldLock(ssa::qt::toQString(realParent / ".ssa_import.lock"));
    heldLock.setStaleLockTime(0);
    REQUIRE(heldLock.tryLock(0));

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputAlias, dbPath, importColumns());
    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(result.message.starts_with("import_already_running"));
    requireClassificationMessage(result);
    REQUIRE(std::filesystem::exists(inputDirectory / "pending.xlsx"));
    REQUIRE_FALSE(std::filesystem::exists(dbPath));
}

TEST_CASE("spreadsheet import freezes the canonical corpus behind a parent symlink") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(parentAlias / "docs_entrada", dbPath,
                                                              importColumns());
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

TEST_CASE("spreadsheet import rejects a second input root targeting the same database") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto firstInput = root / "first" / "docs_entrada";
    const auto secondInput = root / "second" / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(firstInput);
    std::filesystem::create_directories(secondInput);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto databaseLockPath = databaseImportLockPathForTest(dbPath);
    QLockFile heldLock(ssa::qt::toQString(databaseLockPath));
    heldLock.setStaleLockTime(0);
    REQUIRE(heldLock.tryLock(0));
    createSparseFile(secondInput / "pending.xlsx", 0);

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(secondInput, dbPath, importColumns());
    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(result.message.starts_with("database_write_lock_failed"));
    requireClassificationMessage(result);
    REQUIRE(std::filesystem::exists(secondInput / "pending.xlsx"));
    REQUIRE_FALSE(std::filesystem::exists(dbPath));
}

TEST_CASE("sqlite mutators fail closed while the import database lock is held") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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

TEST_CASE("spreadsheet import lock resolves database symlink aliases") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "input" / "docs_entrada";
    const auto databasePath = root / "data" / "ssas.db";
    const auto aliasPath = root / "aliases" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(databasePath.parent_path());
    std::filesystem::create_directories(aliasPath.parent_path());
    std::ofstream{databasePath}.close();
    std::error_code error;
    std::filesystem::create_symlink(databasePath, aliasPath, error);
    if (error) {
        SKIP("symbolic links are unavailable in this environment");
    }

    QLockFile heldLock(ssa::qt::toQString(databaseImportLockPathForTest(databasePath)));
    heldLock.setStaleLockTime(0);
    REQUIRE(heldLock.tryLock(0));
    createSparseFile(inputDirectory / "pending.xlsx", 0);

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, aliasPath,
                                                              importColumns());
    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(result.message.starts_with("database_write_lock_failed"));
    requireClassificationMessage(result);
    REQUIRE(std::filesystem::exists(inputDirectory / "pending.xlsx"));
}

TEST_CASE("spreadsheet import recreates a renamed database without deleting the backup") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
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

TEST_CASE("external import lock failure preserves the selected file inventory") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "alternate.sqlite";
    const auto first = root / "first.xlsx";
    const auto second = root / "second.xlsx";
    createSparseFile(first, 0);
    createSparseFile(second, 0);
    QLockFile heldLock(ssa::qt::toQString(root / ".ssa_import.lock"));
    heldLock.setStaleLockTime(0);
    REQUIRE(heldLock.tryLock(0));
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.importExternalFiles({.files = {first, second}});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(result.message.starts_with("import_already_running"));
    REQUIRE_FALSE(result.diagnostic.empty());
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->discovered == 2);
    REQUIRE(result.importSummary->rejected == 0);
    REQUIRE(result.importSummary->ignored == 0);
    REQUIRE(result.importSummary->failed == 2);
    REQUIRE(result.importSummary->preserved == 2);
    REQUIRE(result.importSummary->files.size() == 2);
    REQUIRE(result.importSummary->files[0].source == "first.xlsx");
    REQUIRE(result.importSummary->files[0].status == ssa::ports::ImportFileStatus::Failed);
    REQUIRE(result.importSummary->files[1].source == "second.xlsx");
    REQUIRE(result.importSummary->files[1].status == ssa::ports::ImportFileStatus::Failed);
    requireClassificationMessage(result);
    REQUIRE_FALSE(std::filesystem::exists(dbPath));
}

TEST_CASE("database write lock failure preserves its public error code") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "alternate.sqlite";
    const auto source = root / "selected.xlsx";
    createSparseFile(source, 0);
    QLockFile heldDatabaseLock(ssa::qt::toQString(databaseImportLockPathForTest(dbPath)));
    heldDatabaseLock.setStaleLockTime(0);
    REQUIRE(heldDatabaseLock.tryLock(0));
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.importExternalFiles({.files = {source}});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(result.message.starts_with("database_write_lock_failed"));
    REQUIRE(result.diagnostic.find("database write lock") != std::string::npos);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->preserved == 1);
    requireClassificationMessage(result);
    REQUIRE_FALSE(std::filesystem::exists(dbPath));
}

#ifndef _WIN32
TEST_CASE("external import lock permission failure includes a technical diagnostic") {
    if (::geteuid() == 0) {
        SKIP("permission lock failure cannot be simulated as root");
    }
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "alternate.sqlite";
    const auto source = root / "selected.xlsx";
    createSparseFile(source, 0);
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    std::filesystem::permissions(
        root, std::filesystem::perms::owner_read | std::filesystem::perms::owner_exec,
        std::filesystem::perm_options::replace);

    const auto result = port.importExternalFiles({.files = {source}});

    std::filesystem::permissions(root, std::filesystem::perms::owner_all,
                                 std::filesystem::perm_options::replace);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(result.message.starts_with("import_lock_failed"));
    REQUIRE_FALSE(result.diagnostic.empty());
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->discovered == 1);
    REQUIRE(result.importSummary->preserved == 1);
    REQUIRE(result.importSummary->files.front().source == "selected.xlsx");
    requireClassificationMessage(result);
    REQUIRE_FALSE(std::filesystem::exists(dbPath));
}
#endif

TEST_CASE("spreadsheet import workflow holds the corpus lock until an alternate database import "
          "finishes") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    REQUIRE(writer.write({}, 0, 0, false).rowsWritten == 0);
    ssa::infra::sqlite::SqliteConnection blocker(dbPath,
                                                 ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
    REQUIRE(sqlite3_exec(blocker.handle(), "BEGIN EXCLUSIVE", nullptr, nullptr, nullptr) ==
            SQLITE_OK);
    const auto writerBusyEntered =
        std::make_shared<ssa::infra::sqlite::SqliteSsaImportWriter::SynchronizationSemaphore>(0);
    ssa::infra::importing::SpreadsheetImportWorkflowPort::SynchronizationSignals synchronization;
    synchronization.writerBusyEntered = writerBusyEntered;
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(
        inputDirectory, dbPath, importColumns(), true, synchronization);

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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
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
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(root / "docs_entrada", dbPath,
                                                              importColumns(), false);

    const auto result = port.importExternalFiles({.files = {path}});

    INFO(result.message << " | " << result.diagnostic);
    REQUIRE(result.ok());
    REQUIRE(result.message.find("too large") == std::string::npos);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "SELECT descricao_ssa FROM ssa_table WHERE numero_ssa='202600777'") ==
            "Large report");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("spreadsheet import workflow rejects files larger than 128 MiB before staging") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    constexpr std::uintmax_t maxFileBytes = 128ULL * 1024ULL * 1024ULL;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto source = root / "oversized.xlsx";
    const auto blockedInputPath = root / "input-is-a-file";
    const auto dbPath = root / "data" / "ssas.db";
    createSparseFile(source, maxFileBytes + 1);
    createSparseFile(blockedInputPath, 1);
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(blockedInputPath, dbPath,
                                                              importColumns());
    ssa::ports::ImportExternalFilesRequest request;
    request.files = {source};

    const auto result = port.importExternalFiles(request);

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Rejected);
    REQUIRE(result.message.find("file_too_large max_bytes=134217728") != std::string::npos);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->rejected == 1);
    REQUIRE(result.importSummary->ignored == 0);
    REQUIRE(result.importSummary->failed == 0);
    REQUIRE_FALSE(std::filesystem::exists(dbPath));
}

TEST_CASE("spreadsheet import workflow rejects batches larger than 1 GiB before staging") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    constexpr std::uintmax_t maxFileBytes = 128ULL * 1024ULL * 1024ULL;
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "source";
    const auto blockedInputPath = root / "input-is-a-file";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    createSparseFile(blockedInputPath, 1);
    ssa::ports::ImportExternalFilesRequest request;
    for (std::size_t index = 0; index < 9; ++index) {
        const auto source = sourceDirectory / ("part_" + std::to_string(index) + ".xlsx");
        createSparseFile(source, maxFileBytes);
        request.files.push_back(source);
    }
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(blockedInputPath, dbPath,
                                                              importColumns());

    const auto result = port.importExternalFiles(request);

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Rejected);
    REQUIRE(result.message.find("batch_too_large max_bytes=1073741824") != std::string::npos);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->rejected == 9);
    REQUIRE(result.importSummary->ignored == 0);
    REQUIRE(result.importSummary->failed == 0);
    REQUIRE_FALSE(std::filesystem::exists(dbPath));
}

TEST_CASE("P86 rescan staging has no total size limit across the input and processed folders") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());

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

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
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

    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600011'") == 0);
    // Like the Python app's new database: the second full rescan restarts ids and sequence.
    REQUIRE(scalarInt(db, "SELECT id FROM ssa_table") == 1);
    REQUIRE(scalarInt(db, "SELECT seq FROM sqlite_sequence WHERE name='ssa_table'") == 1);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("full rescan publishes the analytics sidecar with the database") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto header =
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")});
    writeWorkbook(inputDirectory / "first.xlsx",
                  header + row(2, {inlineCell("A2", "202600020"), inlineCell("B2", "SPG"),
                                   inlineCell("C2", "Primeira"), inlineCell("D2", "2026-07-01")}));
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    const auto first = port.rescan({ssa::ports::RescanMode::Full});
    INFO(first.message);
    INFO(first.diagnostic);
    REQUIRE(first.ok());
    writeWorkbook(inputDirectory / "second.xlsx",
                  header + row(2, {inlineCell("A2", "202600021"), inlineCell("B2", "APG"),
                                   inlineCell("C2", "Segunda"), inlineCell("D2", "2026-07-02")}));

    const auto second = port.rescan({ssa::ports::RescanMode::Full});

    INFO(second.diagnostic);
    REQUIRE(second.ok());
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 2);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM sqlite_master "
                          "WHERE name LIKE '%activity_analytics%'") == 0);
    ssa::infra::sqlite::SqliteActivityAnalyticsProjection::attachSidecar(db);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM activity_analytics_snapshot") == 6);
    // The published analytics describe the published rows, not the first rescan.
    REQUIRE(scalarText(db, "SELECT source_fingerprint FROM activity_analytics_snapshot "
                           "WHERE metric='pending'") ==
            ssa::infra::sqlite::SqliteActivityAnalyticsProjection::canonicalSourceFingerprint(
                db, "ssa_table"));
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("full rescan leaves legacy XLS pending and imports valid XLSX") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    ssa::infra::importing::ResolvedSsaImportRows previous;
    previous.rows.push_back(
        {{"numero_ssa", "202600399"}, {"situacao", "ASE"}, {"descricao_ssa", "Anterior"}});
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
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
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Full});

    REQUIRE(result.ok());
    REQUIRE(std::filesystem::exists(legacy));
    REQUIRE(std::filesystem::exists(inputDirectory / "processadas" / "valid.xlsx"));
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600399'") == 0);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600400'") == 1);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}
#ifndef _WIN32
TEST_CASE("full rescan rejects a symlinked processed directory without clearing the database") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto outsideDirectory = root / "outside";
    const auto seedDirectory = root / "seed";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(outsideDirectory);
    std::filesystem::create_directories(seedDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto seedWorkbook = seedDirectory / "seed.xlsx";
    writeWorkbook(
        seedWorkbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600126"), inlineCell("B2", "ASE"),
                    inlineCell("C2", "Linha preservada"), inlineCell("D2", "2026-07-01")}));
    writeWorkbook(outsideDirectory / "outside.xlsx",
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                          inlineCell("C1", "Descricao da SSA")}) +
                      row(2, {inlineCell("A2", "202600127"), inlineCell("B2", "ASE"),
                              inlineCell("C2", "Fora da entrada")}));
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    ssa::ports::ImportExternalFilesRequest seedRequest;
    seedRequest.files = {seedWorkbook};
    REQUIRE(port.importExternalFiles(seedRequest).ok());
    REQUIRE(std::filesystem::remove_all(inputDirectory / "processadas") > 0);
    REQUIRE_FALSE(std::filesystem::exists(inputDirectory / "processadas"));
    std::filesystem::create_directory_symlink(outsideDirectory, inputDirectory / "processadas");

    const auto result = port.rescan({ssa::ports::RescanMode::Full});

    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Rejected);
    REQUIRE(result.message.find("processed_directory_symlink") != std::string::npos);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->discovered == 1);
    REQUIRE(result.importSummary->pending == 1);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600126'") == 1);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
    REQUIRE(std::filesystem::exists(outsideDirectory / "outside.xlsx"));
}
#endif

TEST_CASE("full rescan rejects empty input without clearing the database") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    ssa::infra::importing::ResolvedSsaImportRows previous;
    previous.rows.push_back({{"numero_ssa", "202600401"}, {"descricao_ssa", "Anterior"}});
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    REQUIRE(writer.write(previous, 1, 0, false).rowsWritten == 1);

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    const auto result = port.rescan({ssa::ports::RescanMode::Full});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Rejected);
    REQUIRE(result.message.find("no_importable_files") != std::string::npos);
    requireClassificationMessage(result);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600401'") == 1);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("incremental import exposes truthful per-file and aggregate summary") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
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

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto workbook = inputDirectory / "unknown-header.xlsx";
    writeWorkbook(workbook, row(1, {inlineCell("A1", "Unknown A"), inlineCell("B1", "Unknown B")}));

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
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
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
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

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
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
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600602'") == 1);
    REQUIRE(result.message.find("ignored=1") != std::string::npos);
    REQUIRE(result.message.find("failed_files=0") != std::string::npos);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("incremental cancellation before publication preserves the original database") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto processedDirectory = inputDirectory / "processadas";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto firstWorkbook = inputDirectory / "a-first.xlsx";
    writeWorkbook(
        firstWorkbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600603"), inlineCell("B2", "ASE"),
                    inlineCell("C2", "Committed before cancel"), inlineCell("D2", "2026-07-01")}));
    const auto secondWorkbook = inputDirectory / "b-second.xlsx";
    writeWorkbook(
        secondWorkbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600604"), inlineCell("B2", "ASE"),
                    inlineCell("C2", "Canceled second"), inlineCell("D2", "2026-07-01")}));

    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows previous;
    previous.rows.push_back({{"numero_ssa", "202600605"}, {"descricao_ssa", "Original"}});
    REQUIRE(writer.write(previous, 1, 0, false).rowsWritten == 1);

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    std::stop_source stopSource;
    stopSource.request_stop();
    const auto result = port.rescan({ssa::ports::RescanMode::Incremental}, stopSource.get_token());

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Canceled);
    REQUIRE_FALSE(std::filesystem::exists(processedDirectory / firstWorkbook.filename()));
    REQUIRE_FALSE(std::filesystem::exists(processedDirectory / secondWorkbook.filename()));
    REQUIRE_FALSE(std::filesystem::exists(inputDirectory / "processadas" / "nosurvivor" /
                                          firstWorkbook.filename()));
    REQUIRE(std::filesystem::exists(firstWorkbook));
    REQUIRE(std::filesystem::exists(secondWorkbook));
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600605'") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600603'") == 0);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600604'") == 0);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("incremental cancellation during snapshot publication preserves the original database") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    const auto workbook = inputDirectory / "during-publication.xlsx";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    writeWorkbook(workbook, row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                                    inlineCell("C1", "Descricao da SSA"),
                                    inlineCell("D1", "Data de emissao")}) +
                                row(2, {inlineCell("A2", "202600606"), inlineCell("B2", "ASE"),
                                        inlineCell("C2", "Canceled during publication"),
                                        inlineCell("D2", "2026-07-01")}));

    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows previous;
    previous.rows.push_back({{"numero_ssa", "202600607"}, {"descricao_ssa", "Original"}});
    REQUIRE(writer.write(previous, 1, 0, false).rowsWritten == 1);
    sqlite3* blocker = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &blocker) == SQLITE_OK);
    REQUIRE(sqlite3_exec(blocker, "PRAGMA journal_mode=DELETE", nullptr, nullptr, nullptr) ==
            SQLITE_OK);
    REQUIRE(sqlite3_exec(blocker, "BEGIN", nullptr, nullptr, nullptr) == SQLITE_OK);
    sqlite3_stmt* statement = nullptr;
    REQUIRE(sqlite3_prepare_v2(blocker, "SELECT COUNT(*) FROM ssa_table", -1, &statement,
                               nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_step(statement) == SQLITE_ROW);

    const auto snapshotLocked =
        std::make_shared<ssa::infra::sqlite::SqliteSsaImportWriter::SynchronizationSemaphore>(0);
    ssa::infra::importing::SpreadsheetImportWorkflowPort::SynchronizationSignals synchronization;
    synchronization.snapshotLocked = snapshotLocked;
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(
        inputDirectory, dbPath, importColumns(), true, synchronization);
    ssa::ports::RescanRequest request;
    request.mode = ssa::ports::RescanMode::Incremental;
    request.execution.sqliteBusyWait = std::chrono::milliseconds{3'000};
    std::stop_source stopSource;
    auto future = std::async(std::launch::async,
                             [&] { return port.rescan(request, stopSource.get_token()); });
    REQUIRE(snapshotLocked->try_acquire_for(kWorkerEventTimeout));
    stopSource.request_stop();
    const bool canceledPromptly =
        future.wait_for(std::chrono::milliseconds{500}) == std::future_status::ready;
    REQUIRE(sqlite3_finalize(statement) == SQLITE_OK);
    REQUIRE(sqlite3_exec(blocker, "ROLLBACK", nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_close(blocker) == SQLITE_OK);
    REQUIRE(future.wait_for(std::chrono::seconds{4}) == std::future_status::ready);
    const auto result = future.get();
    REQUIRE_FALSE(snapshotLocked->try_acquire());

    CHECK(canceledPromptly);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Canceled);
    REQUIRE(std::filesystem::exists(workbook));
    REQUIRE_FALSE(std::filesystem::exists(inputDirectory / "processadas" / workbook.filename()));
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600607'") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600606'") == 0);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
    REQUIRE_FALSE(std::filesystem::exists(dbPath.string() + "-journal"));
    REQUIRE_FALSE(std::filesystem::exists(dbPath.string() + "-wal"));
    REQUIRE_FALSE(std::filesystem::exists(dbPath.string() + "-shm"));
}

TEST_CASE("incremental rescan cancels promptly after SQLite busy is observed") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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

    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows previous;
    previous.rows.push_back({{"numero_ssa", "202600609"}, {"descricao_ssa", "Original"}});
    REQUIRE(writer.write(previous, 1, 0, false).rowsWritten == 1);

    ssa::infra::sqlite::SqliteConnection blocker(dbPath,
                                                 ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
    REQUIRE(sqlite3_exec(blocker.handle(), "PRAGMA journal_mode=DELETE", nullptr, nullptr,
                         nullptr) == SQLITE_OK);
    REQUIRE(sqlite3_exec(blocker.handle(), "BEGIN EXCLUSIVE", nullptr, nullptr, nullptr) ==
            SQLITE_OK);

    const auto writerBusyEntered =
        std::make_shared<ssa::infra::sqlite::SqliteSsaImportWriter::SynchronizationSemaphore>(0);
    ssa::infra::importing::SpreadsheetImportWorkflowPort::SynchronizationSignals synchronization;
    synchronization.writerBusyEntered = writerBusyEntered;
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(
        inputDirectory, dbPath, importColumns(), true, synchronization);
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

TEST_CASE("full rescan rejects an unrelated-only folder without clearing or moving the source") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    ssa::infra::importing::ResolvedSsaImportRows previous;
    previous.rows.push_back({{"numero_ssa", "202600402"}, {"descricao_ssa", "Anterior"}});
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    REQUIRE(writer.write(previous, 1, 0, false).rowsWritten == 1);
    const auto workbook = inputDirectory / "unknown-header.xlsx";
    writeWorkbook(workbook, row(1, {inlineCell("A1", "Unknown A"), inlineCell("B1", "Unknown B"),
                                    inlineCell("C1", "Unknown C")}) +
                                row(2, {inlineCell("A2", "one"), inlineCell("B2", "two"),
                                        inlineCell("C2", "three")}));

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    const auto result = port.rescan({ssa::ports::RescanMode::Full});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Rejected);
    REQUIRE(result.message.find("no_valid_rows") != std::string::npos);
    requireClassificationMessage(result);
    REQUIRE(std::filesystem::exists(workbook));
    REQUIRE_FALSE(std::filesystem::exists(inputDirectory / "processadas"));
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600402'") == 1);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("spreadsheet workflow rejects ambiguous positional headers without moving the source") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto workbook = inputDirectory / "ambiguous.xlsx";
    writeWorkbook(
        workbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Número da SSA Relacionada"),
                inlineCell("C1", "Numero SSA"), inlineCell("D1", "Descricao"),
                inlineCell("E1", "Data Cadastro")}) +
            row(2, {inlineCell("A2", "202600001"), inlineCell("B2", "202600002"),
                    inlineCell("C2", "202600003"), inlineCell("D2", "Colisao"),
                    inlineCell("E2", "2026-07-14")}));
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Rejected);
    REQUIRE(result.message.find("ambiguous_headers") != std::string::npos);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->rejected == 1);
    REQUIRE(result.importSummary->ignored == 0);
    REQUIRE(result.importSummary->failed == 0);
    REQUIRE(result.importSummary->files.front().reason == "ambiguous_headers");
    REQUIRE(std::filesystem::exists(workbook));
    REQUIRE_FALSE(std::filesystem::exists(inputDirectory / "processadas"));
}

TEST_CASE("spreadsheet workflow skips a cover sheet and imports the following data sheet") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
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
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->validRows == 2);
    REQUIRE(result.importSummary->inserts == 2);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 2);
    REQUIRE(scalarText(db, "SELECT descricao_ssa FROM ssa_table WHERE numero_ssa='202600321'") ==
            "Imported from sheet two");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("spreadsheet workflow rejects an unknown sheet after valid data") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto workbook = inputDirectory / "invalid-tail.xlsx";
    const auto valid = row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                               inlineCell("C1", "Data Cadastro")}) +
                       row(2, {inlineCell("A2", "202600323"), inlineCell("B2", "Must roll back"),
                               inlineCell("C2", "2026-07-14")});
    writeWorkbookSheets(workbook,
                        {valid, row(1, {inlineCell("A1", "Unexpected trailing report")}) +
                                    row(2, {inlineCell("A2", "free text without an SSA")})});
    ssa::infra::importing::ResolvedSsaImportRows seedRows;
    seedRows.rows.push_back({{"numero_ssa", "202600100"}, {"descricao_ssa", "Existing"}});
    const ssa::infra::sqlite::SqliteSsaImportWriter seedWriter(sqliteWriterAccess(), dbPath,
                                                               importColumns());
    REQUIRE(seedWriter.write(seedRows, 1, 0, false).rowsWritten == 1);
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Rejected);
    REQUIRE(std::filesystem::exists(workbook));
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 1);
    REQUIRE(scalarText(db, "SELECT descricao_ssa FROM ssa_table WHERE numero_ssa='202600100'") ==
            "Existing");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("spreadsheet workflow keeps rows of an unknown trailing sheet out of a mixed batch") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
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
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    INFO(result.message);
    REQUIRE(result.importSummary.has_value());
    const auto tailResult = std::ranges::find(result.importSummary->files, std::string{"tail.xlsx"},
                                              &ssa::ports::ImportFileResult::source);
    REQUIRE(tailResult != result.importSummary->files.end());
    CHECK(tailResult->status == ssa::ports::ImportFileStatus::Rejected);
    CHECK(tailResult->reason == "header_not_recognized");
    CHECK(std::filesystem::exists(tail));
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600323'") == 0);
    CHECK(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600324'") == 1);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("an unknown sheet blocks its workbook only when it has data, in any order") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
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
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns(), false);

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

TEST_CASE("import keeps and logs the first row of an SSA repeated in the same sheet") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    writeWorkbook(
        inputDirectory / "executors.xlsx",
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                inlineCell("C1", "Data Cadastro"), inlineCell("D1", "Responsavel na Execucao")}) +
            row(2, {inlineCell("A2", "202600326"), inlineCell("B2", "Same"),
                    inlineCell("C2", "2026-07-14"), inlineCell("D2", "FELIPE")}) +
            row(3, {inlineCell("A3", "202600326"), inlineCell("B3", "Same"),
                    inlineCell("C3", "2026-07-14"), inlineCell("D3", "PAULO")}));
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    struct WarningCapture final {
        static QStringList& lines() {
            static QStringList captured;
            return captured;
        }
        QtMessageHandler previous = qInstallMessageHandler(
            [](QtMsgType, const QMessageLogContext&, const QString& text) { lines() << text; });
        ~WarningCapture() {
            qInstallMessageHandler(previous);
            lines().clear();
        }
    } capture;

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    INFO(result.message);
    INFO(WarningCapture::lines().join('\n').toStdString());
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(result.message.find("conflicts=0") != std::string::npos);
    REQUIRE(WarningCapture::lines().contains(QStringLiteral(
        "Import repeated SSA, resolved by content: ssa=202600326 field=responsavel_execucao "
        "existing=\"FELIPE\" incoming=\"PAULO\" existing_file=\"executors.xlsx\" "
        "incoming_file=\"executors.xlsx\"")));
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "SELECT responsavel_execucao FROM ssa_table "
                           "WHERE numero_ssa='202600326'") == "PAULO");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("reprogramming report row label does not overwrite the reprogramming count") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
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
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "SELECT num_reprogramacoes FROM ssa_table "
                           "WHERE numero_ssa='202208352'") == "3");
    REQUIRE(scalarText(db, "SELECT total_de_reprogramacoes FROM ssa_table "
                           "WHERE numero_ssa='202208352'") == "3");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("deviation report row label does not overwrite the deviation count") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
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
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "SELECT numero_desvios FROM ssa_table WHERE numero_ssa='202208334'") ==
            "3");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("full rescan names the workbook that holds a duplicate conflict") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto header = row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                                inlineCell("C1", "Data Cadastro")});
    // Two workbooks of the same snapshot instant disagree on SSA 202600325.
    const auto first = inputDirectory / "A_SSA_14-07-2026_0145PM.xlsx";
    const auto conflicting = inputDirectory / "B_SSA_14-07-2026_0145PM.xlsx";
    writeWorkbook(first, header + row(2, {inlineCell("A2", "202600325"), inlineCell("B2", "First"),
                                          inlineCell("C2", "2026-07-14")}));
    writeWorkbook(conflicting,
                  header + row(2, {inlineCell("A2", "202600325"), inlineCell("B2", "Second"),
                                   inlineCell("C2", "2026-07-14")}));
    setLocalModificationTime(first, 2026, 7, 14, 13, 45);
    setLocalModificationTime(conflicting, 2026, 7, 14, 13, 45);
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    struct WarningCapture final {
        static QStringList& lines() {
            static QStringList captured;
            return captured;
        }
        QtMessageHandler previous = qInstallMessageHandler(
            [](QtMsgType, const QMessageLogContext&, const QString& text) { lines() << text; });
        ~WarningCapture() {
            qInstallMessageHandler(previous);
            lines().clear();
        }
    } capture;

    const auto result = port.rescan({ssa::ports::RescanMode::Full});

    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(result.message.find("duplicate_conflict") == std::string::npos);
    INFO(WarningCapture::lines().join('\n').toStdString());
    // The full rescan journals which workbooks disagreed and which value it kept.
    REQUIRE(WarningCapture::lines().contains(QStringLiteral(
        "Import repeated SSA, resolved by content: ssa=202600325 field=descricao_ssa "
        "existing=\"First\" incoming=\"Second\" "
        "existing_file=\"A_SSA_14-07-2026_0145PM.xlsx\" "
        "incoming_file=\"B_SSA_14-07-2026_0145PM.xlsx\"")));
}

TEST_CASE("spreadsheet workflow resolves an SSA repeated across worksheets by content") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto workbook = inputDirectory / "conflict.xlsx";
    const auto header = row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                                inlineCell("C1", "Data Cadastro")});
    writeWorkbookSheets(workbook,
                        {header + row(2, {inlineCell("A2", "202600324"), inlineCell("B2", "First"),
                                          inlineCell("C2", "2026-07-14")}),
                         header + row(2, {inlineCell("A2", "202600324"), inlineCell("B2", "Second"),
                                          inlineCell("C2", "2026-07-14")})});
    ssa::infra::importing::ResolvedSsaImportRows seedRows;
    seedRows.rows.push_back({{"numero_ssa", "202600100"}, {"descricao_ssa", "Existing"}});
    const ssa::infra::sqlite::SqliteSsaImportWriter seedWriter(sqliteWriterAccess(), dbPath,
                                                               importColumns());
    REQUIRE(seedWriter.write(seedRows, 1, 0, false).rowsWritten == 1);
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    // Each worksheet is a separate chunk, so the repeat is resolved against the stored row.
    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(result.message.find("conflicts=0") != std::string::npos);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 2);
    // Resolved by content, not by worksheet order: "Second" has the larger serialization.
    REQUIRE(scalarText(db, "SELECT descricao_ssa FROM ssa_table WHERE numero_ssa='202600324'") ==
            "Second");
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

TEST_CASE("full rescan keeps valid rows from mixed workbooks") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    ssa::infra::importing::ResolvedSsaImportRows previous;
    previous.rows.push_back({{"numero_ssa", "202600519"}, {"descricao_ssa", "Previous"}});
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    REQUIRE(writer.write(previous, 1, 0, false).rowsWritten == 1);
    const auto workbook = inputDirectory / "mixed.xlsx";
    writeWorkbook(
        workbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600520"), inlineCell("B2", "ASE"),
                    inlineCell("C2", "Valid"), inlineCell("D2", "2026-07-01")}) +
            row(3, {inlineCell("A3", "invalid"), inlineCell("B3", "APV"), inlineCell("C3", ""),
                    inlineCell("D3", "2026-07-01")}));

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    const auto result = port.rescan({ssa::ports::RescanMode::Full});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(result.message.find("invalid_rows=1") != std::string::npos);
    REQUIRE(result.message.find("invalid_rows file=") == std::string::npos);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->files.size() == 1);
    REQUIRE(result.importSummary->files.front().invalidNumberRows == 1);
    REQUIRE(result.importSummary->files.front().invalidDescriptionRows == 0);
    REQUIRE(result.importSummary->files.front().invalidDateRows == 0);
    requireClassificationMessage(result);
    REQUIRE_FALSE(std::filesystem::exists(workbook));
    REQUIRE(std::filesystem::exists(inputDirectory / "processadas"));
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600519'") == 0);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600520'") == 1);
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("full rescan imports valid workbooks while preserving an unrelated workbook") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    ssa::infra::importing::ResolvedSsaImportRows previous;
    previous.rows.push_back({{"numero_ssa", "202600404"}, {"descricao_ssa", "Anterior"}});
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    REQUIRE(writer.write(previous, 1, 0, false).rowsWritten == 1);

    const auto validWorkbook = inputDirectory / "a-valid.xlsx";
    writeWorkbook(
        validWorkbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600405"), inlineCell("B2", "ASE"),
                    inlineCell("C2", "Nova"), inlineCell("D2", "2026-07-01")}));
    const auto invalidWorkbook = inputDirectory / "b-invalid.xlsx";
    writeWorkbook(invalidWorkbook,
                  row(1, {inlineCell("A1", "Unknown A"), inlineCell("B1", "Unknown B"),
                          inlineCell("C1", "Unknown C")}));

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    const auto result = port.rescan({ssa::ports::RescanMode::Full});

    REQUIRE(result.ok());
    REQUIRE(result.warning);
    REQUIRE(std::filesystem::exists(invalidWorkbook));
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600404'") == 0);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600405'") == 1);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

// Real case: a UTR points list in the input folder rejected a 2,119-workbook full rescan and
// left the database empty, because its generic headers (description...) looked like an SSA sheet.
TEST_CASE("full rescan imports valid workbooks next to a sheet with no SSA number column") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto validWorkbook = inputDirectory / "a-valid.xlsx";
    writeWorkbook(
        validWorkbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600405"), inlineCell("B2", "ASE"),
                    inlineCell("C2", "Nova"), inlineCell("D2", "2026-07-01")}));
    const auto pointsWorkbook = inputDirectory / "b-points.xlsx";
    writeWorkbook(
        pointsWorkbook,
        row(1, {inlineCell("A1", "UTR"), inlineCell("B1", "ITEM"), inlineCell("C1", "RTUNO"),
                inlineCell("D1", "DESCRICAO"), inlineCell("E1", "Entrada/Saida"),
                inlineCell("F1", "BITBYTE"), inlineCell("G1", "Disp Primario"),
                inlineCell("H1", "Origem"), inlineCell("I1", "Cabo"), inlineCell("J1", "STS"),
                inlineCell("K1", "Destino")}) +
            row(2,
                {inlineCell("A2", "UTR506"), inlineCell("B2", "30SK3"), inlineCell("C2", "ULP-18"),
                 inlineCell("D2", "MOTO VENT 1/2 REC ANEL COL ANORM")}));

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    const auto result = port.rescan({ssa::ports::RescanMode::Full});

    INFO(result.message << " | " << result.diagnostic);
    REQUIRE(result.ok());
    REQUIRE(std::filesystem::exists(pointsWorkbook));
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600405'") == 1);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("full rescan rejects workbooks without valid rows and preserves their sources") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    ssa::infra::importing::ResolvedSsaImportRows previous;
    previous.rows.push_back({{"numero_ssa", "202600403"}, {"descricao_ssa", "Anterior"}});
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    REQUIRE(writer.write(previous, 1, 0, false).rowsWritten == 1);
    const auto workbook = inputDirectory / "header-only.xlsx";
    writeWorkbook(workbook, row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                                    inlineCell("C1", "Descricao da SSA"),
                                    inlineCell("D1", "Data de emissao")}));

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    const auto result = port.rescan({ssa::ports::RescanMode::Full});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Rejected);
    REQUIRE(result.message.find("no_valid_rows") != std::string::npos);
    REQUIRE(std::filesystem::exists(workbook));
    REQUIRE_FALSE(std::filesystem::exists(inputDirectory / "processadas"));
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600403'") == 1);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("full rescan rolls back valid data when another workbook has no valid rows") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    ssa::infra::importing::ResolvedSsaImportRows previous;
    previous.rows.push_back(
        {{"numero_ssa", "202600412"}, {"situacao", "ASE"}, {"descricao_ssa", "Anterior"}});
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    REQUIRE(writer.write(previous, 1, 0, false).rowsWritten == 1);

    const auto validWorkbook = inputDirectory / "a-valid.xlsx";
    writeWorkbook(
        validWorkbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600413"), inlineCell("B2", "ASE"),
                    inlineCell("C2", "Nova"), inlineCell("D2", "2026-07-01")}));
    const auto emptyWorkbook = inputDirectory / "b-empty.xlsx";
    writeWorkbook(
        emptyWorkbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}));

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    const auto result = port.rescan({ssa::ports::RescanMode::Full});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Rejected);
    REQUIRE(result.message.find("no_valid_rows") != std::string::npos);
    REQUIRE(std::filesystem::exists(validWorkbook));
    REQUIRE(std::filesystem::exists(emptyWorkbook));
    REQUIRE_FALSE(std::filesystem::exists(inputDirectory / "processadas"));
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600412'") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600413'") == 0);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("full rescan reports database open failure for a valid workbook") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "missing-parent" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    const auto workbook = inputDirectory / "valid.xlsx";
    writeWorkbook(workbook, row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                                    inlineCell("C1", "Descricao da SSA"),
                                    inlineCell("D1", "Data de emissao")}) +
                                row(2, {inlineCell("A2", "202600406"), inlineCell("B2", "ASE"),
                                        inlineCell("C2", "Nova"), inlineCell("D2", "2026-07-01")}));

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    const auto result = port.rescan({ssa::ports::RescanMode::Full});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(result.message.find("rescan database snapshot failed") != std::string::npos);
    REQUIRE_FALSE(result.diagnostic.empty());
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->discovered == 1);
    REQUIRE(result.importSummary->accepted == 0);
    REQUIRE(result.importSummary->inserts == 0);
    REQUIRE(result.importSummary->updates == 0);
    REQUIRE(result.importSummary->preserved == 1);
    REQUIRE(result.importSummary->files.size() == 1);
    REQUIRE(result.importSummary->files.front().source == workbook.filename().string());
    REQUIRE(result.importSummary->files.front().status == ssa::ports::ImportFileStatus::Failed);
    requireClassificationMessage(result);
    REQUIRE(std::filesystem::exists(workbook));
}

TEST_CASE("full rescan plan failure preserves discovered inventory before publication") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows seed;
    seed.rows.push_back({{"numero_ssa", "202603001"}, {"descricao_ssa", "Seed intacto"}});
    REQUIRE(writer.write(seed, 1, 0, false).rowsWritten == 1);
    const auto workbook = inputDirectory / "valid.xlsx";
    writeWorkbook(workbook, row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                                    inlineCell("C1", "Descricao da SSA"),
                                    inlineCell("D1", "Data de emissao")}) +
                                row(2, {inlineCell("A2", "202603002"), inlineCell("B2", "ASE"),
                                        inlineCell("C2", "Nova"), inlineCell("D2", "2026-07-01")}));

    const auto withheldWorkbook = root / "withheld.xlsx";
    bool blockedPlan = false;
    ssa::ports::RescanRequest request{ssa::ports::RescanMode::Full};
    request.progress = [&](const auto& update) {
        if (!blockedPlan && update.stage == ssa::ports::WorkflowProgressStage::Committing) {
            std::filesystem::rename(workbook, withheldWorkbook);
            blockedPlan = true;
        }
    };
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    const auto result = port.rescan(request);
    std::filesystem::rename(withheldWorkbook, workbook);

    REQUIRE(blockedPlan);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->discovered == 1);
    REQUIRE(result.importSummary->accepted == 0);
    REQUIRE(result.importSummary->inserts == 0);
    REQUIRE(result.importSummary->updates == 0);
    REQUIRE(result.importSummary->preserved == 1);
    REQUIRE(result.importSummary->files.size() == 1);
    REQUIRE(result.importSummary->files.front().status == ssa::ports::ImportFileStatus::Failed);
    REQUIRE(std::filesystem::exists(workbook));
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202603001'") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202603002'") == 0);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("full rescan plan failure preserves ignored workbook classification") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows seed;
    seed.rows.push_back({{"numero_ssa", "202603005"}, {"descricao_ssa", "Seed intacto"}});
    REQUIRE(writer.write(seed, 1, 0, false).rowsWritten == 1);
    const auto validWorkbook = inputDirectory / "01-valid.xlsx";
    writeWorkbook(
        validWorkbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202603006"), inlineCell("B2", "ASE"),
                    inlineCell("C2", "Nova"), inlineCell("D2", "2026-07-01")}));
    const auto ignoredWorkbook = inputDirectory / "02-unknown.xlsx";
    writeWorkbook(ignoredWorkbook,
                  row(1, {inlineCell("A1", "Unknown one"), inlineCell("B1", "Unknown two")}) +
                      row(2, {inlineCell("A2", "value"), inlineCell("B2", "value")}));

    const auto withheldWorkbook = root / "withheld-valid.xlsx";
    bool blockedPlan = false;
    ssa::ports::RescanRequest request{ssa::ports::RescanMode::Full};
    request.progress = [&](const auto& update) {
        if (!blockedPlan && update.stage == ssa::ports::WorkflowProgressStage::Committing) {
            std::filesystem::rename(validWorkbook, withheldWorkbook);
            blockedPlan = true;
        }
    };
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    const auto result = port.rescan(request);
    std::filesystem::rename(withheldWorkbook, validWorkbook);

    REQUIRE(blockedPlan);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(result.importSummary.has_value());
    const auto& summary = *result.importSummary;
    REQUIRE(summary.discovered == 2);
    REQUIRE(summary.accepted == 0);
    REQUIRE(summary.inserts == 0);
    REQUIRE(summary.updates == 0);
    REQUIRE(summary.ignored == 1);
    REQUIRE(summary.failed == 1);
    REQUIRE(summary.preserved == 2);
    REQUIRE(summary.files.size() == 2);
    REQUIRE(summary.files[0].source == validWorkbook.filename().string());
    REQUIRE(summary.files[0].status == ssa::ports::ImportFileStatus::Failed);
    REQUIRE(summary.files[1].source == ignoredWorkbook.filename().string());
    REQUIRE(summary.files[1].status == ssa::ports::ImportFileStatus::Ignored);
    requireClassificationMessage(result);
    REQUIRE(std::filesystem::exists(validWorkbook));
    REQUIRE(std::filesystem::exists(ignoredWorkbook));
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202603005'") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202603006'") == 0);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("full rescan cancellation at commit preserves discovered inventory") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows seed;
    seed.rows.push_back({{"numero_ssa", "202603003"}, {"descricao_ssa", "Seed intacto"}});
    REQUIRE(writer.write(seed, 1, 0, false).rowsWritten == 1);
    const auto workbook = inputDirectory / "cancel-at-commit.xlsx";
    writeWorkbook(workbook, row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                                    inlineCell("C1", "Descricao da SSA"),
                                    inlineCell("D1", "Data de emissao")}) +
                                row(2, {inlineCell("A2", "202603004"), inlineCell("B2", "ASE"),
                                        inlineCell("C2", "Nova"), inlineCell("D2", "2026-07-01")}));

    std::stop_source stopSource;
    ssa::ports::RescanRequest request{ssa::ports::RescanMode::Full};
    request.progress = [&](const auto& update) {
        if (update.stage == ssa::ports::WorkflowProgressStage::Committing) {
            stopSource.request_stop();
        }
    };
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    const auto result = port.rescan(request, stopSource.get_token());

    REQUIRE(stopSource.stop_requested());
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Canceled);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->discovered == 1);
    REQUIRE(result.importSummary->accepted == 0);
    REQUIRE(result.importSummary->inserts == 0);
    REQUIRE(result.importSummary->updates == 0);
    REQUIRE(result.importSummary->preserved == 1);
    REQUIRE(result.importSummary->files.size() == 1);
    REQUIRE(result.importSummary->files.front().status == ssa::ports::ImportFileStatus::Canceled);
    REQUIRE(std::filesystem::exists(workbook));
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202603003'") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202603004'") == 0);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("spreadsheet import workflow leaves selected legacy xls pending") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "source";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());

    const auto legacy = sourceDirectory / "legacy.xls";
    std::ofstream output(legacy);
    output << "legacy";
    output.close();

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    ssa::ports::ImportExternalFilesRequest request;
    request.files = {legacy};

    const auto result = port.importExternalFiles(request);

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Rejected);
    REQUIRE(result.message.find("legacy_xls=1") != std::string::npos);
    REQUIRE(result.message.find("converted_xls=0") != std::string::npos);
    REQUIRE(result.diagnostic.empty());
    REQUIRE(std::filesystem::exists(legacy));
}

TEST_CASE("import file stager counts legacy xls with existing xlsx without conversion") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto inputDirectory = std::filesystem::path{tempDir.path().toStdString()};
    const auto legacy = inputDirectory / "legacy.xls";
    const auto workbook = inputDirectory / "legacy.xlsx";
    {
        std::ofstream output(legacy);
        output << "legacy";
    }
    {
        std::ofstream output(workbook);
        output << "already converted";
    }

    const ssa::infra::importing::ImportFileStager stager(inputDirectory);

    const auto result = stager.stageInputFiles();

    REQUIRE(result.legacyXls == 1);
    REQUIRE(result.convertedXls == 0);
    REQUIRE(result.failedLegacyXls == 0);
    REQUIRE(result.unsupported == 0);
    REQUIRE(result.files.size() == 1);
    REQUIRE(result.files.front().workbookPath == workbook);
    REQUIRE(result.files.front().consolidationSources ==
            std::vector<std::filesystem::path>{workbook});
}

TEST_CASE("incremental rescan keeps an unrelated legacy file pending beside an existing xlsx") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto processedDirectory = inputDirectory / "processadas";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto legacy = inputDirectory / "legacy.xls";
    const auto workbook = inputDirectory / "legacy.xlsx";
    {
        std::ofstream output(legacy);
        output << "independent legacy content";
    }
    writeWorkbook(
        workbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")}) +
            row(2, {inlineCell("A2", "202600128"), inlineCell("B2", "ASE"),
                    inlineCell("C2", "Existing workbook"), inlineCell("D2", "2026-07-01")}));
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(std::filesystem::exists(legacy));
    REQUIRE_FALSE(std::filesystem::exists(workbook));
    REQUIRE(std::filesystem::exists(processedDirectory / workbook.filename()));
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600128'") == 1);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("import file stager rejects an input path that is not a directory") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto inputPath = std::filesystem::path{tempDir.path().toStdString()} / "not-a-folder";
    {
        std::ofstream output(inputPath);
        output << "not a directory";
    }

    const ssa::infra::importing::ImportFileStager stager(inputPath);

    const auto result = stager.stageInputFiles();

    REQUIRE(result.rejectionReason == "input_directory_not_directory");
    REQUIRE(result.files.empty());
}

#ifndef _WIN32
TEST_CASE("spreadsheet import workflow reports an unreadable input directory as failed") {
    if (::geteuid() == 0) {
        SKIP("permission scan failure cannot be simulated as root");
    }
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::permissions(inputDirectory, std::filesystem::perms::none,
                                 std::filesystem::perm_options::replace);
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    std::filesystem::permissions(inputDirectory, std::filesystem::perms::owner_all,
                                 std::filesystem::perm_options::replace);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(result.message.find("input_directory_unreadable") != std::string::npos);
    REQUIRE_FALSE(result.diagnostic.empty());
    REQUIRE_FALSE(std::filesystem::exists(dbPath));
}

TEST_CASE("spreadsheet import workflow reports input status IO errors as failed") {
    if (::geteuid() == 0) {
        SKIP("permission status failure cannot be simulated as root");
    }
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto blockedDirectory = root / "blocked";
    const auto inputDirectory = blockedDirectory / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(blockedDirectory);
    std::filesystem::permissions(blockedDirectory, std::filesystem::perms::none,
                                 std::filesystem::perm_options::replace);
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    std::filesystem::permissions(blockedDirectory, std::filesystem::perms::owner_all,
                                 std::filesystem::perm_options::replace);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(result.message.find("input_directory_status_unavailable") != std::string::npos);
    REQUIRE_FALSE(result.diagnostic.empty());
    REQUIRE_FALSE(std::filesystem::exists(dbPath));
}
#endif

#ifndef _WIN32
TEST_CASE("spreadsheet import workflow does not invoke the legacy converter") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "source";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());

    const auto legacyWorkbook = sourceDirectory / "legacy.xls";
    writeWorkbook(
        legacyWorkbook,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Setor Executor"), inlineCell("D1", "Descricao da SSA")}) +
            row(2, {inlineCell("A2", "202600099"), inlineCell("B2", "ASE"),
                    inlineCell("C2", "MEL2"), inlineCell("D2", "Legado convertido")}));

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    ssa::ports::ImportExternalFilesRequest request;
    request.files = {legacyWorkbook};

    const auto result = port.importExternalFiles(request);

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Rejected);
    REQUIRE(result.message.find("legacy_xls=1") != std::string::npos);
    REQUIRE(result.message.find("converted_xls=0") != std::string::npos);
    REQUIRE_FALSE(std::filesystem::exists(dbPath));
    REQUIRE(std::filesystem::exists(legacyWorkbook));
}

TEST_CASE("SAM manifest count mismatch rolls back the entire external import") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "sam";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto workbook = sourceDirectory / "result.xlsx";
    writeWorkbook(workbook,
                  row(1, {inlineCell("A1", "ssa_number"), inlineCell("B1", "localization"),
                          inlineCell("C1", "description"), inlineCell("D1", "issue_datetime"),
                          inlineCell("E1", "emission_datetime"), inlineCell("F1", "emitter_sector"),
                          inlineCell("G1", "executor_sector"), inlineCell("H1", "year_week"),
                          inlineCell("I1", "situation_desc"), inlineCell("J1", "process_status"),
                          inlineCell("K1", "detail_present")}) +
                      row(2, {inlineCell("A2", "202600701"), inlineCell("B2", "LOC-1"),
                              inlineCell("C2", "SAM row"), inlineCell("D2", "2026-07-15T08:00:00Z"),
                              inlineCell("E2", "2026-07-15T09:00:00Z"), inlineCell("F2", "IEE2"),
                              inlineCell("G2", "IEE3"), inlineCell("H2", "202629"),
                              inlineCell("I2", "STE - SERVICO TERMINADO"),
                              inlineCell("J2", "SSA Terminada"), inlineCell("K2", "true")}));
    ssa::infra::importing::ResolvedSsaImportRows seedRows;
    seedRows.rows.push_back({{"numero_ssa", "202600700"},
                             {"descricao_ssa", "Existing row"},
                             {"data_cadastro", "2026-07-14"}});
    const ssa::infra::sqlite::SqliteSsaImportWriter seedWriter(sqliteWriterAccess(), dbPath,
                                                               importColumns());
    REQUIRE(seedWriter.write(seedRows, 1, 0, false).rowsWritten == 1);
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.importSamArtifacts({{{workbook, "IEE3", 2, 1, 1}}});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Rejected);
    REQUIRE(result.message.find("physical_count_mismatch") != std::string::npos);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600700'") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600701'") == 0);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
    REQUIRE(std::filesystem::exists(workbook));
}

TEST_CASE("SAM service validates and imports a real workbook into SQLite") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "sam";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto workbook = sourceDirectory / "result.xlsx";
    writeWorkbook(
        workbook,
        row(1, {inlineCell("A1", "ssa_number"), inlineCell("B1", "localization"),
                inlineCell("C1", "description"), inlineCell("D1", "issue_datetime"),
                inlineCell("E1", "emission_datetime"), inlineCell("F1", "emitter_sector"),
                inlineCell("G1", "executor_sector"), inlineCell("H1", "year_week"),
                inlineCell("I1", "situation_desc"), inlineCell("J1", "process_status"),
                inlineCell("K1", "detail_present")}) +
            row(2, {inlineCell("A2", "202600702"), inlineCell("B2", "LOC-2"),
                    inlineCell("C2", "Imported from SAM"), inlineCell("D2", "2026-01-01T06:00:00Z"),
                    inlineCell("E2", "23/02/2026 10:52:02"), inlineCell("F2", "MEL3"),
                    inlineCell("G2", "MEL4"), inlineCell("H2", "202608"),
                    inlineCell("I2", "AGUARDANDO PROGRAMACAO"), inlineCell("J2", "SSA Planejada"),
                    inlineCell("K2", "true")}));
    auto importPort = std::make_shared<ssa::infra::importing::SpreadsheetImportWorkflowPort>(
        inputDirectory, dbPath, importColumns());
    auto samPort = std::make_shared<StaticSamPort>();
    samPort->result = {
        ssa::ports::WorkflowStatus::Succeeded, "fetched", {{workbook, "MEL4", 1, 1, 0}}};
    const ssa::application::SsaWorkflowService service(importPort, nullptr, nullptr, nullptr,
                                                       samPort, importPort);

    const auto result = service.refreshSam({});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(samPort->discardCalls == 1);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600702'") == 1);
    REQUIRE(scalarText(db, "SELECT descricao_ssa FROM ssa_table WHERE numero_ssa='202600702'") ==
            "Imported from SAM");
    REQUIRE(scalarText(db, "SELECT arquivo_origem FROM ssa_table WHERE numero_ssa='202600702'") ==
            "result.xlsx");
    REQUIRE(scalarText(db, "SELECT setor_executor FROM ssa_table WHERE numero_ssa='202600702'") ==
            "MEL4");
    REQUIRE(scalarText(db, "SELECT situacao FROM ssa_table WHERE numero_ssa='202600702'") == "APG");
    REQUIRE(scalarText(db, "SELECT data_cadastro FROM ssa_table WHERE numero_ssa='202600702'") ==
            "2026-02-23 10:52:02");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("SAM physical row mismatch rolls back valid rows hidden by an invalid row") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "sam";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto workbook = sourceDirectory / "result.xlsx";
    const auto headers =
        row(1, {inlineCell("A1", "ssa_number"), inlineCell("B1", "localization"),
                inlineCell("C1", "description"), inlineCell("D1", "issue_datetime"),
                inlineCell("E1", "emission_datetime"), inlineCell("F1", "emitter_sector"),
                inlineCell("G1", "executor_sector"), inlineCell("H1", "year_week"),
                inlineCell("I1", "situation_desc"), inlineCell("J1", "process_status"),
                inlineCell("K1", "detail_present")});
    const auto validRow =
        row(2, {inlineCell("A2", "202600703"), inlineCell("B2", "LOC-3"),
                inlineCell("C2", "Valid SAM row"), inlineCell("D2", "2026-07-15T08:00:00Z"),
                inlineCell("E2", "2026-07-15T09:00:00Z"), inlineCell("F2", "IEE2"),
                inlineCell("G2", "IEE3"), inlineCell("H2", "202629"),
                inlineCell("I2", "STE - SERVICO TERMINADO"), inlineCell("J2", "SSA Terminada"),
                inlineCell("K2", "true")});
    const auto invalidRow =
        row(3, {inlineCell("A3", "invalid"), inlineCell("B3", "LOC-4"),
                inlineCell("C3", "Invalid SAM row"), inlineCell("D3", "2026-07-15T08:00:00Z"),
                inlineCell("E3", "2026-07-15T09:00:00Z"), inlineCell("F3", "IEE2"),
                inlineCell("G3", "IEE3"), inlineCell("H3", "202629"),
                inlineCell("I3", "STE - SERVICO TERMINADO"), inlineCell("J3", "SSA Terminada"),
                inlineCell("K3", "false")});
    writeWorkbook(workbook, headers + validRow + invalidRow);
    ssa::infra::importing::ResolvedSsaImportRows seedRows;
    seedRows.rows.push_back({{"numero_ssa", "202600700"},
                             {"descricao_ssa", "Existing row"},
                             {"data_cadastro", "2026-07-14"}});
    const ssa::infra::sqlite::SqliteSsaImportWriter seedWriter(sqliteWriterAccess(), dbPath,
                                                               importColumns());
    REQUIRE(seedWriter.write(seedRows, 1, 0, false).rowsWritten == 1);
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.importSamArtifacts({{{workbook, "IEE3", 1, 1, 0}}});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Rejected);
    REQUIRE(result.message.find("physical_count_mismatch") != std::string::npos);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600700'") == 1);
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
    REQUIRE(std::filesystem::exists(workbook));
}

TEST_CASE("SAM import stages every sector before opening the atomic write session") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "sam";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto validWorkbook = sourceDirectory / "valid.xlsx";
    const auto missingWorkbook = sourceDirectory / "missing.xlsx";
    writeWorkbook(validWorkbook, samWorkbookRows("202600704", "IEE3", "First sector"));
    ssa::infra::importing::ResolvedSsaImportRows seedRows;
    seedRows.rows.push_back({{"numero_ssa", "202600700"},
                             {"descricao_ssa", "Existing row"},
                             {"data_cadastro", "2026-07-14"}});
    const ssa::infra::sqlite::SqliteSsaImportWriter seedWriter(sqliteWriterAccess(), dbPath,
                                                               importColumns());
    REQUIRE(seedWriter.write(seedRows, 1, 0, false).rowsWritten == 1);
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.importSamArtifacts(
        {{{validWorkbook, "IEE3", 1, 1, 0}, {missingWorkbook, "MEL4", 1, 1, 0}}});

    REQUIRE_FALSE(result.ok());
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 1);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600704'") == 0);
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
    REQUIRE(std::filesystem::exists(validWorkbook));
    REQUIRE_FALSE(std::filesystem::exists(inputDirectory / "processadas"));
}

TEST_CASE("SAM import rejects invalid SQLite busy wait before staging") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "sam";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto workbook = sourceDirectory / "invalid-busy-wait.xlsx";
    writeWorkbook(workbook, samWorkbookRows("202600708", "IEE3", "Invalid busy wait"));
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    ssa::ports::SamImportRequest request;
    request.artifacts = {{workbook, "IEE3", 1, 1, 0}};
    request.sqliteBusyWait = std::chrono::milliseconds{1};

    const auto result = port.importSamArtifacts(request);

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Rejected);
    REQUIRE(result.message.starts_with(
        "sam_import invalid_import_execution_options sqlite_busy_wait_ms must be a multiple of 5"));
    requireClassificationMessage(result);
    REQUIRE(std::filesystem::exists(workbook));
    REQUIRE_FALSE(std::filesystem::exists(inputDirectory / "processadas"));
    REQUIRE_FALSE(std::filesystem::exists(dbPath));
}

TEST_CASE("SAM import rejects invalid rows per chunk before staging") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "sam";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto workbook = sourceDirectory / "invalid-rows-per-chunk.xlsx";
    writeWorkbook(workbook, samWorkbookRows("202600712", "IEE3", "Invalid rows per chunk"));
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    ssa::ports::SamImportRequest request;
    request.artifacts = {{workbook, "IEE3", 1, 1, 0}};
    request.rowsPerChunk = 0;

    const auto result = port.importSamArtifacts(request);

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Rejected);
    REQUIRE(result.message.find("invalid_import_execution_options") != std::string::npos);
    REQUIRE(result.message.find("rows_per_chunk") != std::string::npos);
    REQUIRE(std::filesystem::exists(workbook));
    REQUIRE_FALSE(std::filesystem::exists(inputDirectory / "processadas"));
    REQUIRE_FALSE(std::filesystem::exists(dbPath));
}

TEST_CASE("SAM import honors zero SQLite busy wait while writing") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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
    const auto writerBusyEntered =
        std::make_shared<ssa::infra::sqlite::SqliteSsaImportWriter::SynchronizationSemaphore>(0);
    ssa::infra::importing::SpreadsheetImportWorkflowPort::SynchronizationSignals synchronization;
    synchronization.writerBusyEntered = writerBusyEntered;
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(
        inputDirectory, dbPath, importColumns(), true, synchronization);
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

TEST_CASE("SAM import honors zero SQLite busy wait while resuming consolidation") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    auto session = writer.startSession(false);
    session.recordConsolidation({{{pendingSource, pendingDestination, true}}});
    static_cast<void>(session.finish());

    sqlite3* blocker = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &blocker) == SQLITE_OK);
    REQUIRE(sqlite3_exec(blocker, "PRAGMA journal_mode=DELETE", nullptr, nullptr, nullptr) ==
            SQLITE_OK);
    REQUIRE(sqlite3_exec(blocker, "BEGIN EXCLUSIVE", nullptr, nullptr, nullptr) == SQLITE_OK);

    const auto workbook = sourceDirectory / "zero-resume-busy-wait.xlsx";
    writeWorkbook(workbook, samWorkbookRows("202600711", "IEE3", "Zero resume busy wait"));
    const auto writerBusyEntered =
        std::make_shared<ssa::infra::sqlite::SqliteSsaImportWriter::SynchronizationSemaphore>(0);
    ssa::infra::importing::SpreadsheetImportWorkflowPort::SynchronizationSignals synchronization;
    synchronization.writerBusyEntered = writerBusyEntered;
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(
        inputDirectory, dbPath, importColumns(), true, synchronization);
    ssa::ports::SamImportRequest request;
    request.artifacts = {{workbook, "IEE3", 1, 1, 0}};
    request.sqliteBusyWait = std::chrono::milliseconds{0};

    auto operation =
        std::async(std::launch::async, [&] { return port.importSamArtifacts(request); });
    REQUIRE(writerBusyEntered->try_acquire_for(kWorkerEventTimeout));
    const auto immediateStatus = operation.wait_for(std::chrono::milliseconds{500});
    REQUIRE(sqlite3_exec(blocker, "ROLLBACK", nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(operation.wait_for(std::chrono::seconds{4}) == std::future_status::ready);
    const auto result = operation.get();

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(immediateStatus == std::future_status::ready);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(result.message == "import_consolidation_resume_failed");
    REQUIRE(std::filesystem::exists(pendingSource));
    REQUIRE_FALSE(std::filesystem::exists(pendingDestination));
    REQUIRE(std::filesystem::exists(workbook));
    REQUIRE(writer.pendingConsolidation().size() == 1);
    REQUIRE(scalarText(blocker, "PRAGMA integrity_check") == "ok");
    REQUIRE(scalarInt(blocker, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600711'") == 0);

    const auto retry = port.importSamArtifacts(request);

    INFO(retry.message);
    INFO(retry.diagnostic);
    REQUIRE(retry.ok());
    REQUIRE_FALSE(std::filesystem::exists(pendingSource));
    REQUIRE(std::filesystem::exists(pendingDestination));
    REQUIRE(std::filesystem::exists(workbook));
    REQUIRE(std::filesystem::exists(inputDirectory / "processadas" / workbook.filename()));
    REQUIRE(writer.pendingConsolidation().empty());
    REQUIRE(scalarText(blocker, "PRAGMA integrity_check") == "ok");
    REQUIRE(scalarInt(blocker, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600711'") == 1);
    REQUIRE(sqlite3_close(blocker) == SQLITE_OK);
}

TEST_CASE("SAM import resumes prior consolidation and still imports the current batch") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    auto session = writer.startSession(false);
    session.recordConsolidation({{{pendingSource, pendingDestination, true}}});
    static_cast<void>(session.finish());
    const auto workbook = sourceDirectory / "current.xlsx";
    writeWorkbook(workbook, samWorkbookRows("202600705", "IEE3", "Current SAM batch"));
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.importSamArtifacts({{{workbook, "IEE3", 1, 1, 0}}});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.ok());
    REQUIRE_FALSE(std::filesystem::exists(pendingSource));
    REQUIRE(std::filesystem::exists(pendingDestination));
    REQUIRE(writer.pendingConsolidation().empty());
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600705'") == 1);
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("SAM import reports cancellation while resuming a prior journal") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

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
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    auto session = writer.startSession(false);
    session.recordConsolidation({{{pendingSource, pendingDestination, true}}});
    static_cast<void>(session.finish());
    const auto workbook = sourceDirectory / "current.xlsx";
    writeWorkbook(workbook, samWorkbookRows("202600706", "IEE3", "Canceled SAM batch"));
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    std::stop_source stopSource;
    stopSource.request_stop();

    const auto result =
        port.importSamArtifacts({{{workbook, "IEE3", 1, 1, 0}}}, stopSource.get_token());

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Canceled);
    REQUIRE(result.message.find("canceled_during_consolidation_resume") != std::string::npos);
    REQUIRE(std::filesystem::exists(workbook));
    REQUIRE(std::filesystem::exists(pendingSource));
    REQUIRE_FALSE(std::filesystem::exists(pendingDestination));
    REQUIRE(writer.pendingConsolidation().size() == 1);
}

TEST_CASE("rescan reports a partial journal resume as failed, not as completed") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    const auto movable = inputDirectory / "movable.xlsx";
    const auto missing = inputDirectory / "missing.xlsx";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    createSparseFile(movable, 1);
    createSparseFile(missing, 1);
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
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
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    // The resume stopped short and the rescan never ran: "completed with warnings" (CLI exit
    // 0) was wrong while fresh.xlsx was left unimported.
    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(std::filesystem::exists(fresh));
    REQUIRE(writer.pendingConsolidation().size() == 1);
}

TEST_CASE("SAM import preserves a real failure while resuming a prior journal") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto sourceDirectory = root / "sam";
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    const auto missingSource = inputDirectory / "missing-pending.xlsx";
    const auto missingDestination = inputDirectory / "processadas" / "missing-pending.xlsx";
    std::filesystem::create_directories(sourceDirectory);
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    createSparseFile(missingSource, 1);
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    auto session = writer.startSession(false);
    session.recordConsolidation({{{missingSource, missingDestination, true}}});
    static_cast<void>(session.finish());
    std::filesystem::remove(missingSource);
    const auto workbook = sourceDirectory / "current.xlsx";
    writeWorkbook(workbook, samWorkbookRows("202600707", "IEE3", "Blocked SAM batch"));
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());

    const auto result = port.importSamArtifacts({{{workbook, "IEE3", 1, 1, 0}}});

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(result.message.find("resume_failed") != std::string::npos);
    REQUIRE(std::filesystem::exists(workbook));
    REQUIRE(writer.pendingConsolidation().size() == 1);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202600707'") == 0);
    REQUIRE(scalarText(db, "PRAGMA integrity_check") == "ok");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("incremental rescan leaves legacy xls pending without conversion") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
    const auto legacyWorkbook = inputDirectory / "legacy-input.xls";
    writeWorkbook(legacyWorkbook,
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                          inlineCell("C1", "Descricao da SSA")}) +
                      row(2, {inlineCell("A2", "202600123"), inlineCell("B2", "ASE"),
                              inlineCell("C2", "Legado da entrada")}));

    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    const auto result = port.rescan({ssa::ports::RescanMode::Incremental});

    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Rejected);
    REQUIRE(result.message.find("legacy_xls=1") != std::string::npos);
    REQUIRE(std::filesystem::exists(legacyWorkbook));
    REQUIRE_FALSE(std::filesystem::exists(inputDirectory / "legacy-input.xlsx"));
    REQUIRE_FALSE(std::filesystem::exists(inputDirectory / "processadas"));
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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto older = root / "SSA_14-07-2026_0900AM.xlsx";
    const auto newer = root / "SSA_15-07-2026_0900AM.xlsx";
    writeSsaWorkbook(older, "202600901", "ADM", "Old version");
    writeSsaWorkbook(newer, "202600901", "APV", "New version");
    const bool reversed = GENERATE(false, true);
    const auto dbPath = root / (reversed ? "reversed" : "forward") / "ssas.db";
    std::filesystem::create_directories(dbPath.parent_path());
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(dbPath.parent_path() / "docs_entrada",
                                                              dbPath, importColumns(), false);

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
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(ssaTableDump(db) == "202600901|APV|New version|SSA_15-07-2026_0900AM.xlsx");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("import run A then B then A over a database at A rewrites only metadata once") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(dbPath.parent_path());
    const auto first = root / "SSA_13-07-2026_0900AM.xlsx";
    const auto changed = root / "SSA_14-07-2026_0900AM.xlsx";
    const auto again = root / "SSA_15-07-2026_0900AM.xlsx";
    writeSsaWorkbook(first, "202600902", "ADM", "Version A");
    writeSsaWorkbook(changed, "202600902", "ADM", "Version B");
    writeSsaWorkbook(again, "202600902", "ADM", "Version A");
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(root / "docs_entrada", dbPath,
                                                              importColumns(), false);
    REQUIRE(port.importExternalFiles({.files = {first}}).status ==
            ssa::ports::WorkflowStatus::Succeeded);

    const auto result = port.importExternalFiles({.files = {changed, again}});

    // One comparison against A: the business values are equal, only the source moves on.
    INFO(result.message);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->updates == 0);
    REQUIRE(result.importSummary->verified == 1);
    REQUIRE(result.message.find(" rows=1 ") != std::string::npos);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(ssaTableDump(db) == "202600902|ADM|Version A|SSA_15-07-2026_0900AM.xlsx");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("import run warns about an open row newer than a stored terminal row") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(dbPath.parent_path());
    const auto stored = root / "SSA_01-07-2026_0900AM.xlsx";
    const auto reopened = root / "SSA_02-07-2026_0900AM.xlsx";
    const auto closedAgain = root / "SSA_03-07-2026_0900AM.xlsx";
    writeSsaWorkbook(stored, "202600903", "STE", "Closed");
    writeSsaWorkbook(reopened, "202600903", "APV", "Stale reopen");
    writeSsaWorkbook(closedAgain, "202600903", "STE", "Closed later");
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(root / "docs_entrada", dbPath,
                                                              importColumns(), false);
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
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    // Slice 4 (D8): was "STE|Closed|SSA_01-07-2026..." (the stored terminal row frozen against
    // the newer terminal row of the run). The newest terminal row now decides the state and,
    // having the newest value of the description, also that field.
    REQUIRE(ssaTableDump(db) == "202600903|STE|Closed later|SSA_03-07-2026_0900AM.xlsx");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("import run keeps a file with an invalid related SSA in the run as Python") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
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
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(dbPath.parent_path() / "docs_entrada",
                                                              dbPath, importColumns(), false);

    const auto result = port.importExternalFiles(
        {.files = reversed ? std::vector{valid, broken} : std::vector{broken, valid}});

    INFO(result.message);
    REQUIRE(result.ok());
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    // The newer file wins 202600911; the other row of the older file is imported too.
    REQUIRE(scalarText(db, "SELECT group_concat(numero_ssa || '|' || descricao_ssa || '|' || "
                           "arquivo_origem, ';') FROM (SELECT * FROM ssa_table "
                           "ORDER BY numero_ssa)") ==
            "202600911|Fixed|SSA_15-07-2026_0900AM.xlsx;"
            "202600912|Valid but in the broken file|SSA_14-07-2026_0900AM.xlsx");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("import run breaks a tie between same-named files by their original path") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto first = root / "dirA" / "report.xlsx";
    const auto second = root / "dirB" / "report.xlsx";
    std::filesystem::create_directories(first.parent_path());
    std::filesystem::create_directories(second.parent_path());
    // Same canonical content in two spellings; same name and same modification time.
    writeSsaWorkbook(first, "202600913", "ADM", "1");
    writeSsaWorkbook(second, "202600913", "ADM", "1.0");
    setLocalModificationTime(first, 2026, 7, 15, 9, 0);
    setLocalModificationTime(second, 2026, 7, 15, 9, 0);
    const bool reversed = GENERATE(false, true);
    const auto dbPath = root / (reversed ? "reversed" : "forward") / "ssas.db";
    std::filesystem::create_directories(dbPath.parent_path());
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(dbPath.parent_path() / "docs_entrada",
                                                              dbPath, importColumns(), false);

    const auto result = port.importExternalFiles(
        {.files = reversed ? std::vector{second, first} : std::vector{first, second}});

    INFO(result.message);
    REQUIRE(result.ok());
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    // dirB sorts after dirA: its spelling wins whatever the selection order.
    REQUIRE(ssaTableDump(db) == "202600913|ADM|1.0|report.xlsx");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("import run keeps files with invalid weeks and their valid sibling rows") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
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
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(root / "docs_entrada", dbPath,
                                                              importColumns(), false);

    const auto result = port.importExternalFiles({.files = {broken, valid}});

    INFO(result.message);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(fileResultNamed(*result.importSummary, broken.filename().string()).status ==
            ssa::ports::ImportFileStatus::Applied);
    REQUIRE(fileResultNamed(*result.importSummary, valid.filename().string()).status ==
            ssa::ports::ImportFileStatus::Applied);
    REQUIRE(result.diagnostic.find("invalid integer value in import batch") == std::string::npos);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table") == 2);
    REQUIRE(scalarInt(db, "SELECT COUNT(*) FROM ssa_table WHERE semana_programada IS NULL") == 2);
    REQUIRE(scalarText(db, "SELECT descricao_ssa FROM ssa_table WHERE numero_ssa='202600921'") ==
            "Fixed");
    REQUIRE(scalarText(db, "SELECT descricao_ssa FROM ssa_table WHERE numero_ssa='202600922'") ==
            "Valid but in the broken file");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("sqlite import warns about a stored open row newer than the oldest run terminal") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows stored;
    stored.rows.push_back({{"numero_ssa", "202600923"},
                           {"descricao_ssa", "Open"},
                           {"situacao", "APV"},
                           {"data_planilha", "2026-07-02"}});
    REQUIRE(writer.write(stored, 1, 0, false).rowsWritten == 1);
    const auto terminalAt = [](const std::string& date) {
        ssa::infra::importing::SsaImportBatch batch;
        batch.rows = {{{"numero_ssa", "202600923"},
                       {"descricao_ssa", "Closed " + date},
                       {"situacao", "STE"},
                       {"data_planilha", date}}};
        return batch;
    };
    const auto run =
        ssa::infra::importing::SsaImportConflictResolver{}.resolveBySsaNumberKeepingUnkeyedRows(
            {terminalAt("2026-07-01"), terminalAt("2026-07-03")});

    const auto summary = writer.write(run, 1, 0, false);

    // The stored APV of July 2 is newer than the July 1 terminal row of the run, even if the
    // July 3 terminal row wins it.
    REQUIRE(summary.openAfterTerminalRows == 1);
    REQUIRE(summary.rowsWritten == 1);
}

TEST_CASE("selection above 64 files is imported oldest file first, whatever its order") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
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
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(dbPath.parent_path() / "docs_entrada",
                                                              dbPath, importColumns(), false);

    const auto result = port.importExternalFiles({.files = selection});

    INFO(result.message);
    REQUIRE(result.ok());
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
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
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(dbPath.parent_path() / "docs_entrada",
                                                              dbPath, importColumns(), false);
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
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    const auto split = scalarText(db, sql);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
    REQUIRE(sqlite3_open(aloneDb.string().c_str(), &db) == SQLITE_OK);
    const auto together = scalarText(db, sql);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
    REQUIRE(together == "Zeta|Ana");
    REQUIRE(split == together);
}

TEST_CASE("selection above 64 files breaks a date tie by the case-folded file name") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    // No date in either name and the same modification time: "a" sorts before "Z" once
    // case-folded, although 'Z' < 'a' in raw bytes.
    const auto lower = root / "a.xlsx";
    const auto upper = root / "Z.xlsx";
    writeSsaWorkbook(lower, "202600932", "SCA", "Lower name");
    writeSsaWorkbook(upper, "202600932", "STE", "Upper name");
    setLocalModificationTime(lower, 2026, 7, 10, 9, 0);
    setLocalModificationTime(upper, 2026, 7, 10, 9, 0);
    // 63 older fillers and one newer: the tied pair straddles the boundary of 64 files.
    std::vector<std::filesystem::path> fillers;
    for (int index = 0; index < 64; ++index) {
        const auto date = index < 63 ? std::string{"05-07-2026"} : std::string{"15-07-2026"};
        fillers.push_back(root / ("SSA_" + date + "_0900AM (" + std::to_string(index) + ").xlsx"));
        writeSsaWorkbook(fillers.back(), std::to_string(202601100 + index), "ADM", "Filler");
    }
    const bool upperFirst = GENERATE(false, true);
    std::vector<std::filesystem::path> selection{upperFirst ? upper : lower};
    selection.insert(selection.end(), fillers.begin(), fillers.end());
    selection.push_back(upperFirst ? lower : upper);
    const auto dbPath = root / (upperFirst ? "upper" : "lower") / "ssas.db";
    std::filesystem::create_directories(dbPath.parent_path());
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(dbPath.parent_path() / "docs_entrada",
                                                              dbPath, importColumns(), false);

    const auto result = port.importExternalFiles({.files = selection});

    INFO(result.message);
    REQUIRE(result.ok());
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "SELECT situacao FROM ssa_table WHERE numero_ssa='202600932'") == "SCA");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("selection above 64 files puts a file without any date last") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    // A selected file that no longer exists has neither a date in its name nor a
    // modification time: Python sorts it after every dated file.
    std::vector<std::filesystem::path> selection{root / "aaa_missing.xlsx"};
    for (int index = 0; index < 64; ++index) {
        selection.push_back(root / ("SSA_15-07-2026_0900AM (" + std::to_string(index) + ").xlsx"));
        writeSsaWorkbook(selection.back(), std::to_string(202601200 + index), "ADM", "Filler");
    }
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(dbPath.parent_path());
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(root / "docs_entrada", dbPath,
                                                              importColumns(), false);

    const auto result = port.importExternalFiles({.files = selection});

    INFO(result.message);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->files.size() == 65);
    REQUIRE(result.importSummary->files.back().source == "aaa_missing.xlsx");
    REQUIRE(result.importSummary->inserts == 64);
}

TEST_CASE("spreadsheet import preserves null literals and trims business text") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto workbook = root / "SSA_15-07-2026.xlsx";
    const auto dbPath = root / "ssas.db";
    writeWorkbook(workbook,
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                          inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao"),
                          inlineCell("E1", "Setor Executor"), inlineCell("F1", "Setor Emissor")}) +
                      row(2, {inlineCell("A2", "202601300"), inlineCell("B2", "ADM"),
                              inlineCell("C2", "Trim and null"), inlineCell("D2", "2026-07-01"),
                              inlineCell("E2", "  Equipe A  "), inlineCell("F2", " NULL ")}));
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(root / "docs_entrada", dbPath,
                                                              importColumns(), false);

    const auto result = port.importExternalFiles({.files = {workbook}});

    INFO(result.message);
    REQUIRE(result.ok());
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "SELECT setor_executor FROM ssa_table WHERE numero_ssa='202601300'") ==
            "Equipe A");
    REQUIRE(scalarText(db, "SELECT setor_emissor FROM ssa_table "
                           "WHERE numero_ssa='202601300'") == "NULL");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("sqlite import normalizes direct rows and retained merged business values") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows rows;
    rows.rows.push_back({{"numero_ssa", "202601301"},
                         {"descricao_ssa", "  Original  "},
                         {"setor_emissor", " NULL "},
                         {"arquivo_origem", "  source.xlsx  "},
                         {"data_planilha", "2026-07-01"}});
    REQUIRE(writer.write(rows, 1, 0, false).rowsWritten == 1);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(
        sqliteWriterAccess(), dbPath, ssa::domain::ColumnCatalog::storageColumns());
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
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "SELECT justificativa FROM ssa_table") == "-");
    REQUIRE(scalarInt(db, "SELECT valores_originais IS NULL FROM ssa_table") == 1);
    REQUIRE(writer.write(rows, 1, 0, false).rowsWritten == 0);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("sqlite import includes literal null text when breaking a content tie") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows rows;
    rows.rows.push_back(
        {{"numero_ssa", "202601302"}, {"descricao_ssa", "A"}, {"data_planilha", "2026-07-01"}});
    REQUIRE(writer.write(rows, 1, 0, false).rowsWritten == 1);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db,
                         "UPDATE ssa_table SET setor_executor='NULL', descricao_ssa='A', "
                         "data_planilha='2026-07-01' WHERE numero_ssa='202601302'",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    REQUIRE(scalarText(db, "SELECT setor_executor FROM ssa_table") == "NULL");

    rows.rows.front()["descricao_ssa"] = "Z";
    rows.rows.front()["setor_executor"] = " NULL ";
    REQUIRE(writer.write(rows, 1, 0, false).rowsWritten == 1);

    // Both literal NULL fields count as content. With equal field counts and dates,
    // the larger canonical JSON wins: descricao_ssa "Z" sorts after "A".
    REQUIRE(scalarText(db, "SELECT descricao_ssa FROM ssa_table") == "Z");
    REQUIRE(scalarText(db, "SELECT setor_executor FROM ssa_table") == "NULL");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("spreadsheet import replay of padded business cells writes zero rows") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto workbook = root / "SSA_15-07-2026.xlsx";
    const auto dbPath = root / "ssas.db";
    writeWorkbook(workbook,
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                          inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao"),
                          inlineCell("E1", "Setor Executor")}) +
                      row(2, {inlineCell("A2", "202601303"), inlineCell("B2", "ADM"),
                              inlineCell("C2", "Padded replay"), inlineCell("D2", "2026-07-01"),
                              inlineCell("E2", "  Equipe A  ")}));
    setLocalModificationTime(workbook, 2026, 7, 15, 9, 0);
    // The same file again would be skipped as already imported: replay an identical copy
    // (same name and modification time) from another folder, so it is compared row by row.
    const auto copy = root / "again" / workbook.filename();
    std::filesystem::create_directories(copy.parent_path());
    std::filesystem::copy_file(workbook, copy);
    setLocalModificationTime(copy, 2026, 7, 15, 9, 0);
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(root / "docs_entrada", dbPath,
                                                              importColumns());
    const auto first = port.importExternalFiles({.files = {workbook}});
    INFO(first.message);
    REQUIRE(first.ok());
    REQUIRE(first.importSummary.has_value());
    REQUIRE(first.importSummary->inserts == 1);

    const auto replay = port.importExternalFiles({.files = {copy}});
    INFO(replay.message);
    REQUIRE(replay.ok());
    REQUIRE(replay.importSummary.has_value());
    const auto& summary = *replay.importSummary;
    REQUIRE(summary.inserts + summary.updates + summary.verified == 0);
    REQUIRE(summary.unchangedRows == 1);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarText(db, "SELECT setor_executor FROM ssa_table WHERE numero_ssa='202601303'") ==
            "Equipe A");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("workbook source dates overwrite sheet cells with the filename date or local mtime") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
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
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(root / "docs_entrada", dbPath,
                                                              importColumns());
    const auto result = port.importExternalFiles({.files = {workbook}});
    INFO(result.message);
    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->inserts == 2);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto workbook = root / "counts.xlsx";
    writeWorkbook(workbook,
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                          inlineCell("C1", "Data Cadastro"), inlineCell("D1", "Reprogramacoes"),
                          inlineCell("E1", "Total de Reprogramacoes")}) +
                      row(2, {inlineCell("A2", "202600001"), inlineCell("B2", "Valid first row"),
                              inlineCell("C2", "2026-07-14"), inlineCell("D2", "3.0"),
                              inlineCell("E2", "7")}) +
                      row(3, {inlineCell("A3", "202600002"), inlineCell("B3", "Fraction"),
                              inlineCell("C3", "2026-07-14"), inlineCell("D3", "2.5"),
                              inlineCell("E3", "7")}));
    const auto dbPath = root / "ssas.db";
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(root / "docs_entrada", dbPath,
                                                              importColumns(), false);
    std::vector<ssa::ports::WorkflowProgress> progress;
    const auto result = port.importExternalFiles(
        {.files = {workbook}, .progress = [&](const auto& update) { progress.push_back(update); }});
    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.ok());
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->validRows == 2);
    const auto shown = std::ranges::find_if(progress, [](const auto& update) {
        return update.level == ssa::ports::WorkflowProgressLevel::Warning &&
               update.status.find("contagem(ns) invalida(s)") != std::string::npos;
    });
    REQUIRE(shown != progress.end());
    REQUIRE(shown->status.find("num_reprogramacoes='2.5'") != std::string::npos);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(
                db, "SELECT num_reprogramacoes FROM ssa_table WHERE numero_ssa='202600001'") == 3);
    // Empty, not backfilled with the total of 7; the sheet text stays in valores_originais.
    REQUIRE(scalarInt(db, "SELECT num_reprogramacoes IS NULL FROM ssa_table "
                          "WHERE numero_ssa='202600002'") == 1);
    REQUIRE(scalarInt(db, "SELECT total_de_reprogramacoes FROM ssa_table "
                          "WHERE numero_ssa='202600002'") == 7);
    REQUIRE(scalarText(db, "SELECT valores_originais FROM ssa_table WHERE numero_ssa='202600002'")
                .find(R"("num_reprogramacoes":"2.5")") != std::string::npos);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("sqlite legacy deviation counts use the same numeric coercion") {
    for (const auto* text : {"Desvio: 2", "sem desvio", "2,0", "Desvio #2", "3.0", "2.5"}) {
        INFO(text);
        QTemporaryDir tempDir;
        REQUIRE(tempDir.isValid());
        const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
        const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                               importColumns());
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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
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
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(
        root / "docs_entrada", dbPath, ssa::domain::ColumnCatalog::storageColumns());
    const auto first = port.importExternalFiles({.files = {workbook}});
    INFO(first.message);
    REQUIRE(first.ok());
    REQUIRE(first.importSummary.has_value());
    REQUIRE(first.importSummary->inserts == 1);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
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

TEST_CASE("sqlite original-only changes do not write and a new value clears its last original") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(sqlite3_exec(db,
                         "CREATE TABLE ssa_table (id INTEGER PRIMARY KEY, numero_ssa TEXT, "
                         "descricao_ssa TEXT, data_cadastro TEXT, data_planilha TEXT)",
                         nullptr, nullptr, nullptr) == SQLITE_OK);
    const std::vector<ssa::domain::ColumnDef> columns{
        {"id", ssa::domain::ColumnType::Integer},
        {"numero_ssa", ssa::domain::ColumnType::Text},
        {"descricao_ssa", ssa::domain::ColumnType::Text},
        {"data_cadastro", ssa::domain::ColumnType::DateText},
        {"data_planilha", ssa::domain::ColumnType::DateText},
        {"valores_originais", ssa::domain::ColumnType::Text}};
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath, columns);
    ssa::infra::importing::ResolvedSsaImportRows rows;
    rows.rows.push_back(
        {{"numero_ssa", "202660001"},
         {"descricao_ssa", "old"},
         {"data_cadastro", "2026-07-13 00:00:00"},
         {"data_planilha", "2026-09-01T08:00:00"},
         {"valores_originais", "{\"descricao_ssa\":\" old \",\"solicitante\":\"N/A\"}"}});
    REQUIRE(writer.write(rows, 1, 0, false).rowsInserted == 1);
    REQUIRE(scalarText(db, "SELECT type FROM pragma_table_info('ssa_table') "
                           "WHERE name='valores_originais'") == "TEXT");
    const auto version = scalarInt(db, "PRAGMA data_version");
    rows.rows.front()["valores_originais"] = "{\"descricao_ssa\":\"old \"}";
    const auto repeated = writer.write(rows, 1, 0, false);
    REQUIRE(repeated.rowsWritten == 0);
    REQUIRE(repeated.rowsUpdated == 0);
    REQUIRE(repeated.rowsVerified == 0);
    REQUIRE(repeated.rowsUnchanged == 1);
    REQUIRE(scalarInt(db, "PRAGMA data_version") == version);
    REQUIRE(scalarText(db, "SELECT valores_originais FROM ssa_table") ==
            "{\"descricao_ssa\":\" old \"}");
    rows.rows.front()["descricao_ssa"] = "new";
    rows.rows.front()["data_planilha"] = "2026-09-02T08:00:00";
    rows.rows.front().erase("valores_originais");
    REQUIRE(writer.write(rows, 1, 0, false).rowsUpdated == 1);
    REQUIRE(scalarText(db, "SELECT descricao_ssa FROM ssa_table") == "new");
    REQUIRE(scalarInt(db, "SELECT valores_originais IS NULL FROM ssa_table") == 1);
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
}

TEST_CASE("sqlite replay creates originals column only on a real write") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto dbPath = std::filesystem::path{tempDir.path().toStdString()} / "ssas.db";
    const ssa::infra::sqlite::SqliteSsaImportWriter writer(sqliteWriterAccess(), dbPath,
                                                           importColumns());
    ssa::infra::importing::ResolvedSsaImportRows rows;
    rows.rows.push_back({{"numero_ssa", "202660001"},
                         {"descricao_ssa", "text"},
                         {"data_cadastro", "2026-07-13 00:00:00"},
                         {"data_planilha", "2026-09-01T08:00:00"}});
    REQUIRE(writer.write(rows, 1, 0, false).rowsInserted == 1);
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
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

TEST_CASE("spreadsheet deadline status keeps the original under prazo_limite") {
    ssa::infra::importing::SpreadsheetTable table;
    table.rows = {{"numero_ssa", "descricao_ssa", "data_cadastro", "Prazo Limite"},
                  {"202660001", "Description", "2026-07-13 00:00:00", "Nao Aplica"}};
    const auto mapped = ssa::infra::importing::SsaSpreadsheetMapper::map(table);
    REQUIRE(mapped.rows.size() == 1);
    const auto& values = mapped.rows.front();
    REQUIRE(values.at("status_execucao_prazo") == "Nao Aplica");
    REQUIRE_FALSE(values.contains("prazo_limite"));
    REQUIRE(values.at("valores_originais") == "{\"prazo_limite\":\"Nao Aplica\"}");
}

TEST_CASE("xlsx registration dates never use another column for empty or sparse cells") {
    const auto layout = GENERATE("absent", "empty", "sparse", "trailing", "missing-canonical");
    INFO(layout);
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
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

TEST_CASE("a newer file that differs only in original spelling is verified, not updated") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto older = root / "SSA_14-07-2026_0900AM.xlsx";
    const auto newer = root / "SSA_15-07-2026_0900AM.xlsx";
    writeSsaWorkbook(older, "202600941", "ADM", "Same text");
    // Same business value after trimming; only the original cell differs.
    writeSsaWorkbook(newer, "202600941", "ADM", "  Same text  ");
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(dbPath.parent_path());
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(root / "docs_entrada", dbPath,
                                                              importColumns(), false);
    REQUIRE(port.importExternalFiles({.files = {older}}).ok());

    const auto result = port.importExternalFiles({.files = {newer}});

    INFO(result.message);
    REQUIRE(result.importSummary.has_value());
    REQUIRE(result.importSummary->updates == 0);
    REQUIRE(result.importSummary->verified == 1);
}

TEST_CASE("an empty data_cadastro stays null even with another date") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto workbook = root / "SSA_15-07-2026_0900AM.xlsx";
    writeWorkbook(workbook,
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao da SSA"),
                          inlineCell("C1", "Data Cadastro"), inlineCell("D1", "Desde"),
                          inlineCell("E1", "Desde")}) +
                      row(2, {inlineCell("A2", "202609917"), inlineCell("B2", "Fallback"),
                              inlineCell("C2", ""), inlineCell("D2", ""),
                              inlineCell("E2", "08/07/2026 15:50:41")}));
    const auto dbPath = root / "ssas.db";
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(
        root / "docs_entrada", dbPath, ssa::domain::ColumnCatalog::storageColumns(), false);

    const auto result = port.importExternalFiles({.files = {workbook}});

    INFO(result.message);
    REQUIRE(result.ok());
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
    REQUIRE(scalarInt(db, "SELECT data_cadastro IS NULL FROM ssa_table") == 1);
    REQUIRE(scalarText(db, "SELECT valores_originais FROM ssa_table") ==
            "{\"desde_1\":\"08/07/2026 15:50:41\"}");
    REQUIRE(sqlite3_close(db) == SQLITE_OK);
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

TEST_CASE("initial data setup accepts a later snapshot of an SSA an earlier workbook holds") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto root = ssa::qt::toFileSystemPath(tempDir.path());
    const auto projectRoot = root / "project";
    const auto sourceDirectory = root / "external";
    std::filesystem::create_directories(sourceDirectory);
    const auto header =
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Data de emissao")});
    // Real corpora hold the same SSA in many weekly exports; the later snapshot wins and no row
    // is lost, so the setup must not fail only because the number repeats.
    const auto earlier = sourceDirectory / "A_SSA_06-07-2026_0922AM.xlsx";
    const auto later = sourceDirectory / "B_SSA_13-07-2026_0922AM.xlsx";
    writeWorkbook(earlier,
                  header + row(2, {inlineCell("A2", "202600801"), inlineCell("B2", "APV"),
                                   inlineCell("C2", "First"), inlineCell("D2", "2026-07-01")}));
    writeWorkbook(later,
                  header + row(2, {inlineCell("A2", "202600801"), inlineCell("B2", "APV"),
                                   inlineCell("C2", "Second"), inlineCell("D2", "2026-07-01")}));
    setLocalModificationTime(earlier, 2026, 7, 6, 9, 22);
    setLocalModificationTime(later, 2026, 7, 13, 9, 22);
    ssa::infra::importing::DataSetupPort port(ssa::platform::publishFileExclusively);

    const auto result = port.execute({.action = ssa::ports::DataSetupAction::ImportXlsx,
                                      .projectRoot = projectRoot,
                                      .xlsxFiles = {earlier, later}});

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.ok);
    ssa::infra::sqlite::SqliteConnection database(projectRoot / "data" / "ssas.db",
                                                  ssa::infra::sqlite::SqliteOpenMode::ReadOnly);
    REQUIRE(scalarInt(database.handle(), "SELECT COUNT(*) FROM ssa_table") == 1);
    REQUIRE(scalarText(database.handle(),
                       "SELECT descricao_ssa FROM ssa_table WHERE numero_ssa = '202600801'") ==
            "Second");
    for (const auto& file : {earlier, later}) {
        REQUIRE(std::filesystem::exists(file));
        REQUIRE(std::filesystem::exists(projectRoot / "docs_entrada" / "processadas" /
                                        file.filename()));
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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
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
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(root / "input", root / "ssas.db",
                                                              importColumns(), false);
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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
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
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(input, dbPath, importColumns(),
                                                              false);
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
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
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
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(root / "input", dbPath,
                                                              importColumns(), false);
    const auto result = port.importExternalFiles({.files = {workbook}});
    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.ok());
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto workbook = root / "SSA_16-07-2026.xlsx";
    writeWorkbook(workbook,
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao"),
                          inlineCell("C1", "Data Cadastro")}) +
                      row(2, {inlineCell("A2", "202600001.5"), inlineCell("B2", "Fraction"),
                              inlineCell("C2", "2026-07-14")}) +
                      row(3, {inlineCell("A3", "202600002"), inlineCell("B3", "Valid"),
                              inlineCell("C3", "2026-07-14")}));
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(root / "input", root / "ssas.db",
                                                              importColumns(), false);
    const auto result = port.importExternalFiles({.files = {workbook}});
    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE_FALSE(result.ok());
}

TEST_CASE("P7 repeated workbook event updates metadata and preserves legacy payload and sequence") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto dbPath = root / "ssas.db";
    std::filesystem::create_directories(root / "input" / "processadas" / "nosurvivor");
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(root / "input", dbPath,
                                                              importColumns());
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
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto root = std::filesystem::path{tempDir.path().toStdString()};
    const auto inputDirectory = root / "docs_entrada";
    const auto dbPath = root / "data" / "ssas.db";
    std::filesystem::create_directories(inputDirectory);
    std::filesystem::create_directories(dbPath.parent_path());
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
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(inputDirectory, dbPath,
                                                              importColumns());
    ssa::ports::RescanRequest request;
    request.mode = ssa::ports::RescanMode::Full;
    request.execution.rowsPerChunk = 3; // the SSA of row 3 has its child in the next chunk

    const auto result = port.rescan(request);

    INFO(result.message);
    INFO(result.diagnostic);
    REQUIRE(result.ok());
    sqlite3* db = nullptr;
    REQUIRE(sqlite3_open(dbPath.string().c_str(), &db) == SQLITE_OK);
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
            ssa::infra::importing::SpreadsheetImportWorkflowPort port(base / "docs_entrada", dbPath,
                                                                      importColumns());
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

TEST_CASE("source values identify a file by its content, not by its name") {
    SourceValuesFixture fixture;
    const auto copy = fixture.sources / "SSAs Executadas_11-06-2026_0929AM__1.xlsx";
    const auto laterName = fixture.sources / "SSAs Executadas_12-06-2026_0800AM.xlsx";
    std::filesystem::copy_file(fixture.executadas, copy);
    std::filesystem::copy_file(fixture.executadas, laterName);
    const auto dbPath = fixture.importRuns("names", {{copy}, {laterName}, {fixture.executadas}});
    const ssa::infra::sqlite::SqliteConnection db(dbPath);
    REQUIRE(scalarInt(db.handle(), "SELECT COUNT(DISTINCT file_sha256) FROM ssa_source_files") ==
            1);
    // Same content: one entry per file date, the smallest name for each date.
    REQUIRE(scalarInt(db.handle(), "SELECT COUNT(*) FROM ssa_source_files") == 2);
    REQUIRE(scalarText(db.handle(),
                       "SELECT file_name FROM ssa_source_files ORDER BY "
                       "file_timestamp LIMIT 1") == "SSAs Executadas_11-06-2026_0929AM.xlsx");
    CHECK(sourceTableRows(fixture.importRuns(
              "names2", {{fixture.executadas}, {laterName}, {copy}})) == sourceTableRows(dbPath));
    // Same name, different content (another folder): two identities, nothing mixed.
    const auto otherFolder = fixture.root / "other";
    std::filesystem::create_directories(otherFolder);
    const auto sameName = otherFolder / fixture.executadas.filename();
    writeWorkbook(sameName, consultaSourceRows());
    const auto mixed = fixture.importRuns("samename", {{fixture.executadas}, {sameName}});
    const ssa::infra::sqlite::SqliteConnection mixedDb(mixed);
    CHECK(scalarInt(mixedDb.handle(), "SELECT COUNT(DISTINCT file_sha256) FROM ssa_source_files") ==
          2);
    CHECK(scalarInt(mixedDb.handle(), "SELECT COUNT(*) FROM ssa_source_values WHERE "
                                      "column_key='situacao' AND value='SCA' AND first_file="
                                      "(SELECT file_sha256 FROM ssa_source_files WHERE "
                                      "headers_json NOT LIKE '%Semana%')") == 1);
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
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(base / "docs_entrada", dbPath,
                                                              importColumns());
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

TEST_CASE("source values keep the original SAM report, not the adapted table") {
    SourceValuesFixture fixture;
    const auto samRoot = fixture.root / "sam-ok";
    const auto samDb = samRoot / "data" / "ssas.db";
    std::filesystem::create_directories(samDb.parent_path());
    const auto workbook = fixture.sources / "sam.xlsx";
    writeWorkbook(workbook, samWorkbookRows("202600713", "IEE3", "First sector"));
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(samRoot / "docs_entrada", samDb,
                                                              importColumns());
    const auto result = port.importSamArtifacts({{{workbook, "IEE3", 1, 1, 0}}});
    INFO(result.message);
    REQUIRE(result.ok());
    // Both dates and the fields the adapter drops stay, with sheet and Excel row.
    for (const auto* header : {"issue_datetime", "emission_datetime", "process_status",
                               "detail_present", "situation_desc"}) {
        INFO(header);
        CHECK(sourceValueCount(samDb, std::string{"numero_ssa='202600713' AND source_header='"} +
                                          header +
                                          "' AND first_sheet='Consulta SSA' AND "
                                          "first_row=2") == 1);
    }
    CHECK(sourceValueCount(samDb, "source_header='situation_desc' AND "
                                  "value='STE - SERVICO TERMINADO'") == 1);
}

TEST_CASE("source values of a sheet read in chunks equal the whole sheet, with Excel rows") {
    SourceValuesFixture fixture;
    const auto workbook = fixture.sources / "Consulta SSA - 03-07-2026_0900AM.xlsx";
    std::string rows =
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Situacao"),
                inlineCell("C1", "Descricao da SSA"), inlineCell("D1", "Emitida Em")});
    for (int line = 2; line <= 6; ++line) {
        const auto index = std::to_string(line);
        rows += row(line, {inlineCell(("A" + index).c_str(), "20260790" + index),
                           inlineCell(("B" + index).c_str(), "APG"),
                           inlineCell(("C" + index).c_str(), "Linha " + index),
                           inlineCell(("D" + index).c_str(), "26/05/2026 09:00:00")});
    }
    writeWorkbook(workbook, rows);
    std::vector<std::vector<std::string>> results;
    for (const std::size_t chunk : {std::size_t{1}, std::size_t{2}, std::size_t{1000}}) {
        const auto base = fixture.root / ("chunk" + std::to_string(chunk));
        const auto dbPath = base / "data" / "ssas.db";
        std::filesystem::create_directories(dbPath.parent_path());
        ssa::infra::importing::SpreadsheetImportWorkflowPort port(base / "docs_entrada", dbPath,
                                                                  importColumns());
        ssa::ports::ImportExternalFilesRequest request{.files = {workbook}};
        request.execution.rowsPerChunk = chunk;
        const auto result = port.importExternalFiles(request);
        INFO(result.message);
        REQUIRE(result.ok());
        REQUIRE(sourceValueCount(dbPath,
                                 "numero_ssa='202607906' AND column_key='descricao_ssa' "
                                 "AND value='Linha 6' AND first_row=6 AND last_row=6") == 1);
        results.push_back(sourceTableRows(dbPath));
    }
    CHECK(results[0] == results[2]);
    CHECK(results[1] == results[2]);
}

TEST_CASE("a repeated header means the same in every report family through its context") {
    SourceValuesFixture fixture;
    // Pendentes: "Desde" after "Tempo Excedido" is the 1st "Desde" of the row; in Desvio it is
    // the 2nd. Same meaning, same stored column: one value, not two.
    const auto pendentes = fixture.sources / "Pendentes de Execucao_04-11-2026_0917AM.xlsx";
    writeWorkbook(pendentes,
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao da SSA"),
                          inlineCell("C1", "Emitida Em"), inlineCell("D1", "Tempo Excedido"),
                          inlineCell("E1", "Desde"), inlineCell("F1", "Tempo Total"),
                          inlineCell("G1", "Desde")}) +
                      row(2, {inlineCell("A2", "202607918"), inlineCell("B2", "Coleta"),
                              inlineCell("C2", "26/05/2026 09:00:00"), inlineCell("D2", "1d"),
                              inlineCell("E2", "10/06/2026 10:00:00"), inlineCell("F2", "2d"),
                              inlineCell("G2", "09/06/2026 10:00:00")}));
    const auto desvio = fixture.sources / "SSAs com Desvio na Programacao_04-11-2026_0918AM.xlsx";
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
    const auto dbPath = fixture.importRuns("families", {{pendentes, desvio}});
    CHECK(sourceValueCount(dbPath, "source_header='Desde' AND header_context='Tempo Excedido' "
                                   "AND header_occurrence=1 AND value='10/06/2026 10:00:00'") == 1);
    CHECK(sourceValueCount(dbPath, "source_header='Desde' AND header_context='Tempo Total' "
                                   "AND value='09/06/2026 10:00:00'") == 1);
    CHECK(sourceValueCount(dbPath, "source_header='Desde' AND header_context='Tempo Disponivel' "
                                   "AND value='01/06/2026 10:00:00'") == 1);
}

// Slice 2A: column_key is the source meaning of a cell, not only an app column. None of these keys
// is a ColumnCatalog column; the SQLite writer stores them as they are.
TEST_CASE("Justificativa and Justificativa sem APR keep distinct source keys") {
    SourceValuesFixture fixture;
    const auto headers = [](const std::string& justification) {
        return row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao da SSA"),
                       inlineCell("C1", "Emitida Em"), inlineCell("D1", justification)});
    };
    const auto values = [](const std::string& text) {
        return row(2, {inlineCell("A2", "202607918"), inlineCell("B2", "Coleta"),
                       inlineCell("C2", "26/05/2026 09:00:00"), inlineCell("D2", text)});
    };
    const auto withApr = fixture.sources / "SSAs com Desvio na Programacao_05-11-2026_0900AM.xlsx";
    const auto withoutApr = fixture.sources / "SSAs sem APR_05-11-2026_0901AM.xlsx";
    writeWorkbook(withApr, headers("Justificativa") + values("por desvio"));
    writeWorkbook(withoutApr, headers("Justificativa sem APR") + values("sem apr"));
    const auto dbPath = fixture.importRuns("just", {{withApr, withoutApr}});
    CHECK(sourceValueCount(dbPath, "column_key='justificativa' AND source_header='Justificativa' "
                                   "AND value='por desvio'") == 1);
    CHECK(sourceValueCount(dbPath,
                           "column_key='justificativa_sem_apr' AND "
                           "source_header='Justificativa sem APR' AND value='sem apr'") == 1);
    CHECK(sourceValueCount(dbPath, "column_key='justificativa' AND "
                                   "source_header='Justificativa sem APR'") == 0);
}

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

TEST_CASE("source keys are the same in any import order") {
    SourceValuesFixture fixture;
    const auto desvio = fixture.sources / "SSAs com Desvio na Programacao_05-11-2026_0920AM.xlsx";
    writeWorkbook(desvio,
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao da SSA"),
                          inlineCell("C1", "Emitida Em"), inlineCell("D1", "Justificativa"),
                          inlineCell("E1", "Tempo Excedido"), inlineCell("F1", "Desde"),
                          inlineCell("G1", "Ate"), inlineCell("H1", "Tempo Total"),
                          inlineCell("I1", "Desde"), inlineCell("J1", "Ate")}) +
                      row(2, {inlineCell("A2", "202607918"), inlineCell("B2", "Coleta"),
                              inlineCell("C2", "26/05/2026 09:00:00"), inlineCell("D2", "a"),
                              inlineCell("E2", "1d"), inlineCell("F2", "10/06/2026 10:00:00"),
                              inlineCell("G2", "11/06/2026 10:00:00"), inlineCell("H2", "2d"),
                              inlineCell("I2", "09/06/2026 10:00:00"),
                              inlineCell("J2", "12/06/2026 10:00:00")}));
    const auto semApr = fixture.sources / "SSAs sem APR_05-11-2026_0921AM.xlsx";
    writeWorkbook(
        semApr,
        row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao da SSA"),
                inlineCell("C1", "Emitida Em"), inlineCell("D1", "Justificativa sem APR")}) +
            row(2, {inlineCell("A2", "202607918"), inlineCell("B2", "Coleta"),
                    inlineCell("C2", "26/05/2026 09:00:00"), inlineCell("D2", "b")}));
    const auto expected = sourceTableRows(fixture.importRuns("ds", {{desvio}, {semApr}}));
    REQUIRE_FALSE(expected.empty());
    CHECK(sourceTableRows(fixture.importRuns("sd", {{semApr}, {desvio}})) == expected);
    CHECK(sourceTableRows(fixture.importRuns("both", {{semApr, desvio}})) == expected);
}

// Characterizes slice 1 (it passes before slice 2A): both timestamps are kept; only the winner of
// columnMapFromHeader carries the app key. Separate columns are not defined by any document.
TEST_CASE("Emitida Em and Data Cadastro are both kept, in either column order") {
    SourceValuesFixture fixture;
    const auto issueFirst = fixture.sources / "Consulta SSA - 05-11-2026_0930AM.xlsx";
    writeWorkbook(issueFirst,
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao da SSA"),
                          inlineCell("C1", "Data Cadastro"), inlineCell("D1", "Emitida Em")}) +
                      row(2, {inlineCell("A2", "202607001"), inlineCell("B2", "Coleta"),
                              inlineCell("C2", "27/05/2026 10:00:00"),
                              inlineCell("D2", "26/05/2026 09:00:00")}));
    const auto emissionFirst = fixture.sources / "Consulta SSA - 05-11-2026_0931AM.xlsx";
    writeWorkbook(emissionFirst,
                  row(1, {inlineCell("A1", "Numero SSA"), inlineCell("B1", "Descricao da SSA"),
                          inlineCell("C1", "Emitida Em"), inlineCell("D1", "Data Cadastro")}) +
                      row(2, {inlineCell("A2", "202607002"), inlineCell("B2", "Coleta"),
                              inlineCell("C2", "26/05/2026 09:00:00"),
                              inlineCell("D2", "27/05/2026 10:00:00")}));
    const auto dbPath = fixture.importRuns("q2", {{issueFirst}, {emissionFirst}});
    for (const auto* number : {"202607001", "202607002"}) {
        const std::string ssa = std::string{"numero_ssa='"} + number + "' AND ";
        CHECK(sourceValueCount(dbPath, ssa + "column_key='data_cadastro' AND "
                                             "source_header='Emitida Em' AND "
                                             "value='26/05/2026 09:00:00'") == 1);
        CHECK(sourceValueCount(dbPath, ssa + "column_key='' AND source_header='Data Cadastro' AND "
                                             "value='27/05/2026 10:00:00'") == 1);
    }
}

TEST_CASE("full rescan keeps the source value tables") {
    SourceValuesFixture fixture;
    const auto dbPath = fixture.importRuns("rescan", {{fixture.executadas}});
    {
        const ssa::infra::sqlite::SqliteConnection db(
            dbPath, ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
        ssa::infra::sqlite::executeSqlScript(
            db.handle(), "INSERT INTO ssa_source_values VALUES ('999999999','descricao_ssa',"
                         "'Descricao da SSA','',1,'sentinela','2020-01-01 00:00:00','zz','S',2,"
                         "'2020-01-01 00:00:00','zz','S',2)");
    }
    ssa::infra::importing::SpreadsheetImportWorkflowPort port(
        fixture.root / "rescan" / "docs_entrada", dbPath, importColumns());
    ssa::ports::RescanRequest request;
    request.mode = ssa::ports::RescanMode::Full;
    const auto result = port.rescan(request);
    INFO(result.message);
    INFO(result.diagnostic);
    // The rescan really ran (ssa_table rebuilt from the processed file) and kept the sentinel.
    REQUIRE(result.ok());
    const ssa::infra::sqlite::SqliteConnection db(dbPath);
    REQUIRE(scalarInt(db.handle(), "SELECT COUNT(*) FROM ssa_table WHERE numero_ssa='202607918'") ==
            1);
    CHECK(sourceValueCount(dbPath, "value='sentinela'") == 1);
}
