// Implementation of StageIndicatorsViewModel: texts of the stage cards and the count off the GUI
// thread.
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

        domain::SsaPageRequest filtersOf(domain::SsaPageRequest request) {
            request.pageIndex = 0;
            request.pageSize = domain::kDefaultRequestPageSize;
            request.sort = {};
            request.visibleColumns.clear();
            return request;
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
        dayTimer_.setInterval(std::chrono::minutes{1});
        connect(&dayTimer_, &QTimer::timeout, this,
                [this] { refreshIfDayChanged(QDate::currentDate()); });
        dayTimer_.start();
    }

    StageIndicatorsViewModel::~StageIndicatorsViewModel() {
        stopSource_.request_stop();
        watcher_.waitForFinished();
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
        watcher_.setFuture(
            QtConcurrent::run([port = port_, request = std::move(request),
                               observedDate = countedDay_.toString(Qt::ISODate).toStdString(),
                               token = stopSource_.get_token()]() -> Loaded {
                try {
                    QElapsedTimer elapsed;
                    elapsed.start();
                    auto rows = displayRows(port->stageIndicators(request, observedDate, token));
                    return {std::move(rows), {}, elapsed.elapsed()};
                } catch (const std::exception& error) {
                    // A stopped count was replaced or canceled: nothing reads its result.
                    if (!token.stop_requested()) {
                        qWarning() << "StageIndicatorsViewModel::refresh" << error.what();
                    }
                    return {{}, QStringLiteral("Falha ao carregar os indicadores")};
                } catch (...) {
                    // Any other type would be rethrown by result() on the GUI thread (owner
                    // 2026-12-04, exception sweep F2).
                    logAsyncOperationError("StageIndicatorsViewModel::refresh",
                                           std::current_exception());
                    return {{}, QStringLiteral("Falha ao carregar os indicadores")};
                }
            }));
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
        // The next change of the search counts again.
        countedFilters_.reset();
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
        return watcher_.isRunning();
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
                {QStringLiteral("value"),
                 indicator.value ? QString::number(*indicator.value) : QStringLiteral("sem dado")},
                {QStringLiteral("caption"), caption},
                {QStringLiteral("late"), lateText(indicator, rule)},
                {QStringLiteral("lateCount"),
                 lateCounted ? QVariant::fromValue<qlonglong>(*indicator.late) : QVariant{}},
                {QStringLiteral("trend"), trend}});
        }
        return rows;
    }

} // namespace ssa::presentation
