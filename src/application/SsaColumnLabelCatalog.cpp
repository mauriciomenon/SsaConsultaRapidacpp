// Implementation of SsaColumnLabelCatalog: the label table and its lookup by column key.
#include "application/SsaColumnLabelCatalog.h"

#include <algorithm>
#include <array>
#include <ranges>

namespace ssa::application {

    namespace {

        // Owner 2026-12-17 (P186): the whole names (labelFull) of the abbreviated columns come
        // from the Python program (gui/gui_config.py COLUMN_HEADER_LABEL_VARIANTS "long",
        // config/display_mappings.json), with accents; the SAM spreadsheet header only where
        // Python has no long form (grau_prioridade_emissao, grau_prioridade_planejamento).
        // Owner 2026-12-17 21h5x ("falta versoes de texto curto para varios termos"): 13 more
        // columns get a short header and keep their old name as the whole one. "Horas Prog.",
        // "N\xC2\xBA Reprog.", "Sit. Parc." and "Tot. Reprog." come from the Python program
        // (display_mappings.json, gui_config.py "short"); the other nine follow the
        // abbreviations of this table ("Sit.", "Prog.", "Reprog.") and are a design choice.
        constexpr std::array<SsaColumnLabel, 86> kLabels{{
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
            {"semana_cadastro", "Sem. Cad.", "Semana de Cadastro"},
            {"descricao_localizacao", "Desc. Loc.", "Descri\xC3\xA7\xC3\xA3o Local"},
            {"equipamento", "Equip.", "Equipamento"},
            {"descricao_execucao", "Descri\xC3\xA7\xC3\xA3o Execu\xC3\xA7\xC3\xA3o", ""},
            {"solicitante", "Solicitante", ""},
            {"responsavel_programacao", "Resp. Programa\xC3\xA7\xC3\xA3o",
             "Respons\xC3\xA1vel Programa\xC3\xA7\xC3\xA3o"},
            {"responsavel_execucao", "Resp. Execu\xC3\xA7\xC3\xA3o",
             "Respons\xC3\xA1vel Execu\xC3\xA7\xC3\xA3o"},
            {"servico_origem", "Servi\xC3\xA7o Origem", ""},
            {"sistema_origem", "Sistema Origem", ""},
            {"arquivo_origem", "Arquivo Origem", ""},
            {"data_planilha", "Data Planilha", ""},
            {"grau_prioridade_emissao", "Prior. Emiss\xC3\xA3o",
             "Grau de Prioridade Emiss\xC3\xA3o"},
            {"grau_prioridade_planejamento", "Prior. Planej.", "Grau de Prioridade Planejamento"},
            {"execucao_simples", "Exec. Simples", "Execu\xC3\xA7\xC3\xA3o Simples"},
            {"semana_programada", "Sem. Prog.", "Semana Programada"},
            {"prazo_limite", "Prazo Lim.", "Prazo Limite"},
            {"status_execucao_prazo", "Status Prazo", ""},
            {"tempo_disponivel", "Tempo Dispon\xC3\xADvel", ""},
            {"data_limite", "Data Lim.", "Data Limite"},
            {"tempo_excedido", "Tempo Excedido", ""},
            {"desde", "Desde", ""},
            {"tempo_total", "Tempo Total", ""},
            {"desde_1", "Desde 1", ""},
            {"total_tempo_tpe_planejado", "TPE Planejado", ""},
            {"total_tempo_tex_planejado", "TEX Planejado", ""},
            {"total_tempo_tpo_planejado", "TPO Planejado", ""},
            {"total_horas_programadas", "Horas Prog.", "Horas Programadas"},
            {"total_tempo_tpe_executada", "TPE Executada", ""},
            {"semana_executada", "Sem. Exec.", "Semana Executada"},
            {"num_reprogramacoes", "N\xC2\xBA Reprog.",
             "Reprograma\xC3\xA7\xC3\xB5"
             "es"},
            {"execucao_parcial", "Exec. Parcial", "Execu\xC3\xA7\xC3\xA3o Parcial"},
            {"anomalia", "Anomalia", ""},
            {"registros_espera", "Reg. Espera", "Registros de Espera"},
            // Owner 2026-12-15 (P174): "Reprovacoes" with accents on screen; the key keeps the SAM
            // spreadsheet header "N de Reprobaciones" (SsaSpreadsheetHeaderCatalog.cpp).
            {"num_reprobaciones",
             "Reprova\xC3\xA7\xC3\xB5"
             "es",
             ""},
            {"situacao_espera", "Sit. Espera", "Situa\xC3\xA7\xC3\xA3o Espera"},
            {"numero_desvios", "Desvios", ""},
            {"ate", "At\xC3\xA9", ""},
            {"justificativa", "Justificativa", ""},
            {"total_tempo_tex_executada", "TEX Executada", ""},
            {"parciais", "Parciais", ""},
            {"situacao_da_parcial", "Sit. Parc.", "Situa\xC3\xA7\xC3\xA3o Parcial"},
            {"ate_1", "At\xC3\xA9 1", ""},
            {"ate_2", "At\xC3\xA9 2", ""},
            {"desde_2", "Desde 2", ""},
            {"total_tempo_tpo_executada", "TPO Executada", ""},
            {"atividade_especial", "Atividade Especial", ""},
            {"equipamento_retirado", "Equip. Retirado", "Equipamento Retirado"},
            {"sn_retirado", "SN Retirado", ""},
            {"destino", "Destino", ""},
            {"equipamento_instalado", "Equip. Instalado", "Equipamento Instalado"},
            {"sn_instalado", "SN Instalado", ""},
            {"sn_extra", "SN Extra", ""},
            {"origem", "Origem", ""},
            {"desativacao_da_localizacao", "Desativa\xC3\xA7\xC3\xA3o Local",
             "Desativa\xC3\xA7\xC3\xA3o da Localiza\xC3\xA7\xC3\xA3o"},
            {"instalacao_estimada", "Instala\xC3\xA7\xC3\xA3o Estimada", ""},
            {"executado", "Executado", ""},
            {"concluido",
             "Conclu\xC3\xAD"
             "do",
             ""},
            {"data_inicio_programada",
             "In\xC3\xAD"
             "cio Prog.",
             "In\xC3\xAD"
             "cio Programado"},
            {"data_programacao", "Data Prog.", "Data Programa\xC3\xA7\xC3\xA3o"},
            {"data_inicio_reprogramada",
             "In\xC3\xAD"
             "cio Reprog.",
             "In\xC3\xAD"
             "cio Reprogramado"},
            {"data_reprogramacao", "Data Reprog.", "Data Reprograma\xC3\xA7\xC3\xA3o"},
            {"situacao_reprogramacao", "Sit. Reprog.",
             "Situa\xC3\xA7\xC3\xA3o de Reprograma\xC3\xA7\xC3\xA3o"},
            {"total_de_reprogramacoes", "Tot. Reprog.",
             "Total de Reprograma\xC3\xA7\xC3\xB5"
             "es"},
            {"situacao_de_desvio", "Sit. Desvio", "Situa\xC3\xA7\xC3\xA3o Desvio"},
            {"numero_ssa_relacionada_1", "SSA Rel. 1", "N\xC2\xBA SSA Relacionada"},
            {"numero_ssa_relacionada_2", "SSA Rel. 2", "N\xC2\xBA SSA Relacionada 2"},
            {"numero_ssa_relacionada_3", "SSA Rel. 3", "N\xC2\xBA SSA Relacionada 3"},
            {"setor_emissor_relacionado_1", "Setor Em. Rel. 1", "Setor Emissor Relacionado"},
            {"setor_emissor_relacionado_2", "Setor Em. Rel. 2", "Setor Emissor Relacionado 2"},
            {"setor_executor_relacionado_1", "Setor Ex. Rel. 1", "Setor Executor Relacionado"},
            {"setor_executor_relacionado_2", "Setor Ex. Rel. 2", "Setor Executor Relacionado 2"},
            {"situacao_relacionada_1", "Situa\xC3\xA7\xC3\xA3o Rel. 1",
             "Situa\xC3\xA7\xC3\xA3o Relacionada"},
            {"situacao_relacionada_2", "Situa\xC3\xA7\xC3\xA3o Rel. 2",
             "Situa\xC3\xA7\xC3\xA3o Relacionada 2"},
            {"relacao", "Rela\xC3\xA7\xC3\xA3o", ""},
            {"data_arquivo_origem", "Data Arq. Origem", "Data do Arquivo de Origem"},
            // Owner 2026-12-17 (P195, "1. b"): what each SSA needs (domain/PendingAction.h).
            {"acao_pendente", "A\xC3\xA7\xC3\xA3o Pend.", "A\xC3\xA7\xC3\xA3o pendente"},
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
