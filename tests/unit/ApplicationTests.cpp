// Catch2 tests of the application layer: layer dependencies, column labels, browse, workflow.
#include "application/SsaBrowseService.h"
#include "application/SsaColumnLabelCatalog.h"
#include "application/SsaWorkflowService.h"
#include "application/UnavailableWorkflowPort.h"
#include "ports/ISsaBrowsePort.h"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <filesystem>
#include <fstream>
#include <limits>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace {

    class FakeBrowsePort final : public ssa::ports::ISsaBrowsePort {
      public:
        [[nodiscard]] ssa::domain::SsaPageResult page(const ssa::domain::SsaPageRequest& request,
                                                      std::stop_token = {}) const override {
            lastRequest = request;
            ssa::domain::SsaPageResult result;
            result.pageIndex = request.pageIndex;
            result.pageSize = request.pageSize;
            result.totalRows = 1;
            result.rows.push_back(ssa::domain::SsaRecord{{{"numero_ssa", "202500001"}}});
            return result;
        }

        [[nodiscard]] std::size_t count(const ssa::domain::SsaPageRequest& request,
                                        std::stop_token = {}) const override {
            lastRequest = request;
            return 1;
        }

        [[nodiscard]] std::optional<ssa::domain::SsaRecord>
        details(const ssa::domain::SsaNumber& id, std::stop_token = {}) const override {
            if (id.value() != "202500001") {
                return std::nullopt;
            }
            return ssa::domain::SsaRecord{{{"numero_ssa", id.value()}}};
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

        [[nodiscard]] ssa::ports::SsaReadResult readAll(const ssa::domain::SsaPageRequest& request,
                                                        ssa::ports::SsaRecordConsumer consume,
                                                        std::stop_token = {}) const override {
            auto pageResult = page(request);
            std::size_t rowCount = 0;
            for (const auto& row : pageResult.rows) {
                if (auto error = consume(row); error.has_value()) {
                    return {rowCount, *error};
                }
                ++rowCount;
            }
            return {rowCount, {}};
        }

        mutable ssa::domain::SsaPageRequest lastRequest;
    };

    class CapturingImportPort final : public ssa::ports::IImportWorkflowPort {
      public:
        [[nodiscard]] ssa::ports::WorkflowResult
        importExternalFiles(const ssa::ports::ImportExternalFilesRequest& request,
                            std::stop_token = {}) override {
            requests.push_back(request);
            return {ssa::ports::WorkflowStatus::Succeeded, "regular import completed"};
        }

        [[nodiscard]] ssa::ports::WorkflowResult rescan(const ssa::ports::RescanRequest&,
                                                        std::stop_token = {}) override {
            return {ssa::ports::WorkflowStatus::Succeeded, "rescan completed"};
        }

        std::vector<ssa::ports::ImportExternalFilesRequest> requests;
    };

    class CapturingDerivadasPort final : public ssa::ports::IDerivadasPort {
      public:
        [[nodiscard]] bool legacySpreadsheetConverterAvailable() const override {
            return true;
        }

        [[nodiscard]] ssa::ports::WorkflowResult
        importDerivations(const ssa::ports::ImportDerivationsRequest& request,
                          std::stop_token = {}) override {
            requests.push_back(request);
            return nextResult;
        }

        [[nodiscard]] ssa::ports::WorkflowResult
        cleanOrphanDerivations(std::stop_token = {}) override {
            return {ssa::ports::WorkflowStatus::Succeeded, "orphan cleanup completed"};
        }

        ssa::ports::WorkflowResult nextResult{ssa::ports::WorkflowStatus::Succeeded,
                                              "derivadas import completed"};
        std::vector<ssa::ports::ImportDerivationsRequest> requests;
    };

} // namespace

TEST_CASE("source layers reject forbidden direct dependencies") {
    struct LayerRule {
        std::string_view directory;
        std::vector<std::string_view> forbiddenIncludes;
    };
    const std::array rules{
        LayerRule{
            "domain",
            {"query/", "ports/", "application/", "infra/", "platform/", "presentation/", "<Q"}},
        LayerRule{"ports",
                  {"query/", "application/", "infra/", "platform/", "presentation/", "<Q"}},
        LayerRule{"query", {"application/", "infra/", "platform/", "presentation/", "<Q"}},
        LayerRule{"application", {"query/", "infra/", "platform/", "presentation/", "<Q"}},
        LayerRule{"infra", {"application/", "platform/", "presentation/"}},
        LayerRule{"platform", {"query/", "application/", "infra/", "presentation/"}},
        LayerRule{"presentation", {"query/", "infra/", "platform/"}},
    };
    const auto sourceRoot = std::filesystem::weakly_canonical(std::filesystem::path{__FILE__})
                                .parent_path()
                                .parent_path()
                                .parent_path() /
                            "src";
    REQUIRE(std::filesystem::is_directory(sourceRoot));

    for (const auto& rule : rules) {
        for (const auto& entry :
             std::filesystem::recursive_directory_iterator(sourceRoot / rule.directory)) {
            if (!entry.is_regular_file() ||
                (entry.path().extension() != ".cpp" && entry.path().extension() != ".h")) {
                continue;
            }
            std::ifstream source(entry.path());
            REQUIRE(source.is_open());
            std::string line;
            std::size_t lineNumber = 0;
            while (std::getline(source, line)) {
                ++lineNumber;
                if (!line.starts_with("#include")) {
                    continue;
                }
                for (const auto forbidden : rule.forbiddenIncludes) {
                    CAPTURE(entry.path(), lineNumber, line, forbidden);
                    REQUIRE(line.find(forbidden) == std::string::npos);
                }
            }
        }
    }
}

