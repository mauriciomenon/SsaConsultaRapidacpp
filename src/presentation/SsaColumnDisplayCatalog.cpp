// Implementation of SsaColumnDisplayCatalog: labels and defaults resolved from the column catalogs.
#include "presentation/SsaColumnDisplayCatalog.h"

#include "application/SsaColumnLabelCatalog.h"

#include <algorithm>
#include <array>
#include <stdexcept>

namespace ssa::presentation {

    namespace {

        struct AdvancedFilterDisplay final {
            std::string_view key;
            std::string_view label;
            std::string_view shortLabel;
        };

        constexpr std::array<AdvancedFilterDisplay, 12> kAdvancedFilterDisplay{{
            {"setor_emissor", "Setor emissor", "Emis."},
            {"setor_executor", "Setor executor", "Exec."},
            {"situacao", "Situa\xC3\xA7\xC3\xA3o", "Sit."},
            {"solicitante", "Solicitante", "Solicit."},
            {"responsavel_programacao", "Respons\xC3\xA1vel programa\xC3\xA7\xC3\xA3o",
             "Resp. Plan."},
            {"responsavel_execucao", "Respons\xC3\xA1vel execu\xC3\xA7\xC3\xA3o", "Resp. Exec."},
            {"localizacao_codigo", "Localiza\xC3\xA7\xC3\xA3o", "Loc."},
            {"status_execucao_prazo", "Status prazo", "Stat. Prazo"},
            {"anomalia", "Anomalia", "Anom."},
            {"situacao_espera", "Situa\xC3\xA7\xC3\xA3o espera", "Sit. Esp."},
            {"situacao_da_parcial", "Situa\xC3\xA7\xC3\xA3o parcial", "Sit. Parc."},
            // Owner 2026-12-17 (P195): what each SSA needs; the "Precisa de a\xC3\xA7\xC3\xA3o"
            // macro fills this card.
            {"acao_pendente", "A\xC3\xA7\xC3\xA3o pendente", "A\xC3\xA7\xC3\xA3o pend."},
        }};

        struct DefaultWidth final {
            std::string_view key;
            int width{0};
        };

        // The 15 columns shown by default keep their widths (owner 2026-12-18: "para os antigos
        // esta bom"). The others (owner the same day: "valores padrao absurdos sem cuidado e sem
        // correlacao com o tamanho de caracter dos dados") were measured on 2026-12-18: the wider
        // of the short title with the sort mark and the longest value in a copy of the real
        // database, in the table font at the normal density (13 px), plus the two 8 px cell
        // margins, between 80 px (the narrowest column) and 360 px (as "Descricao Execucao"); the
        // long texts are cut there.
        constexpr std::array<DefaultWidth, 86> kDefaultWidths{{
            {"id", 80},
            {"numero_ssa", 98},
            {"situacao", 60},
            {"localizacao_codigo", 84},
            {"setor_emissor", 68},
            {"setor_executor", 68},
            {"qtd_derivadas", 66},
            {"descricao_ssa", 640},
            {"data_cadastro", 134},
            {"derivada_de", 88},
            {"semana_cadastro", 84},
            {"descricao_localizacao", 360},
            {"equipamento", 80},
            {"descricao_execucao", 360},
            {"solicitante", 240},
            {"responsavel_programacao", 250},
            {"responsavel_execucao", 250},
            {"servico_origem", 123},
            {"sistema_origem", 126},
            {"arquivo_origem", 360},
            {"data_planilha", 134},
            {"grau_prioridade_emissao", 116},
            {"grau_prioridade_planejamento", 105},
            {"execucao_simples", 111},
            {"semana_programada", 86},
            {"prazo_limite", 93},
            {"status_execucao_prazo", 113},
            {"tempo_disponivel", 155},
            {"data_limite", 134},
            {"tempo_excedido", 156},
            {"desde", 134},
            {"tempo_total", 236},
            {"desde_1", 134},
            {"total_tempo_tpe_planejado", 115},
            {"total_tempo_tex_planejado", 116},
            {"total_tempo_tpo_planejado", 118},
            {"total_horas_programadas", 103},
            {"total_tempo_tpe_executada", 117},
            {"semana_executada", 86},
            {"num_reprogramacoes", 99},
            {"execucao_parcial", 104},
            {"anomalia", 360},
            {"registros_espera", 102},
            {"num_reprobaciones", 95},
            {"situacao_espera", 94},
            {"numero_desvios", 80},
            {"ate", 134},
            {"justificativa", 360},
            {"total_tempo_tex_executada", 118},
            {"parciais", 80},
            {"situacao_da_parcial", 82},
            {"ate_1", 134},
            {"ate_2", 134},
            {"desde_2", 134},
            {"total_tempo_tpo_executada", 120},
            {"atividade_especial", 174},
            {"equipamento_retirado", 122},
            {"sn_retirado", 155},
            {"destino", 80},
            {"equipamento_instalado", 126},
            {"sn_instalado", 153},
            {"sn_extra", 83},
            {"origem", 80},
            {"desativacao_da_localizacao", 137},
            {"instalacao_estimada", 148},
            {"executado", 134},
            {"concluido", 134},
            {"data_inicio_programada", 134},
            {"data_programacao", 134},
            {"data_inicio_reprogramada", 134},
            {"data_reprogramacao", 134},
            {"situacao_reprogramacao", 100},
            {"total_de_reprogramacoes", 104},
            {"situacao_de_desvio", 93},
            {"numero_ssa_relacionada_1", 90},
            {"numero_ssa_relacionada_2", 90},
            {"numero_ssa_relacionada_3", 90},
            {"setor_emissor_relacionado_1", 124},
            {"setor_emissor_relacionado_2", 124},
            {"setor_executor_relacionado_1", 119},
            {"setor_executor_relacionado_2", 119},
            {"situacao_relacionada_1", 117},
            {"situacao_relacionada_2", 117},
            {"relacao", 80},
            {"data_arquivo_origem", 136},
            // The longest category, "Aprovacao da execucao", as the 160 px columns of this table.
            {"acao_pendente", 160},
        }};

