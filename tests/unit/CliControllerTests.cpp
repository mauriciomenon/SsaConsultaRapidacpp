// Catch2 tests of the CLI controller, request mapper and printer: arguments, output and workflows.
#include "SsaCliController.h"
#include "SsaCliPrinter.h"
#include "SsaCliRequestMapper.h"
#include "SsaCliUsageError.h"
#include "ports/ISsaBrowsePort.h"
#include "ports/IWorkflowPorts.h"
#include "qt/FilesystemPath.h"

#include <catch2/catch_test_macros.hpp>

#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include <fstream>
#include <iostream>
#include <regex>
#include <sstream>

namespace {

    class CapturingImportPort final : public ssa::ports::IImportWorkflowPort {
      public:
        [[nodiscard]] ssa::ports::WorkflowResult
        importExternalFiles(const ssa::ports::ImportExternalFilesRequest& request,
                            std::stop_token = {}) override {
            (void)request;
            return {ssa::ports::WorkflowStatus::NotImplemented,
                    "import external files workflow adapter is unavailable"};
        }

        [[nodiscard]] ssa::ports::WorkflowResult rescan(const ssa::ports::RescanRequest& request,
                                                        std::stop_token = {}) override {
            lastRequest = request;
            called = true;
            return {ssa::ports::WorkflowStatus::Succeeded, "rescan requested"};
        }

        ssa::ports::RescanRequest lastRequest;
        bool called = false;
    };

    class CapturingDerivadasPort final : public ssa::ports::IDerivadasPort {
      public:
        [[nodiscard]] bool legacySpreadsheetConverterAvailable() const override {
            return false;
        }

        [[nodiscard]] ssa::ports::WorkflowResult
        importDerivations(const ssa::ports::ImportDerivationsRequest&,
                          std::stop_token = {}) override {
            return {ssa::ports::WorkflowStatus::Succeeded, "derivadas import requested"};
        }

        [[nodiscard]] ssa::ports::WorkflowResult
        cleanOrphanDerivations(std::stop_token = {}) override {
            called = true;
            return {ssa::ports::WorkflowStatus::Succeeded, "orphan derivation cleanup requested"};
        }

        bool called = false;
    };

    class UnusedBrowsePort final : public ssa::ports::ISsaBrowsePort {
      public:
        ssa::domain::SsaPageResult page(const ssa::domain::SsaPageRequest&,
                                        std::stop_token = {}) const override {
            return {};
        }
        std::size_t count(const ssa::domain::SsaPageRequest&, std::stop_token = {}) const override {
            return 0;
        }
        std::optional<ssa::domain::SsaRecord> details(const ssa::domain::SsaNumber&,
                                                      std::stop_token = {}) const override {
            return std::nullopt;
        }
        std::vector<ssa::domain::SsaDerivadaEntry>
        derivadasDiretas(const ssa::domain::SsaNumber&, std::stop_token = {}) const override {
            return {};
        }
        std::vector<std::string> distinctValues(const ssa::domain::DistinctValuesRequest&,
                                                std::stop_token = {}) const override {
            return {};
        }
        std::size_t maxValueLength(std::string_view, std::stop_token = {}) const override {
            return 0;
        }
        ssa::ports::SsaReadResult readAll(const ssa::domain::SsaPageRequest&,
                                          ssa::ports::SsaRecordConsumer,
                                          std::stop_token = {}) const override {
            return {};
        }
    };

    std::shared_ptr<ssa::application::SsaBrowseService>
    unusedBrowseFactory(const std::filesystem::path& path) {
        (void)path;
        return {};
    }

    ssa::app::cli::SsaCliController
    controllerWithWorkflow(const std::shared_ptr<ssa::application::SsaWorkflowService>& workflows) {
        return ssa::app::cli::SsaCliController{
            unusedBrowseFactory, [workflows] { return workflows; },
            [workflows](const std::filesystem::path&, const std::filesystem::path&) {
                return workflows;
            }};
    }

    std::string existingDatabaseArgument() {
        const auto path = std::filesystem::temp_directory_path() / "ssa_cli_controller_test.db";
        {
            std::ofstream database(path);
        }
        return path.string();
    }

    class StderrCapture final {
      public:
        StderrCapture() : previous_(std::cerr.rdbuf(buffer_.rdbuf())) {}

        ~StderrCapture() {
            std::cerr.rdbuf(previous_);
        }

        [[nodiscard]] std::string text() const {
            return buffer_.str();
        }

      private:
        std::ostringstream buffer_;
        std::streambuf* previous_;
    };

} // namespace

