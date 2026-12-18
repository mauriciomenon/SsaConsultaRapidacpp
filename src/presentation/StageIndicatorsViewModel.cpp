// Implementation of StageIndicatorsViewModel: texts of the stage cards, and the count and the list
// of one card off the GUI thread.
#include "presentation/StageIndicatorsViewModel.h"

#include "presentation/AsyncOperationErrorLog.h"

#include <QDate>
#include <QDebug>
#include <QElapsedTimer>
#include <QVariantMap>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <exception>
#include <utility>

namespace ssa::presentation {

    namespace {

        // Owner 2026-12-17 (P157): the card of a search without rows says "Sem dados", as the
        // list (was "sem dado"); never 0 (contract sam-ssa-analytics.md 6.3).
        constexpr const char* kNoRowsText = "Sem dados";

        struct StageTexts final {
            const char* family;
            const char* caption;
            const char* captionOne;
        };

        // In domain::SsaStage order. Captions of the approved drawing (owner 2026-12-03).
        constexpr std::array<StageTexts, 4> kStageTexts{{
            {"Emiss\xC3\xA3o", "pendentes de aprova\xC3\xA7\xC3\xA3o",
             "pendente de aprova\xC3\xA7\xC3\xA3o"},
            {"Planejamento", "pendentes", "pendente"},
            {"Programa\xC3\xA7\xC3\xA3o", "pendentes", "pendente"},
            {"Execu\xC3\xA7\xC3\xA3o", "pendentes", "pendente"},
        }};

        QString lateText(const domain::StageIndicator& indicator,
                         const domain::StageLateRule rule) {
            if (!indicator.value || rule == domain::StageLateRule::None) {
                return {};
            }
            const bool overdue = rule == domain::StageLateRule::Overdue;
            if (!indicator.late) {
                return overdue ? QStringLiteral("atrasadas: sem dado")
                               : QStringLiteral("em desvio: sem dado");
            }
            if (!overdue) {
                return QStringLiteral("%1 em desvio").arg(*indicator.late);
            }
            return *indicator.late == 1 ? QStringLiteral("1 atrasada")
                                        : QStringLiteral("%1 atrasadas").arg(*indicator.late);
        }

        // Owner 2026-12-17 (P196): the wait after a partial execution, in the words of the SAM
        // report R07 ("Pendentes com execucao parcial"); empty on the cards without that line.
        QString partialText(const domain::StageIndicator& indicator) {
            if (!indicator.value || !indicator.partial) {
                return {};
            }
            return QStringLiteral("%1 com execu\u00E7\u00E3o parcial").arg(*indicator.partial);
        }

        domain::SsaPageRequest filtersOf(domain::SsaPageRequest request) {
            request.pageIndex = 0;
            request.pageSize = domain::kDefaultRequestPageSize;
            request.sort = {};
            request.visibleColumns.clear();
            return request;
        }

        QVariantList ssaRows(const domain::StageSsaList& list) {
            QVariantList rows;
            rows.reserve(static_cast<qsizetype>(list.rows.size()));
            for (const auto& entry : list.rows) {
                rows.push_back(QVariantMap{
                    {QStringLiteral("number"), QString::fromStdString(entry.number)},
                    {QStringLiteral("location"), QString::fromStdString(entry.location)},
                    {QStringLiteral("description"), QString::fromStdString(entry.description)},
                    {QStringLiteral("overdue"), entry.overdue}});
            }
            return rows;
        }

        // The body of a worker: work(), or `failure` with the cause in the log. A stopped worker
        // was replaced or canceled: nothing reads its result, so its stop is not logged.
        template <typename Result, typename Work>
        Result runOrFail(const char* context, const std::stop_token& token, Result failure,
                         const Work& work) {
            try {
                return work();
            } catch (const std::exception& error) {
                if (!token.stop_requested()) {
                    qWarning() << context << error.what();
                }
            } catch (...) {
                // Any other type would be rethrown by result() on the GUI thread (owner
                // 2026-12-04, exception sweep F2).
                logAsyncOperationError(context, std::current_exception());
            }
            return failure;
        }

    } // namespace

