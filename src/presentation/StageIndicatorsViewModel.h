// StageIndicatorsViewModel: the indicators per stage of the SSA (Emissao, Planejamento,
// Programacao, Execucao) over the rows of the search in front, counted off the GUI thread, and
// the list of the SSAs one card counts.
#pragma once

#include "domain/SsaTypes.h"
#include "domain/StageIndicators.h"
#include "ports/IStageIndicatorPort.h"

#include <QDate>
#include <QFutureWatcher>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantList>

#include <functional>
#include <memory>
#include <optional>
#include <stop_token>
#include <vector>

namespace ssa::presentation {

    // The latest count wins: an earlier one never publishes over it.
    class StageIndicatorsViewModel final : public QObject {
        Q_OBJECT
        // One map per stage card: family, value ("Sem dados" when unknown), caption, late (empty
        // when the stage has none) and trend (weekly counts, oldest first; empty when none).
        Q_PROPERTY(QVariantList indicators READ indicators NOTIFY changed)
        Q_PROPERTY(bool loading READ loading NOTIFY changed)
        Q_PROPERTY(QString error READ error NOTIFY changed)
        // Review 2026-12-04: the cards on screen. Hidden cards count nothing (each count scans
        // every filtered row); showing them again counts the search in front.
        Q_PROPERTY(bool shown READ shown WRITE setShown NOTIFY shownChanged)
        // Owner 2026-12-16: the SSAs of the card loadSsaList asked for, one map each: number,
        // location, description and overdue (P182 (2)); in the order of ssaListSortColumn, at
        // most domain::kStageSsaListLimit.
        Q_PROPERTY(QVariantList ssaList READ ssaList NOTIFY ssaListChanged)
        // Owner 2026-12-17 (P182 (3)): the header the list is sorted by, "number" or "location",
        // and its direction; empty: the worst case first.
        Q_PROPERTY(QString ssaListSortColumn READ ssaListSortColumn NOTIFY ssaListChanged)
        Q_PROPERTY(bool ssaListSortAscending READ ssaListSortAscending NOTIFY ssaListChanged)
        Q_PROPERTY(bool ssaListLoading READ ssaListLoading NOTIFY ssaListChanged)
        // Every SSA the card counts; above the length of ssaList when the list was cut.
        Q_PROPERTY(qlonglong ssaListTotal READ ssaListTotal NOTIFY ssaListChanged)
        Q_PROPERTY(bool ssaListTruncated READ ssaListTruncated NOTIFY ssaListChanged)
        Q_PROPERTY(QString ssaListError READ ssaListError NOTIFY ssaListChanged)

      public:
        // The request of the search in front.
        using RequestSource = std::function<domain::SsaPageRequest()>;

        StageIndicatorsViewModel(std::shared_ptr<const ports::IStageIndicatorPort> port,
                                 RequestSource requestSource, QObject* parent = nullptr);
        ~StageIndicatorsViewModel() override;

        [[nodiscard]] QVariantList indicators() const;
        [[nodiscard]] bool loading() const;
        [[nodiscard]] const QString& error() const;
        [[nodiscard]] bool shown() const;
        void setShown(bool isShown);
        [[nodiscard]] QVariantList ssaList() const;
        [[nodiscard]] bool ssaListLoading() const;
        [[nodiscard]] qlonglong ssaListTotal() const;
        [[nodiscard]] bool ssaListTruncated() const;
        [[nodiscard]] const QString& ssaListError() const;
        [[nodiscard]] QString ssaListSortColumn() const;
        [[nodiscard]] bool ssaListSortAscending() const;

        // Lists the SSAs that the card `card` (an index of domain::kStageDefinitions) counts in
        // the search in front, worst case first. The latest list wins: an earlier one is stopped
        // and never published.
        Q_INVOKABLE void loadSsaList(int card);
        // The list of the last card again, sorted by `column` ("number" or "location"): A-Z,
        // then Z-A on the next click of the same header.
        Q_INVOKABLE void sortSsaList(const QString& column);
        // The list of the last card again, worst case first.
        Q_INVOKABLE void sortSsaListByWorstCase();

        // Counts the search in front again (after an import the same filters count other rows).
        Q_INVOKABLE void refresh();
        // Counts only when the filters of the search in front differ from the last count; a new
        // page, sort or column set selects the same rows.
        void refreshIfFiltersChanged();
        // "Carregar dados" (owner 2026-12-10, every data refresh counts again): the next page
        // counts, with its own filters, even when they are the same.
        void countNextPage();
        // Owner 2026-12-10: "atrasadas" is counted against the day of the count, so a new day
        // with the program open counts again. Checked each minute: a timer to midnight would
        // fire late after a standby.
        void refreshIfDayChanged(QDate today);
        // Cancel All and shutdown: stops the count and the list; their late results are never
        // published.
        void cancel();
        // A worker is still running, even after cancel (shutdown waits for it).
        [[nodiscard]] bool running() const;

        [[nodiscard]] static QVariantList
        displayRows(const std::vector<domain::StageIndicator>& indicators);

      signals:
        void changed();
        void shownChanged();
        void ssaListChanged();
        // A worker finished (published or not); MainViewModel rechecks its activity.
        void runningChanged();

      private:
        struct Loaded {
            QVariantList indicators;
            QString error;
            qint64 elapsedMs = 0;
        };

        struct LoadedList {
            QVariantList rows;
            qint64 total = 0;
            QString error;
        };

        // A worker replaced by a newer one runs on until it sees its stop: running() and the
        // destructor wait for it too, and its end emits runningChanged (pi review 2026-12-16).
        void keepWaitingFor(const QFuture<void>& replaced);
        // Lists the SSAs of ssaListCard_ in ssaListOrder_.
        void querySsaList();

        std::shared_ptr<const ports::IStageIndicatorPort> port_;
        RequestSource requestSource_;
        // Workers replaced while still running; each watcher leaves when its worker ends.
        std::vector<QFutureWatcher<void>*> replaced_;
        QFutureWatcher<Loaded> watcher_;
        std::stop_source stopSource_;
        QFutureWatcher<LoadedList> listWatcher_;
        std::stop_source listStopSource_;
        QTimer dayTimer_;
        // The filters of the last count, without page, sort and columns.
        std::optional<domain::SsaPageRequest> countedFilters_;
        // The day "atrasadas" was last counted against.
        QDate countedDay_;
        QVariantList indicators_;
        QString error_;
        bool loading_ = false;
        bool shown_ = true;
        QVariantList ssaList_;
        qint64 ssaListTotal_ = 0;
        QString ssaListError_;
        bool ssaListLoading_ = false;
        // The card of the last loadSsaList; -1 before the first one.
        int ssaListCard_ = -1;
        domain::StageSsaOrder ssaListOrder_ = domain::StageSsaOrder::WorstCase;
    };

} // namespace ssa::presentation
