// StageIndicatorsViewModel: the indicators per stage of the SSA (Emissao, Planejamento,
// Programacao, Execucao) over the rows of the search in front, counted off the GUI thread.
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
        // One map per stage card: family, value ("sem dado" when unknown), caption, late (empty
        // when the stage has none) and trend (weekly counts, oldest first; empty when none).
        Q_PROPERTY(QVariantList indicators READ indicators NOTIFY changed)
        Q_PROPERTY(bool loading READ loading NOTIFY changed)
        Q_PROPERTY(QString error READ error NOTIFY changed)
        // Review 2026-12-04: the cards on screen. Hidden cards count nothing (each count scans
        // every filtered row); showing them again counts the search in front.
        Q_PROPERTY(bool shown READ shown WRITE setShown NOTIFY shownChanged)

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
        // Cancel All and shutdown: stops the count; its late result is never published.
        void cancel();
        // The worker is still running, even after cancel (shutdown waits for it).
        [[nodiscard]] bool running() const;

        [[nodiscard]] static QVariantList
        displayRows(const std::vector<domain::StageIndicator>& indicators);

      signals:
        void changed();
        void shownChanged();
        // The worker finished (published or not); MainViewModel rechecks its activity.
        void runningChanged();

      private:
        struct Loaded {
            QVariantList indicators;
            QString error;
            qint64 elapsedMs = 0;
        };

        std::shared_ptr<const ports::IStageIndicatorPort> port_;
        RequestSource requestSource_;
        QFutureWatcher<Loaded> watcher_;
        std::stop_source stopSource_;
        QTimer dayTimer_;
        // The filters of the last count, without page, sort and columns.
        std::optional<domain::SsaPageRequest> countedFilters_;
        // The day "atrasadas" was last counted against.
        QDate countedDay_;
        QVariantList indicators_;
        QString error_;
        bool loading_ = false;
        bool shown_ = true;
    };

} // namespace ssa::presentation
