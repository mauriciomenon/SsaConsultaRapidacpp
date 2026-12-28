// Catch2 tests of the CSV export port: full filtered list, partial output, formula prefixes.
#include "infra/export/CsvExportPort.h"
#include "ports/ISsaRepository.h"
#include "ports/OperationError.h"

#include <QTemporaryDir>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <stop_token>
#include <system_error>

namespace {

    class FakeRepository : public ssa::ports::ISsaRepository {
      public:
        FakeRepository()
            : rows_{ssa::domain::SsaRecord{{{"numero_ssa", "202500001"}, {"descricao_ssa", "A,B"}}},
                    ssa::domain::SsaRecord{
                        {{"numero_ssa", "202500002"}, {"descricao_ssa", "Plain"}}}} {}

        explicit FakeRepository(std::vector<ssa::domain::SsaRecord> rows)
            : rows_(std::move(rows)) {}

        [[nodiscard]] ssa::domain::SsaPageResult page(const ssa::domain::SsaPageRequest& request,
                                                      std::stop_token = {}) const override {
            ssa::domain::SsaPageResult result;
            result.pageIndex = request.pageIndex;
            result.pageSize = request.pageSize;
            result.totalRows = rows_.size();
            const auto start = request.pageIndex * request.pageSize;
            const auto end = std::min(start + request.pageSize, rows_.size());
            for (std::size_t index = start; index < end; ++index) {
                result.rows.push_back(rows_[index]);
            }
            return result;
        }

        [[nodiscard]] std::size_t count(const ssa::domain::SsaPageRequest& request,
                                        std::stop_token = {}) const override {
            (void)request;
            return rows_.size();
        }

        [[nodiscard]] std::optional<ssa::domain::SsaRecord>
        recordBySsaNumber(const ssa::domain::SsaNumber& id, std::stop_token = {}) const override {
            (void)id;
            return std::nullopt;
        }
        std::vector<ssa::domain::SsaDerivadaEntry>
        derivadasDiretas(const ssa::domain::SsaNumber&, std::stop_token = {}) const override {
            return {};
        }

        [[nodiscard]] std::vector<std::string>
        distinctValues(const ssa::domain::DistinctValuesRequest& request,
                       std::stop_token = {}) const override {
            (void)request;
            return {};
        }

        [[nodiscard]] std::size_t maxValueLength(std::string_view,
                                                 std::stop_token = {}) const override {
            return 0;
        }

        [[nodiscard]] ssa::ports::SsaReadResult
        readAll(const ssa::domain::SsaPageRequest& request, ssa::ports::SsaRecordConsumer consume,
                const std::stop_token stopToken = {}) const override {
            if (stopToken.stop_requested()) {
                throw std::system_error(std::make_error_code(std::errc::operation_canceled));
            }
            std::size_t rowCount = 0;
            auto allRowsRequest = request;
            allRowsRequest.pageIndex = 0;
            while (true) {
                auto pageResult = page(allRowsRequest);
                for (const auto& row : pageResult.rows) {
                    if (auto error = consume(row); error.has_value()) {
                        return {rowCount, *error};
                    }
                    ++rowCount;
                }
                if (pageResult.rows.empty() || rowCount >= pageResult.totalRows) {
                    break;
                }
                ++allRowsRequest.pageIndex;
            }
            return {rowCount, {}};
        }

      private:
        std::vector<ssa::domain::SsaRecord> rows_;
    };

    class FailingAfterFirstRowRepository final : public FakeRepository {
      public:
        [[nodiscard]] ssa::ports::SsaReadResult readAll(const ssa::domain::SsaPageRequest& request,
                                                        ssa::ports::SsaRecordConsumer consume,
                                                        const std::stop_token = {}) const override {
            const auto firstPage = page(request);
            REQUIRE_FALSE(firstPage.rows.empty());
            REQUIRE_FALSE(consume(firstPage.rows.front()).has_value());
            return {1, "simulated repository failure"};
        }
    };

    class RacingDestinationRepository final : public FakeRepository {
      public:
        explicit RacingDestinationRepository(std::filesystem::path outputPath)
            : outputPath_(std::move(outputPath)) {}

        [[nodiscard]] ssa::ports::SsaReadResult
        readAll(const ssa::domain::SsaPageRequest& request, ssa::ports::SsaRecordConsumer consume,
                const std::stop_token stopToken = {}) const override {
            std::ofstream competingOutput(outputPath_);
            competingOutput << "competing\n";
            competingOutput.close();
            return FakeRepository::readAll(request, std::move(consume), stopToken);
        }

      private:
        std::filesystem::path outputPath_;
    };

    class CancelAfterFirstRowRepository final : public FakeRepository {
      public:
        explicit CancelAfterFirstRowRepository(std::stop_source& stopSource)
            : stopSource_(stopSource) {}

