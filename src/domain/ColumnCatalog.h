// ColumnCatalog: the SSA column contract of the domain - keys, types, default visible and details
// fields, filter and week columns and the situation codes. Schema: docs/contracts/sqlite-schema.md.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace ssa::domain {

    enum class ColumnType : std::uint8_t {
        Text,
        Integer,
        DateText,     // stored as ISO, shown as dd/MM/yyyy
        DateTimeText, // stored as ISO, shown as stored (keeps the time, as the Python app)
    };

    [[nodiscard]] constexpr bool storesIsoDate(const ColumnType type) noexcept {
        return type == ColumnType::DateText || type == ColumnType::DateTimeText;
    }

    struct ColumnDef {
        std::string key;
        ColumnType type = ColumnType::Text;
        bool generalSearch = false;
    };

    // SAM situation code and its meaning (Manual G05), as the Python app shows them.
    struct StatusCode {
        std::string_view code;
        std::string_view description;
    };

    class ColumnCatalog final {
      public:
        [[nodiscard]] static constexpr std::string_view schemaTableName() noexcept {
            return "ssa_table";
        }
        // user_version stamped by C++ builds before the schema shared with Python (which uses 0).
        [[nodiscard]] static constexpr int legacySchemaVersion() noexcept {
            return 1;
        }
        [[nodiscard]] static std::vector<ColumnDef> schemaColumns();
        [[nodiscard]] static std::span<const std::string_view> requiredSchemaColumns();
        [[nodiscard]] static std::span<const ColumnDef> all();
        [[nodiscard]] static std::vector<ColumnDef> storageColumns();
        [[nodiscard]] static std::vector<std::string> defaultVisibleKeys();
        [[nodiscard]] static std::vector<std::string>
        visibleKeysOrDefault(std::vector<std::string> keys);
        // Details panel and details window: the fields with a defined position, in display
        // order. A field outside this list is shown after them, in record order.
        [[nodiscard]] static std::vector<std::string> defaultDetailsFieldKeys();
        // A saved details field order: unknown and repeated keys are dropped and the default
        // fields missing from it are appended in default order.
        [[nodiscard]] static std::vector<std::string>
        normalizedDetailsFieldKeys(std::vector<std::string> keys);
        [[nodiscard]] static std::vector<std::string> generalSearchKeys();
        [[nodiscard]] static const std::vector<std::string>& orderedFilterColumnKeys();
        [[nodiscard]] static std::span<const std::string_view> advancedFilterKeys();
        // Cards of the advanced filter panel in display order: one per advancedFilterKeys()
        // column, then macro, reprogramming, week_emission, week_execution and derivation.
        [[nodiscard]] static std::span<const std::string_view> advancedFilterCardKeys();
        // A saved list of hidden advanced filter cards: unknown and repeated keys are dropped
        // and the result follows the card order.
        [[nodiscard]] static std::vector<std::string>
        normalizedHiddenAdvancedFilterCards(const std::vector<std::string>& keys);
        // The same for the lines of the per-column filters, in orderedFilterColumnKeys() order.
        [[nodiscard]] static std::vector<std::string>
        normalizedHiddenColumnFilters(const std::vector<std::string>& keys);
        // Owner 2026-12-09 (P181 (3)): a saved order of the advanced filter cards. Its known cards
        // come first, once each, in the saved order; the cards missing from it follow in
        // advancedFilterCardKeys() order. An empty list gives that default order.
        [[nodiscard]] static std::vector<std::string>
        normalizedAdvancedFilterCardOrder(const std::vector<std::string>& keys);
        // The same for the lines of the per-column filters, over orderedFilterColumnKeys().
        [[nodiscard]] static std::vector<std::string>
        normalizedColumnFilterOrder(const std::vector<std::string>& keys);
        // The same for the details fields the user chose not to show (every column but the row
        // id), in catalog order.
        [[nodiscard]] static std::vector<std::string>
        normalizedHiddenDetailsFields(const std::vector<std::string>& keys);
        [[nodiscard]] static std::string defaultFilterColumnKey();
        [[nodiscard]] static std::string_view statusColumnKey();
        [[nodiscard]] static std::string_view executorColumnKey();
        [[nodiscard]] static std::string_view derivationColumnKey();
        [[nodiscard]] static std::string_view derivedCountColumnKey();
        [[nodiscard]] static std::span<const StatusCode> statusShortcutCodes();
        // Empty for a code outside the catalog.
        [[nodiscard]] static std::string_view statusDescription(std::string_view code);
        [[nodiscard]] static std::string_view downloadableStatusFilterExpression();
        [[nodiscard]] static std::span<const std::string_view> excludedStatusCodes();
        [[nodiscard]] static std::span<const std::string_view> closedStatusCodes();
        [[nodiscard]] static bool containsExcludedStatusCode(std::string_view filterExpression);
        [[nodiscard]] static std::span<const std::string_view> weekColumnKeys();
        [[nodiscard]] static std::string_view defaultAdvancedWeekColumnKey();
        [[nodiscard]] static std::string_view issueWeekColumnKey();
        [[nodiscard]] static std::string_view executionWeekColumnKey();
        [[nodiscard]] static std::span<const std::string_view> reprogrammingColumnKeys();
        [[nodiscard]] static std::string_view primaryReprogrammingColumnKey();
        [[nodiscard]] static bool isQuickSectorFilterColumn(std::string_view key);
        [[nodiscard]] static bool isStatusExclusionFilterColumn(std::string_view key);
        [[nodiscard]] static bool isReprogrammingColumn(std::string_view key);
        // A column read from the row or its relations and never stored: the derived count and the
        // pending action (P195). Outside the table schema, the import and the field ranks.
        [[nodiscard]] static bool isComputedColumn(std::string_view key);
        // A Text column of durations kept as the SAM text; sorted by their minutes (SQL function
        // ssa_duration_minutes, registered by every SqliteConnection).
        [[nodiscard]] static bool isDurationTextColumn(std::string_view key);
        // A Text column whose values are numbers kept as the SAM text; sorted by value.
        [[nodiscard]] static bool isNumericTextColumn(std::string_view key);
        [[nodiscard]] static bool isDerivedCountColumn(std::string_view key);
        [[nodiscard]] static bool isCanonicalStorageKey(std::string_view key);
        // Storage-only metadata the import writer adds to ssa_table (slice 4: who owns each
        // field). Not a catalog column: never validated, shown, filtered or mapped from a sheet,
        // but it may be named in the writer's own SQL.
        [[nodiscard]] static bool isFieldRanksColumn(std::string_view key);
        [[nodiscard]] static const ColumnDef* find(std::string_view key);
        [[nodiscard]] static bool contains(std::string_view key);
    };

} // namespace ssa::domain
