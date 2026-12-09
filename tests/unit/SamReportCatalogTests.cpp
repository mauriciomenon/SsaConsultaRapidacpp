// Catch2 tests of the SAM report catalog (activity B): the file names the owner downloaded on
// 2026-12-03 find their report, a copy of one too, any other name none; keys, main reports, ready
// reports and import profiles.
#include "domain/SamReportCatalog.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <map>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

    std::string_view keyFor(const std::string_view fileName) {
        const auto* report = ssa::domain::samReportForFile(fileName);
        return report == nullptr ? std::string_view{} : report->key;
    }

} // namespace

// The names of .clawness/work/sessao-2026-12-03/arquivos-sam-importacao-2026-12-03.md, with the
// accents in UTF-8 as the SAM writes them.
TEST_CASE("each SAM file name of 2026-12-03 finds its report") {
    const std::vector<std::pair<std::string_view, std::string_view>> cases{
        // The list gives the time of the seven Consulta SSA files as "09xx".
        {"Consulta SSA - 03-12-2026_0950AM.xlsx", "consulta_ssa"},
        {"SSAs Executadas_03-12-2026_0948AM.xlsx", "executadas"},
        {"SSAs Derivadas e Relacionadas_03-12-2026_0944AM.xlsx", "derivadas_relacionadas"},
        {"SSAs Pendentes de Aprova\xC3\xA7\xC3\xA3o na "
         "Execu\xC3\xA7\xC3\xA3o_03-12-2026_0943AM.xlsx",
         "aprovacao_execucao"},
        {"SSAs Pendentes com Execu\xC3\xA7\xC3\xA3o Parcial_03-12-2026_0942AM.xlsx",
         "execucao_parcial"},
        {"Em Execu\xC3\xA7\xC3\xA3o_03-12-2026_0942AM.xlsx", "em_execucao"},
        {"Pendentes de Execu\xC3\xA7\xC3\xA3o_03-12-2026_0942AM.xlsx", "pendentes_execucao"},
        {"SSAs Pendentes Geral - 03-12-2026_0936AM.xlsx", "pendentes"},
        {"SSAscomReprograma\xC3\xA7\xC3\xB5"
         "es_03-12-2026_0936AM.xlsx",
         "reprogramacoes"},
        {"SSAs com Desvio na Programa\xC3\xA7\xC3\xA3o_03-12-2026_0916AM.xlsx",
         "com_desvio_programacao"},
        {"SSAs em Desvio na Programa\xC3\xA7\xC3\xA3o_03-12-2026_0915AM.xlsx",
         "em_desvio_programacao"},
        {"Pendentes de Programar_03-12-2026_0914AM.xlsx", "pendentes_programacao"},
        {"Pendentes de Planejamento_03-12-2026_0914AM.xlsx", "pendentes_planejamento"},
        {"SSAs Pendentes de Aprova\xC3\xA7\xC3\xA3o na Emiss\xC3\xA3o_03-12-2026_0907AM.xlsx",
         "aprovacao_emissao"},
    };
    for (const auto& [fileName, key] : cases) {
        INFO(fileName);
        CHECK(keyFor(fileName) == key);
    }
}

TEST_CASE("a copy suffix or another letter case still finds the report") {
    CHECK(keyFor("Consulta SSA - 03-12-2026_0950AM (3).xlsx") == "consulta_ssa");
    CHECK(keyFor("SSAs Executadas_03-12-2026_0948AM (3).xlsx") == "executadas");
    CHECK(keyFor("ssas executadas_03-12-2026_0948AM.xlsx") == "executadas");
}

TEST_CASE("a file that is no SAM report finds none") {
    for (const std::string_view fileName :
         {"Relatorio Qualquer_03-12-2026_0900AM.xlsx", "SSAs Executadas.xlsx",
          "SSAs Pendentes_03-12-2026_0936AM.xlsx", "03-12-2026_0900AM.xlsx", ""}) {
        INFO(fileName);
        CHECK(ssa::domain::samReportForFile(fileName) == nullptr);
    }
}