        [[nodiscard]] ssa::ports::SsaReadResult
        readAll(const ssa::domain::SsaPageRequest& request, ssa::ports::SsaRecordConsumer consume,
                const std::stop_token stopToken = {}) const override {
            const auto firstPage = page(request);
            REQUIRE_FALSE(firstPage.rows.empty());
            REQUIRE_FALSE(consume(firstPage.rows.front()).has_value());
            stopSource_.request_stop();
            if (stopToken.stop_requested()) {
                throw std::system_error(std::make_error_code(std::errc::operation_canceled));
            }
            return {1, {}};
        }

      private:
        std::stop_source& stopSource_;
    };

    class ThrowingRepository final : public FakeRepository {
      public:
        [[nodiscard]] ssa::ports::SsaReadResult readAll(const ssa::domain::SsaPageRequest&,
                                                        ssa::ports::SsaRecordConsumer,
                                                        const std::stop_token = {}) const override {
            throw ssa::ports::OperationError("Falha ao acessar o banco de dados",
                                             "sqlite step failed: rc=5");
        }
    };

    std::string readFile(const std::filesystem::path& path) {
        std::ifstream input(path);
        std::ostringstream buffer;
        buffer << input.rdbuf();
        return buffer.str();
    }

    // The exported bytes as written: a text-mode read would turn CRLF into LF on Windows.
    std::string readBytes(const std::filesystem::path& path) {
        std::ifstream input(path, std::ios::binary);
        std::ostringstream buffer;
        buffer << input.rdbuf();
        return buffer.str();
    }

} // namespace

TEST_CASE("csv export port exports complete filtered list from any current page") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto repository = std::make_shared<FakeRepository>();
    ssa::infra::exporting::CsvExportPort port(repository);
    const auto outputPath =
        std::filesystem::path{tempDir.path().toStdString()} / "ssa_cpp_export_page.csv";

    ssa::ports::ExportFilteredListRequest request;
    request.outputPath = outputPath;
    request.query.pageIndex = 1;
    request.query.pageSize = 1;
    request.query.visibleColumns = {"numero_ssa", "descricao_ssa"};
    request.headerLabels = {"No SSA", "Descricao SSA"};

    const auto result = port.exportFilteredList(request);

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    // Export must emit the COMPLETE filtered list regardless of the current page,
    // not just the rows of page 1. Both rows must appear in the file.
    // P138 (owner 2026-12-01): BOM + CRLF as the Python export; was LF without BOM.
    REQUIRE(readBytes(outputPath) == "\xEF\xBB\xBF"
                                     "No SSA,Descricao SSA\r\n202500001,\"A,B\"\r\n"
                                     "202500002,Plain\r\n");
}

TEST_CASE("csv export port removes partial output after a repository failure") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto repository = std::make_shared<FailingAfterFirstRowRepository>();
    ssa::infra::exporting::CsvExportPort port(repository);
    ssa::ports::ExportFilteredListRequest request;
    request.outputPath =
        std::filesystem::path{tempDir.path().toStdString()} / "ssa_cpp_export_failed.csv";

    const auto result = port.exportFilteredList(request);

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE_FALSE(std::filesystem::exists(request.outputPath));
    REQUIRE(std::filesystem::is_empty(std::filesystem::path{tempDir.path().toStdString()}));
}

TEST_CASE("csv export port removes partial output after midstream cancellation") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    std::stop_source stopSource;
    const auto repository = std::make_shared<CancelAfterFirstRowRepository>(stopSource);
    ssa::infra::exporting::CsvExportPort port(repository);
    ssa::ports::ExportFilteredListRequest request;
    request.outputPath =
        std::filesystem::path{tempDir.path().toStdString()} / "ssa_cpp_export_canceled_mid.csv";

    const auto result = port.exportFilteredList(request, stopSource.get_token());

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Canceled);
    REQUIRE_FALSE(std::filesystem::exists(request.outputPath));
    REQUIRE(std::filesystem::is_empty(std::filesystem::path{tempDir.path().toStdString()}));
}

TEST_CASE("csv export port never replaces a destination created during export") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const auto outputPath =
        std::filesystem::path{tempDir.path().toStdString()} / "ssa_cpp_export_race.csv";
    const auto repository = std::make_shared<RacingDestinationRepository>(outputPath);
    ssa::infra::exporting::CsvExportPort port(repository);
    ssa::ports::ExportFilteredListRequest request;
    request.outputPath = outputPath;

    const auto result = port.exportFilteredList(request);

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Failed);
    REQUIRE(readFile(outputPath) == "competing\n");
    REQUIRE(std::ranges::distance(std::filesystem::directory_iterator(tempDir.path().toStdString()),
                                  std::filesystem::directory_iterator{}) == 1);
}

