// SamReportCatalog: the SAM reports the owner downloads every morning (activity B, "automatizar
// busca por relatorios"): key, family, the title the SAM writes at the start of the downloaded file
// name, the report contract (docs/contracts/sam-ssa-analytics.md section 7), the five main reports
// and the report page when it is known. Domain data, no Qt.
#pragma once

#include <array>
#include <string_view>

namespace ssa::domain {

    struct SamReport final {
        std::string_view key;
        // The families of the owner's list (2026-12-03), plus Consulta for the SSA query export.
        std::string_view family;
        // UTF-8 (byte escapes: this target has no UTF-8 execution character set on MSVC).
        std::string_view title;
        // R01..R12 of the contract; empty when the report has none.
        std::string_view contract;
        bool main = false;
        // "divisao" (SMIN.DT) or "setor" (IEE3); empty while the page fields are not known.
        std::string_view scopeField;
        // Path on the SAM host, from the report address map the levantamento B chose as the base;
        // empty means "sem endereco". Owner 2026-12-09: the list of the SAM reports page gave the
        // rest.
        std::string_view page;
        // Owner 2026-12-09: how to run the report on the SAM page (date fields, view, time it
        // takes); empty when there is nothing to say. Shown as a tip on the report name.
        std::string_view note;
    };

    // Family by family, in the order of the owner's list.
    inline constexpr auto kSamReports = std::array{
        SamReport{.key = "aprovacao_emissao",
                  .family = "Emissao",
                  .title = "SSAs Pendentes de Aprova\xC3\xA7\xC3\xA3o na Emiss\xC3\xA3o",
                  .contract = "R06",
                  .main = true,
                  .page = "/SAM_SMA_Reports/SSAsPendingOfApprovalOnEmission.aspx"},
        SamReport{.key = "pendentes_planejamento",
                  .family = "Planejamento",
                  .title = "Pendentes de Planejamento",
                  .contract = "R05",
                  .main = true,
                  .page = "/SAM_SMA_Reports/PendingForPlanning.aspx"},
        // Title from the owner's list: no downloaded file seen yet.
        SamReport{.key = "nao_planejadas_espera",
                  .family = "Planejamento",
                  .title = "N\xC3\xA3o Planejadas em Espera",
                  .page = "/SAM_SMA_Reports/NoPlannedInAwaiting.aspx"},
        SamReport{.key = "pendentes_programacao",
                  .family = "Programacao",
                  .title = "Pendentes de Programar",
                  .contract = "R01",
                  .page = "/SAM_SMA_Reports/PendingForProgramming.aspx"},
        SamReport{.key = "em_desvio_programacao",
                  .family = "Programacao",
                  .title = "SSAs em Desvio na Programa\xC3\xA7\xC3\xA3o",
                  .contract = "R02",
                  .page = "/SAM_SMA_Reports/InDeviationInProgramming.aspx"},
        SamReport{.key = "com_desvio_programacao",
                  .family = "Programacao",
                  .title = "SSAs com Desvio na Programa\xC3\xA7\xC3\xA3o",
                  .contract = "R03",
                  .page = "/SAM_SMA_Reports/WithDeviationInProgramming.aspx",
                  .note =
                      "Costuma dar timeout: dividir em dois relat\xC3\xB3rios, semanas 201001 a "
                      "202301 e 202301 a semana atual. Cada um leva 2 a 3 minutos."},
        SamReport{.key = "reprogramacoes",
                  .family = "Programacao",
                  .title = "SSAscomReprograma\xC3\xA7\xC3\xB5"
                           "es",
                  .contract = "R04",
                  .page = "/SAM_SMA_Reports/SSAsRescheduled.aspx",
                  .note = "Demora bastante."},
        SamReport{.key = "pendentes_execucao",
                  .family = "Execucao",
                  .title = "Pendentes de Execu\xC3\xA7\xC3\xA3o",
                  .contract = "R09",
                  .main = true,
                  .page = "/SAM_SMA_Reports/PendingToExecution.aspx"},
        SamReport{.key = "em_execucao",
                  .family = "Execucao",
                  .title = "Em Execu\xC3\xA7\xC3\xA3o",
                  .contract = "R08",
                  .main = true,
                  .page = "/SAM_SMA_Reports/SSAInExecution.aspx"},
        SamReport{.key = "execucao_parcial",
                  .family = "Execucao",
                  .title = "SSAs Pendentes com Execu\xC3\xA7\xC3\xA3o Parcial",
                  .contract = "R07",
                  .page = "/SAM_SMA_Reports/SSAsPendingWithPartialExecution.aspx"},
        SamReport{.key = "aprovacao_execucao",
                  .family = "Execucao",
                  .title = "SSAs Pendentes de Aprova\xC3\xA7\xC3\xA3o na Execu\xC3\xA7\xC3\xA3o",
                  .page = "/SAM_SMA_Reports/SSAsPendingOfApprovalOnExecution.aspx"},
        SamReport{.key = "executadas",
                  .family = "Execucao",
                  .title = "SSAs Executadas",
                  .contract = "R10",
                  .main = true,
                  .page = "/SAM_SMA_Reports/SSAsExecuted.aspx",
                  .note = "Datas: a semana atual e a \xC3\xBAltima em execu\xC3\xA7\xC3\xA3o."},
        // Title from the owner's list: no downloaded file seen yet.
        SamReport{.key = "aprovacao_cancelamento",
                  .family = "Cancelamento",
                  .title = "SSAs Pendentes de Aprova\xC3\xA7\xC3\xA3o no Cancelamento",
                  .contract = "R12",
                  .page = "/SAM_SMA_Reports/SSAsPendingOfApprovalForCancel.aspx"},
        SamReport{.key = "pendentes",
                  .family = "Geral",
                  .title = "SSAs Pendentes Geral",
                  .page = "/SAM_SMA_Reports/PendingGeneralSSAs.aspx"},
        SamReport{.key = "derivadas_relacionadas",
                  .family = "Geral",
                  .title = "SSAs Derivadas e Relacionadas",
                  .contract = "R11",
                  .page = "/SAM_SMA_Reports/SSAsDerivatedAndRelated.aspx",
                  .note =
                      "Datas de emiss\xC3\xA3o: a \xC3\xBAltima semana completa e a atual, ainda "
                      "incompleta. Marcar visualiza\xC3\xA7\xC3\xA3o expandida, n\xC3\xA3o a "
                      "simplificada. Mesmo assim pode dar erro de conex\xC3\xA3o pelo "
                      "n\xC3\xBAmero de SSAs."},
        SamReport{.key = "consulta_ssa", .family = "Consulta", .title = "Consulta SSA"},
    };

    // Ready to open: the report page is known.
    [[nodiscard]] constexpr bool isReady(const SamReport& report) noexcept {
        return !report.page.empty();
    }

    // The import has a profile of its own for the report's files (not Geral); the rule is
    // SsaImportPolicy::classifySourceProfile.
    [[nodiscard]] bool hasImportProfile(const SamReport& report);

    // The report a downloaded file name (no folders) belongs to: the text before its date is the
    // title, read as the import policy reads file names (ASCII case ignored, accents as written).
    // nullptr for any other file.
    [[nodiscard]] const SamReport* samReportForFile(std::string_view fileName);

} // namespace ssa::domain
