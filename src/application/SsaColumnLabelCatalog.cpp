// Implementation of SsaColumnLabelCatalog: the label table and its lookup by column key.
#include "application/SsaColumnLabelCatalog.h"

#include <algorithm>
#include <array>
#include <ranges>

namespace ssa::application {

    namespace {

        constexpr std::array<SsaColumnLabel, 85> kLabels{{
            {"id", "ID", ""},
            {"numero_ssa", "No SSA", ""},
            {"situacao", "Sit.", "Situa\xC3\xA7\xC3\xA3o"},
            {"localizacao_codigo", "Loc.", "Localiza\xC3\xA7\xC3\xA3o"},
            {"setor_emissor", "Emis.", "Emiss\xC3\xA3o"},
            {"setor_executor", "Exec.", "Executor"},
            {"qtd_derivadas", "Qtd Der.", "Qtd Derivadas"},
            {"descricao_ssa", "Descri\xC3\xA7\xC3\xA3o SSA", ""},
            {"data_cadastro", "Cadastro", ""},
            {"derivada_de", "Der. de", "Derivada da SSA:"},
            {"semana_cadastro", "Sem. Cad.", ""},
            {"descricao_localizacao", "Desc. Loc.", "Descri\xC3\xA7\xC3\xA3o Local"},
            {"equipamento", "Equip.", "Equipamento"},
            {"descricao_execucao", "Descri\xC3\xA7\xC3\xA3o Execu\xC3\xA7\xC3\xA3o", ""},
            {"solicitante", "Solicitante", ""},
            {"responsavel_programacao", "Resp. Programa\xC3\xA7\xC3\xA3o", ""},
            {"responsavel_execucao", "Resp. Execu\xC3\xA7\xC3\xA3o", ""},
            {"servico_origem", "Servi\xC3\xA7o Origem", ""},
            {"sistema_origem", "Sistema Origem", ""},
            {"arquivo_origem", "Arquivo Origem", ""},
            {"data_planilha", "Data Planilha", ""},
            {"grau_prioridade_emissao", "Prior. Emiss\xC3\xA3o", ""},
            {"grau_prioridade_planejamento", "Prior. Planej.", ""},
            {"execucao_simples", "Exec. Simples", ""},
            {"semana_programada", "Sem. Prog.", ""},
            {"prazo_limite", "Prazo Limite", ""},
            {"status_execucao_prazo", "Status Prazo", ""},
            {"tempo_disponivel", "Tempo Dispon\xC3\xADvel", ""},
            {"data_limite", "Data Limite", ""},
            {"tempo_excedido", "Tempo Excedido", ""},
            {"desde", "Desde", ""},
            {"tempo_total", "Tempo Total", ""},
            {"desde_1", "Desde 1", ""},
            {"total_tempo_tpe_planejado", "TPE Planejado", ""},
            {"total_tempo_tex_planejado", "TEX Planejado", ""},
            {"total_tempo_tpo_planejado", "TPO Planejado", ""},
            {"total_horas_programadas", "Horas Programadas", ""},
            {"total_tempo_tpe_executada", "TPE Executada", ""},
            {"semana_executada", "Sem. Exec.", ""},
            {"num_reprogramacoes",
             "Reprograma\xC3\xA7\xC3\xB5"
             "es",
             ""},
            {"execucao_parcial", "Exec. Parcial", ""},
            {"anomalia", "Anomalia", ""},
            {"registros_espera", "Reg. Espera", ""},
            // Owner 2026-12-15 (P174): "Reprovacoes" with accents on screen; the key keeps the SAM
            // spreadsheet header "N de Reprobaciones" (SsaSpreadsheetHeaderCatalog.cpp).
            {"num_reprobaciones",
             "Reprova\xC3\xA7\xC3\xB5"
             "es",
             ""},
            {"situacao_espera", "Situa\xC3\xA7\xC3\xA3o Espera", ""},
            {"numero_desvios", "Desvios", ""},
            {"ate", "At\xC3\xA9", ""},
            {"justificativa", "Justificativa", ""},
            {"total_tempo_tex_executada", "TEX Executada", ""},
            {"parciais", "Parciais", ""},
            {"situacao_da_parcial", "Situa\xC3\xA7\xC3\xA3o Parcial", ""},
            {"ate_1", "At\xC3\xA9 1", ""},
            {"ate_2", "At\xC3\xA9 2", ""},
            {"desde_2", "Desde 2", ""},
            {"total_tempo_tpo_executada", "TPO Executada", ""},
            {"atividade_especial", "Atividade Especial", ""},
            {"equipamento_retirado", "Equip. Retirado", ""},
            {"sn_retirado", "SN Retirado", ""},
            {"destino", "Destino", ""},
            {"equipamento_instalado", "Equip. Instalado", ""},
            {"sn_instalado", "SN Instalado", ""},
            {"sn_extra", "SN Extra", ""},
            {"origem", "Origem", ""},
            {"desativacao_da_localizacao", "Desativa\xC3\xA7\xC3\xA3o Local", ""},
            {"instalacao_estimada", "Instala\xC3\xA7\xC3\xA3o Estimada", ""},
            {"executado", "Executado", ""},
            {"concluido",
             "Conclu\xC3\xAD"
             "do",
             ""},
            {"data_inicio_programada",
             "In\xC3\xAD"
             "cio Programado",
             ""},
            {"data_programacao", "Data Programa\xC3\xA7\xC3\xA3o", ""},
            {"data_inicio_reprogramada",
             "In\xC3\xAD"
             "cio Reprogramado",
             ""},
            {"data_reprogramacao", "Data Reprograma\xC3\xA7\xC3\xA3o", ""},
            {"situacao_reprogramacao", "Situa\xC3\xA7\xC3\xA3o Reprog.", ""},
            {"total_de_reprogramacoes", "Total Reprog.", ""},
            {"situacao_de_desvio", "Situa\xC3\xA7\xC3\xA3o Desvio", ""},
            {"numero_ssa_relacionada_1", "SSA Rel. 1", ""},
            {"numero_ssa_relacionada_2", "SSA Rel. 2", ""},
            {"numero_ssa_relacionada_3", "SSA Rel. 3", ""},
            {"setor_emissor_relacionado_1", "Setor Em. Rel. 1", ""},
            {"setor_emissor_relacionado_2", "Setor Em. Rel. 2", ""},
            {"setor_executor_relacionado_1", "Setor Ex. Rel. 1", ""},
            {"setor_executor_relacionado_2", "Setor Ex. Rel. 2", ""},
            {"situacao_relacionada_1", "Situa\xC3\xA7\xC3\xA3o Rel. 1", ""},
            {"situacao_relacionada_2", "Situa\xC3\xA7\xC3\xA3o Rel. 2", ""},
            {"relacao", "Rela\xC3\xA7\xC3\xA3o", ""},
            {"data_arquivo_origem", "Data Arq. Origem", ""},
        }};

    } // namespace

    std::span<const SsaColumnLabel> SsaColumnLabelCatalog::all() noexcept {
        return kLabels;
    }

    const SsaColumnLabel* SsaColumnLabelCatalog::find(const std::string_view key) noexcept {
        const auto label = std::ranges::find(kLabels, key, &SsaColumnLabel::key);
        return label == kLabels.end() ? nullptr : &*label;
    }

} // namespace ssa::application