// Review 2026-12-24: the status bar showed the English reason; it is the diagnostic now (log and
// terminal), and the message is Portuguese.
TEST_CASE("csv export port keeps the reason apart from the text the user reads") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());
    const std::filesystem::path folder{tempDir.path().toStdString()};
    ssa::ports::ExportFilteredListRequest request;
    const auto exported = [&request](std::shared_ptr<FakeRepository> repository) {
        return ssa::infra::exporting::CsvExportPort(std::move(repository))
            .exportFilteredList(request);
    };

    request.outputPath = folder / "report.txt";
    const auto wrongName = exported(std::make_shared<FakeRepository>());
    CHECK(wrongName.status == ssa::ports::WorkflowStatus::Rejected);
    CHECK(wrongName.message == "O arquivo de exporta\xC3\xA7\xC3\xA3o precisa terminar em .csv");
    CHECK(wrongName.diagnostic == "export output path must use .csv extension");
    // External review 2026-12-28: a name typed with ".CSV" is a CSV too.
    request.outputPath = folder / "REPORT.CSV";
    CHECK(exported(std::make_shared<FakeRepository>()).status ==
          ssa::ports::WorkflowStatus::Succeeded);

    request.outputPath = folder / "taken.csv";
    std::ofstream{request.outputPath} << "kept";
    const auto taken = exported(std::make_shared<FakeRepository>());
    CHECK(taken.status == ssa::ports::WorkflowStatus::Rejected);
    CHECK(taken.message ==
          "O arquivo de exporta\xC3\xA7\xC3\xA3o j\xC3\xA1 existe; escolha outro nome");
    CHECK(taken.diagnostic == "export output file already exists");
    CHECK(readFile(request.outputPath) == "kept");

    request.outputPath = folder / "failed.csv";
    const auto unread = exported(std::make_shared<FailingAfterFirstRowRepository>());
    CHECK(unread.message == "Falha ao exportar dados");
    CHECK(unread.diagnostic == "simulated repository failure");
    const auto locked = exported(std::make_shared<ThrowingRepository>());
    CHECK(locked.status == ssa::ports::WorkflowStatus::Failed);
    CHECK(locked.message == "Falha ao acessar o banco de dados");
    CHECK(locked.diagnostic == "sqlite step failed: rc=5");
}

TEST_CASE("csv export port neutralizes formula prefixes and leading controls") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    const std::vector<std::string> values{"=SUM(A1)",
                                          "+1",
                                          "-1",
                                          "@cmd",
                                          "\t=SUM(A1)",
                                          "\r=SUM(A1)",
                                          "\n=SUM(A1)",
                                          "\v=SUM(A1)",
                                          "\xEF\xBC\x9D"
                                          "SUM(A1)",
                                          "\xEF\xBC\x8B"
                                          "1",
                                          "\xEF\xBC\x8D"
                                          "1",
                                          "\xEF\xBC\xA0"
                                          "cmd"};
    std::vector<ssa::domain::SsaRecord> rows;
    rows.reserve(values.size());
    for (const auto& value : values) {
        rows.push_back(ssa::domain::SsaRecord{{{"descricao_ssa", value}}});
    }
    const auto repository = std::make_shared<FakeRepository>(std::move(rows));
    ssa::infra::exporting::CsvExportPort port(repository);
    ssa::ports::ExportFilteredListRequest request;
    request.outputPath =
        std::filesystem::path{tempDir.path().toStdString()} / "ssa_cpp_export_formulas.csv";
    request.query.visibleColumns = {"descricao_ssa"};

    const auto result = port.exportFilteredList(request);
    const auto exported = readBytes(request.outputPath);

    REQUIRE(result.status == ssa::ports::WorkflowStatus::Succeeded);
    for (const auto& value : values) {
        // P138 (owner 2026-12-01): rows end in CRLF; was "\"\n" read in text mode.
        REQUIRE(exported.find("\"'" + value + "\"\r\n") != std::string::npos);
    }
}

TEST_CASE("P138 csv export starts with the UTF-8 BOM and ends every row with CRLF") {
    QTemporaryDir tempDir;
    REQUIRE(tempDir.isValid());

    // "Descricao" with c-cedilla and a-tilde, and a value with a line break inside quotes.
    const std::string accented = "Descri\xC3\xA7\xC3\xA3o";
    const auto repository = std::make_shared<FakeRepository>(std::vector<ssa::domain::SsaRecord>{
        ssa::domain::SsaRecord{{{"numero_ssa", "202500001"}, {"descricao_ssa", accented}}},
        ssa::domain::SsaRecord{{{"numero_ssa", "202500002"}, {"descricao_ssa", "two\nlines"}}}});
    ssa::infra::exporting::CsvExportPort port(repository);
    ssa::ports::ExportFilteredListRequest request;
    request.outputPath =
        std::filesystem::path{tempDir.path().toStdString()} / "ssa_cpp_export_bom.csv";
    request.query.visibleColumns = {"numero_ssa", "descricao_ssa"};
    request.headerLabels = {"No SSA", accented};

    REQUIRE(port.exportFilteredList(request).status == ssa::ports::WorkflowStatus::Succeeded);
    REQUIRE(readBytes(request.outputPath) == "\xEF\xBB\xBF"
                                             "No SSA," +
                                                 accented + "\r\n202500001," + accented +
                                                 "\r\n202500002,\"two\nlines\"\r\n");
}
