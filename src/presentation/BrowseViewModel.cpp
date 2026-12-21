// Implementation of BrowseViewModel: sub-model wiring, table headers and detached details windows.
#include "presentation/BrowseViewModel.h"

#include "domain/ColumnCatalog.h"
#include "presentation/SsaColumnDisplayCatalog.h"

#include <QVariantMap>

#include <algorithm>
#include <utility>

namespace ssa::presentation {

    BrowseViewModel::BrowseViewModel(std::shared_ptr<ports::ISsaBrowsePort> browsePort,
                                     std::shared_ptr<ports::IExecutadasReportPort> reportPort,
                                     QObject* parent,
                                     std::shared_ptr<ports::ISsaBrowsePort> detailsPort)
        : QObject(parent), search_(this), filters_(browsePort, std::move(reportPort), this),
          details_(detailsPort ? detailsPort : browsePort, this), status_(this),
          tableModel_(std::string{domain::kSsaNumberColumnKey}, this),
          orchestrator_(browsePort, search_, filters_, details_, status_, tableModel_, this),
          detailsPort_(detailsPort ? std::move(detailsPort) : std::move(browsePort)) {
        connect(&orchestrator_, &BrowseOrchestrator::pageChanged, this, [this] {
            invalidateTableHeaders();
            emit pageChanged();
        });
        connect(&orchestrator_, &BrowseOrchestrator::sortChanged, this, [this] {
            invalidateTableHeaders();
            emit sortChanged();
            emit tableHeadersChanged();
        });
        connect(&orchestrator_, &BrowseOrchestrator::currentRowChanged, this,
                &BrowseViewModel::currentRowChanged);
        // P144: the panel reports every keystroke of its editors, but the headers change only
        // with a column filter, and each notification rebuilds every header cell with its menu.
        connect(&filters_, &FilterPanelViewModel::changed, this, [this] {
            const auto lastRead = cachedTableHeaders_;
            invalidateTableHeaders();
            if (tableHeaders() != lastRead) {
                emit tableHeadersChanged();
            }
        });
        connect(&tableModel_, &SsaTableModel::columnsChanged, this, [this] {
            invalidateTableHeaders();
            emit tableHeadersChanged();
        });
        connect(&orchestrator_, &BrowseOrchestrator::preferencesSaveRequested, this,
                &BrowseViewModel::preferencesSaveRequested);
        connect(&orchestrator_, &BrowseOrchestrator::filterHistoryChanged, this,
                &BrowseViewModel::filterHistoryChanged);
        connect(&filters_, &FilterPanelViewModel::backgroundActivityChanged, this,
                &BrowseViewModel::backgroundActivityChanged);
        connect(&details_, &DetailsViewModel::relationStatusChanged, this,
                &BrowseViewModel::backgroundActivityChanged);
        connect(&details_, &DetailsViewModel::activeOperationsChanged, this,
                &BrowseViewModel::backgroundActivityChanged);
        connect(&orchestrator_, &BrowseOrchestrator::activeOperationsChanged, this,
                &BrowseViewModel::backgroundActivityChanged);
        // The macro report counts what the grid shows (search included), as the export does.
        auto& macroReport = filters_.macroReport();
        macroReport.setShownRequestSource([this] { return orchestrator_.displayedRequest(); });
        connect(&orchestrator_, &BrowseOrchestrator::pageChanged, &macroReport,
                &AdvancedMacroFilterViewModel::checkReportFreshness);
    }

    SearchViewModel* BrowseViewModel::search() {
        return &search_;
    }

    const std::optional<ports::UserPreferencesSnapshot>& BrowseViewModel::publishedState() const {
        return orchestrator_.publishedState();
    }

    FilterPanelViewModel* BrowseViewModel::filters() {
        return &filters_;
    }

    DetailsViewModel* BrowseViewModel::details() {
        return &details_;
    }

    StatusViewModel* BrowseViewModel::status() {
        return &status_;
    }

    SsaTableModel* BrowseViewModel::tableModel() {
        return &tableModel_;
    }

    int BrowseViewModel::pageNumber() const {
        return orchestrator_.pageNumber();
    }

    int BrowseViewModel::pageCount() const {
        return orchestrator_.pageCount();
    }

    qlonglong BrowseViewModel::totalRows() const {
        return orchestrator_.totalRows();
    }