    StageIndicatorsViewModel::StageIndicatorsViewModel(
        std::shared_ptr<const ports::IStageIndicatorPort> port, RequestSource requestSource,
        QObject* parent)
        : QObject(parent), port_(std::move(port)), requestSource_(std::move(requestSource)) {
        connect(&watcher_, &QFutureWatcher<Loaded>::finished, this, [this] {
            emit runningChanged();
            // A canceled count is no longer loading and publishes nothing.
            if (!loading_) {
                return;
            }
            auto loaded = watcher_.result();
            loading_ = false;
            // Owner 2026-12-10: the cost of each count, for its average in the log.
            if (loaded.error.isEmpty()) {
                qInfo().noquote() << "Stage indicators counted in" << loaded.elapsedMs << "ms";
            }
            error_ = std::move(loaded.error);
            indicators_ = std::move(loaded.indicators);
            emit changed();
        });
        connect(&listWatcher_, &QFutureWatcher<LoadedList>::finished, this, [this] {
            emit runningChanged();
            // A canceled list is no longer loading and publishes nothing.
            if (!ssaListLoading_) {
                return;
            }
            auto loaded = listWatcher_.result();
            ssaListLoading_ = false;
            ssaList_ = std::move(loaded.rows);
            ssaListTotal_ = loaded.total;
            ssaListError_ = std::move(loaded.error);
            emit ssaListChanged();
        });
        dayTimer_.setInterval(std::chrono::minutes{1});
        connect(&dayTimer_, &QTimer::timeout, this,
                [this] { refreshIfDayChanged(QDate::currentDate()); });
        dayTimer_.start();
    }

    StageIndicatorsViewModel::~StageIndicatorsViewModel() {
        stopSource_.request_stop();
        listStopSource_.request_stop();
        watcher_.waitForFinished();
        listWatcher_.waitForFinished();
        for (auto* replaced : replaced_) {
            replaced->waitForFinished();
        }
    }

    void StageIndicatorsViewModel::keepWaitingFor(const QFuture<void>& replaced) {
        if (replaced.isFinished()) {
            return;
        }
        auto* watcher = new QFutureWatcher<void>(this);
        replaced_.push_back(watcher);
        connect(watcher, &QFutureWatcher<void>::finished, this, [this, watcher] {
            std::erase(replaced_, watcher);
            watcher->deleteLater();
            emit runningChanged();
        });
        watcher->setFuture(replaced);
    }

    QVariantList StageIndicatorsViewModel::indicators() const {
        return indicators_;
    }

    bool StageIndicatorsViewModel::loading() const {
        return loading_;
    }

    const QString& StageIndicatorsViewModel::error() const {
        return error_;
    }

    bool StageIndicatorsViewModel::shown() const {
        return shown_;
    }

    void StageIndicatorsViewModel::setShown(const bool isShown) {
        if (shown_ == isShown) {
            return;
        }
        shown_ = isShown;
        emit shownChanged();
        if (shown_) {
            refreshIfFiltersChanged();
        } else {
            cancel();
        }
    }

    void StageIndicatorsViewModel::refresh() {
        stopSource_.request_stop();
        stopSource_ = {};
        // A list of the earlier search never publishes next to the new count (Codex review
        // 2026-12-16): stop it and drop what it showed.
        listStopSource_.request_stop();
        if (ssaListLoading_ || !ssaList_.isEmpty() || !ssaListError_.isEmpty()) {
            ssaListLoading_ = false;
            ssaList_.clear();
            ssaListTotal_ = 0;
            ssaListError_.clear();
            emit ssaListChanged();
        }
        countedDay_ = QDate::currentDate();
        if (!shown_) {
            // Counted when the cards are shown again.
            countedFilters_.reset();
            return;
        }
        auto request = requestSource_();
        countedFilters_ = filtersOf(request);
        if (!port_) {
            indicators_.clear();
            error_ = QStringLiteral("Indicadores indispon\u00EDveis");
            loading_ = false;
            emit changed();
            return;
        }
        // The cards keep the last numbers until the new ones arrive; `loading` tells them apart.
        error_.clear();
        loading_ = true;
        emit changed();
        // setFuture detaches the previous count: only this one publishes (latest wins).
        keepWaitingFor(watcher_.future());
        watcher_.setFuture(QtConcurrent::run([port = port_, request = std::move(request),
                                              observedDate =
                                                  countedDay_.toString(Qt::ISODate).toStdString(),
                                              token = stopSource_.get_token()]() -> Loaded {
            return runOrFail("StageIndicatorsViewModel::refresh", token,
                             Loaded{{}, QStringLiteral("Falha ao carregar os indicadores")}, [&] {
                                 QElapsedTimer elapsed;
                                 elapsed.start();
                                 auto rows = displayRows(
                                     port->stageIndicators(request, observedDate, token));
                                 return Loaded{std::move(rows), {}, elapsed.elapsed()};
                             });
        }));
    }