TEST_CASE("cli prints actionable database guidance when db is missing") {
    auto importPort = std::make_shared<CapturingImportPort>();
    auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(importPort);

    const auto controller = controllerWithWorkflow(workflows);
    StderrCapture stderrCapture;

    const int exitCode = controller.run({"ssa"});

    REQUIRE(exitCode == 2);
    const auto output = stderrCapture.text();
    REQUIRE(output.find("error: missing required --db") != std::string::npos);
    REQUIRE(output.find("ssa_consulta_rapida_cli --db <path-to-ssas.db>") != std::string::npos);
    REQUIRE((output.find("Detected project database:") != std::string::npos ||
             output.find("Place the database at <repo>/data/ssas.db") != std::string::npos));
}

TEST_CASE("cli treats rescan as full rescan compatibility alias") {
    auto importPort = std::make_shared<CapturingImportPort>();
    auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(importPort);

    const auto controller = controllerWithWorkflow(workflows);

    const auto databasePath = existingDatabaseArgument();
    const int exitCode =
        controller.run({"ssa", "--rescan", "--db", databasePath.c_str(), "--docs-dir", "."});

    REQUIRE(exitCode == 0);
    REQUIRE(importPort->called);
    REQUIRE(importPort->lastRequest.mode == ssa::ports::RescanMode::Full);
}

// Owner 2026-11-24: a full rescan runs for an hour; stderr names the workbook in progress.
TEST_CASE("cli rescan prints the workbook in progress and the other stages on stderr") {
    auto importPort = std::make_shared<CapturingImportPort>();
    auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(importPort);
    const auto controller = controllerWithWorkflow(workflows);
    const auto databasePath = existingDatabaseArgument();
    StderrCapture stderrCapture;

    REQUIRE(controller.run({"ssa", "--incremental-rescan", "--db", databasePath.c_str(),
                            "--docs-dir", "."}) == 0);
    REQUIRE(importPort->lastRequest.progress);
    using ssa::ports::WorkflowProgressLevel;
    using ssa::ports::WorkflowProgressStage;
    importPort->lastRequest.progress({.stage = WorkflowProgressStage::ProcessingFile,
                                      .currentFile = 3,
                                      .totalFiles = 2247,
                                      .fileName = "SSAs Executadas_23-11-2026_1049AM.xlsx",
                                      .status = "Arquivo 3/2247"});
    importPort->lastRequest.progress({.stage = WorkflowProgressStage::ProcessingFile,
                                      .level = WorkflowProgressLevel::Warning,
                                      .status = "Setor novo fora do cadastro SAM: XYZ1"});
    importPort->lastRequest.progress(
        {.stage = WorkflowProgressStage::Committing, .status = "Gravando no banco"});
    // The summary is the workflow result, printed once by the CLI; the stage does not repeat it.
    importPort->lastRequest.progress(
        {.stage = WorkflowProgressStage::Completed, .status = "import_xlsx_to_sqlite files=3"});

    const std::regex expected{"\\d\\d:\\d\\d:\\d\\d planilha 3 de 2247: SSAs "
                              "Executadas_23-11-2026_1049AM\\.xlsx\n"
                              "\\d\\d:\\d\\d:\\d\\d aviso: Setor novo fora do cadastro SAM: XYZ1\n"
                              "\\d\\d:\\d\\d:\\d\\d Gravando no banco\n$"};
    CHECK(std::regex_search(stderrCapture.text(), expected));
}

// Owner decision 2026-11-25: a command line to fix exits with 2 (was 1 in the rejections of this
// file); a failure while running keeps 1.
TEST_CASE("cli rejects invalid import execution parameters before the workflow") {
    SECTION("nonnumeric chunk size") {
        auto importPort = std::make_shared<CapturingImportPort>();
        auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(importPort);
        const auto controller = controllerWithWorkflow(workflows);
        const auto databasePath = existingDatabaseArgument();
        StderrCapture stderrCapture;

        const int exitCode =
            controller.run({"ssa", "--incremental-rescan", "--import-chunk-rows", "many", "--db",
                            databasePath.c_str(), "--docs-dir", "."});

        CHECK(exitCode == 2);
        CHECK_FALSE(importPort->called);
        CHECK(stderrCapture.text().find("invalid import execution options") != std::string::npos);
    }

    SECTION("busy wait outside retry granularity") {
        auto importPort = std::make_shared<CapturingImportPort>();
        auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(importPort);
        const auto controller = controllerWithWorkflow(workflows);
        const auto databasePath = existingDatabaseArgument();
        StderrCapture stderrCapture;

        const int exitCode = controller.run({"ssa", "--incremental-rescan", "--sqlite-busy-wait-ms",
                                             "7", "--db", databasePath.c_str(), "--docs-dir", "."});

        CHECK(exitCode == 2);
        CHECK_FALSE(importPort->called);
        CHECK(stderrCapture.text().find("invalid import execution options") != std::string::npos);
    }

    SECTION("import execution options without a rescan command") {
        auto importPort = std::make_shared<CapturingImportPort>();
        auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(importPort);
        const auto controller = controllerWithWorkflow(workflows);
        const auto databasePath = existingDatabaseArgument();
        StderrCapture stderrCapture;

        const int exitCode = controller.run(
            {"ssa", "--import-chunk-rows", "10", "--db", databasePath.c_str(), "--docs-dir", "."});

        CHECK(exitCode == 2);
        CHECK_FALSE(importPort->called);
        CHECK(stderrCapture.text().find("require a rescan command") != std::string::npos);
    }
}