    qlonglong BrowseViewModel::totalRowsAll() const {
        return orchestrator_.totalRowsAll();
    }

    int BrowseViewModel::pageSize() const {
        return orchestrator_.pageSize();
    }

    void BrowseViewModel::setPageSize(const int value) {
        orchestrator_.setPageSize(value);
    }

    QString BrowseViewModel::sortColumnKey() const {
        return orchestrator_.sortColumnKey();
    }

    bool BrowseViewModel::sortAscending() const {
        return orchestrator_.sortAscending();
    }

    QVariantList BrowseViewModel::sortColumnChoices() {
        const SsaColumnDisplayCatalog catalog;
        QVariantList choices;
        for (const auto& column : catalog.all()) {
            choices.push_back(QVariantMap{
                {QStringLiteral("key"), QString::fromStdString(column.key)},
                {QStringLiteral("label"), QString::fromStdString(catalog.wholeLabel(column.key))}});
        }
        return choices;
    }

    void BrowseViewModel::setSort(const QString& columnKey, const bool ascending) {
        orchestrator_.setSort(columnKey, ascending);
    }

    int BrowseViewModel::currentRow() const {
        return orchestrator_.currentRow();
    }

    bool BrowseViewModel::canSelectNextRow() const {
        const int row = orchestrator_.currentRow();
        if (row < 0) {
            return false;
        }
        if (row < tableModel_.rowCount() - 1) {
            return true;
        }
        return orchestrator_.hasMorePages();
    }

    bool BrowseViewModel::canSelectPreviousRow() const {
        const int row = orchestrator_.currentRow();
        if (row > 0) {
            return true;
        }
        if (row < 0) {
            return false;
        }
        return orchestrator_.hasPreviousPages();
    }

    bool BrowseViewModel::canUndoFilters() const {
        return orchestrator_.canUndoFilters();
    }

    int BrowseViewModel::filterUndoDepth() const {
        return orchestrator_.filterUndoDepth();
    }

    QString BrowseViewModel::filterHistoryText() const {
        return orchestrator_.filterHistoryText();
    }

    QVariantList BrowseViewModel::tableHeaders() const {
        if (!tableHeadersDirty_) {
            return cachedTableHeaders_;
        }
        rebuildTableHeaders();
        return cachedTableHeaders_;
    }

    void BrowseViewModel::rebuildTableHeaders() const {
        const auto columns = tableModel_.tableColumns();
        const auto widths = tableModel_.columnWidths();
        QVariantList headers;
        headers.reserve(columns.size());
        const auto currentSortColumn = sortColumnKey();
        const auto isSortAscending = sortAscending();
        static const auto ssaNumberKey = QString::fromUtf8(domain::kSsaNumberColumnKey.data(),
                                                           domain::kSsaNumberColumnKey.size());

        for (qsizetype index = 0; index < columns.size(); ++index) {
            QVariantMap header = columns[index].toMap();
            const auto key = header.value("key").toString();
            header.insert("filtered", filters_.hasFilterForColumn(key));
            header.insert("sorted", key == currentSortColumn);
            header.insert("sortAscending", isSortAscending);
            header.insert("opensSam", key == ssaNumberKey);
            header.insert("width", index < widths.size() ? widths[index].toInt() : 0);
            headers.push_back(header);
        }
        cachedTableHeaders_.swap(headers);
        tableHeadersDirty_ = false;
    }

    // The list stays: it is the one last read, which the filter notification compares with.
    void BrowseViewModel::invalidateTableHeaders() const {
        tableHeadersDirty_ = true;
    }

    domain::SsaPageRequest BrowseViewModel::displayedRequest() const {
        return orchestrator_.displayedRequest();
    }

    const std::vector<std::string>& BrowseViewModel::visibleColumns() const {
        return orchestrator_.visibleColumns();
    }

    const std::map<std::string, int>& BrowseViewModel::columnWidths() const {
        return orchestrator_.columnWidths();
    }

    void BrowseViewModel::setFilterPanelFocusColumn(const QString& key) {
        filters_.requestColumnFocus(key);
    }

