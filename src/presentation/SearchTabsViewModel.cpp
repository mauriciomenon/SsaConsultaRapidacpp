// Implementation of SearchTabsViewModel: async capture, tab list and active tab selection.
#include "presentation/SearchTabsViewModel.h"

#include "presentation/AsyncOperationErrorLog.h"
#include "presentation/BackgroundTask.h"

#include <QDateTime>
#include <QVariantMap>
#include <QtConcurrentRun>

#include <utility>

namespace ssa::presentation {

    SearchTabsViewModel::FrozenTab::FrozenTab(ports::FrozenSearchSnapshot snapshot,
                                              const ports::UserPreferencesSnapshot& state)
        : browse(std::move(snapshot.browsePort), nullptr, nullptr, std::move(snapshot.detailsPort)),
          columnFlow(browse, columns, {}, {}), exportPort(std::move(snapshot.exportPort)),
          files(std::move(snapshot.files)) {
        browse.applyPreferences(state);
        columns.applyPreferences(browse.visibleColumns(), browse.columnWidths());
        const auto timestamp = std::chrono::duration_cast<std::chrono::milliseconds>(
                                   snapshot.capturedAt.time_since_epoch())
                                   .count();
        tooltip = QStringLiteral("Busca: %1\nFiltros: %2\nCaptura: %3\nLinhas: %4")
                      .arg(QString::fromStdString(state.filters.searchText),
                           browse.filters()->activeFilterSummary(),
                           QDateTime::fromMSecsSinceEpoch(timestamp).toString(Qt::ISODate))
                      .arg(snapshot.rowCount);
        if (snapshot.rowCount >= kLargeFrozenSearchRowCount) {
            // Appended, so the page position stays visible next to the warning.
            QObject::connect(&browse, &BrowseViewModel::pageChanged, &browse, [this] {
                const auto message = browse.status()->message();
                if (!browse.status()->loading() && !message.endsWith(kLargeFrozenSearchWarning)) {
                    browse.status()->setMessage(message + kLargeFrozenSearchWarning);
                }
            });
        }
    }

    SearchTabsViewModel::SearchTabsViewModel(BrowseViewModel& liveBrowse,
                                             ColumnSettingsModel& liveColumns,
                                             MainColumnFlowCoordinator& liveColumnFlow,
                                             std::shared_ptr<ports::IFrozenSearchPort> capturePort,
                                             QObject* parent)
        : QObject(parent), liveBrowse_(liveBrowse), liveColumns_(liveColumns),
          liveColumnFlow_(liveColumnFlow), capturePort_(std::move(capturePort)) {
        connect(&liveBrowse_, &BrowseViewModel::pageChanged, this, &SearchTabsViewModel::changed);
        connect(&watcher_, &QFutureWatcher<void>::finished, this,
                &SearchTabsViewModel::finishCapture);
    }

    SearchTabsViewModel::~SearchTabsViewModel() {
        disconnect(&watcher_, nullptr, this, nullptr);
        clear();
        watcher_.waitForFinished();
    }

    BrowseViewModel* SearchTabsViewModel::activeBrowse() const {
        return frozenActive() ? &tabs_[activeIndex_ - 1]->browse : &liveBrowse_;
    }

    ColumnSettingsModel* SearchTabsViewModel::activeColumns() const {
        return frozenActive() ? &tabs_[activeIndex_ - 1]->columns : &liveColumns_;
    }

    QObject* SearchTabsViewModel::activeColumnFlow() const {
        return frozenActive() ? &tabs_[activeIndex_ - 1]->columnFlow : &liveColumnFlow_;
    }

    std::shared_ptr<ports::IExportPort> SearchTabsViewModel::activeExportPort() const {
        return frozenActive() ? tabs_[activeIndex_ - 1]->exportPort : nullptr;
    }

    int SearchTabsViewModel::activeIndex() const {
        return activeIndex_;
    }

    bool SearchTabsViewModel::frozenActive() const {
        return activeIndex_ > 0;
    }

    QVariantList SearchTabsViewModel::entries() const {
        QVariantList result{QVariantMap{{"title", QStringLiteral("Pesquisa atual")},
                                        {"tooltip", QStringLiteral("Dados atuais do banco")}}};
        for (const auto& tab : tabs_) {
            result.push_back(QVariantMap{{"title", tab->title}, {"tooltip", tab->tooltip}});
        }
        return result;
    }

    bool SearchTabsViewModel::capturing() const {
        return capturing_;
    }

    bool SearchTabsViewModel::releasing() const {
        return releasing_ > 0;
    }

    // Owner 2026-12-04 (P148 o7): the snapshot file of a closed tab is deleted on a worker.
    void SearchTabsViewModel::releaseFiles(std::shared_ptr<const void> files) {
        if (!files) {
            return;
        }
        ++releasing_;
        emit changed();
        runInBackground(
            *this, "Frozen search release failed:",
            [files = std::move(files)]() mutable {
                files.reset();
                return true;
            },
            false,
            [this](bool) {
                --releasing_;
                emit changed();
            });
    }

