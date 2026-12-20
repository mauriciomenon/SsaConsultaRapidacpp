// BrowseViewModel: root view model of one search view (the live one or a frozen tab). Gives QML
// the search, filters, details, status and table model, plus paging, sort, row selection and
// filter undo.
#pragma once

#include "domain/SsaTypes.h"
#include "ports/IExecutadasReportPort.h"
#include "ports/ISsaBrowsePort.h"
#include "ports/IUserPreferencesStore.h"
#include "presentation/BrowseOrchestrator.h"
#include "presentation/DetailsViewModel.h"
#include "presentation/FilterPanelViewModel.h"
#include "presentation/SearchViewModel.h"
#include "presentation/SsaTableModel.h"
#include "presentation/StatusViewModel.h"

#include <QObject>
#include <QPointer>
#include <QVariantList>

#include <map>
#include <memory>
#include <vector>

namespace ssa::presentation {

    class BrowseViewModel final : public QObject {
        Q_OBJECT
        Q_PROPERTY(SearchViewModel* search READ search CONSTANT)
        Q_PROPERTY(FilterPanelViewModel* filters READ filters CONSTANT)
        Q_PROPERTY(DetailsViewModel* details READ details CONSTANT)
        Q_PROPERTY(StatusViewModel* status READ status CONSTANT)
        Q_PROPERTY(SsaTableModel* tableModel READ tableModel CONSTANT)
        Q_PROPERTY(int pageNumber READ pageNumber NOTIFY pageChanged)
        Q_PROPERTY(int pageCount READ pageCount NOTIFY pageChanged)
        Q_PROPERTY(qlonglong totalRows READ totalRows NOTIFY pageChanged)
        Q_PROPERTY(qlonglong totalRowsAll READ totalRowsAll NOTIFY pageChanged)
        Q_PROPERTY(int pageSize READ pageSize WRITE setPageSize NOTIFY pageChanged)
        Q_PROPERTY(QString sortColumnKey READ sortColumnKey NOTIFY sortChanged)
        Q_PROPERTY(bool sortAscending READ sortAscending NOTIFY sortChanged)
        // Owner 2026-12-20 (P157 (9)): the columns "Ordenar por" of Preferencias > Tabela offers,
        // {key, label} with the whole name, in the order of the column list.
        Q_PROPERTY(QVariantList sortColumnChoices READ sortColumnChoices CONSTANT)
        Q_PROPERTY(int currentRow READ currentRow NOTIFY currentRowChanged)
        Q_PROPERTY(bool canSelectNextRow READ canSelectNextRow NOTIFY currentRowChanged)
        Q_PROPERTY(bool canSelectPreviousRow READ canSelectPreviousRow NOTIFY currentRowChanged)
        Q_PROPERTY(bool canUndoFilters READ canUndoFilters NOTIFY filterHistoryChanged)
        Q_PROPERTY(int filterUndoDepth READ filterUndoDepth NOTIFY filterHistoryChanged)
        Q_PROPERTY(QVariantList tableHeaders READ tableHeaders NOTIFY tableHeadersChanged)

      public:
        explicit BrowseViewModel(std::shared_ptr<ports::ISsaBrowsePort> browsePort,
                                 std::shared_ptr<ports::IExecutadasReportPort> reportPort = nullptr,
                                 QObject* parent = nullptr,
                                 std::shared_ptr<ports::ISsaBrowsePort> detailsPort = nullptr);

        [[nodiscard]] SearchViewModel* search();
        [[nodiscard]] FilterPanelViewModel* filters();
        [[nodiscard]] DetailsViewModel* details();
        [[nodiscard]] StatusViewModel* status();
        [[nodiscard]] SsaTableModel* tableModel();
        [[nodiscard]] int pageNumber() const;
        [[nodiscard]] int pageCount() const;
        [[nodiscard]] qlonglong totalRows() const;
        [[nodiscard]] qlonglong totalRowsAll() const;
        [[nodiscard]] int pageSize() const;
        void setPageSize(int value);
        [[nodiscard]] QString sortColumnKey() const;
        [[nodiscard]] bool sortAscending() const;
        [[nodiscard]] int currentRow() const;
        [[nodiscard]] bool canSelectNextRow() const;
        [[nodiscard]] bool canSelectPreviousRow() const;
        [[nodiscard]] bool canUndoFilters() const;
        [[nodiscard]] int filterUndoDepth() const;
        Q_INVOKABLE QString filterHistoryText() const;
        [[nodiscard]] QVariantList tableHeaders() const;
        [[nodiscard]] domain::SsaPageRequest displayedRequest() const;
        [[nodiscard]] const std::optional<ports::UserPreferencesSnapshot>& publishedState() const;
        [[nodiscard]] const std::vector<std::string>& visibleColumns() const;
        [[nodiscard]] const std::map<std::string, int>& columnWidths() const;
        Q_INVOKABLE void setFilterPanelFocusColumn(const QString& key);
        [[nodiscard]] static QVariantList sortColumnChoices();
        // Preferencias > Tabela: the column and the direction at once (the header click steps
        // through them); an unknown key changes nothing.
        Q_INVOKABLE void setSort(const QString& columnKey, bool ascending);
        Q_INVOKABLE ssa::presentation::DetailsViewModel*
        createDetailsWindowModel(const QString& ssaNumber, QObject* parent);

        void applyPreferences(const ports::UserPreferencesSnapshot& snapshot);
        void setFilterPreferences(const ports::UserPreferencesSnapshot& snapshot);
        void writePreferences(ports::UserPreferencesSnapshot& snapshot) const;
        void applyColumnSettings(std::vector<std::string> shownColumns,
                                 std::map<std::string, int> widths);
        // Drops the cached pages, grand total and filter options read from the database.
        void invalidateDataSource();
        [[nodiscard]] bool backgroundWorkRunning() const;
        void cancelBackgroundWork();
        // Takes over the detached details windows of a tab that is closing (P73e).
        void adoptDetachedDetailsFrom(BrowseViewModel& other);

      signals:
        void pageChanged();
        void sortChanged();
        void currentRowChanged(int row);
        void tableHeadersChanged();
        void preferencesSaveRequested();
        void filterHistoryChanged();
        void backgroundActivityChanged();
        // "Carregar dados" asked for the data again (reload()).
        void reloadRequested();

      public slots:
        void load();
        // "Carregar dados": reads the database again instead of serving cached pages.
        void reload();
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
        void resetSort();

      private:
        void trackDetachedDetails(DetailsViewModel* model);
        void invalidateTableHeaders() const;
        void rebuildTableHeaders() const;

        SearchViewModel search_;
        FilterPanelViewModel filters_;
        DetailsViewModel details_;
        StatusViewModel status_;
        SsaTableModel tableModel_;
        BrowseOrchestrator orchestrator_;
        mutable QVariantList cachedTableHeaders_;
        mutable bool tableHeadersDirty_{true};
        std::shared_ptr<ports::ISsaBrowsePort> detailsPort_;
        std::vector<QPointer<DetailsViewModel>> detachedDetails_;
    };

} // namespace ssa::presentation