TEST_CASE("column label catalog covers every canonical schema column") {
    const auto columns = ssa::domain::ColumnCatalog::all();
    const auto labels = ssa::application::SsaColumnLabelCatalog::all();

    REQUIRE(labels.size() == columns.size());
    for (const auto& column : columns) {
        const auto* display = ssa::application::SsaColumnLabelCatalog::find(column.key);
        CAPTURE(column.key);
        REQUIRE(display != nullptr);
        REQUIRE_FALSE(display->label.empty());
    }
    REQUIRE(ssa::application::SsaColumnLabelCatalog::find("missing_column") == nullptr);
}

// Owner 2026-12-17 (P186): an abbreviated column name has a whole name for the column window,
// the details, the filters and the header tooltip.
TEST_CASE("column label catalog gives every abbreviated label a whole name") {
    for (const auto& label : ssa::application::SsaColumnLabelCatalog::all()) {
        CAPTURE(label.key, label.label);
        if (label.label.find('.') != std::string_view::npos) {
            CHECK_FALSE(label.labelFull.empty());
            CHECK(label.labelFull.find('.') == std::string_view::npos);
        }
    }
    const auto* week = ssa::application::SsaColumnLabelCatalog::find("semana_cadastro");
    REQUIRE(week != nullptr);
    CHECK(week->labelFull == "Semana de Cadastro");
    const auto* total = ssa::application::SsaColumnLabelCatalog::find("total_de_reprogramacoes");
    REQUIRE(total != nullptr);
    CHECK(total->labelFull == "Total de Reprograma\xC3\xA7\xC3\xB5"
                              "es");
}

// Owner 2026-12-17 21h5x: the long headers he shows got a short form; the old name stays whole.
TEST_CASE("column label catalog gives the long headers a short form and keeps the old name") {
    const std::array<std::array<std::string_view, 3>, 4> expected{{
        {"situacao_espera", "Sit. Espera", "Situa\xC3\xA7\xC3\xA3o Espera"},
        {"num_reprogramacoes", "N\xC2\xBA Reprog.",
         "Reprograma\xC3\xA7\xC3\xB5"
         "es"},
        {"total_horas_programadas", "Horas Prog.", "Horas Programadas"},
        {"data_limite", "Data Lim.", "Data Limite"},
    }};
    for (const auto& [key, shortLabel, wholeLabel] : expected) {
        CAPTURE(key);
        const auto* label = ssa::application::SsaColumnLabelCatalog::find(key);
        REQUIRE(label != nullptr);
        CHECK(label->label == shortLabel);
        CHECK(label->labelFull == wholeLabel);
    }
}

TEST_CASE("browse service validates requested sort column") {
    const auto browsePort = std::make_shared<FakeBrowsePort>();
    const ssa::application::SsaBrowseService service(browsePort);

    ssa::domain::SsaPageRequest request;
    request.sort.columnKey = "missing_column";

    REQUIRE_THROWS_AS(service.page(request), std::invalid_argument);
    REQUIRE_THROWS_AS(service.count(request), std::invalid_argument);
}

TEST_CASE("workflow service reports missing adapters explicitly") {
    const ssa::application::SsaWorkflowService workflows;

    const auto rescan = workflows.rescan({});
    const auto exportResult = workflows.exportFilteredList({});
    const auto derivadas = workflows.cleanOrphanDerivations();

    REQUIRE(rescan.status == ssa::ports::WorkflowStatus::NotImplemented);
    REQUIRE(exportResult.status == ssa::ports::WorkflowStatus::NotImplemented);
    REQUIRE(derivadas.status == ssa::ports::WorkflowStatus::NotImplemented);
}

TEST_CASE("workflow service imports a mixed selection in one regular round") {
    const auto regular = std::make_shared<CapturingImportPort>();
    const auto derivadas = std::make_shared<CapturingDerivadasPort>();
    const ssa::application::SsaWorkflowService workflows(regular, nullptr, nullptr, derivadas);
    const ssa::ports::ImportExternalFilesRequest request{
        {"Consulta SSA - 24-07-2026_0829AM.xlsx",
         "SSAs Derivadas e Relacionadas_24-07-2026_0829AM.xlsx"}};

    const auto result = workflows.importExternalFiles(request);

    // The regular round reads the derivadas sheets in its single sync, as the Python import.
    REQUIRE(result.ok());
    REQUIRE(regular->requests.size() == 1);
    REQUIRE(regular->requests.front().files == request.files);
    REQUIRE(derivadas->requests.empty());
}

TEST_CASE("workflow service sends a derivadas-only selection to the derivadas import") {
    const auto regular = std::make_shared<CapturingImportPort>();
    const auto derivadas = std::make_shared<CapturingDerivadasPort>();
    const ssa::application::SsaWorkflowService workflows(regular, nullptr, nullptr, derivadas);
    const ssa::ports::ImportExternalFilesRequest request{
        {std::filesystem::path{u8"SSAs Derivadas e Relacionadas_\u00f3\u6f22.xlsx"}}};

    const auto result = workflows.importExternalFiles(request);

    REQUIRE(result.ok());
    REQUIRE(regular->requests.empty());
    REQUIRE(derivadas->requests.size() == 1);
    REQUIRE(derivadas->requests.front().files == request.files);
}