    void StageIndicatorsViewModel::loadSsaList(const int card) {
        if (card < 0 || static_cast<std::size_t>(card) >= domain::kStageDefinitions.size()) {
            qWarning() << "StageIndicatorsViewModel::loadSsaList: no card" << card;
            return;
        }
        ssaListCard_ = card;
        ssaListOrder_ = domain::StageSsaOrder::WorstCase;
        querySsaList();
    }

    void StageIndicatorsViewModel::sortSsaList(const QString& column) {
        using Order = domain::StageSsaOrder;
        if (column == QStringLiteral("number")) {
            ssaListOrder_ = ssaListOrder_ == Order::NumberAscending ? Order::NumberDescending
                                                                    : Order::NumberAscending;
        } else if (column == QStringLiteral("location")) {
            ssaListOrder_ = ssaListOrder_ == Order::LocationAscending ? Order::LocationDescending
                                                                      : Order::LocationAscending;
        } else {
            qWarning() << "StageIndicatorsViewModel::sortSsaList: no column" << column;
            return;
        }
        if (ssaListCard_ >= 0) {
            querySsaList();
        }
    }

    void StageIndicatorsViewModel::sortSsaListByWorstCase() {
        ssaListOrder_ = domain::StageSsaOrder::WorstCase;
        if (ssaListCard_ >= 0) {
            querySsaList();
        }
    }

    void StageIndicatorsViewModel::querySsaList() {
        listStopSource_.request_stop();
        listStopSource_ = {};
        // The list of another card never shows while this one loads.
        ssaList_.clear();
        ssaListTotal_ = 0;
        if (!port_) {
            ssaListLoading_ = false;
            ssaListError_ = QStringLiteral("Lista indispon\u00EDvel");
            emit ssaListChanged();
            return;
        }
        ssaListError_.clear();
        ssaListLoading_ = true;
        emit ssaListChanged();
        // setFuture detaches the previous list: only this one publishes (latest wins).
        keepWaitingFor(listWatcher_.future());
        listWatcher_.setFuture(QtConcurrent::run(
            // The search the cards counted, so the list matches the number shown.
            // The day the cards measured "atrasadas" to, so the marks match the card.
            [port = port_, request = countedFilters_.value_or(requestSource_()),
             stage = domain::kStageDefinitions.at(static_cast<std::size_t>(ssaListCard_)).stage,
             order = ssaListOrder_,
             observedDate = (countedDay_.isValid() ? countedDay_ : QDate::currentDate())
                                .toString(Qt::ISODate)
                                .toStdString(),
             token = listStopSource_.get_token()]() -> LoadedList {
                return runOrFail("StageIndicatorsViewModel::loadSsaList", token,
                                 LoadedList{{}, 0, QStringLiteral("Falha ao carregar a lista")},
                                 [&] {
                                     const auto list =
                                         port->stageSsas(request, stage, domain::kStageSsaListLimit,
                                                         order, observedDate, token);
                                     return LoadedList{ssaRows(list), list.total, {}};
                                 });
            }));
    }

    QString StageIndicatorsViewModel::ssaListSortColumn() const {
        switch (ssaListOrder_) {
        case domain::StageSsaOrder::NumberAscending:
        case domain::StageSsaOrder::NumberDescending:
            return QStringLiteral("number");
        case domain::StageSsaOrder::LocationAscending:
        case domain::StageSsaOrder::LocationDescending:
            return QStringLiteral("location");
        case domain::StageSsaOrder::WorstCase:
            break;
        }
        return {};
    }

