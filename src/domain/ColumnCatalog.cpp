// Implementation of ColumnCatalog: the column table, the key lists and the situation code tables.
#include "domain/ColumnCatalog.h"

#include "domain/AsciiText.h"
#include "domain/PendingAction.h"

#include "domain/TextFilterToken.h"

#include <algorithm>
#include <array>
#include <iterator>
#include <ranges>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace ssa::domain {

    namespace {

        using enum ColumnType;

        // Storage-only metadata: never offered by the visual/filter catalog. A function-local
        // static: no non-POD object built before main (clazy non-pod-global-static).
        const ColumnDef& originalValuesColumn() {
            static const ColumnDef column{"valores_originais", Text, false};
            return column;
        }

        constexpr std::string_view kStatusColumnKey = "situacao";
        constexpr std::string_view kExecutorColumnKey = "setor_executor";
        constexpr std::string_view kDerivationColumnKey = "derivada_de";
        constexpr std::string_view kDerivedCountColumnKey = "qtd_derivadas";
        constexpr std::array<StatusCode, 26> kStatusShortcutCodes{{
            {"AAD", "Aguardando Atualizacao de Desenhos"},
            {"AAT", "Aguardando Atendimento de Terceiros"},
            {"ACC", "Aguardando Condicoes Climaticas"},
            {"ACS", "Aguardando Condicoes do Sistema"},
            {"ADI", "Aguardando Aprovacao da Divisao na Emissao"},
            {"ADM", "Aguardando Departamento de Manutencao"},
            {"AIM", "Aguardando Departamento de Engenharia de Manutencao"},
            {"ALE", "Aguardando Liberacao do Equipamento"},
            {"AMP", "Aguardando Manutencao Periodica"},
            {"APG", "Aguardando Programacao"},
            {"APL", "Aguardando Planejamento"},
            {"APV", "Aguardando Provisionamento"},
            {"ASE", "Aguardando Aprovacao do Setor na Emissao"},
            {"ASL", "Aguardando Servicos de Laboratorio"},
            {"ASO", "Aguardando Servicos de Oficina"},
            {"SAD", "Aguardando Aprovacao da Divisao na Execucao"},
            {"SAS", "Aguardando Aprovacao do Setor na Execucao"},
            {"SCA", "Servico Cancelado"},
            {"SCC", "Cancelada no Cadastramento"},
            {"SCD", "Cancelada Aguardando Aprovacao da Divisao"},
            {"SCS", "Cancelada Aguardando Aprovacao do Setor"},
            {"SEE", "Servico em Execucao"},
            {"SES", "Servico com Execucao Simples"},
            {"SPG", "Servico Programado"},
            {"SRP", "Servico Reprogramado"},
            {"STE", "Servico Terminado"},
        }};
        // M6: the "diferente de" form the rest of the panel writes ("!=COD").
        constexpr std::string_view kDownloadableStatusFilterExpression = "!=SCA,!=SCC,!=SES,!=STE";
        constexpr std::array<std::string_view, 3> kExcludedStatusCodes{"SCA", "SES", "STE"};
        // Closed statuses for the derivation filter, as in the Python GUI (SSA_ENCERRADAS).
        constexpr std::array<std::string_view, 4> kClosedStatusCodes{"SCA", "SCC", "SES", "STE"};
        constexpr std::array<std::string_view, 3> kWeekColumnKeys{
            "semana_cadastro", "semana_programada", "semana_executada"};
        constexpr std::array<std::string_view, 2> kReprogrammingColumnKeys{
            "num_reprogramacoes", "total_de_reprogramacoes"};
        // Numbers the import keeps as the SAM text (hours with a decimal point, the partial
        // count): stored as they came, read as numbers to sort (owner 2026-12-17: "horas
        // programadas" sorted 99.5 before 160).
        constexpr std::array<std::string_view, 8> kNumericTextColumnKeys{
            "total_horas_programadas",   "execucao_parcial",          "total_tempo_tpe_planejado",
            "total_tempo_tex_planejado", "total_tempo_tpo_planejado", "total_tempo_tpe_executada",
            "total_tempo_tex_executada", "total_tempo_tpo_executada"};
        // Durations the import keeps as the SAM text ("2a, 10m, 24d 7h : 28mi", "P7M8DT10H58M"):
        // sorted by their minutes (domain/SamDuration.h, P197).
        constexpr std::array<std::string_view, 3> kDurationTextColumnKeys{
            "tempo_disponivel", "tempo_total", "tempo_excedido"};
        constexpr std::array<std::string_view, 15> kDefaultVisibleColumnKeys{{
            "numero_ssa",
            "situacao",
            "localizacao_codigo",
            "setor_emissor",
            "setor_executor",
            "qtd_derivadas",
            "descricao_ssa",
            "semana_cadastro",
            "solicitante",
            "derivada_de",
            "responsavel_programacao",
            "responsavel_execucao",
            "semana_programada",
            "semana_executada",
            "descricao_execucao",
        }};
        // Owner 2026-11-20: execution description right after its responsible; sheet date and
        // source file close the list (fields outside the order go before them).
        constexpr std::array<std::string_view, 31> kDefaultDetailsFieldKeys{{
            "numero_ssa",
            "situacao",
            "localizacao_codigo",
            "setor_emissor",
            "setor_executor",
            "qtd_derivadas",
            "derivada_de",
            "data_cadastro",
            "semana_cadastro",
            "descricao_ssa",
            "grau_prioridade_emissao",
            "grau_prioridade_planejamento",
            "solicitante",
            "responsavel_programacao",
            "responsavel_execucao",
            "descricao_execucao",
            "descricao_localizacao",
            "equipamento",
            "servico_origem",
            "sistema_origem",
            "execucao_simples",
            "semana_programada",
            "semana_executada",
            "status_execucao_prazo",
            "num_reprogramacoes",
            "total_de_reprogramacoes",
            "execucao_parcial",
            "justificativa",
            "parciais",
            "data_planilha",
            "arquivo_origem",
        }};
        constexpr std::array<std::string_view, 12> kAdvancedFilterKeys{{
            "setor_emissor",
            "setor_executor",
            "situacao",
            "solicitante",
            "responsavel_programacao",
            "responsavel_execucao",
            "localizacao_codigo",
            "status_execucao_prazo",
            "anomalia",
            "situacao_espera",
            "situacao_da_parcial",
            "acao_pendente",
        }};

        // A function-local static: no non-POD object built before main (clazy
        // non-pod-global-static).
        const std::array<ColumnDef, 86>& columnDefs() {
            static const std::array<ColumnDef, 86> columns{{
                {"id", Integer, false},
                {"numero_ssa", Text, true},
                {"situacao", Text, true},
                {"localizacao_codigo", Text, true},
                {"setor_emissor", Text, true},
                {"setor_executor", Text, true},
                {"qtd_derivadas", Integer, false},
                {"descricao_ssa", Text, true},
                {"data_cadastro", DateText, false},
                {"derivada_de", Text, true},
                {"semana_cadastro", Integer, true},
                {"descricao_localizacao", Text, true},
                {"equipamento", Text, true},
                {"descricao_execucao", Text, true},
                {"solicitante", Text, true},
                {"responsavel_programacao", Text, true},
                {"responsavel_execucao", Text, true},
                {"servico_origem", Text, true},
                {"sistema_origem", Text, true},
                {"arquivo_origem", Text, true},
                {"data_planilha", DateText, false},
                {"grau_prioridade_emissao", Text, true},
                {"grau_prioridade_planejamento", Text, true},
                {"execucao_simples", Text, false},
                {"semana_programada", Integer, true},
                {"prazo_limite", DateText, false},
                {"status_execucao_prazo", Text, false},
                {"tempo_disponivel", Text, false},
                {"data_limite", DateText, false},
                {"tempo_excedido", Text, false},
                {"desde", DateTimeText, false},
                {"tempo_total", Text, false},
                {"desde_1", DateTimeText, false},
                {"total_tempo_tpe_planejado", Text, false},
                {"total_tempo_tex_planejado", Text, false},
                {"total_tempo_tpo_planejado", Text, false},
                {"total_horas_programadas", Text, false},
                {"total_tempo_tpe_executada", Text, false},
                {"semana_executada", Integer, true},
                {"num_reprogramacoes", Integer, false},
                {"execucao_parcial", Text, false},
                {"anomalia", Text, true},
                {"registros_espera", Text, false},
                {"num_reprobaciones", Integer, false},
                {"situacao_espera", Text, true},
                {"numero_desvios", Integer, false},
                {"ate", DateTimeText, false},
                {"justificativa", Text, true},
                {"total_tempo_tex_executada", Text, false},
                {"parciais", Text, false},
                {"situacao_da_parcial", Text, false},
                {"ate_1", DateTimeText, false},
                {"ate_2", DateTimeText, false},
                {"desde_2", DateTimeText, false},
                {"total_tempo_tpo_executada", Text, false},
                {"atividade_especial", Text, true},
                {"equipamento_retirado", Text, false},
                {"sn_retirado", Text, false},
                {"destino", Text, true},
                {"equipamento_instalado", Text, false},
                {"sn_instalado", Text, false},
                {"sn_extra", Text, false},
                {"origem", Text, true},
                {"desativacao_da_localizacao", Text, false},
                {"instalacao_estimada", Text, false},
                {"executado", Text, false},
                {"concluido", Text, false},
                {"data_inicio_programada", DateText, false},
                {"data_programacao", DateText, false},
                {"data_inicio_reprogramada", DateText, false},
                {"data_reprogramacao", DateText, false},
                {"situacao_reprogramacao", Text, true},
                {"total_de_reprogramacoes", Integer, false},
                {"situacao_de_desvio", Text, true},
                {"numero_ssa_relacionada_1", Text, true},
                {"numero_ssa_relacionada_2", Text, true},
                {"numero_ssa_relacionada_3", Text, true},
                {"setor_emissor_relacionado_1", Text, true},
                {"setor_emissor_relacionado_2", Text, true},
                {"setor_executor_relacionado_1", Text, true},
                {"setor_executor_relacionado_2", Text, true},
                {"situacao_relacionada_1", Text, true},
                {"situacao_relacionada_2", Text, true},
                {"relacao", Text, true},
                {"data_arquivo_origem", DateText, false},
                // Owner 2026-12-17 (P195): read from the row, never stored
                // (domain/PendingAction.h).
                {std::string{kPendingActionColumnKey}, Text, false},
            }};
            return columns;
        }

        template <typename Predicate> std::vector<std::string> keysMatching(Predicate predicate) {
            const auto& columns = columnDefs();
            std::vector<std::string> result;
            result.reserve(columns.size());
            for (const auto& column : columns) {
                if (predicate(column)) {
                    result.push_back(column.key);
                }
            }
            return result;
        }

        const std::unordered_map<std::string_view, ColumnDef>& columnByKey() {
            static const std::unordered_map<std::string_view, ColumnDef> columns = [] {
                std::unordered_map<std::string_view, ColumnDef> result;
                result.reserve(columnDefs().size());
                for (const auto& column : columnDefs()) {
                    if (!ColumnCatalog::isCanonicalStorageKey(column.key)) {
                        throw std::logic_error("column catalog contains a non-canonical key");
                    }
                    if (!result.emplace(column.key, column).second) {
                        throw std::logic_error("column catalog contains a duplicate key");
                    }
                }
                result.emplace(originalValuesColumn().key, originalValuesColumn());
                return result;
            }();
            return columns;
        }

        std::vector<std::string> buildOrderedFilterColumnKeys() {
            auto keys = keysMatching([](const ColumnDef& column) {
                return column.key != "id" && !ColumnCatalog::isDerivedCountColumn(column.key);
            });
            const auto status = std::string{ColumnCatalog::statusColumnKey()};
            const auto statusIt = std::ranges::find(keys, status);
            if (statusIt != keys.end() && statusIt != keys.begin()) {
                keys.erase(statusIt);
                keys.insert(keys.begin(), status);
            }
            return keys;
        }

        // The entries of order found in keys, in the order of order: unknown and repeated keys
        // are dropped.
        std::vector<std::string> keysInOrder(const std::ranges::input_range auto& order,
                                             const std::vector<std::string>& keys) {
            std::vector<std::string> found;
            for (const auto& key : order) {
                if (std::ranges::find(keys, key) != keys.end()) {
                    found.emplace_back(key);
                }
            }
            return found;
        }

        // The entries of order named in saved, once each, in the order of saved; then the other
        // entries of order. Unknown keys of saved are dropped.
        std::vector<std::string> savedOrderThenDefault(const std::ranges::input_range auto& order,
                                                       const std::vector<std::string>& saved) {
            std::vector<std::string> result;
            const auto appendOnce = [&result](const std::string_view key) {
                if (std::ranges::find(result, key) == result.end()) {
                    result.emplace_back(key);
                }
            };
            for (const auto& key : saved) {
                if (std::ranges::find(order, key) != std::ranges::end(order)) {
                    appendOnce(key);
                }
            }
            for (const auto& key : order) {
                appendOnce(key);
            }
            return result;
        }

    } // namespace

    std::span<const ColumnDef> ColumnCatalog::all() {
        return columnDefs();
    }

    std::vector<ColumnDef> ColumnCatalog::schemaColumns() {
        return storageColumns();
    }

    std::span<const std::string_view> ColumnCatalog::requiredSchemaColumns() {
        static constexpr std::array<std::string_view, 3> required{"numero_ssa", "descricao_ssa",
                                                                  "data_cadastro"};
        return required;
    }

    std::vector<ColumnDef> ColumnCatalog::storageColumns() {
        std::vector<ColumnDef> result;
        std::ranges::copy_if(columnDefs(), std::back_inserter(result), [](const ColumnDef& column) {
            return !ColumnCatalog::isComputedColumn(column.key);
        });
        result.push_back(originalValuesColumn());
        return result;
    }

    std::vector<std::string> ColumnCatalog::defaultVisibleKeys() {
        std::vector<std::string> result;
        result.reserve(kDefaultVisibleColumnKeys.size());
        std::ranges::transform(kDefaultVisibleColumnKeys, std::back_inserter(result),
                               [](const auto key) { return std::string{key}; });
        return result;
    }

    std::vector<std::string> ColumnCatalog::visibleKeysOrDefault(std::vector<std::string> keys) {
        std::erase(keys, originalValuesColumn().key);
        if (keys.empty()) {
            keys = defaultVisibleKeys();
        }
        const auto invalidKey =
            std::ranges::find_if(keys, [](const std::string& key) { return !contains(key); });
        if (invalidKey != keys.end()) {
            throw std::invalid_argument("unknown column: " + *invalidKey);
        }
        return keys;
    }

    std::vector<std::string> ColumnCatalog::defaultDetailsFieldKeys() {
        return normalizedDetailsFieldKeys({});
    }

    std::vector<std::string>
    ColumnCatalog::normalizedDetailsFieldKeys(std::vector<std::string> keys) {
        std::vector<std::string> result;
        result.reserve(keys.size() + kDefaultDetailsFieldKeys.size());
        const auto appendOnce = [&result](std::string key) {
            if (std::ranges::find(result, key) == result.end()) {
                result.push_back(std::move(key));
            }
        };
        for (auto& key : keys) {
            // The row id and valores_originais are never shown as details fields.
            if (key != "id" && key != originalValuesColumn().key && contains(key)) {
                appendOnce(std::move(key));
            }
        }
        for (const auto key : kDefaultDetailsFieldKeys) {
            appendOnce(std::string{key});
        }
        return result;
    }

    std::vector<std::string> ColumnCatalog::generalSearchKeys() {
        return keysMatching([](const ColumnDef& column) { return column.generalSearch; });
    }

    const std::vector<std::string>& ColumnCatalog::orderedFilterColumnKeys() {
        static const auto keys = buildOrderedFilterColumnKeys();
        return keys;
    }

    std::span<const std::string_view> ColumnCatalog::advancedFilterKeys() {
        return kAdvancedFilterKeys;
    }

    std::span<const std::string_view> ColumnCatalog::advancedFilterCardKeys() {
        static const auto keys = [] {
            std::vector<std::string_view> cards(kAdvancedFilterKeys.begin(),
                                                kAdvancedFilterKeys.end());
            cards.insert(cards.end(), {"macro", "reprogramming", "week_emission", "week_execution",
                                       "derivation"});
            return cards;
        }();
        return keys;
    }

    std::vector<std::string>
    ColumnCatalog::normalizedHiddenAdvancedFilterCards(const std::vector<std::string>& keys) {
        return keysInOrder(advancedFilterCardKeys(), keys);
    }

    std::vector<std::string>
    ColumnCatalog::normalizedHiddenColumnFilters(const std::vector<std::string>& keys) {
        return keysInOrder(orderedFilterColumnKeys(), keys);
    }

    std::vector<std::string>
    ColumnCatalog::normalizedAdvancedFilterCardOrder(const std::vector<std::string>& keys) {
        return savedOrderThenDefault(advancedFilterCardKeys(), keys);
    }

    std::vector<std::string>
    ColumnCatalog::normalizedColumnFilterOrder(const std::vector<std::string>& keys) {
        return savedOrderThenDefault(orderedFilterColumnKeys(), keys);
    }

    std::vector<std::string>
    ColumnCatalog::normalizedHiddenDetailsFields(const std::vector<std::string>& keys) {
        return keysInOrder(keysMatching([](const ColumnDef& column) { return column.key != "id"; }),
                           keys);
    }

    std::string ColumnCatalog::defaultFilterColumnKey() {
        return "situacao";
    }

    std::string_view ColumnCatalog::statusColumnKey() {
        return kStatusColumnKey;
    }

    std::string_view ColumnCatalog::executorColumnKey() {
        return kExecutorColumnKey;
    }

    std::string_view ColumnCatalog::derivationColumnKey() {
        return kDerivationColumnKey;
    }

    std::string_view ColumnCatalog::derivedCountColumnKey() {
        return kDerivedCountColumnKey;
    }

    std::span<const StatusCode> ColumnCatalog::statusShortcutCodes() {
        return kStatusShortcutCodes;
    }

    std::string_view ColumnCatalog::statusDescription(const std::string_view code) {
        const auto found = std::ranges::find(kStatusShortcutCodes, code, &StatusCode::code);
        return found == kStatusShortcutCodes.end() ? std::string_view{} : found->description;
    }

    std::string_view ColumnCatalog::downloadableStatusFilterExpression() {
        return kDownloadableStatusFilterExpression;
    }

    std::span<const std::string_view> ColumnCatalog::excludedStatusCodes() {
        return kExcludedStatusCodes;
    }

    std::span<const std::string_view> ColumnCatalog::closedStatusCodes() {
        return kClosedStatusCodes;
    }

    bool ColumnCatalog::containsExcludedStatusCode(const std::string_view filterExpression) {
        const auto tokens = parseTextFilterTokens(filterExpression);
        return std::ranges::any_of(tokens.ordered, [](const auto& token) {
            // The SQL compares status codes with COLLATE NOCASE, so "=ste" names STE too.
            return token.filterOperator == TextFilterOperator::Equals &&
                   std::ranges::any_of(kExcludedStatusCodes, [&token](const auto code) {
                       return std::ranges::equal(token.value, code, [](const char a, const char b) {
                           return ascii::toUpper(a) == b;
                       });
                   });
        });
    }

    std::span<const std::string_view> ColumnCatalog::weekColumnKeys() {
        return kWeekColumnKeys;
    }

    std::string_view ColumnCatalog::defaultAdvancedWeekColumnKey() {
        return kWeekColumnKeys[1];
    }

    std::string_view ColumnCatalog::issueWeekColumnKey() {
        return kWeekColumnKeys[0];
    }

    std::string_view ColumnCatalog::executionWeekColumnKey() {
        return kWeekColumnKeys[2];
    }

    std::span<const std::string_view> ColumnCatalog::reprogrammingColumnKeys() {
        return kReprogrammingColumnKeys;
    }

    std::string_view ColumnCatalog::primaryReprogrammingColumnKey() {
        return kReprogrammingColumnKeys.front();
    }

    bool ColumnCatalog::isQuickSectorFilterColumn(const std::string_view key) {
        return key == kExecutorColumnKey;
    }

    bool ColumnCatalog::isStatusExclusionFilterColumn(const std::string_view key) {
        return key == kStatusColumnKey;
    }

    bool ColumnCatalog::isReprogrammingColumn(const std::string_view key) {
        return std::ranges::find(kReprogrammingColumnKeys, key) != kReprogrammingColumnKeys.end();
    }

    bool ColumnCatalog::isDurationTextColumn(const std::string_view key) {
        return std::ranges::find(kDurationTextColumnKeys, key) != kDurationTextColumnKeys.end();
    }

    bool ColumnCatalog::isComputedColumn(const std::string_view key) {
        return isDerivedCountColumn(key) || key == kPendingActionColumnKey;
    }

    bool ColumnCatalog::isNumericTextColumn(const std::string_view key) {
        return std::ranges::find(kNumericTextColumnKeys, key) != kNumericTextColumnKeys.end();
    }

    bool ColumnCatalog::isDerivedCountColumn(const std::string_view key) {
        return key == kDerivedCountColumnKey;
    }

    bool ColumnCatalog::isFieldRanksColumn(const std::string_view key) {
        return key == "campos_rank";
    }

    bool ColumnCatalog::isCanonicalStorageKey(const std::string_view key) {
        if (key.empty() || key.front() < 'a' || key.front() > 'z') {
            return false;
        }
        return std::ranges::all_of(key, [](const char value) {
            return (value >= 'a' && value <= 'z') || (value >= '0' && value <= '9') || value == '_';
        });
    }

    const ColumnDef* ColumnCatalog::find(const std::string_view key) {
        const auto columnEntry = columnByKey().find(key);
        if (columnEntry == columnByKey().end()) {
            return nullptr;
        }
        return &columnEntry->second;
    }

    bool ColumnCatalog::contains(const std::string_view key) {
        return columnByKey().contains(key);
    }

} // namespace ssa::domain