    DetailsViewModel* BrowseViewModel::createDetailsWindowModel(const QString& ssaNumber,
                                                                QObject* parent) {
        auto* model = new DetailsViewModel(detailsPort_, parent);
        trackDetachedDetails(model);
        if (!ssaNumber.trimmed().isEmpty()) {
            model->requestLoadBySsaNumber(ssaNumber);
        }
        return model;
    }

    void BrowseViewModel::trackDetachedDetails(DetailsViewModel* model) {
        detachedDetails_.emplace_back(model);
        connect(model, &DetailsViewModel::activeOperationsChanged, this,
                &BrowseViewModel::backgroundActivityChanged);
        connect(model, &QObject::destroyed, this, [this, model] {
            std::erase_if(detachedDetails_, [model](const auto& details) {
                return details.isNull() || details.data() == model;
            });
            emit backgroundActivityChanged();
        });
    }

    // P73(e): a detached details window outlives the tab it came from; its owner becomes this
    // view model, so cancel-all, the activity indicator and shutdown still see its queries.
    void BrowseViewModel::adoptDetachedDetailsFrom(BrowseViewModel& other) {
        auto adopted = std::move(other.detachedDetails_);
        other.detachedDetails_.clear();
        for (const auto& window : adopted) {
            if (window) {
                disconnect(window.data(), nullptr, &other, nullptr);
                trackDetachedDetails(window.data());
            }
        }
        emit backgroundActivityChanged();
    }

    void BrowseViewModel::applyPreferences(const ports::UserPreferencesSnapshot& snapshot) {
        orchestrator_.applyPreferences(snapshot);
    }

    void BrowseViewModel::setFilterPreferences(const ports::UserPreferencesSnapshot& snapshot) {
        orchestrator_.setFilterPreferences(snapshot);
    }

    void BrowseViewModel::writePreferences(ports::UserPreferencesSnapshot& snapshot) const {
        orchestrator_.writePreferences(snapshot);
    }

    void BrowseViewModel::applyColumnSettings(std::vector<std::string> shownColumns,
                                              std::map<std::string, int> widths) {
        orchestrator_.applyColumnSettings(std::move(shownColumns), std::move(widths));
    }

    void BrowseViewModel::invalidateDataSource() {
        orchestrator_.invalidateTotalRowsAll();
        filters_.invalidateDataSourceOptions();
    }

    bool BrowseViewModel::backgroundWorkRunning() const {
        const bool detachedActive = std::ranges::any_of(detachedDetails_, [](const auto& details) {
            return details && details->hasActiveOperations();
        });
        return orchestrator_.hasActiveOperations() || filters_.backgroundWorkRunning() ||
               details_.hasActiveOperations() || detachedActive;
    }

    void BrowseViewModel::cancelBackgroundWork() {
        orchestrator_.cancelCurrentRequest();
        filters_.cancelBackgroundWork();
        details_.cancel();
        for (const auto& window : detachedDetails_) {
            if (window) {
                window->cancel();
            }
        }
    }

    void BrowseViewModel::load() {
        orchestrator_.load();
    }

    void BrowseViewModel::reload() {
        invalidateDataSource();
        // Before the load: whatever page it brings, also one published at once, sees it.
        emit reloadRequested();
        // External changes may shrink the page count, so start over like the import refresh.
        orchestrator_.loadFirstPage();
    }

    void BrowseViewModel::apply() {
        orchestrator_.apply();
    }

    void BrowseViewModel::clearSearchAndResetPage() {
        orchestrator_.clearSearchAndResetPage();
    }

    void BrowseViewModel::undoFilters() {
        orchestrator_.undoFilters();
    }

    void BrowseViewModel::undoFilterLevels(const int levels) {
        orchestrator_.undoFilterLevels(levels);
    }

    void BrowseViewModel::nextPage() {
        orchestrator_.nextPage();
    }

    void BrowseViewModel::previousPage() {
        orchestrator_.previousPage();
    }

    void BrowseViewModel::selectRow(const int row) {
        orchestrator_.selectRow(row);
    }

    void BrowseViewModel::selectNextRow() {
        orchestrator_.selectNextRow();
    }

    void BrowseViewModel::selectPreviousRow() {
        orchestrator_.selectPreviousRow();
    }

    void BrowseViewModel::sortByColumn(const int column) {
        orchestrator_.sortByColumn(column);
    }

    void BrowseViewModel::resetSort() {
        orchestrator_.resetSort();
    }

} // namespace ssa::presentation
