// Port for loading and saving user preferences, with the snapshot structs it carries (filters,
// saved filters, SAM refresh, import execution). Schema: docs/contracts/preferences-schema.md.
#pragma once

#include "domain/SsaTypes.h"
#include "ports/UserPreferenceDefaults.h"

#include <cstddef>
#include <filesystem>
#include <map>
#include <optional>
#include <stop_token>
#include <string>
#include <vector>

namespace ssa::ports {

    inline constexpr int kCurrentUserPreferencesSchemaVersion = 14;
    inline constexpr std::size_t kMaxSavedFilterCount = 200;
    inline constexpr std::size_t kMaxSavedFilterNameLength = 128;
    inline constexpr std::size_t kMaxFilterExpressionLength = 4096;

    struct FilterPreferencesSnapshot {
        std::string searchText;
        std::string quickSector{"IEE3"};
        std::map<std::string, std::string> columnFilters;
        std::map<std::string, std::string> advancedTextFilters;
        std::string advancedWeekColumnKey{"semana_programada"};
        std::string advancedYear;
        std::string advancedWeek;
        std::string issueYear;
        std::string executionYear;
        std::string reprogrammingMode{"eq"};
        std::string reprogrammingValues;
        std::string issueWeekStart;
        std::string issueWeekEnd;
        std::string executionWeekStart;
        std::string executionWeekEnd;
        std::string derivationMode{"all"};
        bool excludeScaSesSte{domain::kDefaultExcludeScaSesSte};
        bool onlyReprogrammed{false};

        bool operator==(const FilterPreferencesSnapshot&) const = default;
    };

    struct SavedFilterSnapshot {
        std::string name;
        FilterPreferencesSnapshot filters;
    };

    struct SamRefreshPreferencesSnapshot {
        std::string scrapReportRoot;
        std::string caFile;
        std::string baseUrl{"https://apps.itaipu.gov.br/SAM_SMA_API/rest/SSA_API"};
        std::string executorSectors;
        std::string scope{"consulta"};
        int intervalMinutes{30'000};
        bool enabled{false};
        bool autoRefreshEnabled{false};

        bool operator==(const SamRefreshPreferencesSnapshot&) const = default;
    };

    struct ImportExecutionPreferencesSnapshot {
        static constexpr int kDefaultRowsPerChunk = 1'000;
        static constexpr int kMaxRowsPerChunk = 1'000;
        static constexpr int kDefaultSqliteBusyWaitMs = 3'000;
        static constexpr int kMaxSqliteBusyWaitMs = 3'000;
        static constexpr int kSqliteBusyRetryGranularityMs = 5;

        int rowsPerChunk{kDefaultRowsPerChunk};
        int sqliteBusyWaitMs{kDefaultSqliteBusyWaitMs};

        bool operator==(const ImportExecutionPreferencesSnapshot&) const = default;
    };

    struct UserPreferencesSnapshot {
        std::vector<std::string> visibleColumns;
        std::map<std::string, int> columnWidths;
        std::vector<SavedFilterSnapshot> savedFilters;
        // Order of the SSA details fields (panel and window); empty means the default order.
        std::vector<std::string> detailsFieldOrder;
        // Advanced filter cards the user chose not to show; empty shows every card.
        std::vector<std::string> advancedFilterHiddenCards;
        std::string theme{"ssa-dark"};
        std::string density{"compact"};
        std::string sortColumnKey{"numero_ssa"};
        FilterPreferencesSnapshot filters;
        SamRefreshPreferencesSnapshot samRefresh;
        ImportExecutionPreferencesSnapshot importExecution;
        int schemaVersion{kCurrentUserPreferencesSchemaVersion};
        int pageSize{domain::kDefaultPageSize};
        int detailsPanelWidth{ports::kDefaultDetailsPanelWidth};
        // Share of the window for the details panel; 0 keeps detailsPanelWidth (optional key).
        int detailsPanelWidthPercent{0};
        // Owner 2026-12-03: height of the bottom pane (details and filters) left by a drag; 0
        // follows the window (optional key).
        int bottomPaneHeight{0};
        bool detailsVisible{true};
        // Owner 2026-12-03: "Mostrar filtros" in the Exibir menu (optional key).
        bool filtersVisible{true};
        // Owner 2026-12-01 (lot E): the relations diagram of the details panel starts shown (it
        // can be collapsed for the session), above or below the tabs; "Campos" compact grid.
        bool detailsRelationsShown{true};
        bool detailsRelationsBelow{false};
        bool detailsCompactFields{false};
        bool sortAscending{false};
        // P114 (owner 2026-11-25): keys of the loaded file whose value had another type than the
        // one this version writes; their default was used. Never saved.
        std::vector<std::string> ignoredKeys;
    };

    // An unreadable preferences file moved out of the way (P114, owner decision 2026-11-10).
    struct SetAsidePreferencesFile {
        std::filesystem::path original;
        std::filesystem::path keptAs;
    };

    class IUserPreferencesStore {
      public:
        virtual ~IUserPreferencesStore() = default;

        [[nodiscard]] virtual UserPreferencesSnapshot
        load(std::stop_token stopToken = {}) const = 0;
        virtual void save(const UserPreferencesSnapshot& snapshot,
                          std::stop_token stopToken = {}) const = 0;
        // Moves a file that load() rejected aside, so the defaults saved later never overwrite
        // it. Throws when the move fails; nullopt when there is no file to move or the file
        // belongs to a newer version (it is kept and the caller keeps the failure).
        [[nodiscard]] virtual std::optional<SetAsidePreferencesFile> setAsideUnreadable() const {
            return std::nullopt;
        }
    };

} // namespace ssa::ports