TEST_CASE("report keys are unique and the owner's five main reports are marked") {
    std::set<std::string_view> keys;
    std::set<std::string_view> mainReports;
    for (const auto& report : ssa::domain::kSamReports) {
        CHECK(keys.insert(report.key).second);
        if (report.main) {
            mainReports.insert(report.key);
        }
    }
    CHECK(mainReports == std::set<std::string_view>{"aprovacao_emissao", "pendentes_planejamento",
                                                    "pendentes_execucao", "em_execucao",
                                                    "executadas"});
}

TEST_CASE("a report without a page address is not ready") {
    std::set<std::string_view> ready;
    for (const auto& report : ssa::domain::kSamReports) {
        if (report.page.empty()) {
            CHECK_FALSE(ssa::domain::isReady(report));
        } else {
            CHECK(ssa::domain::isReady(report));
            ready.insert(report.key);
        }
    }
    // Owner 2026-12-09: the list of the SAM reports page gave every report but the SSA query its
    // page (this set had the first seven only).
    CHECK(ready == std::set<std::string_view>{
                       "pendentes", "executadas", "pendentes_execucao", "aprovacao_emissao",
                       "aprovacao_cancelamento", "derivadas_relacionadas", "reprogramacoes",
                       "pendentes_planejamento", "nao_planejadas_espera", "pendentes_programacao",
                       "em_desvio_programacao", "com_desvio_programacao", "em_execucao",
                       "execucao_parcial", "aprovacao_execucao"});
}

// Owner 2026-12-09: the pages of the owner's list, one report each, and his notes on the four
// reports that need care on the SAM page.
TEST_CASE("each report page is the one of the owner's list and the slow reports carry a note") {
    const std::map<std::string_view, std::string_view> pages{
        {"aprovacao_emissao", "SSAsPendingOfApprovalOnEmission"},
        {"pendentes_planejamento", "PendingForPlanning"},
        {"nao_planejadas_espera", "NoPlannedInAwaiting"},
        {"pendentes_programacao", "PendingForProgramming"},
        {"em_desvio_programacao", "InDeviationInProgramming"},
        {"com_desvio_programacao", "WithDeviationInProgramming"},
        {"reprogramacoes", "SSAsRescheduled"},
        {"pendentes_execucao", "PendingToExecution"},
        {"em_execucao", "SSAInExecution"},
        {"execucao_parcial", "SSAsPendingWithPartialExecution"},
        {"aprovacao_execucao", "SSAsPendingOfApprovalOnExecution"},
        {"executadas", "SSAsExecuted"},
        {"aprovacao_cancelamento", "SSAsPendingOfApprovalForCancel"},
        {"pendentes", "PendingGeneralSSAs"},
        {"derivadas_relacionadas", "SSAsDerivatedAndRelated"}};
    std::set<std::string_view> noted;
    for (const auto& report : ssa::domain::kSamReports) {
        const auto page = pages.find(report.key);
        CHECK(report.page == (page == pages.end()
                                  ? std::string{}
                                  : "/SAM_SMA_Reports/" + std::string{page->second} + ".aspx"));
        if (!report.note.empty()) {
            noted.insert(report.key);
        }
    }
    CHECK(noted == std::set<std::string_view>{"com_desvio_programacao", "reprogramacoes",
                                              "executadas", "derivadas_relacionadas"});
    const auto split =
        std::ranges::find(ssa::domain::kSamReports, std::string_view{"com_desvio_programacao"},
                          &ssa::domain::SamReport::key);
    CHECK(split->note.find("201001 a 202301 e 202301 a semana atual") != std::string_view::npos);
    const auto derived =
        std::ranges::find(ssa::domain::kSamReports, std::string_view{"derivadas_relacionadas"},
                          &ssa::domain::SamReport::key);
    CHECK(derived->note.find("visualiza\xC3\xA7\xC3\xA3o expandida") != std::string_view::npos);
}

// Plan section 4: only these file names have an import profile; the others fall into Geral.
TEST_CASE("only executed, derived and deviation reports have an import profile") {
    std::set<std::string_view> importable;
    for (const auto& report : ssa::domain::kSamReports) {
        if (ssa::domain::hasImportProfile(report)) {
            importable.insert(report.key);
        }
    }
    CHECK(importable == std::set<std::string_view>{"executadas", "derivadas_relacionadas",
                                                   "em_desvio_programacao",
                                                   "com_desvio_programacao"});
}
