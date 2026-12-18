// AdvancedMacroFilterViewModel: macro card of the advanced filters. A chosen macro either applies
// a filter preset or builds the executed-SSA report (text, rows, chart) off the GUI thread.
#pragma once

#include "application/SsaExecutadasReportService.h"
#include "domain/SsaTypes.h"
#include "ports/IExecutadasReportPort.h"
#include "presentation/FilterPanelAdvancedState.h"
#include "presentation/FilterPanelState.h"

#include <QDate>
#include <QFutureWatcher>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include <cstdint>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <vector>

namespace ssa::presentation {

    // Execution weeks the macro report counts: the panel's range (current month without one), or
    // a quick period picked in the chart window, which leaves the grid filters alone.
    enum class MacroReportPeriod { Panel, Week, Month, Year };

    class AdvancedMacroFilterViewModel final : public QObject {
        Q_OBJECT
        Q_PROPERTY(QVariantList options READ options CONSTANT)
        Q_PROPERTY(QString selectedMacro READ selectedMacro WRITE setSelectedMacro NOTIFY changed)
        Q_PROPERTY(QString reportTitle READ reportTitle NOTIFY reportChanged)
        Q_PROPERTY(QString reportText READ reportText NOTIFY reportChanged)
        Q_PROPERTY(QVariantList reportRows READ reportRows NOTIFY reportChanged)
        Q_PROPERTY(QVariantMap reportChart READ reportChart NOTIFY reportChanged)
        Q_PROPERTY(bool reportGraphOnly READ reportGraphOnly NOTIFY reportChanged)
        Q_PROPERTY(bool reportLoading READ reportLoading NOTIFY reportChanged)
        Q_PROPERTY(QString reportError READ reportError NOTIFY reportChanged)
        Q_PROPERTY(bool reportStale READ reportStale NOTIFY reportChanged)

      public:
        using CurrentDate = std::function<QDate()>;
        // The request of the grid on screen: the report counts the same search and filters.
        using ShownRequest = std::function<domain::SsaPageRequest()>;

        AdvancedMacroFilterViewModel(
            filterpanel::FilterPanelAdvancedState& advancedState,
            const filterpanel::FilterPanelState& filterState,
            std::shared_ptr<ports::IExecutadasReportPort> reportPort, QObject* parent = nullptr,
            CurrentDate currentDate = [] { return QDate::currentDate(); });
        ~AdvancedMacroFilterViewModel() override;

        [[nodiscard]] const QVariantList& options() const;
        [[nodiscard]] const QString& selectedMacro() const;
        void setSelectedMacro(const QString& value);
        [[nodiscard]] const QString& reportTitle() const;
        [[nodiscard]] QString reportText() const;
        [[nodiscard]] const QVariantList& reportRows() const;
        [[nodiscard]] const QVariantMap& reportChart() const;
        [[nodiscard]] bool reportGraphOnly() const;
        [[nodiscard]] bool reportLoading() const;
        [[nodiscard]] const QString& reportError() const;
        [[nodiscard]] bool reportStale() const;
        [[nodiscard]] bool hasActiveOperations() const;
        void refreshFromState();
        void cancel() const;
        // Without a source (a panel on its own) the report reads the panel state, without search.
        void setShownRequestSource(ShownRequest source);
        // Marks the report out of date once the grid shows other filters than it counted.
        void checkReportFreshness();
        // Reruns the last report for "semana", "mes" or "ano" (current ISO week, weeks of the
        // current month, current ISO year).
        Q_INVOKABLE void showReportPeriod(const QString& period);

      signals:
        void changed();
        void filterStateChanged();
        void reportChanged();
        void activeOperationsChanged();

      private:
        struct ReportTaskState final {
            std::mutex mutex;
            std::optional<application::ExecutadasReportResult> result = std::nullopt;
            std::exception_ptr error;
            bool canceled{false};
        };

        struct ReportOperation final {
            std::uint64_t id{0};
            bool byDivision{false};
            // Period the report covers, for the chart subtitle and the card summary.
            QString periodLabel;
            QFutureWatcher<void> watcher;
            std::shared_ptr<ReportTaskState> state;
            std::stop_source stopSource;
            bool completed{false};
        };

        [[nodiscard]] static QString statusKey();
        [[nodiscard]] domain::SsaPageRequest shownRequest() const;
        [[nodiscard]] bool baixarPresetActive() const;
        void applyBaixarPreset();
        // P195: the "Acao pendente" card holds every category.
        [[nodiscard]] bool pendingActionPresetActive() const;
        void buildExecutadasReport(const QString& value, bool graphOnly,
                                   MacroReportPeriod period = MacroReportPeriod::Panel);
        void finishExecutadasReport(std::uint64_t operationId);
        void stopReportOperations() const;
        void pruneCompletedReports();
        void clearReport();

        filterpanel::FilterPanelAdvancedState& advancedState_;
        const filterpanel::FilterPanelState& filterState_;
        std::shared_ptr<application::SsaExecutadasReportService> reportService_;
        CurrentDate currentDate_;
        ShownRequest shownRequestSource_;
        // Request of the report on screen, compared with the grid to tell it is out of date.
        std::optional<domain::SsaPageRequest> reportRequest_;
        bool reportStale_{false};
        // Macro and period of the report on screen, so a period button can rerun it.
        QString reportMacro_;
        MacroReportPeriod reportPeriod_{MacroReportPeriod::Panel};
        QVariantList options_;
        QString selectedMacro_;
        QString reportTitle_;
        QString reportText_;
        QVariantList reportRows_;
        QVariantMap reportChart_;
        std::vector<std::unique_ptr<ReportOperation>> reportOperations_;
        std::uint64_t latestReportOperationId_{0};
        std::uint64_t nextReportOperationId_{0};
        bool reportLoading_{false};
        bool reportGraphOnly_{false};
        bool shuttingDown_{false};
        QString reportError_;
    };

} // namespace ssa::presentation
