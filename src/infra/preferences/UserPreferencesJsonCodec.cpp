// Implementation of UserPreferencesJsonCodec: reading and checking each key, the schema
// migrations and the document written back, with the option sections saved as the user's
// default and the code defaults.

#include "infra/preferences/UserPreferencesJsonCodec.h"

#include "domain/ColumnCatalog.h"
#include "domain/SsaTypes.h"
#include "infra/preferences/FilterPreferencesJsonCodec.h"
#include "infra/preferences/JsonPersistenceSupport.h"
#include "ports/UserPreferenceDefaults.h"

#include <QJsonArray>
#include <QJsonObject>

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <map>
#include <memory>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace ssa::infra::preferences {

    namespace {
        constexpr std::string_view kDerivationColumnKey = "derivada_de";
        constexpr int kDerivationColumnWidth = 88;
        constexpr std::string_view kExecutorColumnKey = "setor_executor";
        constexpr std::string_view kDerivedCountColumnKey = "qtd_derivadas";
        constexpr std::array<std::string_view, 16> kSchema8DefaultVisibleColumns{{
            "numero_ssa",
            "situacao",
            "derivada_de",
            "localizacao_codigo",
            "semana_cadastro",
            "data_cadastro",
            "descricao_ssa",
            "descricao_execucao",
            "setor_emissor",
            "setor_executor",
            "qtd_derivadas",
            "solicitante",
            "responsavel_programacao",
            "responsavel_execucao",
            "semana_programada",
            "semana_executada",
        }};
        constexpr std::array<std::string_view, 16> kSchema10DefaultVisibleColumns{{
            "numero_ssa",
            "situacao",
            "localizacao_codigo",
            "setor_emissor",
            "setor_executor",
            "qtd_derivadas",
            "descricao_ssa",
            "data_cadastro",
            "derivada_de",
            "semana_cadastro",
            "solicitante",
            "responsavel_programacao",
            "responsavel_execucao",
            "semana_programada",
            "semana_executada",
            "descricao_execucao",
        }};
        // Details default up to 0.9.101; saved with every preference change, so a file holding
        // exactly this list never picked an order and follows the current default.
        constexpr std::array<std::string_view, 29> kLegacyDefaultDetailsFieldOrder{{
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
            "descricao_localizacao",
            "equipamento",
            "servico_origem",
            "sistema_origem",
            "arquivo_origem",
            "execucao_simples",
            "semana_programada",
            "semana_executada",
            "status_execucao_prazo",
            "num_reprogramacoes",
            "total_de_reprogramacoes",
            "execucao_parcial",
            "justificativa",
            "parciais",
        }};
        constexpr std::array<std::string_view, 3> kLegacyHiddenVisibleColumns{
            "equipamento", "grau_prioridade_emissao", "grau_prioridade_planejamento"};
        constexpr std::array<std::string_view, 1> kLegacyVisibleColumnsToDrop{
            "descricao_localizacao"};
        struct WidthMigration {
            std::string_view key;
            int oldWidth{0};
            int newWidth{0};
        };
        constexpr std::array<WidthMigration, 8> kSchema5WidthMigrations{{
            {"localizacao_codigo", 120, 104},
            {"setor_emissor", 90, 82},
            {"setor_executor", 90, 84},
            {"data_cadastro", 120, 112},
            {"semana_cadastro", 95, 90},
            {"descricao_ssa", 360, 560},
            {"solicitante", 180, 220},
            {"responsavel_programacao", 180, 240},
        }};
        constexpr std::array<WidthMigration, 15> kSchema6WidthMigrations{{
            {"numero_ssa", 110, 98},
            {"situacao", 80, 60},
            {"localizacao_codigo", 104, 84},
            {"setor_emissor", 82, 72},
            {"setor_executor", 84, 72},
            {"qtd_derivadas", 72, 70},
            {"derivada_de", 82, kDerivationColumnWidth},
            {"data_cadastro", 112, 100},
            {"semana_cadastro", 90, 84},
            {"descricao_ssa", 560, 640},
            {"solicitante", 220, 240},
            {"responsavel_programacao", 240, 250},
            {"responsavel_execucao", 240, 250},
            {"semana_programada", 95, 86},
            {"semana_executada", 95, 86},
        }};
        constexpr std::array<WidthMigration, 1> kSchema7WidthMigrations{{
            {"derivada_de", 96, kDerivationColumnWidth},
        }};
        constexpr std::array<WidthMigration, 4> kSchema10WidthMigrations{{
            {"setor_emissor", 72, 68},
            {"setor_executor", 72, 68},
            {"qtd_derivadas", 70, 66},
            {"derivada_de", 74, 62},
        }};
        constexpr std::array<WidthMigration, 1> kSchema11WidthMigrations{{
            {"derivada_de", 62, kDerivationColumnWidth},
        }};

        bool matchesVisibleColumns(const std::vector<std::string>& columns,
                                   const std::span<const std::string_view> expected) {
            if (columns.size() != expected.size()) {
                return false;
            }
            for (std::size_t index = 0; index < expected.size(); ++index) {
                if (columns[index] != expected[index]) {
                    return false;
                }
            }
            return true;
        }

        std::vector<std::string> readVisibleColumns(const QJsonObject& root,
                                                    std::vector<std::string> defaults,
                                                    const int schemaVersion) {
            // Fixed bound, not the current version: documents up to schema 12 get the
            // legacy pruning; newer documents hold columns the user picked on purpose.
            const bool dropLegacyColumns = schemaVersion <= 12;
            const QJsonArray visibleColumns = root.value("visible_columns").toArray();
            if (visibleColumns.isEmpty()) {
                return defaults;
            }
            std::vector<std::string> parsedColumns;
            for (const auto& value : visibleColumns) {
                if (value.isString()) {
                    const auto key = value.toString().toStdString();
                    if (key != "valores_originais" && domain::ColumnCatalog::contains(key) &&
                        (!dropLegacyColumns ||
                         (std::ranges::find(kLegacyHiddenVisibleColumns, key) ==
                              kLegacyHiddenVisibleColumns.end() &&
                          std::ranges::find(kLegacyVisibleColumnsToDrop, key) ==
                              kLegacyVisibleColumnsToDrop.end()))) {
                        if (std::ranges::find(parsedColumns, key) != parsedColumns.end()) {
                            throw std::runtime_error("duplicate visible column: " + key);
                        }
                        parsedColumns.push_back(key);
                    }
                }
            }
            return parsedColumns.empty() ? std::move(defaults) : std::move(parsedColumns);
        }

        void migrateDerivedCountColumn(ports::UserPreferencesSnapshot& snapshot) {
            if (snapshot.schemaVersion >= 2) {
                return;
            }
            auto& columns = snapshot.visibleColumns;
            if (std::ranges::find(columns, std::string{kDerivedCountColumnKey}) != columns.end()) {
                return;
            }
            const auto executor = std::ranges::find(columns, std::string{kExecutorColumnKey});
            if (executor == columns.end()) {
                return;
            }
            columns.insert(std::next(executor), std::string{kDerivedCountColumnKey});
        }

        bool hasManualFilterState(const ports::FilterPreferencesSnapshot& filters) {
            return !filters.searchText.empty() || !filters.columnFilters.empty() ||
                   !filters.advancedTextFilters.empty() || !filters.advancedYear.empty() ||
                   !filters.advancedWeek.empty() || !filters.issueYear.empty() ||
                   !filters.executionYear.empty() || !filters.reprogrammingValues.empty() ||
                   !filters.issueWeekStart.empty() || !filters.issueWeekEnd.empty() ||
                   !filters.executionWeekStart.empty() || !filters.executionWeekEnd.empty() ||
                   filters.derivationMode != "all" || filters.onlyReprogrammed;
        }

        void migrateDefaultQuickSector(ports::UserPreferencesSnapshot& snapshot) {
            if (snapshot.schemaVersion >= 6 || !snapshot.filters.quickSector.empty() ||
                hasManualFilterState(snapshot.filters)) {
                return;
            }
            snapshot.filters.quickSector = "IEE3";
        }

        // Each listed width that still has its old default gets the new one.
        void applyWidthMigrations(ports::UserPreferencesSnapshot& snapshot,
                                  const std::span<const WidthMigration> migrations) {
            for (const auto& migration : migrations) {
                const auto width = snapshot.columnWidths.find(std::string{migration.key});
                if (width != snapshot.columnWidths.end() && width->second == migration.oldWidth) {
                    width->second = migration.newWidth;
                }
            }
        }

        void migrateDefaultColumnWidths(ports::UserPreferencesSnapshot& snapshot) {
            if (snapshot.schemaVersion >= 5) {
                return;
            }
            applyWidthMigrations(snapshot, kSchema5WidthMigrations);
            if (const auto width = snapshot.columnWidths.find("responsavel_execucao");
                width != snapshot.columnWidths.end() && width->second == 180) {
                width->second = 240;
            }
        }

        void migrateSchema6ColumnWidths(ports::UserPreferencesSnapshot& snapshot) {
            if (snapshot.schemaVersion >= 6) {
                return;
            }
            applyWidthMigrations(snapshot, kSchema6WidthMigrations);
        }

        void migrateSchema7ColumnWidths(ports::UserPreferencesSnapshot& snapshot) {
            if (snapshot.schemaVersion >= 7) {
                return;
            }
            applyWidthMigrations(snapshot, kSchema7WidthMigrations);
        }

        void migrateSchema8DerivationWidth(ports::UserPreferencesSnapshot& snapshot) {
            if (snapshot.schemaVersion >= 8) {
                return;
            }
            const auto width = snapshot.columnWidths.find(std::string{kDerivationColumnKey});
            if (width != snapshot.columnWidths.end() && width->second > kDerivationColumnWidth) {
                width->second = kDerivationColumnWidth;
            }
        }

        void migrateSchema9DefaultColumns(ports::UserPreferencesSnapshot& snapshot) {
            if (snapshot.schemaVersion >= 9) {
                return;
            }
            if (matchesVisibleColumns(snapshot.visibleColumns, kSchema8DefaultVisibleColumns)) {
                snapshot.visibleColumns = domain::ColumnCatalog::defaultVisibleKeys();
            }
        }

        void migrateSchema10CompactColumns(ports::UserPreferencesSnapshot& snapshot) {
            if (snapshot.schemaVersion >= 10) {
                return;
            }
            applyWidthMigrations(snapshot, kSchema10WidthMigrations);
        }

        void migrateSchema11DefaultColumns(ports::UserPreferencesSnapshot& snapshot) {
            if (snapshot.schemaVersion >= 11) {
                return;
            }
            if (matchesVisibleColumns(snapshot.visibleColumns, kSchema10DefaultVisibleColumns)) {
                snapshot.visibleColumns = domain::ColumnCatalog::defaultVisibleKeys();
            }
        }

        void migrateSchema11DerivationWidth(ports::UserPreferencesSnapshot& snapshot) {
            if (snapshot.schemaVersion >= 11) {
                return;
            }
            applyWidthMigrations(snapshot, kSchema11WidthMigrations);
        }

        void removeVisibleColumn(std::vector<std::string>& columns, const std::string_view key) {
            const auto first = std::ranges::remove(columns, std::string{key}).begin();
            columns.erase(first, columns.end());
        }

        void moveColumnAfter(std::vector<std::string>& columns, const std::string_view column,
                             const std::string_view previous) {
            auto columnIt = std::ranges::find(columns, std::string{column});
            const auto previousIt = std::ranges::find(columns, std::string{previous});
            if (columnIt == columns.end() || previousIt == columns.end() ||
                std::next(previousIt) == columnIt) {
                return;
            }
            std::string value = std::move(*columnIt);
            columns.erase(columnIt);
            const auto refreshedPrevious = std::ranges::find(columns, std::string{previous});
            columns.insert(std::next(refreshedPrevious), std::move(value));
        }

        void migrateSchema12VisibleColumns(ports::UserPreferencesSnapshot& snapshot) {
            if (snapshot.schemaVersion >= 12) {
                return;
            }
            removeVisibleColumn(snapshot.visibleColumns, "data_cadastro");
            moveColumnAfter(snapshot.visibleColumns, "semana_cadastro", "descricao_ssa");
            moveColumnAfter(snapshot.visibleColumns, "solicitante", "semana_cadastro");
            moveColumnAfter(snapshot.visibleColumns, "derivada_de", "solicitante");
        }

        // The default widths before 0.9.114 of the columns whose default changed then (owner
        // 2026-12-18: "valores padrao absurdos sem cuidado e sem correlacao com o tamanho de
        // caracter dos dados"; the new ones are in presentation/SsaColumnDisplayCatalog.cpp). The
        // file keeps a width for every column, so a saved width equal to its old default is read as
        // "never set" and the column takes the new default. Known limit: a width set by hand to
        // exactly that old value also goes back to the new default.
        constexpr std::array<std::pair<std::string_view, int>, 69> kDefaultWidthsBefore0114{{
            {"anomalia", 130},
            {"arquivo_origem", 180},
            {"ate", 120},
            {"ate_1", 120},
            {"ate_2", 120},
            {"atividade_especial", 170},
            {"concluido", 130},
            {"data_arquivo_origem", 160},
            {"data_cadastro", 100},
            {"data_inicio_programada", 160},
            {"data_inicio_reprogramada", 170},
            {"data_limite", 130},
            {"data_planilha", 130},
            {"data_programacao", 160},
            {"data_reprogramacao", 170},
            {"desativacao_da_localizacao", 180},
            {"descricao_localizacao", 220},
            {"desde", 120},
            {"desde_1", 120},
            {"desde_2", 120},
            {"destino", 150},
            {"equipamento", 150},
            {"equipamento_instalado", 170},
            {"equipamento_retirado", 170},
            {"execucao_parcial", 140},
            {"execucao_simples", 130},
            {"executado", 130},
            {"grau_prioridade_emissao", 140},
            {"grau_prioridade_planejamento", 140},
            {"instalacao_estimada", 180},
            {"justificativa", 260},
            {"num_reprobaciones", 130},
            {"num_reprogramacoes", 140},
            {"numero_desvios", 120},
            {"numero_ssa_relacionada_1", 130},
            {"numero_ssa_relacionada_2", 130},
            {"numero_ssa_relacionada_3", 130},
            {"origem", 150},
            {"parciais", 150},
            {"prazo_limite", 140},
            {"registros_espera", 140},
            {"relacao", 160},
            {"servico_origem", 150},
            {"setor_emissor_relacionado_1", 160},
            {"setor_emissor_relacionado_2", 160},
            {"setor_executor_relacionado_1", 160},
            {"setor_executor_relacionado_2", 160},
            {"sistema_origem", 150},
            {"situacao_da_parcial", 160},
            {"situacao_de_desvio", 160},
            {"situacao_espera", 150},
            {"situacao_relacionada_1", 160},
            {"situacao_relacionada_2", 160},
            {"situacao_reprogramacao", 170},
            {"sn_extra", 130},
            {"sn_instalado", 140},
            {"sn_retirado", 140},
            {"status_execucao_prazo", 150},
            {"tempo_disponivel", 150},
            {"tempo_excedido", 150},
            {"tempo_total", 130},
            {"total_de_reprogramacoes", 140},
            {"total_horas_programadas", 160},
            {"total_tempo_tex_executada", 150},
            {"total_tempo_tex_planejado", 150},
            {"total_tempo_tpe_executada", 150},
            {"total_tempo_tpe_planejado", 150},
            {"total_tempo_tpo_executada", 150},
            {"total_tempo_tpo_planejado", 150},
        }};

        bool isDefaultWidthBefore0114(const std::string& key, const int width) {
            return std::ranges::find(kDefaultWidthsBefore0114,
                                     std::pair<std::string_view, int>{key, width}) !=
                   kDefaultWidthsBefore0114.end();
        }

        std::map<std::string, int> readColumnWidths(const QJsonObject& root) {
            std::map<std::string, int> widths;
            const QJsonObject columnWidths = root.value("column_widths").toObject();
            for (auto iterator = columnWidths.begin(); iterator != columnWidths.end(); ++iterator) {
                const auto key = iterator.key().toStdString();
                if (key == "valores_originais" || !domain::ColumnCatalog::contains(key) ||
                    isDefaultWidthBefore0114(key, iterator.value().toInt(0))) {
                    continue;
                }
                // QJsonValue has no toInt(bool* ok); skip non-numeric widths instead of
                // silently coercing them to 0.
                const auto value = iterator.value();
                // P114: a hand-edited -1 or 99999 would hide the column or break scrolling;
                // it is dropped and the column keeps its default width. Saved widths below
                // the settings minimum (the defaults use 60) stay as they are.
                if (const int width = value.toInt(0);
                    value.isDouble() && width > 0 && width <= ports::kMaxColumnWidth) {
                    widths[key] = width;
                }
            }
            return widths;
        }

        void populateSortPreferences(const QJsonObject& root,
                                     ports::UserPreferencesSnapshot& snapshot) {
            const auto defaultSortColumnKey = snapshot.sortColumnKey;
            snapshot.sortColumnKey = root.value("sort_column_key")
                                         .toString(QString::fromStdString(defaultSortColumnKey))
                                         .toStdString();
            if (snapshot.sortColumnKey == "valores_originais" ||
                !domain::ColumnCatalog::contains(snapshot.sortColumnKey)) {
                snapshot.sortColumnKey = defaultSortColumnKey;
            }
            snapshot.sortAscending = root.value("sort_ascending").toBool(snapshot.sortAscending);
        }

        // A missing key or a value that is not a list reads as empty; other entries are skipped.
        std::vector<std::string> readKeyList(const QJsonObject& root, const QLatin1StringView key) {
            std::vector<std::string> keys;
            for (const auto& value : root.value(key).toArray()) {
                if (value.isString()) {
                    keys.push_back(value.toString().toStdString());
                }
            }
            return keys;
        }

        // A file without the key, or with a value that is not a list, keeps the default order.
        std::vector<std::string> readDetailsFieldOrder(const QJsonObject& root) {
            auto keys = readKeyList(root, QLatin1StringView{"details_field_order"});
            if (matchesVisibleColumns(keys, kLegacyDefaultDetailsFieldOrder)) {
                keys.clear();
            }
            return domain::ColumnCatalog::normalizedDetailsFieldKeys(std::move(keys));
        }

        QJsonArray visibleColumnsToJson(const std::vector<std::string>& columns) {
            QJsonArray visibleColumns;
            for (const std::string& key : columns) {
                visibleColumns.append(QString::fromStdString(key));
            }
            return visibleColumns;
        }

        // Owner 2026-12-09 (P181 (3)): an order equal to the default is written as [], so a later
        // change of the default order reaches a user who never reordered.
        QJsonArray filterOrderToJson(const std::vector<std::string>& order,
                                     const std::ranges::input_range auto& defaultOrder) {
            return std::ranges::equal(order, defaultOrder) ? QJsonArray{}
                                                           : visibleColumnsToJson(order);
        }

        QJsonObject columnWidthsToJson(const std::map<std::string, int>& widths) {
            QJsonObject columnWidths;
            for (const auto& [key, width] : widths) {
                columnWidths.insert(QString::fromStdString(key), width);
            }
            return columnWidths;
        }

        std::vector<ports::SavedFilterSnapshot> readSavedFilters(const QJsonObject& root) {
            std::vector<ports::SavedFilterSnapshot> filters;
            const QJsonArray savedFilters = root.value("saved_filters").toArray();
            if (savedFilters.size() > static_cast<qsizetype>(ports::kMaxSavedFilterCount)) {
                throw std::runtime_error("too many saved filters");
            }
            filters.reserve(static_cast<std::size_t>(savedFilters.size()));
            for (const auto& value : savedFilters) {
                if (!value.isObject()) {
                    continue;
                }
                const auto object = value.toObject();
                const auto jsonName = object.value("name").toString().trimmed();
                if (jsonName.isEmpty()) {
                    continue;
                }
                if (jsonName.size() > static_cast<qsizetype>(ports::kMaxSavedFilterNameLength)) {
                    throw std::runtime_error("saved filter name too long");
                }
                ports::SavedFilterSnapshot saved;
                saved.name = jsonName.toStdString();
                saved.filters = FilterPreferencesJsonCodec{}.filtersFromObject(
                    object.value("filters").toObject(), saved.filters);
                filters.push_back(std::move(saved));
            }
            std::ranges::sort(filters, [](const auto& lhs, const auto& rhs) {
                return QString::fromStdString(lhs.name).localeAwareCompare(
                           QString::fromStdString(rhs.name)) < 0;
            });
            return filters;
        }

        QJsonArray savedFiltersToJson(const std::vector<ports::SavedFilterSnapshot>& filters) {
            if (filters.size() > ports::kMaxSavedFilterCount) {
                throw std::runtime_error("too many saved filters");
            }
            QJsonArray savedFilters;
            for (const auto& filter : filters) {
                if (filter.name.empty()) {
                    continue;
                }
                const auto name = QString::fromStdString(filter.name);
                if (name.size() > static_cast<qsizetype>(ports::kMaxSavedFilterNameLength)) {
                    throw std::runtime_error("saved filter name too long");
                }
                QJsonObject item;
                QJsonObject filterObject;
                item.insert("name", name);
                FilterPreferencesJsonCodec{}.writeFilters(filterObject, filter.filters);
                item.insert("filters", filterObject);
                savedFilters.append(item);
            }
            return savedFilters;
        }

        // Owner 2026-12-09: the themes of the user, by name. A theme whose name or base is not
        // accepted is left out, and so is a color that is not "#rrggbb" of a palette key: the
        // program keeps its own themes. An object by name, so two windows merge by theme.
        // Owner 2026-12-13 ("nao verifica nao valida deixa dar merda e depois apaga"): a theme
        // left out, whole or in part, is named in the ignored keys, so the user is told; the
        // store keeps it in the file (JsonUserPreferencesStore::load). A theme saved by the
        // program can still be left out after an update: a new theme of the program with its
        // name, a base or a palette key taken out, or two windows merging past 50 themes.
        // The name reaches the startup notice and the log (PR #18 review): a control character
        // shows as '?' and a name over the limit is cut, so a hand-edited file breaks neither.
        std::string ignoredThemeKey(QString name) {
            const auto limit = static_cast<qsizetype>(ports::kMaxUserThemeNameLength);
            const bool cut = name.size() > limit;
            name.truncate(limit);
            for (auto& character : name) {
                if (character.category() == QChar::Other_Control) {
                    character = u'?';
                }
            }
            return "user_themes." + (cut ? name + QStringLiteral("...") : name).toStdString();
        }

        std::map<std::string, ports::UserThemeSnapshot>
        readUserThemes(const QJsonObject& root, std::vector<std::string>& ignoredKeys) {
            std::map<std::string, ports::UserThemeSnapshot> themes;
            const auto saved = root.value("user_themes").toObject();
            for (auto entry = saved.begin(); entry != saved.end(); ++entry) {
                const auto name = entry.key().toStdString();
                const auto object = entry->toObject();
                ports::UserThemeSnapshot theme;
                theme.base = object.value("base").toString().toStdString();
                if (themes.size() >= ports::kMaxUserThemes || !entry->isObject() ||
                    !ports::isUserThemeNameValid(name) ||
                    !ports::isUserThemeBaseValid(theme.base)) {
                    ignoredKeys.push_back(ignoredThemeKey(entry.key()));
                    continue;
                }
                bool partly = object.contains("colors") && !object.value("colors").isObject();
                const auto colors = object.value("colors").toObject();
                for (auto color = colors.begin(); color != colors.end(); ++color) {
                    const auto key = color.key().toStdString();
                    const auto value = color->toString().toStdString();
                    if (ports::isThemeColorKey(key) && ports::isHexColor(value)) {
                        theme.colors.emplace(key, value);
                    } else {
                        partly = true;
                    }
                }
                if (partly) {
                    ignoredKeys.push_back(ignoredThemeKey(entry.key()));
                }
                themes.emplace(name, std::move(theme));
            }
            return themes;
        }

        QJsonObject
        userThemesToJson(const std::map<std::string, ports::UserThemeSnapshot>& themes) {
            QJsonObject object;
            for (const auto& [name, theme] : themes) {
                QJsonObject colors;
                for (const auto& [key, value] : theme.colors) {
                    colors.insert(QString::fromStdString(key), QString::fromStdString(value));
                }
                object.insert(
                    QString::fromStdString(name),
                    QJsonObject{{"base", QString::fromStdString(theme.base)}, {"colors", colors}});
            }
            return object;
        }

        ports::SamRefreshPreferencesSnapshot readSamRefreshPreferences(const QJsonObject& root) {
            ports::SamRefreshPreferencesSnapshot preferences;
            const auto object = root.value("sam_refresh").toObject();
            preferences.scrapReportRoot =
                object.value("scrap_report_root").toString().toStdString();
            preferences.caFile = object.value("ca_file").toString().toStdString();
            preferences.baseUrl = object.value("base_url")
                                      .toString(QString::fromStdString(preferences.baseUrl))
                                      .toStdString();
            preferences.executorSectors = object.value("executor_sectors").toString().toStdString();
            preferences.scope = object.value("scope")
                                    .toString(QString::fromStdString(preferences.scope))
                                    .toStdString();
            preferences.intervalMinutes = ports::clampSamRefreshIntervalMinutes(
                object.value("interval_minutes").toInt(preferences.intervalMinutes));
            preferences.enabled = object.value("enabled").toBool(false);
            preferences.autoRefreshEnabled = object.value("auto_refresh_enabled").toBool(false);
            return preferences;
        }

        ports::ImportExecutionPreferencesSnapshot
        readImportExecutionPreferences(const QJsonObject& root) {
            ports::ImportExecutionPreferencesSnapshot preferences;
            const auto object = root.value("import_execution").toObject();
            const auto rowsPerChunkValue = object.value("rows_per_chunk");
            const auto rowsPerChunk = rowsPerChunkValue.toInt();
            if (rowsPerChunkValue.isDouble() && rowsPerChunk >= 1 &&
                rowsPerChunk <= ports::ImportExecutionPreferencesSnapshot::kMaxRowsPerChunk) {
                preferences.rowsPerChunk = rowsPerChunk;
            }
            const auto sqliteBusyWaitValue = object.value("sqlite_busy_wait_ms");
            const auto sqliteBusyWaitMs = sqliteBusyWaitValue.toInt();
            if (sqliteBusyWaitValue.isDouble() && sqliteBusyWaitMs >= 0 &&
                sqliteBusyWaitMs <=
                    ports::ImportExecutionPreferencesSnapshot::kMaxSqliteBusyWaitMs &&
                sqliteBusyWaitMs %
                        ports::ImportExecutionPreferencesSnapshot::kSqliteBusyRetryGranularityMs ==
                    0) {
                preferences.sqliteBusyWaitMs = sqliteBusyWaitMs;
            }
            return preferences;
        }

        QJsonObject
        samRefreshPreferencesToJson(const ports::SamRefreshPreferencesSnapshot& preferences) {
            return {{"scrap_report_root", QString::fromStdString(preferences.scrapReportRoot)},
                    {"ca_file", QString::fromStdString(preferences.caFile)},
                    {"base_url", QString::fromStdString(preferences.baseUrl)},
                    {"executor_sectors", QString::fromStdString(preferences.executorSectors)},
                    {"scope", QString::fromStdString(preferences.scope)},
                    {"interval_minutes",
                     ports::clampSamRefreshIntervalMinutes(preferences.intervalMinutes)},
                    {"enabled", preferences.enabled},
                    {"auto_refresh_enabled", preferences.autoRefreshEnabled}};
        }

        QJsonObject importExecutionPreferencesToJson(
            const ports::ImportExecutionPreferencesSnapshot& preferences) {
            const auto rowsPerChunk =
                std::clamp(preferences.rowsPerChunk, 1,
                           ports::ImportExecutionPreferencesSnapshot::kMaxRowsPerChunk);
            const auto busyWaitLimit =
                ports::ImportExecutionPreferencesSnapshot::kMaxSqliteBusyWaitMs;
            const auto busyWait =
                std::clamp(preferences.sqliteBusyWaitMs, 0, busyWaitLimit) /
                ports::ImportExecutionPreferencesSnapshot::kSqliteBusyRetryGranularityMs *
                ports::ImportExecutionPreferencesSnapshot::kSqliteBusyRetryGranularityMs;
            return {{"rows_per_chunk", rowsPerChunk}, {"sqlite_busy_wait_ms", busyWait}};
        }

        QString jsonKey(const std::string_view key) {
            return QString::fromLatin1(key.data(), static_cast<qsizetype>(key.size()));
        }

        void writeWindowPreferences(QJsonObject& root,
                                    const ports::UserPreferencesSnapshot& snapshot) {
            root.insert("schema_version", ports::kCurrentUserPreferencesSchemaVersion);
            root.insert("page_size", domain::clampPageSize(snapshot.pageSize));
            root.insert("theme", QString::fromStdString(snapshot.theme));
            root.insert("density", QString::fromStdString(snapshot.density));
            root.insert("font_size", QString::fromStdString(snapshot.fontSize));
            root.insert("main_layout", QString::fromStdString(snapshot.mainLayout));
            root.insert("details_visible", snapshot.detailsVisible);
            root.insert("details_relations_shown", snapshot.detailsRelationsShown);
            root.insert("details_relations_below", snapshot.detailsRelationsBelow);
            root.insert("details_compact_fields", snapshot.detailsCompactFields);
            root.insert("details_panel_width",
                        ports::clampDetailsPanelWidth(snapshot.detailsPanelWidth));
            root.insert("details_panel_width_percent",
                        ports::clampDetailsPanelWidthPercent(snapshot.detailsPanelWidthPercent));
            root.insert("details_compact_columns",
                        ports::normalizedDetailsCompactColumns(snapshot.detailsCompactColumns));
            root.insert("bottom_pane_height",
                        ports::clampBottomPaneHeight(snapshot.bottomPaneHeight));
            root.insert("filters_visible", snapshot.filtersVisible);
            root.insert("sam_page_mode", QString::fromStdString(snapshot.samPageMode));
            root.insert("sam_zoom_percent", ports::clampSamZoomPercent(snapshot.samZoomPercent));
            root.insert("sam_column_percent",
                        ports::clampSamColumnPercent(snapshot.samColumnPercent));
            QJsonObject analytics;
            for (const auto& option : ports::kAnalyticsOptions) {
                const auto value = snapshot.analyticsOptions.find(std::string{option.key});
                analytics.insert(jsonKey(option.key),
                                 value == snapshot.analyticsOptions.end()
                                     ? option.defaultValue
                                     : ports::analyticsOptionValue(option, value->second));
            }
            root.insert("analytics_options", analytics);
            root.insert(
                "advanced_filter_hidden_cards",
                visibleColumnsToJson(domain::ColumnCatalog::normalizedHiddenAdvancedFilterCards(
                    snapshot.advancedFilterHiddenCards)));
            root.insert("column_filter_hidden_columns",
                        visibleColumnsToJson(domain::ColumnCatalog::normalizedHiddenColumnFilters(
                            snapshot.columnFilterHiddenColumns)));
            root.insert("advanced_filter_card_order",
                        filterOrderToJson(domain::ColumnCatalog::normalizedAdvancedFilterCardOrder(
                                              snapshot.advancedFilterCardOrder),
                                          domain::ColumnCatalog::advancedFilterCardKeys()));
            root.insert("column_filter_order",
                        filterOrderToJson(domain::ColumnCatalog::normalizedColumnFilterOrder(
                                              snapshot.columnFilterOrder),
                                          domain::ColumnCatalog::orderedFilterColumnKeys()));
        }

        void writeColumnPreferences(QJsonObject& root,
                                    const ports::UserPreferencesSnapshot& snapshot) {
            root.insert("sort_column_key", QString::fromStdString(snapshot.sortColumnKey));
            root.insert("sort_ascending", snapshot.sortAscending);
            root.insert("visible_columns", visibleColumnsToJson(snapshot.visibleColumns));
            root.insert("column_widths", columnWidthsToJson(snapshot.columnWidths));
            root.insert("details_field_order",
                        visibleColumnsToJson(domain::ColumnCatalog::normalizedDetailsFieldKeys(
                            snapshot.detailsFieldOrder)));
            root.insert("details_compact_field_order",
                        visibleColumnsToJson(domain::ColumnCatalog::normalizedDetailsFieldKeys(
                            snapshot.detailsCompactFieldOrder)));
            root.insert("details_hidden_fields",
                        visibleColumnsToJson(domain::ColumnCatalog::normalizedHiddenDetailsFields(
                            snapshot.detailsHiddenFields)));
            root.insert("details_compact_hidden_fields",
                        visibleColumnsToJson(domain::ColumnCatalog::normalizedHiddenDetailsFields(
                            snapshot.detailsCompactHiddenFields)));
            root.insert("saved_filters", savedFiltersToJson(snapshot.savedFilters));
            root.insert("user_themes", userThemesToJson(snapshot.userThemes));
        }

        // Every key of a snapshot, without the option sections saved apart.
        QJsonObject preferencesToJson(const ports::UserPreferencesSnapshot& snapshot) {
            QJsonObject root;
            writeWindowPreferences(root, snapshot);
            writeColumnPreferences(root, snapshot);
            root.insert("sam_refresh", samRefreshPreferencesToJson(snapshot.samRefresh));
            root.insert("import_execution",
                        importExecutionPreferencesToJson(snapshot.importExecution));
            FilterPreferencesJsonCodec{}.writeFilters(root, snapshot.filters);
            return root;
        }

        // The keys of one section found in a document; a key the document lacks stays out.
        QJsonObject sectionToJson(const QJsonObject& root,
                                  const ports::PreferenceSection& section) {
            QJsonObject object;
            for (const auto key : section.keys) {
                if (const auto name = jsonKey(key); root.contains(name)) {
                    object.insert(name, root.value(name));
                }
            }
            return object;
        }

        // Owner 2026-12-03 (A32): each section saved as "meu padrao" reads like the same keys at
        // the top of the file. A section that is not an object is left out (the type check names
        // it), and so is a key that does not belong to its section.
        std::map<std::string, std::shared_ptr<const ports::UserPreferencesSnapshot>>
        readUserDefaults(const QJsonObject& root) {
            std::map<std::string, std::shared_ptr<const ports::UserPreferencesSnapshot>> sections;
            const auto saved = root.value("user_defaults").toObject();
            for (const auto& section : ports::kPreferenceSections) {
                const auto value = saved.value(jsonKey(section.name));
                if (!value.isObject()) {
                    continue;
                }
                auto keys = sectionToJson(value.toObject(), section);
                keys.insert("schema_version", ports::kCurrentUserPreferencesSchemaVersion);
                sections.emplace(
                    std::string{section.name},
                    std::make_shared<const ports::UserPreferencesSnapshot>(
                        UserPreferencesJsonCodec::snapshotFromDocument(QJsonDocument(keys))));
            }
            return sections;
        }

        // P114 (owner 2026-11-25): a value of another type than the one written for the defaults
        // fell back to the default; name it instead of hiding it. Null in the defaults means the
        // key takes more than one shape and is not checked. agy audit 2026-11-30, item 15 (AI
        // reviewer), fixed by Claude under the owner's go-ahead of 2026-11-30: the entries of an
        // object key are checked too ("sam_refresh.interval_minutes"), and a fraction where a
        // number is expected ("page_size": 12.5) also fell back to the default.
        void appendWrongTypeKeys(const QJsonObject& expected, const QJsonObject& actual,
                                 const QString& prefix, std::vector<std::string>& keys) {
            for (auto value = actual.begin(); value != actual.end(); ++value) {
                const auto wanted = expected.value(value.key());
                const QString name = prefix + value.key();
                if (wanted.isObject() && value->isObject()) {
                    appendWrongTypeKeys(wanted.toObject(), value->toObject(), name + u'.', keys);
                } else if (!wanted.isUndefined() && !wanted.isNull() &&
                           (wanted.type() != value->type() ||
                            // shortcut: every number this version writes is an integer; check
                            // the key here when a preference with fractions is added.
                            (value->isDouble() &&
                             std::trunc(value->toDouble()) != value->toDouble()))) {
                    keys.push_back(name.toStdString());
                }
            }
        }

    } // namespace

    ports::UserPreferencesSnapshot
    UserPreferencesJsonCodec::snapshotFromDocument(const QJsonDocument& document) {
        if (!document.isObject()) {
            throw std::runtime_error("invalid preferences json");
        }

        ports::UserPreferencesSnapshot snapshot;
        const QJsonObject root = document.object();

        snapshot.schemaVersion = json_persistence::schemaVersion(
            root, ports::kCurrentUserPreferencesSchemaVersion, "preferences file");
        snapshot.pageSize = domain::clampPageSize(root.value("page_size").toInt(snapshot.pageSize));
        snapshot.theme =
            root.value("theme").toString(QString::fromStdString(snapshot.theme)).toStdString();
        snapshot.density =
            root.value("density").toString(QString::fromStdString(snapshot.density)).toStdString();
        // A missing, unknown or wrong-typed font size or main layout reads as the default.
        if (const auto fontSize = root.value("font_size").toString().toStdString();
            ports::isFontSizeValid(fontSize)) {
            snapshot.fontSize = fontSize;
        }
        if (const auto layout = root.value("main_layout").toString().toStdString();
            ports::isMainLayoutValid(layout)) {
            snapshot.mainLayout = layout;
        }
        snapshot.detailsVisible = root.value("details_visible").toBool(snapshot.detailsVisible);
        snapshot.detailsRelationsShown =
            root.value("details_relations_shown").toBool(snapshot.detailsRelationsShown);
        snapshot.detailsRelationsBelow =
            root.value("details_relations_below").toBool(snapshot.detailsRelationsBelow);
        snapshot.detailsCompactFields =
            root.value("details_compact_fields").toBool(snapshot.detailsCompactFields);
        snapshot.detailsPanelWidth = ports::clampDetailsPanelWidth(
            root.value("details_panel_width").toInt(snapshot.detailsPanelWidth));
        snapshot.detailsPanelWidthPercent = ports::clampDetailsPanelWidthPercent(
            root.value("details_panel_width_percent").toInt(snapshot.detailsPanelWidthPercent));
        snapshot.detailsCompactColumns = ports::normalizedDetailsCompactColumns(
            root.value("details_compact_columns").toInt(snapshot.detailsCompactColumns));
        snapshot.bottomPaneHeight = ports::clampBottomPaneHeight(
            root.value("bottom_pane_height").toInt(snapshot.bottomPaneHeight));
        snapshot.filtersVisible = root.value("filters_visible").toBool(snapshot.filtersVisible);
        // A missing, unknown or wrong-typed page mode of the SAM browser reads as the default.
        if (const auto mode = root.value("sam_page_mode").toString().toStdString();
            ports::isSamPageModeValid(mode)) {
            snapshot.samPageMode = mode;
        }
        snapshot.samZoomPercent = ports::clampSamZoomPercent(
            root.value("sam_zoom_percent").toInt(snapshot.samZoomPercent));
        // Owner 2026-12-10: a share of the window. The width in px of before ("sam_column_width")
        // has no share to map to, so it is not read (the file keeps it as written).
        snapshot.samColumnPercent = ports::clampSamColumnPercent(
            root.value("sam_column_percent").toInt(snapshot.samColumnPercent));
        // A missing, wrong-typed or out-of-range Analises choice reads as its default; the type
        // check below names a wrong-typed one.
        const auto analytics = root.value("analytics_options").toObject();
        for (const auto& option : ports::kAnalyticsOptions) {
            snapshot.analyticsOptions[std::string{option.key}] = ports::analyticsOptionValue(
                option, analytics.value(jsonKey(option.key)).toInt(option.defaultValue));
        }
        populateSortPreferences(root, snapshot);
        snapshot.filters = FilterPreferencesJsonCodec{}.filtersFromObject(root, snapshot.filters);
        snapshot.visibleColumns = readVisibleColumns(
            root, domain::ColumnCatalog::defaultVisibleKeys(), snapshot.schemaVersion);
        migrateDerivedCountColumn(snapshot);
        migrateDefaultQuickSector(snapshot);
        snapshot.columnWidths = readColumnWidths(root);
        snapshot.detailsFieldOrder = readDetailsFieldOrder(root);
        snapshot.detailsCompactFieldOrder = domain::ColumnCatalog::normalizedDetailsFieldKeys(
            readKeyList(root, QLatin1StringView{"details_compact_field_order"}));
        snapshot.detailsHiddenFields = domain::ColumnCatalog::normalizedHiddenDetailsFields(
            readKeyList(root, QLatin1StringView{"details_hidden_fields"}));
        snapshot.detailsCompactHiddenFields = domain::ColumnCatalog::normalizedHiddenDetailsFields(
            readKeyList(root, QLatin1StringView{"details_compact_hidden_fields"}));
        snapshot.userDefaults = readUserDefaults(root);
        snapshot.advancedFilterHiddenCards =
            domain::ColumnCatalog::normalizedHiddenAdvancedFilterCards(
                readKeyList(root, QLatin1StringView{"advanced_filter_hidden_cards"}));
        snapshot.columnFilterHiddenColumns = domain::ColumnCatalog::normalizedHiddenColumnFilters(
            readKeyList(root, QLatin1StringView{"column_filter_hidden_columns"}));
        snapshot.advancedFilterCardOrder = domain::ColumnCatalog::normalizedAdvancedFilterCardOrder(
            readKeyList(root, QLatin1StringView{"advanced_filter_card_order"}));
        snapshot.columnFilterOrder = domain::ColumnCatalog::normalizedColumnFilterOrder(
            readKeyList(root, QLatin1StringView{"column_filter_order"}));
        snapshot.savedFilters = readSavedFilters(root);
        snapshot.userThemes = readUserThemes(root, snapshot.ignoredKeys);
        snapshot.samRefresh = readSamRefreshPreferences(root);
        snapshot.importExecution = readImportExecutionPreferences(root);
        migrateDefaultColumnWidths(snapshot);
        migrateSchema6ColumnWidths(snapshot);
        migrateSchema7ColumnWidths(snapshot);
        migrateSchema8DerivationWidth(snapshot);
        migrateSchema9DefaultColumns(snapshot);
        migrateSchema10CompactColumns(snapshot);
        migrateSchema11DefaultColumns(snapshot);
        migrateSchema11DerivationWidth(snapshot);
        migrateSchema12VisibleColumns(snapshot);
        snapshot.schemaVersion = ports::kCurrentUserPreferencesSchemaVersion;
        auto expected = documentFromSnapshot(ports::UserPreferencesSnapshot{}).object();
        // user_defaults has the shape of factory_defaults; factory_defaults is never read, so a
        // value changed there is not checked.
        expected.insert("user_defaults", expected.take("factory_defaults"));
        appendWrongTypeKeys(expected, root, QString{}, snapshot.ignoredKeys);
        return snapshot;
    }

    QJsonDocument
    UserPreferencesJsonCodec::documentFromSnapshot(const ports::UserPreferencesSnapshot& snapshot) {
        auto root = preferencesToJson(snapshot);
        // Owner 2026-12-03 (A32): the code defaults of each section, for reference only; and the
        // sections the user saved as his default, only when there is one.
        const auto defaults = preferencesToJson(ports::defaultUserPreferences());
        QJsonObject factoryDefaults;
        QJsonObject userDefaults;
        for (const auto& section : ports::kPreferenceSections) {
            factoryDefaults.insert(jsonKey(section.name), sectionToJson(defaults, section));
            if (const auto values = snapshot.userDefaults.find(std::string{section.name});
                values != snapshot.userDefaults.end()) {
                userDefaults.insert(jsonKey(section.name),
                                    sectionToJson(preferencesToJson(*values->second), section));
            }
        }
        root.insert("factory_defaults", factoryDefaults);
        if (!userDefaults.isEmpty()) {
            root.insert("user_defaults", userDefaults);
        }
        return QJsonDocument(root);
    }

} // namespace ssa::infra::preferences