TEST_CASE("cli preserves unicode database and import paths") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());

    const QString unicodeRoot = directory.filePath(QString::fromUtf8("cli-unicode-\xE6\xBC\xA2"));
    const QString databasePath = QDir(unicodeRoot).filePath(QStringLiteral("ssas.db"));
    const QString docsPath =
        QDir(unicodeRoot).filePath(QString::fromUtf8("documentos-\xE6\xBC\xA2"));
    REQUIRE(QDir{}.mkpath(docsPath));
    QFile database(databasePath);
    REQUIRE(database.open(QIODevice::WriteOnly));
    database.close();

    auto importPort = std::make_shared<CapturingImportPort>();
    auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(importPort);
    std::filesystem::path capturedDatabasePath;
    std::filesystem::path capturedDocsPath;
    const ssa::app::cli::SsaCliController controller{
        unusedBrowseFactory, [workflows] { return workflows; },
        [&](const std::filesystem::path& databaseValue, const std::filesystem::path& docsValue) {
            capturedDatabasePath = databaseValue;
            capturedDocsPath = docsValue;
            return workflows;
        }};

    const int exitCode = controller.run(
        {"ssa", "--incremental-rescan", "--db", databasePath, "--docs-dir", docsPath});

    REQUIRE(exitCode == 0);
    REQUIRE(capturedDatabasePath == ssa::qt::toFileSystemPath(databasePath));
    REQUIRE(capturedDocsPath == ssa::qt::toFileSystemPath(docsPath));
}

TEST_CASE("cli fails when the listing cannot be written to stdout") {
    // Like a full disk or a closed pipe: every write fails.
    struct FailingBuffer final : std::streambuf {
        int_type overflow(int_type) override {
            return traits_type::eof();
        }
    } failing;
    const auto browse =
        std::make_shared<ssa::application::SsaBrowseService>(std::make_shared<UnusedBrowsePort>());
    const auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(nullptr);
    const ssa::app::cli::SsaCliController controller{
        [browse](const std::filesystem::path&) { return browse; },
        [workflows] { return workflows; },
        [workflows](const std::filesystem::path&, const std::filesystem::path&) {
            return workflows;
        }};
    const auto databasePath = existingDatabaseArgument();
    StderrCapture stderrCapture;
    int exitCode = 0;
    {
        struct StdoutSwap final {
            std::streambuf* previous;
            ~StdoutSwap() {
                std::cout.rdbuf(previous);
                std::cout.clear();
            }
        } swap{std::cout.rdbuf(&failing)};
        exitCode = controller.run({"ssa", "--db", databasePath.c_str()});
    }

    CHECK(exitCode == 1);
    CHECK(stderrCapture.text().find("cannot write output") != std::string::npos);
}

TEST_CASE("cli rejects legacy acao backfill with orphan cleanup guidance") {
    auto derivadasPort = std::make_shared<CapturingDerivadasPort>();
    auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(
        std::make_shared<CapturingImportPort>(), nullptr, nullptr, derivadasPort);

    const auto controller = controllerWithWorkflow(workflows);
    const auto databasePath = existingDatabaseArgument();
    StderrCapture stderrCapture;
    const int exitCode =
        controller.run({"ssa", "--acao", "backfill", "--db", databasePath.c_str()});

    // Owner decision 2026-11-25: a command line to fix exits with 2 (was 1).
    REQUIRE(exitCode == 2);
    REQUIRE_FALSE(derivadasPort->called);
    REQUIRE(stderrCapture.text().find("--clean-orphan-derivations") != std::string::npos);
}

