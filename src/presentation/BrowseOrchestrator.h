// BrowseOrchestrator: wires search, filter panel, table, details and status of one browse view.
// Owns the query state, runs page requests through its coordinators and keeps the filter undo
// history.
#pragma once

#include "domain/SsaTypes.h"
#include "ports/ISsaBrowsePort.h"
#include "ports/IUserPreferencesStore.h"
#include "presentation/BrowseInputCoordinator.h"
#include "presentation/BrowseQueryState.h"
#include "presentation/BrowseRequestCoordinator.h"
#include "presentation/BrowseSelectionCoordinator.h"
#include "presentation/DetailsViewModel.h"
#include "presentation/FilterPanelViewModel.h"
#include "presentation/SearchViewModel.h"
#include "presentation/SsaTableModel.h"
#include "presentation/StatusViewModel.h"

#include <QObject>

#include <deque>
#include <map>
#include <memory>
#include <optional>
#include <vector>

namespace ssa::presentation {

    class BrowseOrchestrator final : public QObject {
        Q_OBJECT

      public:
        BrowseOrchestrator(std::shared_ptr<ports::ISsaBrowsePort> browsePort,
                           SearchViewModel& search, FilterPanelViewModel& filters,
                           DetailsViewModel& details, StatusViewModel& status,
                           SsaTableModel& tableModel, QObject* parent = nullptr);

        [[nodiscard]] int pageNumber() const;
        [[nodiscard]] int pageCount() const;
        [[nodiscard]] qlonglong totalRows() const;
        [[nodiscard]] qlonglong totalRowsAll() const;
        [[nodiscard]] int pageSize() const;
        void setPageSize(int value);
        [[nodiscard]] QString sortColumnKey() const;
        [[nodiscard]] bool sortAscending() const;
        [[nodiscard]] int currentRow() const;
        [[nodiscard]] bool hasMorePages() const;
        [[nodiscard]] bool hasPreviousPages() const;
        [[nodiscard]] bool canUndoFilters() const;
        [[nodiscard]] int filterUndoDepth() const;
        [[nodiscard]] QString filterHistoryText() const;
        [[nodiscard]] domain::SsaPageRequest displayedRequest() const;
        [[nodiscard]] const std::optional<ports::UserPreferencesSnapshot>& publishedState() const;
        [[nodiscard]] const std::vector<std::string>& visibleColumns() const;
        [[nodiscard]] const std::map<std::string, int>& columnWidths() const;

        void applyPreferences(const ports::UserPreferencesSnapshot& snapshot);
        void setFilterPreferences(const ports::UserPreferencesSnapshot& snapshot);
        void writePreferences(ports::UserPreferencesSnapshot& snapshot) const;
        void applyColumnSettings(std::vector<std::string> shownColumns,
                                 std::map<std::string, int> widths);
        void invalidateTotalRowsAll();
        [[nodiscard]] bool hasActiveOperations() const;

      signals:
        void pageChanged();
        void sortChanged();
        void currentRowChanged(int row);
        void preferencesSaveRequested();
        void filterHistoryChanged();
        void activeOperationsChanged();

      public slots:
        void load();
        void loadFirstPage();
        void apply();
        void clearSearchAndResetPage();
        void undoFilters();
        void undoFilterLevels(int levels);
        void nextPage();
        void previousPage();
        void selectRow(int row);
        void selectNextRow();
        void selectPreviousRow();
        void sortByColumn(int column);
        void setSort(const QString& columnKey, bool ascending);
        void resetSort();
        void cancelCurrentRequest();

      private:
        [[nodiscard]] ports::FilterPreferencesSnapshot currentFilters() const;

        SearchViewModel& search_;
        FilterPanelViewModel& filters_;
        StatusViewModel& status_;
        SsaTableModel& tableModel_;
        BrowseQueryState queryState_;
        BrowseInputCoordinator inputCoordinator_;
        BrowseSelectionCoordinator selectionCoordinator_;
        BrowseRequestCoordinator requestCoordinator_;
        std::optional<ports::FilterPreferencesSnapshot> appliedFilters_;
        std::deque<ports::FilterPreferencesSnapshot> filterHistory_;
    };

} // namespace ssa::presentation