    bool StageIndicatorsViewModel::ssaListSortAscending() const {
        return ssaListOrder_ == domain::StageSsaOrder::NumberAscending ||
               ssaListOrder_ == domain::StageSsaOrder::LocationAscending;
    }

    void StageIndicatorsViewModel::refreshIfFiltersChanged() {
        if (countedFilters_ == filtersOf(requestSource_())) {
            return;
        }
        refresh();
    }

    void StageIndicatorsViewModel::countNextPage() {
        countedFilters_.reset();
    }

    void StageIndicatorsViewModel::refreshIfDayChanged(const QDate today) {
        if (countedDay_.isValid() && countedDay_ != today) {
            refresh();
        }
    }

    void StageIndicatorsViewModel::cancel() {
        stopSource_.request_stop();
        listStopSource_.request_stop();
        // The next change of the search counts again.
        countedFilters_.reset();
        if (ssaListLoading_) {
            ssaListLoading_ = false;
            ssaListError_ = QStringLiteral("Lista cancelada");
            emit ssaListChanged();
        }
        if (!loading_) {
            return;
        }
        loading_ = false;
        // The cards held the numbers of an earlier search.
        indicators_.clear();
        error_ = QStringLiteral("Indicadores cancelados");
        emit changed();
    }

    bool StageIndicatorsViewModel::running() const {
        return watcher_.isRunning() || listWatcher_.isRunning() || !replaced_.empty();
    }

    QVariantList StageIndicatorsViewModel::ssaList() const {
        return ssaList_;
    }

    bool StageIndicatorsViewModel::ssaListLoading() const {
        return ssaListLoading_;
    }

    qlonglong StageIndicatorsViewModel::ssaListTotal() const {
        return ssaListTotal_;
    }

    bool StageIndicatorsViewModel::ssaListTruncated() const {
        return ssaListTotal_ > ssaList_.size();
    }

    const QString& StageIndicatorsViewModel::ssaListError() const {
        return ssaListError_;
    }

    QVariantList
    StageIndicatorsViewModel::displayRows(const std::vector<domain::StageIndicator>& indicators) {
        QVariantList rows;
        for (const auto& indicator : indicators) {
            const auto& texts = kStageTexts.at(static_cast<std::size_t>(indicator.stage));
            const auto definition = std::ranges::find(domain::kStageDefinitions, indicator.stage,
                                                      &domain::StageDefinition::stage);
            const auto rule = definition == domain::kStageDefinitions.end()
                                  ? domain::StageLateRule::None
                                  : definition->lateRule;
            QVariantList trend;
            for (const auto week : indicator.trend) {
                trend.push_back(static_cast<qlonglong>(week));
            }
            const auto caption = !indicator.value        ? QString{}
                                 : *indicator.value == 1 ? QString::fromUtf8(texts.captionOne)
                                                         : QString::fromUtf8(texts.caption);
            // The number of the late line, for the state color of the card (owner 2026-12-04);
            // none where that line has no number.
            const bool lateCounted =
                indicator.value && rule != domain::StageLateRule::None && indicator.late;
            // Owner 2026-12-04 (item 8): the level of that number in the card's number; "none"
            // where the late line has no number.
            static constexpr std::array kLevelNames{"ok", "warning", "alert", "late"};
            const auto* state =
                lateCounted ? kLevelNames.at(static_cast<std::size_t>(
                                  domain::stageLateLevel(*indicator.late, *indicator.value)))
                            : "none";
            rows.push_back(QVariantMap{
                {QStringLiteral("state"), QString::fromLatin1(state)},
                {QStringLiteral("family"), QString::fromUtf8(texts.family)},
                {QStringLiteral("value"), indicator.value ? QString::number(*indicator.value)
                                                          : QString::fromLatin1(kNoRowsText)},
                {QStringLiteral("caption"), caption},
                {QStringLiteral("late"), lateText(indicator, rule)},
                {QStringLiteral("partial"), partialText(indicator)},
                {QStringLiteral("lateCount"),
                 lateCounted ? QVariant::fromValue<qlonglong>(*indicator.late) : QVariant{}},
                {QStringLiteral("trend"), trend}});
        }
        return rows;
    }

} // namespace ssa::presentation