namespace {
    ssa::domain::SsaPageRequest mappedRequest(const QStringList& arguments) {
        QCommandLineParser parser;
        parser.addOptions({{"sort", "sort", "key"},
                           {"asc", "asc"},
                           {"desc", "desc"},
                           {"page", "page", "number"},
                           {"page-size", "page size", "number"},
                           {"search", "search", "text"},
                           {"include-sca-ses-ste", "include"}});
        parser.process(QStringList{"ssa"} + arguments);
        return ssa::app::cli::SsaCliRequestMapper::pageRequest(parser, {"numero_ssa"});
    }
} // namespace

TEST_CASE("cli request mapper rejects ignored direction and negative page size") {
    CHECK_THROWS_AS(mappedRequest({"--asc"}), std::invalid_argument);
    CHECK_THROWS_AS(mappedRequest({"--page-size", "-1"}), std::invalid_argument);
    CHECK(mappedRequest({"--page-size", "5"}).pageSize == 5);
}

// Owner decision 2026-11-25: "--page 0" showed page 1 without a word; a typo in the command line
// exits with 2, a failure while running with 1.
TEST_CASE("cli refuses a page below 1 and exits with 2 for a command line to fix") {
    CHECK_THROWS_AS(mappedRequest({"--page", "0"}), ssa::app::cli::SsaCliUsageError);
    CHECK_THROWS_AS(mappedRequest({"--page", "-3"}), ssa::app::cli::SsaCliUsageError);
    CHECK(mappedRequest({"--page", "3"}).pageIndex == 2);

    const auto browse =
        std::make_shared<ssa::application::SsaBrowseService>(std::make_shared<UnusedBrowsePort>());
    const auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(nullptr);
    const ssa::app::cli::SsaCliController controller{
        [browse](const std::filesystem::path&) { return browse; },
        [workflows] { return workflows; },
        [workflows](const std::filesystem::path&, const std::filesystem::path&) {
            return workflows;
        }};
    const auto databasePath = existingDatabaseArgument();
    StderrCapture stderrCapture;

    CHECK(controller.run({"ssa", "--page", "0", "--db", databasePath.c_str()}) == 2);
    CHECK(stderrCapture.text().find("--page must be at least 1") != std::string::npos);
    CHECK(controller.run({"ssa", "--db", "C:/no/such/ssas.db"}) == 2);
    CHECK(controller.run({"ssa", "--page", "1", "--db", databasePath.c_str()}) == 0);
}

// agy audit 2026-11-30, item 16 (AI reviewer), fixed by Claude under the owner's go-ahead of
// 2026-11-30: an unknown --columns or --sort key is a command line to fix (2); it exited with 1
// like a failure while running.
TEST_CASE("cli exits with 2 for an unknown column or sort key") {
    CHECK_THROWS_AS(mappedRequest({"--sort", "no_such_column"}), ssa::app::cli::SsaCliUsageError);
    CHECK(mappedRequest({"--sort", "situacao"}).sort.columnKey == "situacao");

    const auto browse =
        std::make_shared<ssa::application::SsaBrowseService>(std::make_shared<UnusedBrowsePort>());
    const auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(nullptr);
    const ssa::app::cli::SsaCliController controller{
        [browse](const std::filesystem::path&) { return browse; },
        [workflows] { return workflows; },
        [workflows](const std::filesystem::path&, const std::filesystem::path&) {
            return workflows;
        }};
    const auto databasePath = existingDatabaseArgument();
    StderrCapture stderrCapture;

    CHECK(controller.run({"ssa", "--columns", "numero_ssa,no_such_column", "--db",
                          databasePath.c_str()}) == 2);
    CHECK(stderrCapture.text().find("unknown column: no_such_column") != std::string::npos);
    CHECK(controller.run({"ssa", "--sort", "no_such_column", "--db", databasePath.c_str()}) == 2);
    CHECK(stderrCapture.text().find("unknown sort column: no_such_column") != std::string::npos);
    CHECK(controller.run({"ssa", "--columns", "numero_ssa,situacao", "--sort", "situacao", "--db",
                          databasePath.c_str()}) == 0);
}

TEST_CASE("cli printer keeps one line and fixed columns per record") {
    std::ostringstream output;
    const ssa::app::cli::SsaCliPrinter printer(output);
    ssa::domain::SsaPageResult page;
    page.rows.push_back(ssa::domain::SsaRecord{
        {{"numero_ssa", "202600001"}, {"descricao_ssa", "a\tb\nc\x1b[31m"}}});

    printer.printPage(page, {"numero_ssa", "descricao_ssa"});

    CHECK(output.str() == "numero_ssa\tdescricao_ssa\n202600001\ta b c [31m\n");
}