        const AdvancedFilterDisplay* advancedDisplay(const std::string_view key) {
            const auto entry =
                std::ranges::find(kAdvancedFilterDisplay, key, &AdvancedFilterDisplay::key);
            return entry == kAdvancedFilterDisplay.end() ? nullptr : &*entry;
        }

        bool isDefaultVisible(const std::string_view key) {
            const auto keys = domain::ColumnCatalog::defaultVisibleKeys();
            return std::ranges::find(keys, key) != keys.end();
        }

    } // namespace

    SsaDisplayColumn SsaColumnDisplayCatalog::resolve(const std::string& key) const {
        const auto columns = domain::ColumnCatalog::all();
        const auto column = std::ranges::find(columns, key, &domain::ColumnDef::key);
        if (column == columns.end()) {
            throw std::invalid_argument("unknown display column: " + key);
        }
        const auto defaultWidth = std::ranges::find(kDefaultWidths, key, &DefaultWidth::key);
        if (defaultWidth == kDefaultWidths.end()) {
            throw std::logic_error("display width catalog does not match domain columns");
        }
        const auto* labels = application::SsaColumnLabelCatalog::find(key);
        if (labels == nullptr) {
            throw std::logic_error("display label catalog does not match domain columns");
        }
        return {column->key,  std::string{labels->label},    std::string{labels->labelFull},
                column->type, isDefaultVisible(column->key), defaultWidth->width};
    }

    std::vector<SsaDisplayColumn>
    SsaColumnDisplayCatalog::resolveAll(const std::vector<std::string>& keys) const {
        std::vector<SsaDisplayColumn> columns;
        columns.reserve(keys.size());
        for (const auto& key : keys) {
            columns.push_back(resolve(key));
        }
        return columns;
    }

    std::vector<SsaDisplayColumn> SsaColumnDisplayCatalog::all() const {
        std::vector<SsaDisplayColumn> columns;
        columns.reserve(domain::ColumnCatalog::all().size());
        for (const auto& column : domain::ColumnCatalog::all()) {
            columns.push_back(resolve(column.key));
        }
        return columns;
    }

    std::string SsaColumnDisplayCatalog::wholeLabel(const std::string& key) const {
        const auto column = resolve(key);
        auto label = column.labelFull.empty() ? column.label : column.labelFull;
        if (label.ends_with(':')) {
            label.pop_back(); // "Derivada da SSA:"; the views add the colon
        }
        return label;
    }

    std::string SsaColumnDisplayCatalog::advancedFilterLabel(const std::string_view key) const {
        if (const auto* display = advancedDisplay(key); display != nullptr) {
            return std::string{display->label};
        }
        return resolve(std::string{key}).label;
    }

    std::string
    SsaColumnDisplayCatalog::advancedFilterShortLabel(const std::string_view key) const {
        if (const auto* display = advancedDisplay(key); display != nullptr) {
            return std::string{display->shortLabel};
        }
        return resolve(std::string{key}).label;
    }

} // namespace ssa::presentation