    bool SearchTabsViewModel::canFreeze() const {
        return capturePort_ && !capturing_ && !frozenActive() && liveBrowse_.publishedState();
    }

    void SearchTabsViewModel::freeze() {
        if (!canFreeze()) {
            return;
        }
        const auto request = liveBrowse_.displayedRequest();
        capturedState_ = *liveBrowse_.publishedState();
        capturedState_.columnWidths = liveBrowse_.columnWidths();
        stopSource_ = std::stop_source{};
        captureState_ = std::make_shared<CaptureState>();
        capturing_ = true;
        emit changed();
        watcher_.setFuture(QtConcurrent::run(
            [port = capturePort_, state = captureState_, request, token = stopSource_.get_token()] {
                try {
                    auto result = port->capture(request, token);
                    const std::scoped_lock lock(state->mutex);
                    state->result = std::move(result);
                } catch (...) {
                    const std::scoped_lock lock(state->mutex);
                    state->error = std::current_exception();
                    logAsyncOperationError("Frozen search capture failed:", state->error);
                }
            }));
    }

    void SearchTabsViewModel::finishCapture() {
        if (!captureState_) {
            return;
        }
        auto state = std::move(captureState_);
        capturing_ = false;
        const std::scoped_lock lock(state->mutex);
        if (!stopSource_.stop_requested()) {
            if (state->result) {
                // Held here too, so a tab that fails to build drops the file on a worker as well;
                // after a success the tab holds it and this copy is not the last.
                auto files = state->result->files;
                try {
                    auto tab =
                        std::make_unique<FrozenTab>(std::move(*state->result), capturedState_);
                    tab->title = QStringLiteral("Pesquisa %1").arg(++nextNumber_);
                    connect(&tab->browse, &BrowseViewModel::backgroundActivityChanged, this,
                            &SearchTabsViewModel::changed);
                    tabs_.push_back(std::move(tab));
                    activeIndex_ = static_cast<int>(tabs_.size());
                    emit entriesChanged();
                    activeBrowse()->load();
                } catch (...) {
                    logAsyncOperationError("Frozen search publication failed:",
                                           std::current_exception());
                    liveBrowse_.status()->setError(
                        QStringLiteral("Falha ao abrir pesquisa em nova aba"));
                    releaseFiles(std::move(files));
                }
            } else {
                // A work folder that cannot be made says so (P148 o7); other failures keep the
                // text.
                liveBrowse_.status()->setError(publicErrorMessage(
                    state->error, QStringLiteral("Falha ao copiar pesquisa para nova aba")));
            }
        } else if (state->result) {
            // A capture dropped by closeAll: its file is deleted on a worker too.
            auto files = std::move(state->result->files);
            state->result.reset();
            releaseFiles(std::move(files));
        }
        emit changed();
    }

    void SearchTabsViewModel::select(const int index) {
        if (index < 0 || index > static_cast<int>(tabs_.size()) || index == activeIndex_) {
            return;
        }
        activeIndex_ = index;
        emit changed();
    }

    void SearchTabsViewModel::close(const int index) {
        if (index < 1 || index > static_cast<int>(tabs_.size())) {
            return;
        }
        // Owner 2026-11-25 (P74): closing the active tab moves to its left neighbor; closing
        // another tab keeps the active one, whose index shifts when it sat to the right.
        if (activeIndex_ >= index) {
            --activeIndex_;
        }
        auto closed = std::move(tabs_[index - 1]);
        tabs_.erase(tabs_.begin() + index - 1);
        emit entriesChanged();
        emit changed();
        // A detached details window keeps loading: it already reads the live port (P73e).
        liveBrowse_.adoptDetachedDetailsFrom(closed->browse);
        closed->browse.cancelBackgroundWork();
        auto files = std::move(closed->files);
        closed.reset();
        releaseFiles(std::move(files));
    }

    void SearchTabsViewModel::closeAll() {
        // Never waits on the GUI thread: a running capture ends in finishCapture, which drops
        // its result because stop was requested; capturing() stays true until then (P49).
        stopSource_.request_stop();
        activeIndex_ = 0;
        auto closed = std::exchange(tabs_, {});
        emit entriesChanged();
        emit changed();
        // Shutdown and a database switch cancel everything; the windows stay tracked (P73e).
        for (auto& tab : closed) {
            tab->browse.cancelBackgroundWork();
            liveBrowse_.adoptDetachedDetailsFrom(tab->browse);
            auto files = std::move(tab->files);
            tab.reset();
            releaseFiles(std::move(files));
        }
    }

    void SearchTabsViewModel::clear() {
        closeAll();
        // A database replacement must not race a capture still reading the live file.
        watcher_.waitForFinished();
        captureState_.reset();
        capturing_ = false;
        emit changed();
    }

} // namespace ssa::presentation
