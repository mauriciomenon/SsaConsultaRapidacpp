// Implementation of BrowseRequestCoordinator: request building and page query result handling.
#include "presentation/BrowseRequestCoordinator.h"

#include <QObject>

namespace ssa::presentation {

    BrowseRequestCoordinator::BrowseRequestCoordinator(
        std::shared_ptr<ports::ISsaBrowsePort> browsePort, BrowseQueryState& queryState,
        SearchViewModel& search, FilterPanelViewModel& filters, StatusViewModel& status,
        SsaTableModel& tableModel, QObject* parent)
        : QObject(parent), queryState_(queryState), search_(search), filters_(filters),
          tableModel_(tableModel), pageLifecycle_(queryState_, tableModel_, status, this),
          pageQueries_(std::move(browsePort), this) {
        connect(&pageQueries_, &PageQueryCoordinator::activeOperationsChanged, this,
                &BrowseRequestCoordinator::activeOperationsChanged);
        connect(&pageQueries_, &PageQueryCoordinator::started, this, [this] {
            queryState_.writePreferences(pendingState_);
            pendingState_.filters.searchText = search_.text().toStdString();
            filters_.writePreferences(pendingState_);
            pageLifecycle_.markRequestStarted();
        });
        connect(&pageQueries_, &PageQueryCoordinator::stateChanged, this,
                [this](const PageQueryCoordinator::State state) {
                    if (state == PageQueryCoordinator::State::Canceling) {
                        pageLifecycle_.markRequestCanceling();
                    }
                });
        connect(&pageQueries_, &PageQueryCoordinator::succeeded, this,
                [this](PageQueryResult result, const domain::SsaPageRequest& request) {
                    displayedRequest_ = request;
                    publishedState_ = pendingState_;
                    pageLifecycle_.markRequestSucceeded(std::move(result), request);
                    emit pageChanged();
                });
        connect(&pageQueries_, &PageQueryCoordinator::canceled, this, [this] {
            restoreDisplayedPosition();
            pageLifecycle_.markRequestCanceled();
            emit pageChanged();
        });
        connect(&pageQueries_, &PageQueryCoordinator::replaced, this,
                [this] { pageLifecycle_.markRequestReplaced(); });
        connect(&pageQueries_, &PageQueryCoordinator::failed, this, [this](const QString& message) {
            restoreDisplayedPosition();
            pageLifecycle_.markRequestFailed(message);
            emit pageChanged();
        });
    }

    void BrowseRequestCoordinator::restoreDisplayedPosition() {
        if (!displayedRequest_) {
            return;
        }
        const bool sortMoved =
            queryState_.sortColumnKey().toStdString() != displayedRequest_->sort.columnKey ||
            queryState_.sortAscending() != displayedRequest_->sort.ascending;
        queryState_.restorePosition(*displayedRequest_);
        if (sortMoved) {
            emit sortChanged();
        }
    }

    domain::SsaPageRequest BrowseRequestCoordinator::displayedRequest() const {
        return displayedRequest_.has_value() ? *displayedRequest_ : buildRequest();
    }

    void BrowseRequestCoordinator::loadCurrentRequest() {
        runRequest(buildRequest());
    }

    void BrowseRequestCoordinator::cancelCurrentRequest() {
        pageQueries_.cancel();
    }

    void BrowseRequestCoordinator::invalidateTotalRowsAll() {
        pageQueries_.invalidateTotalRowsAll();
    }

    bool BrowseRequestCoordinator::hasActiveOperations() const {
        return pageQueries_.hasActiveOperations();
    }

    domain::SsaPageRequest BrowseRequestCoordinator::buildRequest() const {
        return queryState_.buildRequest(search_.text().toStdString(), filters_.columnFilters(),
                                        filters_.quickSector().trimmed().toStdString(),
                                        filters_.excludeScaSesSte(), filters_.advancedFilters());
    }

    void BrowseRequestCoordinator::runRequest(const domain::SsaPageRequest& request) {
        pageQueries_.run(request);
    }

    const std::optional<ports::UserPreferencesSnapshot>&
    BrowseRequestCoordinator::publishedState() const {
        return publishedState_;
    }

} // namespace ssa::presentation
