// BrowseQueryState: page, page size, sort, totals, visible columns and column widths of a browse
// view; builds the SsaPageRequest sent to the browse port.
#pragma once

#include "domain/SsaTypes.h"
#include "ports/IUserPreferencesStore.h"

#include <QString>

#include <map>
#include <string>
#include <vector>

namespace ssa::presentation {

    class BrowseQueryState final {
      public:
        [[nodiscard]] int pageNumber() const;
        [[nodiscard]] int pageCount() const;
        [[nodiscard]] qlonglong totalRows() const;
        [[nodiscard]] qlonglong totalRowsAll() const;
        [[nodiscard]] int pageSize() const;
        [[nodiscard]] QString sortColumnKey() const;
        [[nodiscard]] bool sortAscending() const;
        [[nodiscard]] const std::vector<std::string>& visibleColumns() const;
        [[nodiscard]] const std::map<std::string, int>& columnWidths() const;

        void setPageSize(int value);
        void resetPage();
        bool nextPage();
        bool previousPage();
        void applyPageResult(const domain::SsaPageResult& result,
                             const std::size_t totalRowsAllValue);
        // A canceled or failed query leaves the table on the displayed page: page, page size
        // and sort go back to that request, so the pager and the header describe what is shown.
        void restorePosition(const domain::SsaPageRequest& displayed);
        void sortByColumnKey(const std::string& columnKey);
        // Preferencias > Tabela: the column and the direction at once; false (nothing changes)
        // for a key outside the catalog or the sort already shown.
        [[nodiscard]] bool setSort(const std::string& columnKey, bool ascending);
        void resetSort();
        void applyColumnSettings(std::vector<std::string> visibleColumnsValue,
                                 std::map<std::string, int> columnWidthsValue);
        void applyPreferences(const ports::UserPreferencesSnapshot& snapshot);
        void writePreferences(ports::UserPreferencesSnapshot& snapshot) const;

        [[nodiscard]] domain::SsaPageRequest
        buildRequest(std::string searchText, std::map<std::string, std::string> columnFilters,
                     std::string quickSector, bool excludeScaSesSte,
                     domain::AdvancedFilterSpec advancedFilters) const;

      private:
        std::vector<std::string> visibleColumns_;
        std::map<std::string, int> columnWidths_;
        domain::SortSpec sort_;
        std::size_t pageIndex_{0};
        std::size_t pageSize_{domain::kDefaultPageSize};
        std::size_t totalRows_{0};
        std::size_t totalRowsAll_{0};
    };

} // namespace ssa::presentation