TEST_CASE("cli details keep one key=value line per field when a value has line breaks") {
    std::ostringstream output;
    const ssa::app::cli::SsaCliPrinter printer(output);

    printer.printDetails(ssa::domain::SsaRecord{{{"descricao_ssa", "a\nnumero_ssa=forged\r"}}});

    CHECK(output.str() == "descricao_ssa=a numero_ssa=forged \n");
}

TEST_CASE("cli rejects workflow commands combined with export or details") {
    auto importPort = std::make_shared<CapturingImportPort>();
    auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(importPort);
    const auto controller = controllerWithWorkflow(workflows);
    const auto databasePath = existingDatabaseArgument();
    QTemporaryDir outputDir;
    REQUIRE(outputDir.isValid());
    const auto csvPath = outputDir.filePath(QStringLiteral("out.csv")).toStdString();

    // Owner decision 2026-11-25: a command line to fix exits with 2 (was 1).
    REQUIRE(controller.run({"ssa", "--rescan", "--export", csvPath.c_str(), "--db",
                            databasePath.c_str(), "--docs-dir", "."}) == 2);
    REQUIRE(controller.run({"ssa", "--incremental-rescan", "--details", "202600001", "--db",
                            databasePath.c_str(), "--docs-dir", "."}) == 2);

    REQUIRE(controller.run({"ssa", "--export", csvPath.c_str(), "--details", "202600001", "--db",
                            databasePath.c_str()}) == 2);

    REQUIRE_FALSE(importPort->called);
    REQUIRE_FALSE(QFile::exists(QString::fromStdString(csvPath)));
}

TEST_CASE("cli refuses browse options and positional arguments next to a workflow command") {
    // Scan 2026-11-11: "--rescan --search X" and "--rescan <path>" ran the rescan and silently
    // dropped the narrowing the user typed.
    auto importPort = std::make_shared<CapturingImportPort>();
    auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(importPort);
    const auto controller = controllerWithWorkflow(workflows);
    const auto databasePath = existingDatabaseArgument();

    // Owner decision 2026-11-25: a command line to fix exits with 2 (was 1).
    REQUIRE(controller.run({"ssa", "--rescan", "--search", "STE", "--db", databasePath.c_str(),
                            "--docs-dir", "."}) == 2);
    REQUIRE(controller.run({"ssa", "--incremental-rescan", "--page", "2", "--db",
                            databasePath.c_str(), "--docs-dir", "."}) == 2);
    REQUIRE(controller.run({"ssa", "--force-rescan", "C:/intended-docs", "--db",
                            databasePath.c_str(), "--docs-dir", "."}) == 2);

    REQUIRE_FALSE(importPort->called);
}

namespace {

    class RecordingMaintenancePort final : public ssa::ports::IDatabaseMaintenancePort {
      public:
        std::vector<std::string> calls;

        ssa::ports::WorkflowResult resetDatabase(std::stop_token = {}) override {
            return record("reset");
        }
        ssa::ports::WorkflowResult resetDatabaseKeepingHistory(std::stop_token = {}) override {
            return record("reset keeping history");
        }
        ssa::ports::WorkflowResult cleanData(std::stop_token = {}) override {
            return record("clean");
        }
        ssa::ports::WorkflowResult vacuumAnalyze(std::stop_token = {}) override {
            return record("vacuum");
        }
        ssa::ports::WorkflowResult checkWriteLock(std::stop_token = {}) override {
            return record("check write lock");
        }

      private:
        ssa::ports::WorkflowResult record(std::string call) {
            calls.push_back(std::move(call));
            return {ssa::ports::WorkflowStatus::Succeeded, "recorded"};
        }
    };

} // namespace

TEST_CASE("cli reset is total and keeps the history only with --keep-history") {
    auto maintenance = std::make_shared<RecordingMaintenancePort>();
    auto workflows =
        std::make_shared<ssa::application::SsaWorkflowService>(nullptr, nullptr, maintenance);
    const auto controller = controllerWithWorkflow(workflows);
    const auto databasePath = existingDatabaseArgument();

    REQUIRE(controller.run({"ssa", "--reset-db", "--db", databasePath.c_str()}) == 0);
    REQUIRE(controller.run({"ssa", "--reset-db", "--keep-history", "--db", databasePath.c_str()}) ==
            0);
    // Owner decision 2026-11-25: a command line to fix exits with 2 (was 1).
    REQUIRE(controller.run(
                {"ssa", "--clean-data", "--keep-history", "--db", databasePath.c_str()}) == 2);

    REQUIRE(maintenance->calls == std::vector<std::string>{"reset", "reset keeping history"});
}
