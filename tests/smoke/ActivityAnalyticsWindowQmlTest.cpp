// QtTest smoke tests of AnalyticsWindow.qml with a fake view model: reloads, custom charts.
#include "domain/ActivityAnalyticsTypes.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QDate>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QGuiApplication>
#include <QImage>
#include <QList>
#include <QLocale>
#include <QObject>
#include <QPointer>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickItemGrabResult>
#include <QQuickWindow>
#include <QRectF>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QStringList>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqml.h>

#include <algorithm>
#include <array>
#include <memory>
#include <string_view>

namespace {

    struct QmlTypeRegistration final {
        const char* fileName;
        const char* typeName;
    };

    constexpr std::array<QmlTypeRegistration, 14> kAnalyticsTypes{{
        {"AnalyticsChart.qml", "AnalyticsChart"},
        {"AnalyticsChartCanvas.qml", "AnalyticsChartCanvas"},
        {"AnalyticsChartLegend.qml", "AnalyticsChartLegend"},
        {"AnalyticsChartSnapshot.qml", "AnalyticsChartSnapshot"},
        {"AnalyticsChartTable.qml", "AnalyticsChartTable"},
        {"AnalyticsChartTooltip.qml", "AnalyticsChartTooltip"},
        {"SimpleBarChart.qml", "SimpleBarChart"},
        {"StackedBarChart.qml", "StackedBarChart"},
        {"PercentStackedBarChart.qml", "PercentStackedBarChart"},
        {"TrendLineChart.qml", "TrendLineChart"},
        {"AnalyticsChartCard.qml", "AnalyticsChartCard"},
        {"AnalyticsDashboard.qml", "AnalyticsDashboard"},
        {"AnalyticsCustomAnalysis.qml", "AnalyticsCustomAnalysis"},
        // A type too: one slot hosts the window in a Loader, as Main.qml does.
        {"AnalyticsWindow.qml", "AnalyticsWindow"},
    }};

    constexpr std::array<QmlTypeRegistration, 12> kControlTypes{{
        {"ActionButton.qml", "ActionButton"},
        {"AppCheckBox.qml", "AppCheckBox"},
        {"AppComboBox.qml", "AppComboBox"},
        // Owner 2026-12-17 (P189 g): ExportBackgroundMenu is an AppMenu.
        {"AppMenu.qml", "AppMenu"},
        {"AppSpinBox.qml", "AppSpinBox"},
        {"AppTextField.qml", "AppTextField"},
        {"ExportBackgroundMenu.qml", "ExportBackgroundMenu"},
        // Owner 2026-12-07: the chart commands are icon buttons.
        {"IconButton.qml", "IconButton"},
        {"PopupWindowFollower.qml", "PopupWindowFollower"},
        {"SlowLoadingTimer.qml", "SlowLoadingTimer"},
        // Owner 2026-12-08: the window and the quick reports take the tabs of the search.
        {"TabFace.qml", "TabFace"},
        {"BrowserTabBar.qml", "BrowserTabBar"},
    }};

    constexpr std::array<const char*, 14> kDashboardKeys{{
        "registeredBySector",
        "registeredMonthly",
        "executedBySector",
        "executedMonthly",
        "partialAttentionBySector",
        "spgBySector",
        "apgBySector",
        "aplBySector",
        "pendingBySector",
        "pendingMonthly",
        "issuedByDivision",
        "issuedMonthly",
        "pendingDeadlinePercentage",
        "pendingDeadlineQuantity",
    }};

    [[nodiscard]] QDir repositoryRoot() {
        QDir root = QFileInfo(QString::fromUtf8(__FILE__)).dir();
        if (!root.cdUp() || !root.cdUp()) {
            qFatal("test repository root could not be resolved");
        }
        return root;
    }

    [[nodiscard]] QQuickItem* findVisualChild(QQuickItem& root, const QString& objectName) {
        if (root.objectName() == objectName) {
            return &root;
        }
        for (auto* child : root.childItems()) {
            if (auto* found = findVisualChild(*child, objectName)) {
                return found;
            }
        }
        return nullptr;
    }

    // The box of a named item in window coordinates; empty when the item is not there.
    [[nodiscard]] QRectF itemBox(QQuickWindow& window, const char* objectName) {
        auto* item = findVisualChild(*window.contentItem(), QString::fromLatin1(objectName));
        return item == nullptr ? QRectF{}
                               : item->mapRectToItem(window.contentItem(),
                                                     QRectF{0, 0, item->width(), item->height()});
    }

    [[nodiscard]] QVariantMap chartModel(const QString& seriesName = QStringLiteral("total")) {
        return {
            {QStringLiteral("categories"), QStringList{QStringLiteral("SMIN")}},
            {QStringLiteral("series"),
             QVariantList{QVariantMap{{QStringLiteral("name"), seriesName},
                                      {QStringLiteral("values"), QVariantList{3.0}},
                                      {QStringLiteral("trendValues"), QVariantList{}}}}},
            {QStringLiteral("subtitle"), QStringLiteral("Semana observada: 202626")},
            {QStringLiteral("qualityText"), QString{}},
            {QStringLiteral("available"), true},
        };
    }

    [[nodiscard]] QVariantMap deadlineModel() {
        return {
            {QStringLiteral("categories"), QStringList{QStringLiteral("202626")}},
            {QStringLiteral("series"),
             QVariantList{
                 QVariantMap{{QStringLiteral("name"), QStringLiteral("on_time")},
                             {QStringLiteral("values"), QVariantList{5.0}}},
                 QVariantMap{{QStringLiteral("name"), QStringLiteral("warning")},
                             {QStringLiteral("values"), QVariantList{2.0}}},
                 QVariantMap{{QStringLiteral("name"), QStringLiteral("overdue")},
                             {QStringLiteral("values"), QVariantList{1.0}}},
             }},
            {QStringLiteral("subtitle"), QStringLiteral("Semana observada: 202626")},
            {QStringLiteral("qualityText"), QStringLiteral("3 itens fora do denominador")},
            {QStringLiteral("available"), true},
        };
    }

    [[nodiscard]] QVariantMap dashboardModel() {
        QVariantMap dashboard;
        for (const auto* key : kDashboardKeys) {
            dashboard.insert(QString::fromUtf8(key), chartModel());
        }
        dashboard.insert(QStringLiteral("executedBySector"),
                         chartModel(QStringLiteral("registered_in_period")));
        dashboard.insert(QStringLiteral("pendingDeadlinePercentage"), deadlineModel());
        dashboard.insert(QStringLiteral("pendingDeadlineQuantity"), deadlineModel());
        return dashboard;
    }

    class FakeAnalyticsViewModel final : public QObject {
        Q_OBJECT
        Q_PROPERTY(bool loading READ loading NOTIFY stateChanged)
        Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY errorMessageChanged)
        Q_PROPERTY(QVariantMap dashboard READ dashboard NOTIFY dashboardChanged)
        Q_PROPERTY(QVariantMap customSeries READ customSeries NOTIFY customSeriesChanged)
        Q_PROPERTY(QVariantMap dimensionValues READ dimensionValues NOTIFY dimensionValuesChanged)
        Q_PROPERTY(
            QVariant warningWindowDays READ warningWindowDays NOTIFY warningWindowDaysChanged)
        // A few codes of the catalog (the real list comes from ColumnCatalog).
        Q_PROPERTY(QVariantList stateOptions READ stateOptions CONSTANT)
        // P130 item 4 (owner 2026-12-01): the warning fields read the domain range from here.
        Q_PROPERTY(int maxWarningWindowDays READ maxWarningWindowDays CONSTANT)
        // P141 b (owner 2026-12-01): the scope a quick report starts on with nothing chosen.
        Q_PROPERTY(QString quickReportDefaultDivision READ quickReportDefaultDivision CONSTANT)
        Q_PROPERTY(QString quickReportDefaultSector READ quickReportDefaultSector CONSTANT)
        // Owner 2026-12-08 (questionnaire item 9): "Tentar de novo" only after a cancel or a
        // failure. Assumed reading: the form reads a status per request kind. The fake answers a
        // chart request at once, so its chart never loads.
        Q_PROPERTY(
            QString dimensionValuesStatus READ dimensionValuesStatus NOTIFY requestStatusChanged)
        Q_PROPERTY(QString customSeriesStatus READ customSeriesStatus CONSTANT)

      public:
        [[nodiscard]] static int maxWarningWindowDays() noexcept {
            return ssa::domain::kMaxWarningWindowDays;
        }
        [[nodiscard]] static QString quickReportDefaultDivision() {
            return QStringLiteral("SMIN");
        }
        [[nodiscard]] static QString quickReportDefaultSector() {
            return QStringLiteral("IEE3");
        }
        [[nodiscard]] static QVariantList stateOptions() {
            return {
                QVariantMap{{"code", "AAD"}, {"description", "Aguardando Atualizacao de Desenhos"}},
                QVariantMap{{"code", "ADM"},
                            {"description", "Aguardando Departamento de Manutencao"}},
                QVariantMap{{"code", "SEE"}, {"description", "Servico em Execucao"}},
                QVariantMap{{"code", "STE"}, {"description", "Servico Terminado"}}};
        }

        explicit FakeAnalyticsViewModel(QObject* parent = nullptr)
            : QObject(parent), dashboard_(dashboardModel()), customSeries_(chartModel()),
              dimensionValues_({
                  {QStringLiteral("divisions"),
                   QStringList{QStringLiteral("SMI"), QStringLiteral("SMM"),
                               QStringLiteral("IEE")}},
                  {QStringLiteral("sectors"),
                   QStringList{QStringLiteral("SMIN"), QStringLiteral("SMIT"),
                               QStringLiteral("IEE1")}},
                  {QStringLiteral("people"),
                   QStringList{QStringLiteral("Ana"), QStringLiteral("Bruno")}},
              }) {}

        // Like the real view model: a dimension request keeps loading true until its result is
        // published, and loading turns false before the result signal.
        [[nodiscard]] bool loading() const noexcept {
            return dimensionsLoading_ || otherKindLoading_;
        }

        [[nodiscard]] QString errorMessage() const {
            return errorMessage_;
        }

        [[nodiscard]] QString dimensionValuesStatus() const {
            return dimensionValuesStatus_;
        }

        [[nodiscard]] static QString customSeriesStatus() {
            return QStringLiteral("idle");
        }

        [[nodiscard]] const QVariantMap& dashboard() const noexcept {
            return dashboard_;
        }

        [[nodiscard]] const QVariantMap& customSeries() const noexcept {
            return customSeries_;
        }

        [[nodiscard]] const QVariantMap& dimensionValues() const noexcept {
            return dimensionValues_;
        }

        [[nodiscard]] const QVariant& warningWindowDays() const noexcept {
            return warningWindowDays_;
        }

        Q_INVOKABLE bool requestDashboard(const QVariantMap& selection) {
            ++dashboardRequestCount_;
            dashboardRequestedDuringTerminalSignal_ =
                dashboardRequestedDuringTerminalSignal_ || terminalSignalActive_;
            callOrder_.push_back(QStringLiteral("dashboard"));
            lastDashboardSelection_ = selection;
            return true;
        }

        Q_INVOKABLE QVariantMap currentMonthSelection() const {
            if (lastCompleteMonth_ != 7) {
                return isoMonthSelection(2026, lastCompleteMonth_);
            }
            return {{QStringLiteral("year"), 2026},      {QStringLiteral("month"), 7},
                    {QStringLiteral("firstYear"), 2026}, {QStringLiteral("firstWeek"), 27},
                    {QStringLiteral("lastYear"), 2026},  {QStringLiteral("lastWeek"), 31}};
        }

        // The month turns while the window stays open.
        void completeAnotherMonth() {
            ++lastCompleteMonth_;
        }

        Q_INVOKABLE QVariantMap calendarMonthSelection(const int year, const int month) const {
            if (year == 2026 && month == 6) {
                return {{QStringLiteral("year"), 2026},      {QStringLiteral("month"), 6},
                        {QStringLiteral("firstYear"), 2026}, {QStringLiteral("firstWeek"), 23},
                        {QStringLiteral("lastYear"), 2026},  {QStringLiteral("lastWeek"), 27}};
            }
            if (year == 2027 && month == 1) {
                return {{QStringLiteral("year"), 2027},      {QStringLiteral("month"), 1},
                        {QStringLiteral("firstYear"), 2027}, {QStringLiteral("firstWeek"), 1},
                        {QStringLiteral("lastYear"), 2027},  {QStringLiteral("lastWeek"), 5}};
            }
            return currentMonthSelection();
        }

        Q_INVOKABLE QVariantMap isoMonthSelection(const int year, const int month) const {
            const QDate firstDay(year, month, 1);
            if (!firstDay.isValid()) {
                return currentMonthSelection();
            }
            const QDate lastDay(year, month, firstDay.daysInMonth());
            const QDate firstThursday =
                firstDay.addDays((Qt::Thursday - firstDay.dayOfWeek() + 7) % 7);
            const QDate lastThursday =
                lastDay.addDays(-((lastDay.dayOfWeek() - Qt::Thursday + 7) % 7));
            int firstIsoYear = 0;
            int lastIsoYear = 0;
            const int firstIsoWeek = firstThursday.weekNumber(&firstIsoYear);
            const int lastIsoWeek = lastThursday.weekNumber(&lastIsoYear);
            return {{QStringLiteral("year"), year},
                    {QStringLiteral("month"), month},
                    {QStringLiteral("firstYear"), firstIsoYear},
                    {QStringLiteral("firstWeek"), firstIsoWeek},
                    {QStringLiteral("lastYear"), lastIsoYear},
                    {QStringLiteral("lastWeek"), lastIsoWeek}};
        }

        Q_INVOKABLE QVariantMap yearToDateSelection() const {
            const QDate today = QDate::currentDate();
            int isoYear = 0;
            const int isoWeek = today.weekNumber(&isoYear);
            return {{QStringLiteral("year"), isoYear},      {QStringLiteral("month"), 0},
                    {QStringLiteral("firstYear"), isoYear}, {QStringLiteral("firstWeek"), 1},
                    {QStringLiteral("lastYear"), isoYear},  {QStringLiteral("lastWeek"), isoWeek}};
        }

        Q_INVOKABLE QVariantMap currentIsoWeekSelection() const {
            const QDate today = QDate::currentDate();
            int isoYear = 0;
            const int isoWeek = today.weekNumber(&isoYear);
            return {
                {QStringLiteral("year"), today.year()}, {QStringLiteral("month"), today.month()},
                {QStringLiteral("firstYear"), isoYear}, {QStringLiteral("firstWeek"), isoWeek},
                {QStringLiteral("lastYear"), isoYear},  {QStringLiteral("lastWeek"), isoWeek}};
        }

        Q_INVOKABLE QVariantMap currentIsoMonthSelection() const {
            return isoMonthSelection(2026, lastCompleteMonth_);
        }

        Q_INVOKABLE QVariantMap lastTwelveIsoMonthsSelection() const {
            return {{QStringLiteral("year"), 2026},      {QStringLiteral("month"), 7},
                    {QStringLiteral("firstYear"), 2025}, {QStringLiteral("firstWeek"), 32},
                    {QStringLiteral("lastYear"), 2026},  {QStringLiteral("lastWeek"), 31}};
        }

        Q_INVOKABLE QVariantList isoYearCalendar(const int year) const {
            QVariantList months;
            for (int month = 1; month <= 12; ++month) {
                const auto period = isoMonthSelection(year, month);
                const int firstYear = period.value(QStringLiteral("firstYear")).toInt();
                const int firstWeek = period.value(QStringLiteral("firstWeek")).toInt();
                const int lastYear = period.value(QStringLiteral("lastYear")).toInt();
                const int lastWeek = period.value(QStringLiteral("lastWeek")).toInt();
                months.push_back(QVariantMap{
                    {QStringLiteral("year"), year},
                    {QStringLiteral("month"), month},
                    {QStringLiteral("firstWeekLabel"),
                     QString::number(firstYear * 100 + firstWeek)},
                    {QStringLiteral("lastWeekLabel"), QString::number(lastYear * 100 + lastWeek)},
                });
            }
            return months;
        }

        // As ActivityAnalyticsViewModel (owner 2026-12-09, Data inicial / Data final).
        Q_INVOKABLE QVariantMap isoWeekOfDate(const QDate date) const {
            int year = 0;
            const int week = date.weekNumber(&year);
            return date.isValid()
                       ? QVariantMap{{QStringLiteral("year"), year}, {QStringLiteral("week"), week}}
                       : QVariantMap{};
        }

        Q_INVOKABLE QVariantMap isoWeekDays(const int year, const int week) const {
            const QDate january4(year, 1, 4);
            const QDate monday = january4.addDays(1 - january4.dayOfWeek() + 7 * (week - 1));
            const QDate thursday = monday.addDays(3);
            return {{QStringLiteral("monday"), monday},
                    {QStringLiteral("sunday"), monday.addDays(6)},
                    {QStringLiteral("month"), thursday.month()}};
        }

        // 28 December is always in the last ISO week of its year.
        Q_INVOKABLE int isoWeeksInYear(const int year) const {
            return QDate(year, 12, 28).weekNumber();
        }

        Q_INVOKABLE QString organizationalUnitLabel(const QString& rawCode) const {
            const auto code = rawCode.trimmed().toUpper();
            if (code == QStringLiteral("IEE")) {
                return QStringLiteral("IEE - Engenharia de Manutencao Eletronica\n"
                                      "Departamento de Engenharia de Manutencao (SMI.DT)");
            }
            if (code == QStringLiteral("IEE1")) {
                return QStringLiteral("IEE1 - Engenharia de Manutencao Eletronica - Protecao\n"
                                      "Departamento de Engenharia de Manutencao (SMI.DT)");
            }
            if (code == QStringLiteral("SMM")) {
                return QStringLiteral("SMM - Departamento de Manutencao\n"
                                      "Superintendencia de Manutencao (SM.DT)");
            }
            return code;
        }

        Q_INVOKABLE void clearCustomSeries() {
            if (customSeries_.isEmpty()) {
                return;
            }
            customSeries_.clear();
            emit customSeriesChanged();
        }

        Q_INVOKABLE QString customChartTitle(const QVariantMap& selection) const {
            const int metric = selection.value(QStringLiteral("metric"), 0).toInt();
            static const QStringList metrics{QStringLiteral("SSAs cadastradas"),
                                             QStringLiteral("SSAs executadas")};
            const QString firstWeek =
                QStringLiteral("%1%2")
                    .arg(selection.value(QStringLiteral("firstYear")).toInt())
                    .arg(selection.value(QStringLiteral("firstWeek")).toInt(), 2, 10, QChar('0'));
            const QString lastWeek =
                QStringLiteral("%1%2")
                    .arg(selection.value(QStringLiteral("lastYear")).toInt())
                    .arg(selection.value(QStringLiteral("lastWeek")).toInt(), 2, 10, QChar('0'));
            const QString period = firstWeek == lastWeek
                                       ? QStringLiteral("em %1").arg(firstWeek)
                                       : QStringLiteral("de %1 a %2").arg(firstWeek, lastWeek);
            return QStringLiteral("%1 %2").arg(metrics.value(metric), period);
        }

        // The real order is tested in ActivityAnalyticsViewModelTest; here: reversed, so a test
        // sees the separate legend take this order.
        Q_INVOKABLE QVariantList sortedLegendEntries(const QVariantList& entries, int order,
                                                     const QVariantMap& selection) const {
            lastLegendOrder = order;
            lowestLegendOrder = std::min(lowestLegendOrder, order);
            lastLegendSelection = selection;
            // Not reversed{entries}: GCC and Clang read the braces as a list of one element.
            QVariantList reversed = entries;
            std::ranges::reverse(reversed);
            return reversed;
        }
        mutable int lastLegendOrder{-1};
        mutable int lowestLegendOrder{0};
        mutable QVariantMap lastLegendSelection;

        Q_INVOKABLE void reportExportFailure() {
            errorMessage_ = QStringLiteral("Falha ao exportar: o arquivo nao foi gravado.");
            emit errorMessageChanged();
        }

        // Owner 2026-12-04: the real one writes on a worker and answers by exportFileWritten.
        Q_INVOKABLE void writeExportFile(const QString& path, const QString& content) {
            QFile file(path);
            emit exportFileWritten(file.open(QIODevice::WriteOnly | QIODevice::Truncate) &&
                                   file.write(content.toUtf8()) >= 0);
        }

        // Like the real view model: the status is ready before loading turns false.
        void publishDimensionValues(const QVariantMap& values) {
            dimensionValues_ = values;
            dimensionsLoading_ = false;
            setDimensionValuesStatus(QStringLiteral("ready"));
            emit stateChanged();
            emit dimensionValuesChanged();
        }

        void publishCurrentDimensionValues() {
            publishDimensionValues(dimensionValues_);
        }

        // Keeps later dimension requests in flight until the test publishes them.
        // The real view model stays loading while another kind (the dashboard) runs.
        void startOtherKind() {
            otherKindLoading_ = true;
            emit stateChanged();
        }

        // The other request publishes its result: loading turns false, then succeeded().
        void completeOtherKind() {
            otherKindLoading_ = false;
            emit stateChanged();
            emit succeeded(0);
        }

        void holdDimensionRequests() {
            holdDimensionRequests_ = true;
        }

        void publishCustomSeries(const QVariantMap& values) {
            customSeries_ = values;
            emit customSeriesChanged();
        }

        Q_INVOKABLE bool requestCustomSeries(const QVariantMap& selection) {
            ++customRequestCount_;
            lastCustomSelection_ = selection;
            return true;
        }

        Q_INVOKABLE bool requestDimensionValues(const QVariantMap& selection) {
            ++dimensionRequestCount_;
            callOrder_.push_back(QStringLiteral("dimensions"));
            lastDimensionSelection_ = selection;
            dimensionsLoading_ = true;
            setDimensionValuesStatus(QStringLiteral("loading"));
            emit stateChanged();
            if (!holdDimensionRequests_) {
                QTimer::singleShot(0, this, [this] { publishCurrentDimensionValues(); });
            }
            return true;
        }

        Q_INVOKABLE void loadWarningWindowDays() {
            ++warningLoadCount_;
            warningLoadPending_ = true;
            callOrder_.push_back(QStringLiteral("warning-load"));
        }

        Q_INVOKABLE bool saveWarningWindowDays(const int days) {
            ++warningSaveCount_;
            warningWindowDays_ = days;
            terminalSignalActive_ = true;
            emit warningWindowDaysChanged();
            terminalSignalActive_ = false;
            return true;
        }

        // The other request kind stands for the dashboard.
        Q_INVOKABLE [[nodiscard]] bool dashboardLoading() const noexcept {
            return otherKindLoading_ || warningLoadPending_;
        }

        Q_INVOKABLE [[nodiscard]] bool dimensionValuesLoading() const noexcept {
            return dimensionsLoading_;
        }

        // Like the real view model: loading turns false before canceled().
        Q_INVOKABLE void cancel() {
            if (dimensionsLoading_ || otherKindLoading_ || warningLoadPending_) {
                if (dimensionsLoading_) {
                    setDimensionValuesStatus(QStringLiteral("canceled"));
                }
                dimensionsLoading_ = false;
                otherKindLoading_ = false;
                warningLoadPending_ = false;
                emit stateChanged();
                emit canceled();
            }
        }

        // Mirrors invalidate(): loading turns false, then the models are cleared and announced.
        void invalidateAfterImport() {
            if (otherKindLoading_) {
                otherKindLoading_ = false;
                emit stateChanged();
            }
            setDimensionValuesStatus(QStringLiteral("idle"));
            dashboard_.clear();
            emit dashboardChanged();
            dimensionValues_.clear();
            emit dimensionValuesChanged();
            emit invalidated();
        }

        void completeWarningLoad(const int days) {
            warningLoadPending_ = false;
            warningWindowDays_ = days;
            terminalSignalActive_ = true;
            emit warningWindowDaysChanged();
            emit succeeded(4);
            emit warningWindowLoadFinished(true);
            terminalSignalActive_ = false;
        }

        void completeWarningLoadWithoutValue() {
            warningLoadPending_ = false;
            terminalSignalActive_ = true;
            emit succeeded(4);
            emit warningWindowLoadFinished(true);
            terminalSignalActive_ = false;
        }

        void failWarningLoad(const QString& message) {
            errorMessage_ = message;
            emit errorMessageChanged();
            terminalSignalActive_ = true;
            emit failed(message);
            emit warningWindowLoadFinished(false);
            terminalSignalActive_ = false;
        }

        [[nodiscard]] int dashboardRequestCount() const noexcept {
            return dashboardRequestCount_;
        }

        [[nodiscard]] int customRequestCount() const noexcept {
            return customRequestCount_;
        }

        [[nodiscard]] int dimensionRequestCount() const noexcept {
            return dimensionRequestCount_;
        }

        [[nodiscard]] int warningLoadCount() const noexcept {
            return warningLoadCount_;
        }

        [[nodiscard]] int warningSaveCount() const noexcept {
            return warningSaveCount_;
        }

        [[nodiscard]] const QVariantMap& lastCustomSelection() const noexcept {
            return lastCustomSelection_;
        }

        [[nodiscard]] const QVariantMap& lastDashboardSelection() const noexcept {
            return lastDashboardSelection_;
        }

        [[nodiscard]] const QVariantMap& lastDimensionSelection() const noexcept {
            return lastDimensionSelection_;
        }

        [[nodiscard]] const QStringList& callOrder() const noexcept {
            return callOrder_;
        }

        [[nodiscard]] bool dashboardRequestedDuringTerminalSignal() const noexcept {
            return dashboardRequestedDuringTerminalSignal_;
        }

      signals:
        void stateChanged();
        void errorMessageChanged();
        void dashboardChanged();
        void customSeriesChanged();
        void dimensionValuesChanged();
        void warningWindowDaysChanged();
        void warningWindowLoadFinished(bool successful);
        void invalidated();
        void canceled();
        void exportFileWritten(bool succeeded);
        // Generated by moc.
        // NOLINTNEXTLINE(clang-diagnostic-undefined-internal,readability-inconsistent-declaration-parameter-name)
        void succeeded(int kind);
        // Generated by moc.
        // NOLINTNEXTLINE(clang-diagnostic-undefined-internal,readability-inconsistent-declaration-parameter-name)
        void failed(QString message);
        void requestStatusChanged();

      private:
        void setDimensionValuesStatus(const QString& status) {
            if (dimensionValuesStatus_ != status) {
                dimensionValuesStatus_ = status;
                emit requestStatusChanged();
            }
        }

        QString dimensionValuesStatus_{QStringLiteral("idle")};
        QVariantMap dashboard_;
        QVariantMap customSeries_;
        QVariantMap dimensionValues_;
        QVariant warningWindowDays_;
        QString errorMessage_;
        QVariantMap lastDashboardSelection_;
        QVariantMap lastCustomSelection_;
        QVariantMap lastDimensionSelection_;
        QStringList callOrder_;
        int dashboardRequestCount_{0};
        int customRequestCount_{0};
        int dimensionRequestCount_{0};
        bool dimensionsLoading_{false};
        bool otherKindLoading_{false};
        int lastCompleteMonth_{7};
        bool warningLoadPending_{false};
        bool holdDimensionRequests_{false};
        int warningLoadCount_{0};
        int warningSaveCount_{0};
        bool terminalSignalActive_{false};
        bool dashboardRequestedDuringTerminalSignal_{false};
    };

    [[nodiscard]] std::unique_ptr<QObject>
    loadWindow(QQmlEngine& engine, FakeAnalyticsViewModel& viewModel, QString& error) {
        const QDir analytics(
            repositoryRoot().filePath(QStringLiteral("app/desktop/qml/analytics")));
        QQmlComponent component(&engine, QUrl::fromLocalFile(analytics.filePath(
                                             QStringLiteral("AnalyticsWindow.qml"))));
        if (!component.isReady()) {
            error = component.errorString();
            return nullptr;
        }
        auto window = std::unique_ptr<QObject>(component.createWithInitialProperties(
            {{QStringLiteral("analyticsViewModel"), QVariant::fromValue(&viewModel)}}));
        if (!window) {
            error = component.errorString();
        }
        return window;
    }

    [[nodiscard]] bool invoke(QObject& object, const char* method) {
        return QMetaObject::invokeMethod(&object, method, Qt::DirectConnection);
    }

    [[nodiscard]] bool invoke(QObject& object, const char* method, const QVariant& argument) {
        return QMetaObject::invokeMethod(&object, method, Qt::DirectConnection,
                                         Q_ARG(QVariant, argument));
    }

    // Owner 2026-12-08 (questionnaire item 5): the breakdown is the three boxes of the form.
    [[nodiscard]] bool setBreakdown(QObject& form, const bool division, const bool sector,
                                    const bool person) {
        return QMetaObject::invokeMethod(&form, "setBreakdown", Qt::DirectConnection,
                                         Q_ARG(QVariant, division), Q_ARG(QVariant, sector),
                                         Q_ARG(QVariant, person));
    }

    [[nodiscard]] bool waitForRenderedFrames(QQuickWindow& window) {
        QSignalSpy frameSpy(&window, &QQuickWindow::frameSwapped);
        for (int frame = 0; frame < 2; ++frame) {
            window.requestUpdate();
            if (frameSpy.isEmpty() && !frameSpy.wait(1000)) {
                return false;
            }
            frameSpy.clear();
        }
        return true;
    }

    class ActivityAnalyticsWindowQmlTest final : public QObject {
        Q_OBJECT

      private slots:
        void initTestCase() {
            const QDir root = repositoryRoot();
            const QUrl themeUrl =
                QUrl::fromLocalFile(root.filePath(QStringLiteral("app/desktop/qml/Theme.qml")));
            QVERIFY(qmlRegisterSingletonType(themeUrl, "SsaConsultaRapida", 1, 0, "Theme") >= 0);

            const QDir analytics(root.filePath(QStringLiteral("app/desktop/qml/analytics")));
            for (const auto& registration : kAnalyticsTypes) {
                const QUrl url = QUrl::fromLocalFile(
                    analytics.filePath(QString::fromUtf8(registration.fileName)));
                QVERIFY2(qmlRegisterType(url, "SsaConsultaRapida", 1, 0, registration.typeName) >=
                             0,
                         registration.typeName);
            }
            const QDir components(root.filePath(QStringLiteral("app/desktop/qml/components")));
            for (const auto& registration : kControlTypes) {
                const QUrl url = QUrl::fromLocalFile(
                    components.filePath(QString::fromUtf8(registration.fileName)));
                QVERIFY2(qmlRegisterType(url, "SsaConsultaRapida", 1, 0, registration.typeName) >=
                             0,
                         registration.typeName);
            }
        }

        void import_invalidation_reloads_an_open_window_and_keeps_selections() {
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QVERIFY2(object != nullptr, qPrintable(error));
            auto* custom = object->findChild<QObject*>(QStringLiteral("analyticsCustomAnalysis"));
            QVERIFY(custom != nullptr);
            QVERIFY(invoke(*object, "open"));
            viewModel.completeWarningLoad(14);
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.dashboardRequestCount(), 1, 1000);
            QVERIFY(invoke(*object, "selectTab", 1));
            QTRY_VERIFY_WITH_TIMEOUT(viewModel.dimensionRequestCount() == 1 && !viewModel.loading(),
                                     1000);
            QVERIFY(invoke(*custom, "selectDivision", QStringLiteral("SMM")));
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.loading(), 1000);
            viewModel.holdDimensionRequests();
            const int dimensionsBefore = viewModel.dimensionRequestCount();

            viewModel.invalidateAfterImport();

            QTRY_COMPARE_WITH_TIMEOUT(viewModel.dashboardRequestCount(), 2, 1000);
            QCOMPARE(viewModel.dimensionRequestCount(), dimensionsBefore + 1);
            QCOMPARE(custom->property("selectedDivisions").toStringList(),
                     QStringList{QStringLiteral("SMM")});
            viewModel.publishDimensionValues(
                {{QStringLiteral("divisions"),
                  QStringList{QStringLiteral("SMI"), QStringLiteral("SMM")}},
                 {QStringLiteral("sectors"), QStringList{}},
                 {QStringLiteral("people"), QStringList{}}});
            QCOMPARE(custom->property("selectedDivisions").toStringList(),
                     QStringList{QStringLiteral("SMM")});
        }

        void hidden_window_reloads_on_reopen_after_invalidation_or_a_cut_short_load() {
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QVERIFY2(object != nullptr, qPrintable(error));
            auto* window = qobject_cast<QQuickWindow*>(object.get());
            QVERIFY(window != nullptr);
            auto* custom = object->findChild<QObject*>(QStringLiteral("analyticsCustomAnalysis"));
            QVERIFY(custom != nullptr);
            QVERIFY(invoke(*object, "open"));
            viewModel.completeWarningLoad(14);
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.dashboardRequestCount(), 1, 1000);
            QVERIFY(invoke(*object, "selectTab", 1));
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.loading(), 1000);
            const int dimensionsBefore = viewModel.dimensionRequestCount();
            viewModel.holdDimensionRequests();

            // An import while the window is closed waits for the next open.
            window->close();
            QTRY_VERIFY_WITH_TIMEOUT(!window->isVisible(), 1000);
            viewModel.invalidateAfterImport();
            QTest::qWait(20);
            QCOMPARE(viewModel.dashboardRequestCount(), 1);
            QCOMPARE(viewModel.dimensionRequestCount(), dimensionsBefore);
            QVERIFY(invoke(*object, "open"));
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.dashboardRequestCount(), 2, 1000);
            QCOMPARE(viewModel.dimensionRequestCount(), dimensionsBefore + 1);
            viewModel.publishDimensionValues({{QStringLiteral("divisions"), QStringList{}},
                                              {QStringLiteral("sectors"), QStringList{}},
                                              {QStringLiteral("people"), QStringList{}}});

            // Closing cancels a running load; reopening asks for that one again, and only that.
            QVERIFY(invoke(*custom, "refreshDimensions"));
            QVERIFY(viewModel.loading());
            window->close();
            QTRY_VERIFY_WITH_TIMEOUT(!window->isVisible() && !viewModel.loading(), 1000);
            const int dimensionsAtClose = viewModel.dimensionRequestCount();
            QVERIFY(invoke(*object, "open"));
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.dimensionRequestCount(), dimensionsAtClose + 1,
                                      1000);
            QTest::qWait(20);
            QCOMPARE(viewModel.dashboardRequestCount(), 2);
            viewModel.publishDimensionValues({{QStringLiteral("divisions"), QStringList{}},
                                              {QStringLiteral("sectors"), QStringList{}},
                                              {QStringLiteral("people"), QStringList{}}});

            viewModel.startOtherKind();
            window->close();
            QTRY_VERIFY_WITH_TIMEOUT(!window->isVisible() && !viewModel.loading(), 1000);
            const int dimensionsAtSecondClose = viewModel.dimensionRequestCount();
            QVERIFY(invoke(*object, "open"));
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.dashboardRequestCount(), 3, 1000);
            QCOMPARE(viewModel.dimensionRequestCount(), dimensionsAtSecondClose);
        }

        void startup_serializes_latest_wins_requests_and_avoids_iso_week_53_default() {
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QVERIFY2(object != nullptr, qPrintable(error));
            auto* dashboard = object->findChild<QObject*>(QStringLiteral("analyticsDashboard"));
            auto* custom = object->findChild<QObject*>(QStringLiteral("analyticsCustomAnalysis"));
            QVERIFY(dashboard != nullptr);
            QVERIFY(custom != nullptr);

            QCOMPARE(viewModel.callOrder(), QStringList{QStringLiteral("warning-load")});
            QVERIFY(dashboard->setProperty("reportFirstYear", 2021));
            QVERIFY(dashboard->setProperty("reportLastYear", 2021));
            QVERIFY(custom->setProperty("firstYear", 2021));
            QVERIFY(custom->setProperty("lastYear", 2021));

            viewModel.completeWarningLoadWithoutValue();
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.dashboardRequestCount(), 1, 1000);
            const QVariantMap dashboardSelection = viewModel.lastDashboardSelection();
            QCOMPARE(dashboardSelection.value(QStringLiteral("reportLastYear")).toInt(), 2021);
            QVERIFY(dashboardSelection.value(QStringLiteral("reportLastWeek")).toInt() <= 52);
            QVERIFY(!dashboardSelection.contains(QStringLiteral("warningWindowDays")));
            QVERIFY(!viewModel.dashboardRequestedDuringTerminalSignal());
            QCOMPARE(viewModel.dimensionRequestCount(), 0);

            QVERIFY(invoke(*object, "selectTab", 1));
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.dimensionRequestCount(), 1, 1000);
            const QVariantMap dimensionSelection = viewModel.lastDimensionSelection();
            QCOMPARE(dimensionSelection.value(QStringLiteral("lastYear")).toInt(), 2021);
            QVERIFY(dimensionSelection.value(QStringLiteral("lastWeek")).toInt() <= 52);
            const QStringList expectedCallOrder{QStringLiteral("warning-load"),
                                                QStringLiteral("dashboard"),
                                                QStringLiteral("dimensions")};
            QCOMPARE(viewModel.callOrder(), expectedCallOrder);

            QVERIFY(invoke(*object, "selectTab", 0));
            QVERIFY(invoke(*object, "selectTab", 1));
            QCOMPARE(viewModel.dimensionRequestCount(), 1);
        }

        void custom_dimension_search_shows_names_and_keeps_raw_codes() {
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QVERIFY2(object != nullptr, qPrintable(error));
            auto* custom = object->findChild<QObject*>(QStringLiteral("analyticsCustomAnalysis"));
            auto* window = qobject_cast<QQuickWindow*>(object.get());
            QVERIFY(custom != nullptr);
            QVERIFY(window != nullptr);
            QVERIFY(invoke(*object, "selectTab", 1));

            auto* divisionList =
                findVisualChild(*window->contentItem(), QStringLiteral("analyticsDivisionList"));
            auto* sectorList =
                findVisualChild(*window->contentItem(), QStringLiteral("analyticsSectorList"));
            QVERIFY(divisionList != nullptr);
            QVERIFY(sectorList != nullptr);
            custom->setProperty("divisionSearchText", QStringLiteral("eletronica"));
            QTRY_COMPARE_WITH_TIMEOUT(divisionList->property("count").toInt(), 1, 1000);
            auto* division = findVisualChild(*window->contentItem(),
                                             QStringLiteral("analyticsDivisionOption-IEE"));
            QVERIFY(division != nullptr);
            QVERIFY(
                division->property("displayText")
                    .toString()
                    .contains(QStringLiteral("Departamento de Engenharia de Manutencao (SMI.DT)")));
            QCOMPARE(division->property("value").toString(), QStringLiteral("IEE"));

            custom->setProperty("sectorSearchText", QStringLiteral("protecao"));
            QTRY_COMPARE_WITH_TIMEOUT(sectorList->property("count").toInt(), 1, 1000);
            auto* sector = findVisualChild(*window->contentItem(),
                                           QStringLiteral("analyticsSectorOption-IEE1"));
            QVERIFY(sector != nullptr);
            QCOMPARE(sector->property("value").toString(), QStringLiteral("IEE1"));
        }

        // Owner rule 38 (text is never cut): "Atualizar painel" fits its button at the largest
        // font size (measured 2026-12-18: 107 px of text in 106).
        void dashboard_refresh_button_shows_its_text_whole_at_the_largest_font() {
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QVERIFY2(object != nullptr, qPrintable(error));
            auto* theme = engine.singletonInstance<QObject*>("SsaConsultaRapida", "Theme");
            QVERIFY(theme != nullptr);
            QVERIFY(theme->setProperty("fontSize", QStringLiteral("larger")));
            auto* window = qobject_cast<QQuickWindow*>(object.get());
            QVERIFY(window != nullptr);
            window->setGeometry(0, 0, 1180, 760);
            window->show();
            QVERIFY(waitForRenderedFrames(*window));
            auto* refresh = findVisualChild(*window->contentItem(),
                                            QStringLiteral("analyticsDashboardRefresh"));
            QVERIFY(refresh != nullptr);
            const auto* text = refresh->property("contentItem").value<QQuickItem*>();
            QVERIFY(text != nullptr);
            QVERIFY2(!text->property("truncated").toBool(),
                     qPrintable(QStringLiteral("text %1 px in a button of %2 px")
                                    .arg(text->implicitWidth())
                                    .arg(refresh->width())));
        }

        void warning_window_stays_empty_until_loaded_and_persists_explicit_value() {
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QVERIFY2(object != nullptr, qPrintable(error));
            auto* dashboard = object->findChild<QObject*>(QStringLiteral("analyticsDashboard"));
            QVERIFY(dashboard != nullptr);

            QCOMPARE(dashboard->property("warningText").toString(), QString{});
            QVERIFY(invoke(*dashboard, "saveWarning"));
            QCOMPARE(viewModel.warningSaveCount(), 0);

            viewModel.completeWarningLoad(14);
            QTRY_COMPARE_WITH_TIMEOUT(dashboard->property("warningText").toString(),
                                      QStringLiteral("14"), 1000);
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.dashboardRequestCount(), 1, 1000);
            QVERIFY(invoke(*dashboard, "setWarningText", QStringLiteral("21")));
            QVERIFY(invoke(*dashboard, "saveWarning"));
            QCOMPARE(viewModel.warningSaveCount(), 1);
            QCOMPARE(viewModel.warningWindowDays().toInt(), 21);
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.dashboardRequestCount(), 2, 1000);
            QVERIFY(!viewModel.dashboardRequestedDuringTerminalSignal());
        }

        void warning_load_failure_is_visible_and_explicit_save_recovers_dashboard() {
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QVERIFY2(object != nullptr, qPrintable(error));
            auto* dashboard = object->findChild<QObject*>(QStringLiteral("analyticsDashboard"));
            auto* errorLabel = object->findChild<QObject*>(QStringLiteral("analyticsErrorMessage"));
            QVERIFY(dashboard != nullptr);
            QVERIFY(errorLabel != nullptr);

            viewModel.failWarningLoad(QStringLiteral("Falha ao ler configuracao de alerta"));
            QTRY_VERIFY_WITH_TIMEOUT(errorLabel->property("visible").toBool(), 1000);
            QCOMPARE(errorLabel->property("text").toString(),
                     QStringLiteral("Falha ao ler configuracao de alerta"));
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.dashboardRequestCount(), 1, 1000);
            QVERIFY(!viewModel.dashboardRequestedDuringTerminalSignal());

            QVERIFY(invoke(*dashboard, "setWarningText", QStringLiteral("7")));
            QVERIFY(invoke(*dashboard, "saveWarning"));
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.dashboardRequestCount(), 2, 1000);
            QVERIFY(!viewModel.dashboardRequestedDuringTerminalSignal());
        }

        void custom_analysis_requires_explicit_person_and_preserves_executor_default() {
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QVERIFY2(object != nullptr, qPrintable(error));
            auto* custom = object->findChild<QObject*>(QStringLiteral("analyticsCustomAnalysis"));
            QVERIFY(custom != nullptr);

            QCOMPARE(custom->property("personRoleIndex").toInt(), 2);
            // Divisao and Pessoa checked (it was the combo index 2).
            QVERIFY(setBreakdown(*custom, true, false, true));
            QCOMPARE(custom->property("requiresExplicitPeople").toBool(), true);
            QCOMPARE(custom->property("canAnalyze").toBool(), false);

            QVERIFY(invoke(*custom, "selectDivision", QStringLiteral("SMI")));
            QVERIFY(invoke(*custom, "selectSector", QStringLiteral("SMIN")));
            QVERIFY(invoke(*custom, "selectPerson", QStringLiteral("Ana")));
            // Each selection reloads the cascading dimensions; Analisar waits for them.
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.loading(), 1000);
            QCOMPARE(custom->property("canAnalyze").toBool(), true);
            QVERIFY(invoke(*custom, "runAnalysis"));
            QCOMPARE(viewModel.customRequestCount(), 1);
            QCOMPARE(viewModel.lastCustomSelection().value(QStringLiteral("people")).toStringList(),
                     QStringList{QStringLiteral("Ana")});
            QVERIFY(viewModel.dimensionRequestCount() >= 2);
            QCOMPARE(viewModel.lastDimensionSelection()
                         .value(QStringLiteral("divisions"))
                         .toStringList(),
                     QStringList{QStringLiteral("SMI")});
        }

        void executed_by_person_preset_fills_current_dimension_values_without_running() {
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QVERIFY2(object != nullptr, qPrintable(error));
            auto* custom = object->findChild<QObject*>(QStringLiteral("analyticsCustomAnalysis"));
            QVERIFY(custom != nullptr);
            auto* window = qobject_cast<QQuickWindow*>(object.get());
            QVERIFY(window != nullptr);
            window->setGeometry(0, 0, 1180, 760);
            QVERIFY(invoke(*object, "selectTab", 1));
            window->show();
            QVERIFY(waitForRenderedFrames(*window));
            auto* button = findVisualChild(*window->contentItem(),
                                           QStringLiteral("analyticsExecutedByPerson"));
            QVERIFY(button != nullptr);
            QTRY_VERIFY_WITH_TIMEOUT(button->width() > 0 && button->height() > 0, 1000);
            auto* controls = findVisualChild(*window->contentItem(),
                                             QStringLiteral("analyticsCustomActionControls"));
            QVERIFY(controls != nullptr);
            const qreal buttonX = button->mapToItem(controls, QPointF{}).x();
            controls->setProperty(
                "contentX", std::max<qreal>(0, buttonX + button->width() - controls->width()));
            QTRY_VERIFY_WITH_TIMEOUT(button->mapToItem(controls, QPointF{}).x() >= 0 &&
                                         button->mapToItem(controls, QPointF{}).x() +
                                                 button->width() <=
                                             controls->width(),
                                     1000);

            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.loading(), 1000);
            viewModel.holdDimensionRequests();
            const int requestsBefore = viewModel.customRequestCount();
            const int dimensionsBefore = viewModel.dimensionRequestCount();
            QVERIFY(QMetaObject::invokeMethod(button, "click", Qt::DirectConnection));

            QTRY_COMPARE_WITH_TIMEOUT(viewModel.dimensionRequestCount(), dimensionsBefore + 1,
                                      1000);
            QCOMPARE(viewModel.customRequestCount(), requestsBefore);
            viewModel.publishDimensionValues(
                {{QStringLiteral("divisions"), QStringList{QStringLiteral("SMM")}},
                 {QStringLiteral("sectors"), QStringList{QStringLiteral("SMM1")}},
                 {QStringLiteral("people"),
                  QStringList{QStringLiteral("Ana Atual"), QStringLiteral("Bruno Atual")}}});

            // The preset fills the selection from the fresh dimensions; the user runs it.
            const QStringList expectedPeople{QStringLiteral("Ana Atual"),
                                             QStringLiteral("Bruno Atual")};
            QTRY_COMPARE_WITH_TIMEOUT(custom->property("selectedPeople").toStringList(),
                                      expectedPeople, 1000);
            QCOMPARE(custom->property("selectedSectors").toStringList(),
                     QStringList{QStringLiteral("SMM1")});
            QTest::qWait(50);
            QCOMPARE(viewModel.customRequestCount(), requestsBefore);

            QVERIFY(invoke(*custom, "runAnalysis"));
            QCOMPARE(viewModel.customRequestCount(), requestsBefore + 1);
            const QVariantMap selection = viewModel.lastCustomSelection();
            QCOMPARE(selection.value(QStringLiteral("sectors")).toStringList(),
                     QStringList{QStringLiteral("SMM1")});
            QCOMPARE(selection.value(QStringLiteral("people")).toStringList(), expectedPeople);
        }

        void canceling_the_first_warning_load_does_not_strand_the_dashboard() {
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QVERIFY2(object != nullptr, qPrintable(error));
            QVERIFY(invoke(*object, "open"));
            QCOMPARE(viewModel.warningLoadCount(), 1);
            QCOMPARE(viewModel.dashboardRequestCount(), 0);

            // "Cancelar" during the first warning-window load, then "Salvar alerta".
            viewModel.cancel();
            QVERIFY(viewModel.saveWarningWindowDays(21));

            QTRY_COMPARE_WITH_TIMEOUT(viewModel.dashboardRequestCount(), 1, 1000);
            QCOMPARE(viewModel.lastDashboardSelection()
                         .value(QStringLiteral("warningWindowDays"))
                         .toInt(),
                     21);
        }

        // Review 2026-12-24: a year without a week 53 takes the week back to 52, on the field and
        // in the request; the request of 2027-W53 was refused.
        void dashboard_year_without_a_week_53_moves_the_week_to_52() {
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QVERIFY2(object != nullptr, qPrintable(error));
            auto* dashboard = object->findChild<QObject*>(QStringLiteral("analyticsDashboard"));
            QVERIFY(dashboard != nullptr);
            viewModel.completeWarningLoadWithoutValue();
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.dashboardRequestCount(), 1, 1000);

            for (const QString& side : {QStringLiteral("First"), QStringLiteral("Last")}) {
                auto* year = object->findChild<QObject*>(
                    QStringLiteral("analyticsDashboard%1Year").arg(side));
                auto* week = object->findChild<QObject*>(
                    QStringLiteral("analyticsDashboard%1Week").arg(side));
                QVERIFY2(year != nullptr && week != nullptr, qPrintable(side));
                const auto weekName = QStringLiteral("report%1Week").arg(side);
                QVERIFY(dashboard->setProperty(qPrintable(weekName), 53));
                QCOMPARE(week->property("value").toInt(), 53);

                const int requests = viewModel.dashboardRequestCount();
                QVERIFY(year->setProperty("value", 2027));
                QVERIFY(QMetaObject::invokeMethod(year, "valueModified", Qt::DirectConnection));

                QCOMPARE(dashboard->property(qPrintable(weekName)).toInt(), 52);
                QCOMPARE(week->property("to").toInt(), 52);
                QCOMPARE(week->property("value").toInt(), 52);
                QTRY_COMPARE_WITH_TIMEOUT(viewModel.dashboardRequestCount(), requests + 1, 1000);
                QCOMPARE(viewModel.lastDashboardSelection().value(weekName).toInt(), 52);
            }
        }

        void reopening_after_a_month_turn_lets_both_tabs_reach_the_new_month() {
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QVERIFY2(object != nullptr, qPrintable(error));
            auto* dashboard = object->findChild<QObject*>(QStringLiteral("analyticsDashboard"));
            auto* custom = object->findChild<QObject*>(QStringLiteral("analyticsCustomAnalysis"));
            QVERIFY(dashboard != nullptr);
            QVERIFY(custom != nullptr);
            QVERIFY(invoke(*object, "open"));
            QVERIFY(!dashboard->property("canNavigateNextMonth").toBool());

            viewModel.completeAnotherMonth();
            QVERIFY(invoke(*object, "open"));

            QVERIFY(dashboard->property("canNavigateNextMonth").toBool());
            QVERIFY(invoke(*dashboard, "nextMonth"));
            QCOMPARE(dashboard->property("periodMonth").toInt(), 8);
            // [2026-12-09] The custom tab has no month arrows any more (owner: "Mes inicial" /
            // "Mes final"); a month box reads the running week each time, so any month up to
            // the running one is reached without a reopening.
            QCOMPARE(custom->property("canNavigateNextMonth"), QVariant{});
        }

        void quick_preset_never_runs_when_another_request_kind_ends() {
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QVERIFY2(object != nullptr, qPrintable(error));
            auto* button = object->findChild<QObject*>(QStringLiteral("analyticsExecutedByPerson"));
            QVERIFY(button != nullptr);
            QVERIFY(invoke(*object, "selectTab", 1));
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.loading(), 1000);
            viewModel.holdDimensionRequests();
            const int requestsBefore = viewModel.customRequestCount();
            QVERIFY(QMetaObject::invokeMethod(button, "click", Qt::DirectConnection));

            // The dashboard starts while the preset waits; the dimensions finish first.
            viewModel.startOtherKind();
            viewModel.publishDimensionValues(
                {{QStringLiteral("divisions"), QStringList{QStringLiteral("SMM")}},
                 {QStringLiteral("sectors"), QStringList{QStringLiteral("SMM1")}},
                 {QStringLiteral("people"), QStringList{QStringLiteral("Ana Atual")}}});
            viewModel.completeOtherKind();
            QTest::qWait(20);

            // The dashboard result used to resume the preset into a run; it no longer does.
            QCOMPARE(viewModel.customRequestCount(), requestsBefore);
        }

        void removed_sector_refreshes_people_before_pruning_them() {
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QVERIFY2(object != nullptr, qPrintable(error));
            auto* custom = object->findChild<QObject*>(QStringLiteral("analyticsCustomAnalysis"));
            QVERIFY(custom != nullptr);
            QVERIFY(invoke(*object, "selectTab", 1));
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.loading(), 1000);
            QVERIFY(invoke(*custom, "selectSector", QStringLiteral("SMIN")));
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.loading(), 1000);
            QVERIFY(invoke(*custom, "selectPerson", QStringLiteral("Ana")));
            viewModel.holdDimensionRequests();
            const int dimensionsBefore = viewModel.dimensionRequestCount();

            // An import moved Ana's only SSA from SMIN to SMIT; the people list still used SMIN.
            // Owner 2026-12-08 (questionnaire item 4): nothing deleted without a warning. Assumed
            // reading of it: the sector the new list lacks stays checked, shown as without data
            // (the look: design recommendation, pending owner questionnaire A-Q1), and nothing is
            // asked again (it was pruned and the lists asked once more).
            viewModel.publishDimensionValues(
                {{QStringLiteral("divisions"), QStringList{QStringLiteral("SMI")}},
                 {QStringLiteral("sectors"), QStringList{QStringLiteral("SMIT")}},
                 {QStringLiteral("people"), QStringList{}}});

            QCOMPARE(viewModel.dimensionRequestCount(), dimensionsBefore);
            QCOMPARE(custom->property("selectedSectors").toStringList(),
                     QStringList{QStringLiteral("SMIN")});
            QCOMPARE(custom->property("selectedPeople").toStringList(),
                     QStringList{QStringLiteral("Ana")});
            viewModel.publishDimensionValues(
                {{QStringLiteral("divisions"), QStringList{QStringLiteral("SMI")}},
                 {QStringLiteral("sectors"), QStringList{QStringLiteral("SMIT")}},
                 {QStringLiteral("people"), QStringList{QStringLiteral("Ana")}}});
            QCOMPARE(custom->property("selectedPeople").toStringList(),
                     QStringList{QStringLiteral("Ana")});
        }

        void custom_chart_hides_only_all_zero_categories_and_lists_known_zeros() {
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QVERIFY2(object != nullptr, qPrintable(error));
            QVERIFY(invoke(*object, "selectTab", 1));

            viewModel.publishCustomSeries({
                {QStringLiteral("categories"),
                 QStringList{QStringLiteral("Zero"), QStringLiteral("Unknown"),
                             QStringLiteral("Mixed")}},
                {QStringLiteral("series"),
                 QVariantList{
                     QVariantMap{{QStringLiteral("name"), QStringLiteral("first")},
                                 {QStringLiteral("values"), QVariantList{0.0, 0.0, 0.0}},
                                 {QStringLiteral("trendValues"), QVariantList{5.0, 5.0, 5.0}}},
                     QVariantMap{{QStringLiteral("name"), QStringLiteral("second")},
                                 {QStringLiteral("values"), QVariantList{0.0, QVariant{}, 2.0}},
                                 {QStringLiteral("trendValues"), QVariantList{}}},
                 }},
                {QStringLiteral("subtitle"), QString{}},
                {QStringLiteral("qualityText"), QString{}},
                {QStringLiteral("available"), true},
            });

            auto* custom = object->findChild<QObject*>(QStringLiteral("analyticsCustomAnalysis"));
            auto* chart = object->findChild<QObject*>(QStringLiteral("customAnalysisChart"));
            auto* customFlick = object->findChild<QObject*>(QStringLiteral("analyticsCustomFlick"));
            auto* zeroTable =
                object->findChild<QObject*>(QStringLiteral("analyticsZeroValuesTable"));
            auto* zeroExport =
                object->findChild<QObject*>(QStringLiteral("analyticsExportZeroCsv"));
            QVERIFY(custom != nullptr);
            QVERIFY(chart != nullptr);
            QVERIFY(customFlick != nullptr);
            QVERIFY(zeroTable != nullptr);
            QVERIFY(zeroExport != nullptr);

            custom->setProperty("hideZeroCategories", true);
            custom->setProperty("listZeroValues", true);
            QTRY_COMPARE_WITH_TIMEOUT(chart->property("hiddenZeroCategoryCount").toInt(), 1, 1000);
            const QVariantList categories = chart->property("categories").toList();
            QCOMPARE(categories.size(), 2);
            QCOMPARE(categories.at(0).toString(), QStringLiteral("Unknown"));
            QCOMPARE(categories.at(1).toString(), QStringLiteral("Mixed"));
            const QVariantList zeroRows = chart->property("zeroRows").toList();
            QCOMPARE(zeroRows.size(), 4);
            QCOMPARE(zeroTable->property("rows").toList().size(), 4);
            QVERIFY(zeroTable->property("visible").toBool());
            QVERIFY(zeroExport->property("enabled").toBool());

            auto* window = qobject_cast<QQuickWindow*>(object.get());
            QVERIFY(window != nullptr);
            window->setGeometry(0, 0, 1580, 940);
            window->show();
            QVERIFY(waitForRenderedFrames(*window));
            const qreal maximumContentY =
                std::max<qreal>(0, customFlick->property("contentHeight").toReal() -
                                       customFlick->property("height").toReal());
            customFlick->setProperty("contentY", maximumContentY);
            QTRY_VERIFY_WITH_TIMEOUT(!window->grabWindow().isNull(), 1000);
            const QImage image = window->grabWindow();
            QVERIFY(image.save(
                QDir(QCoreApplication::applicationDirPath())
                    .filePath(QStringLiteral("activity-analytics-custom-report-1580x940.png"))));
        }

        void custom_chart_hides_zero_series_from_bars_and_legend() {
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QVERIFY2(object != nullptr, qPrintable(error));
            QVERIFY(invoke(*object, "selectTab", 1));

            viewModel.publishCustomSeries({
                {QStringLiteral("categories"),
                 QStringList{QStringLiteral("IEE2"), QStringLiteral("IEE3")}},
                {QStringLiteral("series"),
                 QVariantList{
                     QVariantMap{{QStringLiteral("name"), QStringLiteral("Ana")},
                                 {QStringLiteral("values"), QVariantList{3.0, 0.0}},
                                 {QStringLiteral("trendValues"), QVariantList{1.0, 1.0}}},
                     QVariantMap{{QStringLiteral("name"), QStringLiteral("Bia")},
                                 {QStringLiteral("values"), QVariantList{0.0, 0.0}},
                                 {QStringLiteral("trendValues"), QVariantList{2.0, 2.0}}},
                     QVariantMap{{QStringLiteral("name"), QStringLiteral("Caio")},
                                 {QStringLiteral("values"), QVariantList{QVariant{}, 2.0}},
                                 {QStringLiteral("trendValues"), QVariantList{}}},
                 }},
                {QStringLiteral("trendValues"),
                 QVariantList{QVariantList{1.0, 1.0}, QVariantList{2.0, 2.0}, QVariantList{}}},
                {QStringLiteral("subtitle"), QString{}},
                {QStringLiteral("qualityText"), QString{}},
                {QStringLiteral("available"), true},
            });

            auto* custom = object->findChild<QObject*>(QStringLiteral("analyticsCustomAnalysis"));
            auto* chart = object->findChild<QObject*>(QStringLiteral("customAnalysisChart"));
            QVERIFY(custom != nullptr);
            QVERIFY(chart != nullptr);
            auto* canvas = chart->findChild<QObject*>(QStringLiteral("analyticsChartCanvas"));
            QVERIFY(canvas != nullptr);
            const auto names = [chart](const char* property) {
                QStringList result;
                for (const auto& entry : chart->property(property).toList()) {
                    result.push_back(entry.toMap().value(QStringLiteral("name")).toString());
                }
                return result;
            };
            const QStringList everyone{QStringLiteral("Ana"), QStringLiteral("Bia"),
                                       QStringLiteral("Caio")};
            const QStringList withValues{QStringLiteral("Ana"), QStringLiteral("Caio")};
            QCOMPARE(names("series"), everyone);
            QCOMPARE(names("legendEntries"), everyone);

            // Owner 2026-12-07 (P154 6): series have their own option (was hideZeroCategories).
            custom->setProperty("hideZeroSeries", true);

            QTRY_COMPARE_WITH_TIMEOUT(names("series"), withValues, 1000);
            QCOMPARE(names("legendEntries"), withValues);
            QStringList headers;
            for (const auto& header : chart->property("tableHeaders").toList()) {
                headers.push_back(header.toString());
            }
            QCOMPARE(headers, withValues);
            QCOMPARE(canvas->property("seriesCount").toInt(), 2);
            QCOMPARE(chart->property("trendValues").toList().size(), 2);
            // Both sectors still have a value, so no category leaves with the series.
            QCOMPARE(chart->property("categories").toList().size(), 2);
            const QVariantList rows = chart->property("tableRows").toList();
            QCOMPARE(rows.size(), 2);
            QCOMPARE(rows.at(0).toMap().value(QStringLiteral("values")).toStringList(),
                     (QStringList{QStringLiteral("3"), QStringLiteral("Sem dado")}));

            custom->setProperty("hideZeroSeries", false);
            QTRY_COMPARE_WITH_TIMEOUT(names("legendEntries"), everyone, 1000);
        }

        // Owner 2026-12-07 (P154 6): "Ocultar categorias" no longer hides series and "Ocultar
        // series" no longer hides categories.
        void custom_chart_hides_zero_categories_and_zero_series_apart() {
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QVERIFY2(object != nullptr, qPrintable(error));
            QVERIFY(invoke(*object, "selectTab", 1));
            viewModel.publishCustomSeries({
                {QStringLiteral("categories"),
                 QStringList{QStringLiteral("IEE1"), QStringLiteral("IEE3")}},
                {QStringLiteral("series"),
                 QVariantList{
                     QVariantMap{{QStringLiteral("name"), QStringLiteral("Ana")},
                                 {QStringLiteral("values"), QVariantList{0.0, 4.0}}},
                     QVariantMap{{QStringLiteral("name"), QStringLiteral("Bia")},
                                 {QStringLiteral("values"), QVariantList{0.0, QVariant{}}}},
                 }},
                {QStringLiteral("trendValues"), QVariantList{QVariantList{}, QVariantList{}}},
                {QStringLiteral("subtitle"), QString{}},
                {QStringLiteral("qualityText"), QString{}},
                {QStringLiteral("available"), true},
            });
            auto* custom = object->findChild<QObject*>(QStringLiteral("analyticsCustomAnalysis"));
            auto* chart = object->findChild<QObject*>(QStringLiteral("customAnalysisChart"));
            auto* seriesCheck =
                object->findChild<QObject*>(QStringLiteral("analyticsHideZeroSeries"));
            QVERIFY(custom != nullptr && chart != nullptr && seriesCheck != nullptr);
            const auto names = [chart] {
                QStringList result;
                for (const auto& entry : chart->property("series").toList()) {
                    result.push_back(entry.toMap().value(QStringLiteral("name")).toString());
                }
                return result;
            };
            const QStringList everyone{QStringLiteral("Ana"), QStringLiteral("Bia")};

            custom->setProperty("hideZeroCategories", true);
            QTRY_COMPARE_WITH_TIMEOUT(chart->property("categories").toList().size(), 1, 1000);
            QCOMPARE(names(), everyone);

            custom->setProperty("hideZeroCategories", false);
            QVERIFY(QMetaObject::invokeMethod(seriesCheck, "toggle"));
            QVERIFY(QMetaObject::invokeMethod(seriesCheck, "toggled"));
            QTRY_COMPARE_WITH_TIMEOUT(names(), QStringList{QStringLiteral("Ana")}, 1000);
            QVERIFY(custom->property("hideZeroSeries").toBool());
            QCOMPARE(chart->property("categories").toList().size(), 2);
        }

        // Review 2026-12-07; fix not asked to the
        // owner: with the people only in their sectors, a sector of zeros and gaps of people
        // outside it is still a sector without occurrences.
        void custom_chart_hides_a_sector_of_zeros_and_people_outside_it() {
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QVERIFY2(object != nullptr, qPrintable(error));
            QVERIFY(invoke(*object, "selectTab", 1));
            const auto publish = [&viewModel](const bool gapsAreNoOccurrence) {
                viewModel.publishCustomSeries({
                    {QStringLiteral("categories"),
                     QStringList{QStringLiteral("IEE1"), QStringLiteral("IEE2"),
                                 QStringLiteral("IEE3")}},
                    {QStringLiteral("series"),
                     QVariantList{
                         QVariantMap{
                             {QStringLiteral("name"), QStringLiteral("Ana")},
                             {QStringLiteral("values"), QVariantList{QVariant{}, QVariant{}, 4.0}}},
                         QVariantMap{
                             {QStringLiteral("name"), QStringLiteral("Bia")},
                             {QStringLiteral("values"), QVariantList{0.0, QVariant{}, QVariant{}}}},
                     }},
                    {QStringLiteral("trendValues"), QVariantList{QVariantList{}, QVariantList{}}},
                    {QStringLiteral("subtitle"), QString{}},
                    {QStringLiteral("qualityText"), QString{}},
                    {QStringLiteral("available"), true},
                    {QStringLiteral("gapsAreNoOccurrence"), gapsAreNoOccurrence},
                });
            };
            auto* custom = object->findChild<QObject*>(QStringLiteral("analyticsCustomAnalysis"));
            auto* chart = object->findChild<QObject*>(QStringLiteral("customAnalysisChart"));
            QVERIFY(custom != nullptr && chart != nullptr);
            custom->setProperty("hideZeroCategories", true);

            publish(true);
            QTRY_COMPARE_WITH_TIMEOUT(chart->property("categories").toList().size(), 1, 1000);
            QCOMPARE(chart->property("categories").toList().at(0).toString(),
                     QStringLiteral("IEE3"));
            QCOMPARE(chart->property("hiddenZeroCategoryCount").toInt(), 2);

            // A gap of a missing capture keeps its category, as before.
            publish(false);
            QTRY_COMPARE_WITH_TIMEOUT(chart->property("categories").toList().size(), 3, 1000);
        }

        void custom_chart_legend_with_many_people_fits_inside_the_card() {
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QVERIFY2(object != nullptr, qPrintable(error));
            QVERIFY(invoke(*object, "selectTab", 1));

            QVariantList series;
            for (int person = 1; person <= 12; ++person) {
                // The first name is far longer than any real one, to force the elide.
                const QString name =
                    QStringLiteral("Pessoa Com Nome Bastante Comprido Numero %1").arg(person) +
                    (person == 1 ? QString(600, QLatin1Char('x')) : QString{});
                series.push_back(
                    QVariantMap{{QStringLiteral("name"), name},
                                {QStringLiteral("values"), QVariantList{person, QVariant{}}},
                                {QStringLiteral("trendValues"), QVariantList{}}});
            }
            viewModel.publishCustomSeries({
                {QStringLiteral("categories"),
                 QStringList{QStringLiteral("IEE2"), QStringLiteral("IEE3")}},
                {QStringLiteral("series"), series},
                {QStringLiteral("subtitle"), QString{}},
                {QStringLiteral("qualityText"), QString{}},
                {QStringLiteral("available"), true},
            });

            auto* window = qobject_cast<QQuickWindow*>(object.get());
            QVERIFY(window != nullptr);
            window->setGeometry(0, 0, 1580, 940);
            window->show();
            QVERIFY(waitForRenderedFrames(*window));
            auto* chart = object->findChild<QQuickItem*>(QStringLiteral("customAnalysisChart"));
            QVERIFY(chart != nullptr);
            auto* legend = findVisualChild(*chart, QStringLiteral("analyticsChartLegend"));
            QVERIFY(legend != nullptr);
            QTRY_VERIFY_WITH_TIMEOUT(chart->property("legendOverflowHeight").toReal() > 0, 1000);
            QTRY_COMPARE_WITH_TIMEOUT(chart->height(), chart->implicitHeight(), 1000);

            const qreal legendBottom = legend->mapToItem(chart, QPointF(0, legend->height())).y();
            QStringList colors;
            for (const auto& entry : chart->property("legendEntries").toList()) {
                colors.push_back(entry.toMap().value(QStringLiteral("color")).toString());
            }
            colors.removeDuplicates();
            qreal widestEntry = 0;
            const auto flows = legend->childItems();
            QVERIFY(!flows.isEmpty());
            for (const auto* entry : flows.constFirst()->childItems()) {
                widestEntry = std::max(widestEntry, entry->x() + entry->width());
            }
            qInfo() << "custom chart legend: card" << chart->width() << "x" << chart->height()
                    << "legend" << legend->width() << "x" << legend->height() << "bottom"
                    << legendBottom << "widest entry" << widestEntry << "colors" << colors.size();

            // Owner 2026-12-01: the custom chart is twice the 380 px of the other charts.
            QCOMPARE(chart->implicitHeight(),
                     760 + chart->property("legendOverflowHeight").toReal());
            QCOMPARE(legend->height(), legend->implicitHeight());
            QVERIFY(legendBottom <= chart->height());
            QVERIFY(widestEntry > 0);
            QVERIFY(widestEntry <= legend->width());
            QCOMPARE(colors.size(), 12);
        }

        // Owner 2026-12-01: readable text, a sharper export named after the title, and the legend
        // apart from the chart in the order the view model gives.
        void custom_chart_reads_larger_and_moves_the_legend_apart_on_request() {
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QVERIFY2(object != nullptr, qPrintable(error));
            QVERIFY(invoke(*object, "selectTab", 1));
            viewModel.publishCustomSeries({
                {QStringLiteral("categories"),
                 QStringList{QStringLiteral("IEE2"), QStringLiteral("IEE3")}},
                {QStringLiteral("series"),
                 QVariantList{QVariantMap{{QStringLiteral("name"), QStringLiteral("Ana")},
                                          {QStringLiteral("values"), QVariantList{0.0, 3.0}}},
                              QVariantMap{{QStringLiteral("name"), QStringLiteral("Bia")},
                                          {QStringLiteral("values"), QVariantList{2.0, 0.0}}}}},
                {QStringLiteral("subtitle"), QString{}},
                {QStringLiteral("qualityText"), QString{}},
                {QStringLiteral("available"), true},
            });

            auto* custom = object->findChild<QObject*>(QStringLiteral("analyticsCustomAnalysis"));
            auto* chart = object->findChild<QObject*>(QStringLiteral("customAnalysisChart"));
            auto* legendMode = object->findChild<QObject*>(QStringLiteral("analyticsLegendMode"));
            auto* apart =
                object->findChild<QObject*>(QStringLiteral("customAnalysisSeparateLegend"));
            QVERIFY(custom != nullptr && chart != nullptr && legendMode != nullptr &&
                    apart != nullptr);
            auto* canvas = chart->findChild<QObject*>(QStringLiteral("analyticsChartCanvas"));
            QVERIFY(canvas != nullptr);
            QCOMPARE(canvas->property("fontSize").toInt(), chart->property("fontSize").toInt());
            QVERIFY(chart->property("fontSize").toInt() > 10);
            QCOMPARE(chart->property("exportScale").toReal(), 3.0);
            const QString base = custom->property("exportBaseName").toString();
            QVERIFY2(base.startsWith(QStringLiteral("ssas-")) && !base.contains(QLatin1Char(' ')),
                     qPrintable(base));
            QVERIFY(chart->property("showLegend").toBool());
            QVERIFY(!apart->property("visible").toBool());

            legendMode->setProperty("currentIndex", 2); // apart, by division
            QTRY_VERIFY_WITH_TIMEOUT(!chart->property("showLegend").toBool(), 1000);
            QCOMPARE(chart->property("legendOverflowHeight").toReal(), 0.0);
            QCOMPARE(viewModel.lastLegendOrder, 1);
            // Owner 2026-12-08 (questionnaire item 5): the legend gets the three boxes of the
            // form in its request (it got the index of the old combo).
            for (const char* box : {"breakdownDivision", "breakdownSector", "breakdownPerson"}) {
                QCOMPARE(viewModel.lastLegendSelection.value(QString::fromUtf8(box)).toBool(),
                         custom->property(box).toBool());
            }
            const QVariantList entries = custom->property("separateLegendEntries").toList();
            QCOMPARE(entries.size(), 2);
            // The fake reverses; each person carries the first sector with SSAs.
            QCOMPARE(entries.at(0).toMap().value(QStringLiteral("name")).toString(),
                     QStringLiteral("Bia"));
            QCOMPARE(entries.at(0).toMap().value(QStringLiteral("sector")).toString(),
                     QStringLiteral("IEE2"));
            QCOMPARE(entries.at(1).toMap().value(QStringLiteral("sector")).toString(),
                     QStringLiteral("IEE3"));
            QVERIFY(apart->property("visible").toBool());
        }

        // Control list item 8: SSAs per division in a state, for one or more areas.
        // 2026-11-16, said to be the owner's (no written owner source, audit G1/G2 2026-12-08):
        // "Mes atual ate agora" is offered; picking the running or a later month shows its weeks
        // up to the current week and the combo shows the month applied; after "Ano ate agora"
        // (month 0) a year change no longer fails.
        // P120 (2026-11-25): under the owner's pt-BR locale the monthly period year read "2.026".
        void period_year_boxes_show_the_year_without_a_thousands_separator() {
            const QLocale previous;
            QLocale::setDefault(QLocale(QLocale::Portuguese, QLocale::Brazil));
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QLocale::setDefault(previous);
            QVERIFY2(object != nullptr, qPrintable(error));
            QVERIFY(invoke(*object, "open"));
            // 2026-12-09: the custom year of the month line is gone (owner: Mes inicial / Mes
            // final); its first year has the same box.
            for (const auto* name : {"analyticsDashboardPeriodYear", "analyticsCustomFirstYear"}) {
                auto* box = object->findChild<QObject*>(QString::fromLatin1(name));
                QVERIFY2(box != nullptr, name);
                const auto year = box->property("value").toInt();
                QVERIFY2(year >= 2000, name);
                QCOMPARE(box->property("displayText").toString(), QString::number(year));
            }
        }

        void custom_current_month_to_date_and_month_pick_update_the_weeks() {
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QVERIFY2(object != nullptr, qPrintable(error));
            auto* custom = object->findChild<QObject*>(QStringLiteral("analyticsCustomAnalysis"));
            auto* button =
                object->findChild<QObject*>(QStringLiteral("analyticsCustomCurrentMonthToDate"));
            // Owner 2026-12-09: "Mes final" in place of the month combo.
            auto* monthEnd = object->findChild<QObject*>(QStringLiteral("analyticsCustomMonthEnd"));
            QVERIFY(custom != nullptr);
            QVERIFY(button != nullptr);
            QVERIFY(monthEnd != nullptr);
            QVERIFY(invoke(*object, "open"));
            const auto current = viewModel.currentIsoWeekSelection();
            const auto currentMonth =
                viewModel.isoMonthSelection(current.value(QStringLiteral("year")).toInt(),
                                            current.value(QStringLiteral("month")).toInt());
            const auto checkCurrentMonthToDate = [&] {
                QCOMPARE(custom->property("periodMonth").toInt(),
                         current.value(QStringLiteral("month")).toInt());
                QCOMPARE(custom->property("firstWeek").toInt(),
                         currentMonth.value(QStringLiteral("firstWeek")).toInt());
                QCOMPARE(custom->property("lastWeek").toInt(),
                         current.value(QStringLiteral("lastWeek")).toInt());
                QCOMPARE(custom->property("periodScope").toInt(), 2);
            };

            QVERIFY(QMetaObject::invokeMethod(button, "click", Qt::DirectConnection));
            checkCurrentMonthToDate();

            // December of the running year is the running month or a later one: the range ends
            // at the running week and "Mes final" shows the running month.
            QVERIFY(monthEnd->setProperty("value", 12));
            QVERIFY(QMetaObject::invokeMethod(monthEnd, "valueModified", Qt::DirectConnection));
            checkCurrentMonthToDate();
            QTRY_COMPARE_WITH_TIMEOUT(monthEnd->property("value").toInt(),
                                      current.value(QStringLiteral("month")).toInt(), 1000);

            // Ano ate agora leaves month 0; a past year then starts at its January.
            QVERIFY(invoke(*custom, "applyYearToDate"));
            QCOMPARE(custom->property("periodMonth").toInt(), 0);
            const int pastYear = current.value(QStringLiteral("year")).toInt() - 1;
            QVERIFY(QMetaObject::invokeMethod(custom, "applySelectedMonth", Qt::DirectConnection,
                                              Q_ARG(QVariant, pastYear), Q_ARG(QVariant, 0)));
            const auto january = viewModel.isoMonthSelection(pastYear, 1);
            QCOMPARE(custom->property("periodYear").toInt(), pastYear);
            QCOMPARE(custom->property("periodMonth").toInt(), 1);
            QCOMPARE(custom->property("firstWeek").toInt(),
                     january.value(QStringLiteral("firstWeek")).toInt());
            QCOMPARE(custom->property("lastWeek").toInt(),
                     january.value(QStringLiteral("lastWeek")).toInt());
        }

        void custom_state_filter_is_typed_and_sent_only_for_event_metrics() {
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QVERIFY2(object != nullptr, qPrintable(error));
            auto* custom = object->findChild<QObject*>(QStringLiteral("analyticsCustomAnalysis"));
            QVERIFY(custom != nullptr);
            auto* window = qobject_cast<QQuickWindow*>(object.get());
            QVERIFY(window != nullptr);
            window->setGeometry(0, 0, 1180, 760);
            QVERIFY(invoke(*object, "selectTab", 1));
            window->show();
            QVERIFY(waitForRenderedFrames(*window));
            auto* field =
                findVisualChild(*window->contentItem(), QStringLiteral("analyticsStateFilter"));
            QVERIFY(field != nullptr);
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.loading(), 1000);
            const qreal fieldLeft = field->mapToItem(window->contentItem(), QPointF{}).x();
            qInfo() << "state filter field: x" << fieldLeft << "width" << field->width() << "window"
                    << window->width();
            QVERIFY(fieldLeft >= 0 && fieldLeft + field->width() <= window->width());
            const auto hintFits = [field] {
                qInfo() << "state filter hint" << field->property("placeholderText").toString()
                        << field->property("smokeContentWidth").toReal() << "of"
                        << field->property("smokeAvailableWidth").toReal();
                return field->property("smokeContentWidth").toReal() <=
                       field->property("smokeAvailableWidth").toReal();
            };

            // Without a typed state the request carries no state key.
            QVERIFY(invoke(*custom, "setMetricIndex", 0));
            QVERIFY(invoke(*custom, "selectDivision", QStringLiteral("SMI")));
            QVERIFY(invoke(*custom, "selectDivision", QStringLiteral("SMM")));
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.loading(), 1000);
            QVERIFY(invoke(*custom, "runAnalysis"));
            QVERIFY(!viewModel.lastCustomSelection().contains(QStringLiteral("states")));

            QVERIFY(field->isEnabled());
            QVERIFY(hintFits());
            viewModel.publishCustomSeries(chartModel());
            window->requestActivate();
            QTRY_VERIFY_WITH_TIMEOUT(window->isActive(), 1000);
            field->forceActiveFocus();
            QTRY_VERIFY_WITH_TIMEOUT(field->hasActiveFocus(), 1000);
            for (const char typed : std::string_view{"adm, aad;see"}) {
                QTest::keyClick(window, typed);
            }

            // Typing a state drops the chart of the previous selection.
            QTRY_VERIFY_WITH_TIMEOUT(viewModel.property("customSeries").toMap().isEmpty(), 1000);
            const QStringList expectedStates{QStringLiteral("ADM"), QStringLiteral("AAD"),
                                             QStringLiteral("SEE")};
            QVERIFY(invoke(*custom, "runAnalysis"));
            const QVariantMap selection = viewModel.lastCustomSelection();
            QCOMPARE(selection.value(QStringLiteral("states")).toStringList(), expectedStates);
            QCOMPARE(selection.value(QStringLiteral("metric")).toInt(), 0);
            // Owner 2026-12-08 (questionnaire item 5): three boxes. Assumed reading (owner
            // questionnaire 2, block E2): the default is the box Divisao alone (it was the combo
            // index 0).
            QCOMPARE(selection.value(QStringLiteral("breakdownDivision")).toBool(), true);
            QCOMPARE(selection.value(QStringLiteral("breakdownSector")).toBool(), false);
            QCOMPARE(selection.value(QStringLiteral("breakdownPerson")).toBool(), false);
            QCOMPARE(selection.value(QStringLiteral("divisions")).toStringList(),
                     (QStringList{QStringLiteral("SMI"), QStringLiteral("SMM")}));

            // A stock metric (Pendentes) keeps the text but neither offers nor sends it.
            QVERIFY(invoke(*custom, "setMetricIndex", 6));
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.loading(), 1000);
            QVERIFY(!field->isEnabled());
            QCOMPARE(field->property("text").toString(), QStringLiteral("adm, aad;see"));
            QVERIFY(field->setProperty("text", QString{}));
            QVERIFY(hintFits());
            QVERIFY(field->setProperty("text", QStringLiteral("adm, aad;see")));
            QVERIFY(invoke(*custom, "runAnalysis"));
            QVERIFY(!viewModel.lastCustomSelection().contains(QStringLiteral("states")));

            QVERIFY(invoke(*custom, "setMetricIndex", 7));
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.loading(), 1000);
            QVERIFY(field->isEnabled());
            QVERIFY(invoke(*custom, "runAnalysis"));
            QCOMPARE(viewModel.lastCustomSelection().value(QStringLiteral("states")).toStringList(),
                     expectedStates);

            // The narrow grid (four columns) keeps the field inside the window.
            window->setGeometry(0, 0, 900, 760);
            QVERIFY(waitForRenderedFrames(*window));
            QTRY_VERIFY_WITH_TIMEOUT(field->mapToItem(window->contentItem(), QPointF{}).x() +
                                             field->width() <=
                                         window->width(),
                                     1000);
            qInfo() << "state filter field at 900: x"
                    << field->mapToItem(window->contentItem(), QPointF{}).x() << "width"
                    << field->width();
            QVERIFY(field->width() >= 117);
        }

        void custom_state_chooser_writes_the_field_and_an_unknown_code_blocks_the_chart() {
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QVERIFY2(object != nullptr, qPrintable(error));
            auto* custom = object->findChild<QObject*>(QStringLiteral("analyticsCustomAnalysis"));
            QVERIFY(custom != nullptr);
            auto* window = qobject_cast<QQuickWindow*>(object.get());
            QVERIFY(window != nullptr);
            window->setGeometry(0, 0, 1180, 760);
            QVERIFY(invoke(*object, "selectTab", 1));
            window->show();
            QVERIFY(waitForRenderedFrames(*window));
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.loading(), 1000);
            auto* field =
                findVisualChild(*window->contentItem(), QStringLiteral("analyticsStateFilter"));
            auto* button = findVisualChild(*window->contentItem(),
                                           QStringLiteral("analyticsStateChooserButton"));
            // Owner 2026-12-08 (questionnaire items 1 and 2): the red line under the field became
            // the double outline of the field, with its hint.
            auto* warning = findVisualChild(*window->contentItem(),
                                            QStringLiteral("analyticsStateFilterRequired"));
            QVERIFY(field != nullptr && button != nullptr && warning != nullptr);
            QVERIFY(invoke(*custom, "setMetricIndex", 0));
            QVERIFY(invoke(*custom, "selectDivision", QStringLiteral("SMI")));
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.loading(), 1000);

            // Owner item 8 (e): a typed code outside the catalog is named and blocks the chart.
            QVERIFY(invoke(*custom, "setStateFilterText", QStringLiteral("see, xyz")));
            QCOMPARE(custom->property("unknownStateCodes").toStringList(),
                     QStringList{QStringLiteral("XYZ")});
            QTRY_VERIFY_WITH_TIMEOUT(warning->isVisible(), 1000);
            QVERIFY(warning->property("hint").toString().contains(QStringLiteral("XYZ")));
            QVERIFY(!custom->property("canAnalyze").toBool());
            QVERIFY(invoke(*custom, "runAnalysis"));
            QCOMPARE(viewModel.customRequestCount(), 0);

            // Item 8 (a): "..." lists the catalog situations under the button, inside the window.
            const auto clickAt = [window](QQuickItem* item) {
                QTest::mouseClick(
                    window, Qt::LeftButton, Qt::NoModifier,
                    item->mapToScene(QPointF{item->width() / 2, item->height() / 2}).toPoint());
            };
            clickAt(button);
            auto* chooser = custom->findChild<QObject*>(QStringLiteral("analyticsStateChooser"));
            QVERIFY(chooser != nullptr);
            QTRY_VERIFY_WITH_TIMEOUT(chooser->property("opened").toBool(), 1000);
            auto* list = findVisualChild(*window->contentItem(),
                                         QStringLiteral("analyticsStateChooserList"));
            QVERIFY(list != nullptr);
            QTRY_COMPARE_WITH_TIMEOUT(
                list->property("count").toInt(),
                static_cast<int>(FakeAnalyticsViewModel::stateOptions().size()), 1000);
            const QRectF buttonRect{button->mapToScene(QPointF{}), button->size()};
            const QRectF popupRect{chooser->property("x").toReal(), chooser->property("y").toReal(),
                                   chooser->property("width").toReal(),
                                   chooser->property("height").toReal()};
            qInfo() << "state chooser" << popupRect << "button" << buttonRect << "list"
                    << list->implicitHeight() << list->height()
                    << list->property("contentHeight").toReal() << list->width();
            QVERIFY(popupRect.top() >= buttonRect.bottom());
            QCOMPARE(popupRect.right(), buttonRect.right());
            QVERIFY(popupRect.bottom() <= window->height());
            // Every row fits: no scroll for four codes, and the widest text is not cut.
            QTRY_VERIFY_WITH_TIMEOUT(list->height() > 0 &&
                                         list->property("contentHeight").toReal() <= list->height(),
                                     1000);
            auto* see = findVisualChild(*list, QStringLiteral("analyticsStateOption-SEE"));
            auto* ste = findVisualChild(*list, QStringLiteral("analyticsStateOption-STE"));
            auto* adm = findVisualChild(*list, QStringLiteral("analyticsStateOption-ADM"));
            QVERIFY(see != nullptr && ste != nullptr && adm != nullptr);
            QVERIFY(see->property("checked").toBool());
            QVERIFY(!ste->property("checked").toBool());
            QCOMPARE(see->property("text").toString(), QStringLiteral("SEE - Servico em Execucao"));
            for (auto* option : {see, ste, adm}) {
                auto* text = option->property("contentItem").value<QQuickItem*>();
                QVERIFY(text != nullptr);
                QVERIFY2(!text->property("truncated").toBool(),
                         qPrintable(option->property("text").toString()));
            }

            // A pick adds or drops that code and keeps the others, the unknown one included.
            clickAt(ste);
            QTRY_COMPARE_WITH_TIMEOUT(field->property("text").toString(),
                                      QStringLiteral("SEE, XYZ, STE"), 1000);
            clickAt(see);
            QTRY_COMPARE_WITH_TIMEOUT(field->property("text").toString(),
                                      QStringLiteral("XYZ, STE"), 1000);
            QVERIFY(!custom->property("canAnalyze").toBool());
            auto* clear = findVisualChild(*window->contentItem(),
                                          QStringLiteral("analyticsStateChooserClear"));
            QVERIFY(clear != nullptr);
            clickAt(clear);
            QTRY_COMPARE_WITH_TIMEOUT(field->property("text").toString(), QString{}, 1000);
            QTRY_VERIFY_WITH_TIMEOUT(!warning->isVisible(), 1000);
            clickAt(adm);
            QTRY_COMPARE_WITH_TIMEOUT(field->property("text").toString(), QStringLiteral("ADM"),
                                      1000);
            QVERIFY(custom->property("canAnalyze").toBool());
            QVERIFY(invoke(*custom, "runAnalysis"));
            QCOMPARE(viewModel.lastCustomSelection().value(QStringLiteral("states")).toStringList(),
                     QStringList{QStringLiteral("ADM")});
            QVERIFY(QMetaObject::invokeMethod(chooser, "close"));

            // A stock metric neither offers the list nor checks the codes.
            QVERIFY(invoke(*custom, "setStateFilterText", QStringLiteral("xyz")));
            QVERIFY(invoke(*custom, "setMetricIndex", 6));
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.loading(), 1000);
            QVERIFY(!button->isEnabled());
            QVERIFY(custom->property("unknownStateCodes").toStringList().isEmpty());
            QVERIFY(!warning->isVisible());
        }

        // Owner 2026-12-10 (questionnaire P158, c): under the period fields one line names the ISO
        // weeks of the range and the Thursday of its first and of its last week; the ISO week
        // and the Thursday rule are behind a "?" beside "Periodo", as in the other areas. The
        // line never makes the box taller: the shortcuts beside it reach lower. Pictures of the
        // box and of the open help are saved first (p158 next to this test).
        void custom_period_line_names_the_thursdays_and_the_help_explains_them() {
            const auto restoreFont =
                qScopeGuard([font = QGuiApplication::font()] { QGuiApplication::setFont(font); });
            QFont applicationFont;
            applicationFont.setFamilies({QStringLiteral("Segoe UI"), QStringLiteral("DejaVu Sans"),
                                         QStringLiteral("Arial")});
            applicationFont.setPointSize(9);
            QGuiApplication::setFont(applicationFont);
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QVERIFY2(object != nullptr, qPrintable(error));
            auto* custom = object->findChild<QObject*>(QStringLiteral("analyticsCustomAnalysis"));
            auto* window = qobject_cast<QQuickWindow*>(object.get());
            QVERIFY(custom != nullptr && window != nullptr);
            QVERIFY(invoke(*object, "selectTab", 1));
            window->show();
            const QDir folder(QCoreApplication::applicationDirPath());
            QVERIFY(folder.mkpath(QStringLiteral("p158")));
            const auto item = [window](const char* name) {
                return findVisualChild(*window->contentItem(), QString::fromLatin1(name));
            };
            const auto bottom = [window](const QQuickItem& shown) {
                return shown.mapToItem(window->contentItem(), QPointF{0, shown.height()}).y();
            };
            for (const int width : {1180, 760}) {
                window->setGeometry(0, 0, width, 900);
                QVERIFY(waitForRenderedFrames(*window));
                QTRY_VERIFY_WITH_TIMEOUT(item("analyticsCustomIsoRangeSummary") != nullptr, 1000);
                QVERIFY(window->grabWindow().save(
                    folder.filePath(QStringLiteral("p158/analise-periodo-%1.png").arg(width))));
            }
            window->setGeometry(0, 0, 1180, 900);
            QVERIFY(waitForRenderedFrames(*window));
            auto* help = item("analyticsCustomPeriodAreaHelp");
            QVERIFY(help != nullptr);
            QVERIFY(help->isVisible());
            QTest::mouseClick(
                window, Qt::LeftButton, Qt::NoModifier,
                help->mapToScene(QPointF{help->width() / 2, help->height() / 2}).toPoint());
            auto* popup = object->findChild<QObject*>(QStringLiteral("analyticsAreaHelpPopup"));
            QVERIFY(popup != nullptr);
            QTRY_VERIFY_WITH_TIMEOUT(popup->property("opened").toBool(), 1000);
            // The whole text shows: the window has room for it (it opened one line high).
            auto* helpView = popup->property("contentItem").value<QQuickItem*>();
            QVERIFY(helpView != nullptr);
            QTRY_VERIFY2_WITH_TIMEOUT(
                helpView->property("contentHeight").toReal() <= helpView->height() + 0.5,
                qPrintable(QStringLiteral("help needs %1, has %2")
                               .arg(helpView->property("contentHeight").toReal())
                               .arg(helpView->height())),
                1000);
            QVERIFY(window->grabWindow().save(
                folder.filePath(QStringLiteral("p158/analise-periodo-ajuda-1180.png"))));
            // UTF-8 escapes: MSVC reads the source without /utf-8.
            QCOMPARE(popup->property("title").toString(), QString::fromUtf8("Per\xC3\xADodo"));
            const auto helpText = popup->property("text").toString();
            QVERIFY(helpText.contains(QStringLiteral("segunda a domingo")));
            QVERIFY(helpText.contains(QStringLiteral("quinta-feira")));
            QVERIFY(QMetaObject::invokeMethod(popup, "close"));

            // The weeks as the fields show them and the Thursday of the first and of the last.
            const auto week = [custom](const char* year, const char* number) {
                return QStringLiteral("%1%2")
                    .arg(custom->property(year).toInt())
                    .arg(custom->property(number).toInt(), 2, 10, QChar(u'0'));
            };
            const auto thursday = [custom](const char* year, const char* number) {
                const QDate january4(custom->property(year).toInt(), 1, 4);
                return january4
                    .addDays(4 - january4.dayOfWeek() + 7 * (custom->property(number).toInt() - 1))
                    .toString(QStringLiteral("dd/MM/yyyy"));
            };
            const auto expected =
                QStringLiteral("Semanas ISO de %1 a %2, quintas-feiras de %3 a %4.")
                    .arg(week("firstYear", "firstWeek"), week("lastYear", "lastWeek"),
                         thursday("firstYear", "firstWeek"), thursday("lastYear", "lastWeek"));
            // 760 first: the window is at 1180 now, and a size it already has draws no frame.
            for (const int width : {760, 1180}) {
                window->setGeometry(0, 0, width, 900);
                QVERIFY(waitForRenderedFrames(*window));
                auto* summary = item("analyticsCustomIsoRangeSummary");
                auto* shortcuts = item("analyticsCustomPeriodShortcutsArea");
                QVERIFY(summary != nullptr && shortcuts != nullptr);
                QCOMPARE(summary->property("text").toString(), expected);
                QCOMPARE(summary->property("lineCount").toInt(), 1);
                QVERIFY2(bottom(*summary) <= bottom(*shortcuts),
                         qPrintable(QStringLiteral("line ends at %1, shortcuts at %2")
                                        .arg(bottom(*summary))
                                        .arg(bottom(*shortcuts))));
            }
        }

        // Owner 2026-12-01 (P141 b): three areas in the order period, metrics, quick reports. In
        // the period the two years share the first line, the month comes next and the weeks
        // last; a year or week typed by hand leaves the month combo showing no month.
        void custom_form_areas_follow_the_owner_order_and_a_typed_range_shows_no_month() {
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QVERIFY2(object != nullptr, qPrintable(error));
            auto* custom = object->findChild<QObject*>(QStringLiteral("analyticsCustomAnalysis"));
            QVERIFY(custom != nullptr);
            auto* window = qobject_cast<QQuickWindow*>(object.get());
            QVERIFY(window != nullptr);
            QVERIFY(invoke(*object, "selectTab", 1));
            window->show();
            const auto top = [window](const char* name) -> qreal {
                auto* item = findVisualChild(*window->contentItem(), QString::fromLatin1(name));
                return item == nullptr ? -1 : item->mapToItem(window->contentItem(), QPointF{}).y();
            };
            // Wide and narrow: the order does not depend on the width.
            for (const int width : {1180, 760}) {
                window->setGeometry(0, 0, width, 900);
                QVERIFY(waitForRenderedFrames(*window));
                QTRY_VERIFY_WITH_TIMEOUT(top("analyticsCustomFirstYear") >= 0, 1000);
                QCOMPARE(top("analyticsCustomFirstYear"), top("analyticsCustomLastYear"));
                // Owner 2026-12-09: "Mes inicial" / "Mes final" on the month line; "Grafico"
                // before "Relatorios rapidos".
                QVERIFY(top("analyticsCustomFirstYear") < top("analyticsCustomMonthStart"));
                QCOMPARE(top("analyticsCustomMonthStart"), top("analyticsCustomMonthEnd"));
                QVERIFY(top("analyticsCustomMonthStart") < top("analyticsCustomFirstWeek"));
                QCOMPARE(top("analyticsCustomFirstWeek"), top("analyticsCustomLastWeek"));
                QVERIFY(top("analyticsCustomFirstWeek") < top("analyticsCustomMetricsArea"));
                QVERIFY(top("analyticsCustomPeriodArea") < top("analyticsCustomMetricsArea"));
                QVERIFY(top("analyticsCustomMetricsArea") < top("analyticsCustomChartArea"));
                QVERIFY(top("analyticsCustomChartArea") < top("analyticsCustomQuickReportsArea"));
                // The image is for the owner to look at; the checks above are the contract.
                const QString folder = QDir(QCoreApplication::applicationDirPath())
                                           .filePath(QStringLiteral("analytics-custom"));
                QVERIFY(QDir().mkpath(folder));
                const QImage image = window->grabWindow();
                QVERIFY(!image.isNull());
                QVERIFY(image.save(QDir(folder).filePath(
                    QStringLiteral("analise-customizada-%1.png").arg(width))));
            }

            // Owner 2026-12-09: the months show the months of the range, from its weeks (was: one
            // month combo, "-" for a typed range).
            auto* monthStart =
                object->findChild<QObject*>(QStringLiteral("analyticsCustomMonthStart"));
            auto* firstYear =
                object->findChild<QObject*>(QStringLiteral("analyticsCustomFirstYear"));
            QVERIFY(monthStart != nullptr && firstYear != nullptr);
            QVERIFY(invoke(*custom, "applyLastMonth"));
            QCOMPARE(custom->property("periodScope").toInt(), 2);
            QCOMPARE(monthStart->property("value").toInt(),
                     custom->property("periodMonth").toInt());
            const int lastYear = custom->property("lastYear").toInt();

            QVERIFY(firstYear->setProperty("value", lastYear - 1));
            QVERIFY(QMetaObject::invokeMethod(firstYear, "valueModified", Qt::DirectConnection));
            QCOMPARE(custom->property("firstYear").toInt(), lastYear - 1);
            QCOMPARE(custom->property("periodScope").toInt(), 0);
            QCOMPARE(custom->property("periodMonth").toInt(), 0);
            QCOMPARE(custom->property("periodYear").toInt(), lastYear);
            QCOMPARE(monthStart->property("value").toInt(), custom->property("firstMonth").toInt());

            // Picking January in both month boxes makes it a one-month range again.
            QVERIFY(QMetaObject::invokeMethod(custom, "applySelectedMonth", Qt::DirectConnection,
                                              Q_ARG(QVariant, lastYear), Q_ARG(QVariant, 1)));
            QCOMPARE(custom->property("periodScope").toInt(), 2);
            QCOMPARE(custom->property("periodMonth").toInt(), 1);
            QTRY_COMPARE_WITH_TIMEOUT(monthStart->property("value").toInt(), 1, 1000);
            QCOMPARE(monthStart->property("displayText").toString(), QStringLiteral("Jan"));
        }

        // Owner 2026-12-01 (P141 b): a quick report keeps the divisions and sectors already
        // chosen; with none chosen it starts on SMIN / IEE3 when the lists have both. The lists
        // without them (every sector, as before) are in
        // executed_by_person_preset_fills_current_dimension_values_without_running.
        // [2026-12-09: the default scope is gone (owner: a defect); the name keeps the history.]
        void quick_report_starts_on_the_default_scope_and_keeps_a_chosen_one() {
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QVERIFY2(object != nullptr, qPrintable(error));
            auto* custom = object->findChild<QObject*>(QStringLiteral("analyticsCustomAnalysis"));
            auto* byPerson =
                object->findChild<QObject*>(QStringLiteral("analyticsExecutedByPerson"));
            auto* bySectorWeek =
                object->findChild<QObject*>(QStringLiteral("analyticsExecutedBySectorWeek"));
            QVERIFY(custom != nullptr && byPerson != nullptr && bySectorWeek != nullptr);
            QVERIFY(invoke(*object, "selectTab", 1));
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.loading(), 1000);
            viewModel.holdDimensionRequests();
            const int runsBefore = viewModel.customRequestCount();
            const int dimensionsBefore = viewModel.dimensionRequestCount();
            const auto chosen = [custom](const char* name) {
                return custom->property(name).toStringList();
            };
            const auto asked = [&viewModel](const char* name) {
                return viewModel.lastDimensionSelection()
                    .value(QString::fromLatin1(name))
                    .toStringList();
            };
            const QStringList divisions{QStringLiteral("SMIN"), QStringLiteral("SMME")};

            // Owner 2026-12-09 (was: nothing chosen started on the default division and sector,
            // "SMMU e MMU1" on the owner's data, which the owner named a defect): nothing chosen
            // stays every division; the report by person checks the sectors and the people of
            // its lists, asked once.
            QVERIFY(QMetaObject::invokeMethod(byPerson, "click", Qt::DirectConnection));
            QCOMPARE(viewModel.dimensionRequestCount(), dimensionsBefore + 1);
            const QStringList allSectors{QStringLiteral("IEE1"), QStringLiteral("IEE3"),
                                         QStringLiteral("MEL1")};
            const QStringList allPeople{QStringLiteral("Ana"), QStringLiteral("Bruno"),
                                        QStringLiteral("Dora")};
            viewModel.publishDimensionValues({{QStringLiteral("divisions"), divisions},
                                              {QStringLiteral("sectors"), allSectors},
                                              {QStringLiteral("people"), allPeople}});
            QCOMPARE(chosen("selectedDivisions"), QStringList{});
            QCOMPARE(chosen("selectedSectors"), allSectors);
            QCOMPARE(chosen("selectedPeople"), allPeople);
            QCOMPARE(asked("divisions"), QStringList{});
            QCOMPARE(viewModel.dimensionRequestCount(), dimensionsBefore + 1);
            QCOMPARE(viewModel.customRequestCount(), runsBefore);

            // The user picks another division: a quick report keeps it, with all its sectors.
            const QVariantMap smmeLists{
                {QStringLiteral("divisions"), divisions},
                {QStringLiteral("sectors"),
                 QStringList{QStringLiteral("MEL1"), QStringLiteral("MEL2")}},
                {QStringLiteral("people"), QStringList{QStringLiteral("Dora")}}};
            // Owner 2026-12-08 (item 4): nothing deleted or emptied without a warning. Assumed
            // reading (coordinator), pending owner questionnaire A-Q3: a new division no longer
            // clears the sectors, so the user clears the old sector too.
            QVERIFY(invoke(*custom, "clearDivisions"));
            QVERIFY(invoke(*custom, "clearSectors"));
            QVERIFY(invoke(*custom, "selectDivision", QStringLiteral("SMME")));
            viewModel.publishDimensionValues(smmeLists);
            QVERIFY(QMetaObject::invokeMethod(bySectorWeek, "click", Qt::DirectConnection));
            QCOMPARE(chosen("selectedDivisions"), QStringList{QStringLiteral("SMME")});
            QCOMPARE(asked("divisions"), QStringList{QStringLiteral("SMME")});
            viewModel.publishDimensionValues(smmeLists);
            QCOMPARE(chosen("selectedDivisions"), QStringList{QStringLiteral("SMME")});
            const QStringList smmeSectors{QStringLiteral("MEL1"), QStringLiteral("MEL2")};
            QCOMPARE(chosen("selectedSectors"), smmeSectors);

            // The user narrows it to one sector: the next quick report keeps that sector too.
            QVERIFY(invoke(*custom, "clearSectors"));
            QVERIFY(invoke(*custom, "selectSector", QStringLiteral("MEL2")));
            viewModel.publishDimensionValues(smmeLists);
            QVERIFY(QMetaObject::invokeMethod(byPerson, "click", Qt::DirectConnection));
            QCOMPARE(asked("sectors"), QStringList{QStringLiteral("MEL2")});
            viewModel.publishDimensionValues(smmeLists);
            QCOMPARE(chosen("selectedDivisions"), QStringList{QStringLiteral("SMME")});
            QCOMPARE(chosen("selectedSectors"), QStringList{QStringLiteral("MEL2")});
            QCOMPARE(chosen("selectedPeople"), QStringList{QStringLiteral("Dora")});
            QCOMPARE(viewModel.customRequestCount(), runsBefore);
        }

        // Owner 2026-12-03: the period is one grid. The fields of the three lines share their
        // columns and one width, the month fills the width of the two fields, and the shortcuts
        // stand in two columns of one width: beside their line, or under it in a narrow form.
        // [note 2026-12-09] Owner 2026-12-08 (item 6, mockup menospior.png) replaced that layout:
        // the shortcuts are a bubble of their own, organized vertically; the checks below follow
        // item 6, not the two columns above.
        void period_fields_and_shortcuts_stand_in_columns_of_one_width() {
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QVERIFY2(object != nullptr, qPrintable(error));
            auto* window = qobject_cast<QQuickWindow*>(object.get());
            QVERIFY(window != nullptr);
            QVERIFY(invoke(*object, "selectTab", 1));
            window->show();
            const auto box = [window](const char* name) { return itemBox(*window, name); };
            const auto same = [](qreal left, qreal right) { return qAbs(left - right) <= 0.5; };
            // [2026-12-09] Owner 2026-12-09 replaced item 6: one period box holding its fields and
            // the shortcuts (no bubble of their own); "Mes inicial" / "Mes final" as wide as a year
            // in place of the month with arrows and its year; the SOM/ISO calendar always beside
            // the box, as high, or under it in a narrow row. The checks below follow that order.
            const QList<const char*> fields{"analyticsCustomLastYear", "analyticsCustomMonthStart",
                                            "analyticsCustomMonthEnd", "analyticsCustomFirstWeek",
                                            "analyticsCustomLastWeek"};
            // Owner 2026-12-08 (questionnaire item 6): the four shortcuts are a bubble of their
            // own, in one column; the calendar stays with the period fields. Assumed reading
            // (owner questionnaire 2, block E3): the shortcuts stand beside the period bubble or
            // under it; the calendar on the line of the weeks or under it. Before, the shortcuts
            // and the calendar stood in two columns inside the period, beside their lines.
            const QList<const char*> shortcuts{
                "analyticsCustomYearToDate", "analyticsCustomLastTwelveMonths",
                "analyticsCustomLastMonth", "analyticsCustomCurrentMonthToDate"};
            auto* custom = object->findChild<QObject*>(QStringLiteral("analyticsCustomAnalysis"));
            QVERIFY(custom != nullptr);
            for (const int width : {1180, 760}) {
                window->setGeometry(0, 0, width, 900);
                QVERIFY(waitForRenderedFrames(*window));
                QTRY_VERIFY_WITH_TIMEOUT(box("analyticsCustomFirstYear").width() > 0, 1000);
                const QRectF firstYear = box("analyticsCustomFirstYear");
                const QRectF lastYear = box("analyticsCustomLastYear");
                const QRectF firstWeek = box("analyticsCustomFirstWeek");
                const QRectF lastWeek = box("analyticsCustomLastWeek");
                for (const char* name : fields) {
                    QVERIFY2(same(box(name).width(), firstYear.width()), name);
                }
                QVERIFY(same(firstWeek.left(), firstYear.left()));
                QVERIFY(same(lastWeek.left(), lastYear.left()));
                QVERIFY(same(box("analyticsCustomMonthStart").left(), firstYear.left()));
                QVERIFY(same(box("analyticsCustomMonthEnd").left(), lastYear.left()));
                QVERIFY(same(box("analyticsCustomFirstDate").left(), firstYear.left()));
                QVERIFY(same(box("analyticsCustomLastDate").left(), lastYear.left()));

                const QRectF area = box("analyticsCustomPeriodArea");
                const QRectF shortcutsArea = box("analyticsCustomPeriodShortcutsArea");
                const QRectF yearToDate = box("analyticsCustomYearToDate");
                qreal below = -1;
                for (const char* name : shortcuts) {
                    const QRectF shortcut = box(name);
                    QVERIFY2(same(shortcut.width(), yearToDate.width()), name);
                    QVERIFY2(same(shortcut.left(), yearToDate.left()), name);
                    QVERIFY2(area.contains(shortcut), name);
                    QVERIFY2(shortcut.top() > below, name);
                    below = shortcut.bottom();
                }
                QVERIFY(area.contains(shortcutsArea));
                // The shortcuts go under the fields only when the box does not hold them beside;
                // a fixed window width does not decide it (owner 2026-12-03, font size).
                if (width == 1180) {
                    QVERIFY(custom->property("periodShortcutsBeside").toBool());
                    QVERIFY(custom->property("periodCalendarBeside").toBool());
                }
                if (custom->property("periodShortcutsBeside").toBool()) {
                    QVERIFY(shortcutsArea.left() > lastYear.right());
                } else {
                    QVERIFY(shortcutsArea.top() > lastWeek.bottom());
                }
                const QRectF calendar = box("analyticsIsoMonthCalendar");
                if (custom->property("periodCalendarBeside").toBool()) {
                    QVERIFY(calendar.left() >= area.right());
                    QVERIFY(same(calendar.top(), area.top()));
                    QVERIFY(same(calendar.height(), area.height()));
                } else {
                    QVERIFY(calendar.top() >= area.bottom());
                }
            }
        }

        // Owner 2026-12-03: the chart options and the two commands are an area like the others,
        // after the quick reports. The options stand in one column of three, the width of one
        // more column stays free and the commands sit in the lower right corner, off the border.
        // [2026-12-09: the owner put "Grafico" before the quick reports and its check boxes in
        // columns; the checks below follow that; the name keeps the history.]
        void chart_area_holds_three_options_in_a_column_and_the_two_commands() {
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QVERIFY2(object != nullptr, qPrintable(error));
            auto* window = qobject_cast<QQuickWindow*>(object.get());
            QVERIFY(window != nullptr);
            QVERIFY(invoke(*object, "selectTab", 1));
            window->show();
            const auto box = [window](const char* name) { return itemBox(*window, name); };
            auto* custom = object->findChild<QObject*>(QStringLiteral("analyticsCustomAnalysis"));
            QVERIFY(custom != nullptr);
            for (const int width : {1180, 760}) {
                window->setGeometry(0, 0, width, 900);
                QVERIFY(waitForRenderedFrames(*window));
                QTRY_VERIFY_WITH_TIMEOUT(box("analyticsCustomChartArea").height() > 0, 1000);
                // A row that no longer holds the options and the commands moves the commands
                // under the options in a second layout pass; the boxes are read after it. The
                // wait asserts nothing: the checks below say why when it never settles (CI of
                // df9a158 failed in a QTRY here and never reached the row sizes).
                static_cast<void>(QTest::qWaitFor(
                    [&box] {
                        return box("analyticsCustomChartArea")
                            .contains(box("analyticsCancelCustomAnalysis"));
                    },
                    2000));
                const QRectF area = box("analyticsCustomChartArea");
                const QRectF hide = box("analyticsHideZeroCategories");
                const QRectF hideSeries = box("analyticsHideZeroSeries");
                const QRectF include = box("analyticsIncludeEmptyPeople");
                const QRectF list = box("analyticsListZeroValues");
                const QRectF generate = box("analyticsGenerateChart");
                const QRectF cancel = box("analyticsCancelCustomAnalysis");
                // 2026-12-04: the Linux CI alone puts a command 10 px past the area at 760; the
                // message carries the sizes so the next run shows why.
                const auto rowText = QStringLiteral("; pairs per row %1")
                                         .arg(custom->property("metricsPairsPerRow").toInt());
                for (const QRectF& inside : {hide, hideSeries, include, list, generate, cancel}) {
                    QVERIFY2(inside.isValid() && area.contains(inside),
                             qPrintable(QStringLiteral("window %1: (%2,%3 %4x%5) is not inside "
                                                       "the area (%6,%7 %8x%9)")
                                            .arg(width)
                                            .arg(inside.x())
                                            .arg(inside.y())
                                            .arg(inside.width())
                                            .arg(inside.height())
                                            .arg(area.x())
                                            .arg(area.y())
                                            .arg(area.width())
                                            .arg(area.height()) +
                                        rowText));
                }
                // Owner 2026-12-09 ("dividir em colunas", "deixar alinhado"): the four check boxes
                // in the grid of the pairs, each starting in the column of a label: two columns
                // when the box holds two pairs, one otherwise (was one column of four with a free
                // column beside it).
                QCOMPARE(hideSeries.left(), hide.left());
                QCOMPARE(list.left(), include.left());
                QVERIFY(hide.bottom() <= hideSeries.top());
                QVERIFY(include.bottom() <= list.top());
                if (custom->property("metricsPairsPerRow").toInt() == 2) {
                    QVERIFY(include.left() > hide.right());
                    QCOMPARE(include.top(), hide.top());
                    // Owner 2026-12-09 23h: the check boxes sit above the selection boxes, so
                    // the second pair of the first selection line is Ordenacao (was Legenda).
                    QCOMPARE(include.left(), box("analyticsCategorySort").left() -
                                                 custom->property("metricsLabelWidth").toReal() -
                                                 8);
                } else {
                    QCOMPARE(include.left(), hide.left());
                }
                QVERIFY(cancel.left() > generate.right());
                // The commands in the lower right corner, under the options.
                QVERIFY(generate.top() >= list.bottom());
                // Breathing room: the corner commands do not touch the border of the area.
                QVERIFY(area.right() - cancel.right() >= 8);
                QVERIFY(area.bottom() - cancel.bottom() >= 8);
                // Owner 2026-12-09: "Grafico" before "Relatorios rapidos", the last box before the
                // lists (was: after the quick reports).
                QVERIFY(area.bottom() <= box("analyticsCustomQuickReportsArea").top());
                QVERIFY(area.bottom() <= box("analyticsDivisionSearch").top());
            }
        }

        // 2026-12-04: the free column beside the options gives way when the row is short. It
        // kept its full width and pushed the commands past the border with the Linux font, and
        // on Windows with the large font size of Aparencia (row 752 px in 708 at 760).
        void chart_area_commands_stay_inside_with_the_large_font_size() {
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QVERIFY2(object != nullptr, qPrintable(error));
            auto* window = qobject_cast<QQuickWindow*>(object.get());
            QVERIFY(window != nullptr);
            auto* theme = engine.singletonInstance<QObject*>("SsaConsultaRapida", "Theme");
            QVERIFY(theme != nullptr);
            QVERIFY(theme->setProperty("fontSize", QStringLiteral("large")));
            QVERIFY(invoke(*object, "selectTab", 1));
            window->show();
            window->setGeometry(0, 0, 760, 900);
            QVERIFY(waitForRenderedFrames(*window));
            const auto box = [window](const char* name) { return itemBox(*window, name); };
            QTRY_VERIFY_WITH_TIMEOUT(box("analyticsCustomChartArea").height() > 0, 1000);
            // Settled or not, the checks below say where the commands are.
            static_cast<void>(QTest::qWaitFor(
                [&box] {
                    return box("analyticsCustomChartArea")
                        .contains(box("analyticsCancelCustomAnalysis"));
                },
                2000));
            const QRectF area = box("analyticsCustomChartArea");
            for (const char* name : {"analyticsHideZeroCategories", "analyticsGenerateChart",
                                     "analyticsCancelCustomAnalysis"}) {
                const QRectF inside = box(name);
                QVERIFY2(inside.isValid() && area.contains(inside),
                         qPrintable(QStringLiteral("%1 (%2..%3) is not inside the area (%4..%5)")
                                        .arg(QLatin1String(name))
                                        .arg(inside.left())
                                        .arg(inside.right())
                                        .arg(area.left())
                                        .arg(area.right())));
            }
            QVERIFY(area.right() - box("analyticsCancelCustomAnalysis").right() >= 8);
        }

        // Owner 2026-12-03: "Ano ate agora" keeps the divisions, sectors and people chosen; with
        // none chosen the lists of the year still fill the sectors and people of the breakdown.
        void year_to_date_keeps_the_chosen_scope_and_fills_an_empty_one() {
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QVERIFY2(object != nullptr, qPrintable(error));
            auto* custom = object->findChild<QObject*>(QStringLiteral("analyticsCustomAnalysis"));
            auto* yearToDate =
                object->findChild<QObject*>(QStringLiteral("analyticsCustomYearToDate"));
            QVERIFY(custom != nullptr && yearToDate != nullptr);
            QVERIFY(invoke(*object, "selectTab", 1));
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.loading(), 1000);
            viewModel.holdDimensionRequests();
            const int runsBefore = viewModel.customRequestCount();
            const auto chosen = [custom](const char* name) {
                return custom->property(name).toStringList();
            };
            const QStringList sectors{QStringLiteral("MEL1"), QStringLiteral("MEL2")};
            const QStringList people{QStringLiteral("Dora"), QStringLiteral("Enzo")};
            const QVariantMap lists{{QStringLiteral("divisions"),
                                     QStringList{QStringLiteral("SMIN"), QStringLiteral("SMME")}},
                                    {QStringLiteral("sectors"), sectors},
                                    {QStringLiteral("people"), people}};

            // Sector and person (it was the combo index 3). Owner 2026-12-08 (questionnaire
            // item 5): three boxes. Assumed reading of owner item 4 (owner questionnaire 2, block
            // E1 (b)): the three selections count in every breakdown.
            QVERIFY(setBreakdown(*custom, false, true, true));
            viewModel.publishDimensionValues(lists);
            QVERIFY(invoke(*custom, "selectDivision", QStringLiteral("SMME")));
            viewModel.publishDimensionValues(lists);
            QVERIFY(invoke(*custom, "selectSector", QStringLiteral("MEL2")));
            viewModel.publishDimensionValues(lists);
            QVERIFY(invoke(*custom, "selectPerson", QStringLiteral("Dora")));
            const int dimensionsBefore = viewModel.dimensionRequestCount();

            QVERIFY(QMetaObject::invokeMethod(yearToDate, "click", Qt::DirectConnection));
            QCOMPARE(custom->property("periodScope").toInt(), 1);
            QCOMPARE(viewModel.dimensionRequestCount(), dimensionsBefore + 1);
            QCOMPARE(viewModel.lastDimensionSelection()
                         .value(QStringLiteral("divisions"))
                         .toStringList(),
                     QStringList{QStringLiteral("SMME")});
            viewModel.publishDimensionValues(lists);
            QCOMPARE(chosen("selectedDivisions"), QStringList{QStringLiteral("SMME")});
            QCOMPARE(chosen("selectedSectors"), QStringList{QStringLiteral("MEL2")});
            QCOMPARE(chosen("selectedPeople"), QStringList{QStringLiteral("Dora")});

            // Nothing chosen: the lists of the year fill what the breakdown needs, as before.
            // Owner 2026-12-08 (item 4): nothing deleted or emptied without a warning. Assumed
            // reading (coordinator), pending owner questionnaire A-Q3: clearing the divisions no
            // longer clears the sectors and people, so the three are cleared.
            QVERIFY(invoke(*custom, "clearDivisions"));
            QVERIFY(invoke(*custom, "clearSectors"));
            QVERIFY(invoke(*custom, "clearPeople"));
            viewModel.publishDimensionValues(lists);
            QCOMPARE(chosen("selectedPeople"), QStringList{});
            QVERIFY(QMetaObject::invokeMethod(yearToDate, "click", Qt::DirectConnection));
            viewModel.publishDimensionValues(lists);
            QCOMPARE(chosen("selectedDivisions"), QStringList{});
            QCOMPARE(chosen("selectedSectors"), sectors);
            QCOMPARE(chosen("selectedPeople"), people);
            QCOMPARE(viewModel.customRequestCount(), runsBefore);
        }

        // Owner log of 2026-12-03: while the form was built the legend combo had no index yet
        // and the legend apart was asked in the order -2, one warning on each opening.
        void legend_apart_is_never_asked_in_an_order_that_does_not_exist() {
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QVERIFY2(object != nullptr, qPrintable(error));
            QVERIFY(invoke(*object, "open"));
            auto* legendMode = object->findChild<QObject*>(QStringLiteral("analyticsLegendMode"));
            QVERIFY(legendMode != nullptr);
            QCOMPARE(legendMode->property("currentIndex").toInt(), 0);
            QCOMPARE(viewModel.lowestLegendOrder, 0);

            // A combo with no index is the legend in the chart, not an order.
            legendMode->setProperty("currentIndex", -1);
            QCOMPARE(legendMode->property("currentIndex").toInt(), -1);
            QCOMPARE(viewModel.lowestLegendOrder, 0);
        }

        // Owner 2026-12-03 (point 14): the quick reports together, as before and by default, or
        // the executed ones by period. Each of the six fills the metric, the breakdown and the
        // period of its row, asks for its dimensions and does not run the analysis.
        void quick_reports_switch_between_together_and_by_period() {
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QVERIFY2(object != nullptr, qPrintable(error));
            auto* window = qobject_cast<QQuickWindow*>(object.get());
            QVERIFY(window != nullptr);
            auto* custom = object->findChild<QObject*>(QStringLiteral("analyticsCustomAnalysis"));
            auto* mode = object->findChild<QObject*>(QStringLiteral("analyticsQuickReportsMode"));
            QVERIFY(custom != nullptr && mode != nullptr);
            window->setGeometry(0, 0, 1180, 900);
            QVERIFY(invoke(*object, "selectTab", 1));
            window->show();
            QVERIFY(waitForRenderedFrames(*window));
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.loading(), 1000);
            const auto item = [window](const QString& name) {
                return findVisualChild(*window->contentItem(), name);
            };
            const auto shown = [&item](const QString& name) {
                return item(name) != nullptr && item(name)->isVisible();
            };
            struct Period final {
                const char* key;
                QVariantMap selection;
                int scope;
            };
            const std::array<Period, 3> periods{{{"Week", viewModel.currentIsoWeekSelection(), 0},
                                                 {"Month", viewModel.currentIsoMonthSelection(), 2},
                                                 {"Year", viewModel.yearToDateSelection(), 1}}};
            // Owner 2026-12-08 (questionnaire item 5): three boxes. Spec B 3.5 (assumed reading,
            // not asked to the owner): both check the box Setor; the second checks Pessoa too
            // (they were the combo indexes 1 and 3).
            struct Kind final {
                const char* key;
                const char* text;
                bool person;
            };
            const std::array<Kind, 2> kinds{
                {{"Sector", "Por setor", false}, {"SectorPerson", "Setor/pessoa", true}}};
            const auto boxes = [custom] {
                return std::array<bool, 3>{custom->property("breakdownDivision").toBool(),
                                           custom->property("breakdownSector").toBool(),
                                           custom->property("breakdownPerson").toBool()};
            };
            const QStringList together{QStringLiteral("analyticsOverdueByArea"),
                                       QStringLiteral("analyticsExecutedByPerson"),
                                       QStringLiteral("analyticsExecutedBySectorWeek"),
                                       QStringLiteral("analyticsExecutedBySectorMonth"),
                                       QStringLiteral("analyticsExecutedBySectorPerson")};
            QStringList byPeriod{QStringLiteral("analyticsQuickOverdueByArea")};
            for (const auto& period : periods) {
                for (const auto& kind : kinds) {
                    byPeriod << QStringLiteral("analyticsQuick%1%2")
                                    .arg(QString::fromLatin1(period.key),
                                         QString::fromLatin1(kind.key));
                }
            }

            // "Juntos" is the default: the five buttons of before and none of the period ones.
            QCOMPARE(mode->property("currentIndex").toInt(), 0);
            for (const QString& name : together) {
                QVERIFY2(shown(name), qPrintable(name));
            }
            for (const QString& name : byPeriod) {
                QVERIFY2(item(name) != nullptr && !shown(name), qPrintable(name));
            }

            QVERIFY(mode->setProperty("currentIndex", 1));
            QVERIFY(waitForRenderedFrames(*window));
            for (const QString& name : together) {
                QVERIFY2(!shown(name), qPrintable(name));
            }
            for (const QString& name : byPeriod) {
                QVERIFY2(shown(name), qPrintable(name));
            }

            const int runsBefore = viewModel.customRequestCount();
            const std::array<std::array<const char*, 2>, 6> periodFields{
                {{"year", "periodYear"},
                 {"month", "periodMonth"},
                 {"firstYear", "firstYear"},
                 {"firstWeek", "firstWeek"},
                 {"lastYear", "lastYear"},
                 {"lastWeek", "lastWeek"}}};
            for (const auto& period : periods) {
                for (const auto& kind : kinds) {
                    const QString name =
                        QStringLiteral("analyticsQuick%1%2")
                            .arg(QString::fromLatin1(period.key), QString::fromLatin1(kind.key));
                    auto* button = item(name);
                    QVERIFY2(button != nullptr, qPrintable(name));
                    QCOMPARE(button->property("text").toString(), QString::fromLatin1(kind.text));
                    QTRY_VERIFY_WITH_TIMEOUT(!viewModel.loading(), 1000);
                    const int dimensionsBefore = viewModel.dimensionRequestCount();
                    QVERIFY(QMetaObject::invokeMethod(button, "click", Qt::DirectConnection));
                    QCOMPARE(viewModel.dimensionRequestCount(), dimensionsBefore + 1);
                    QVERIFY2(custom->property("quickPresetWaitingForDimensions").toBool(),
                             qPrintable(name));
                    QCOMPARE(custom->property("metricIndex").toInt(), 1);
                    QCOMPARE(custom->property("grainIndex").toInt(), 0);
                    QCOMPARE(custom->property("personRoleIndex").toInt(), 2);
                    QVERIFY2((boxes() == std::array<bool, 3>{false, true, kind.person}),
                             qPrintable(name));
                    QCOMPARE(custom->property("periodScope").toInt(), period.scope);
                    for (const auto& [selectionKey, formProperty] : periodFields) {
                        // Owner 2026-12-08 (questionnaire item 4): what the screen shows and
                        // the filtered data agree. Assumed reading: out of the month scope the
                        // form shows no month (it kept the month of the selection).
                        const bool noMonth =
                            period.scope != 2 && std::string_view{formProperty} == "periodMonth";
                        const int expected =
                            noMonth
                                ? 0
                                : period.selection.value(QString::fromLatin1(selectionKey)).toInt();
                        QVERIFY2(custom->property(formProperty).toInt() == expected,
                                 qPrintable(name + QLatin1Char(' ') +
                                            QString::fromLatin1(formProperty)));
                    }
                    QCOMPARE(viewModel.customRequestCount(), runsBefore);
                }
            }

            // "Prazo das pendentes por area" has no period and stands once, with its own name.
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.loading(), 1000);
            QVERIFY(QMetaObject::invokeMethod(item(QStringLiteral("analyticsQuickOverdueByArea")),
                                              "click", Qt::DirectConnection));
            QCOMPARE(custom->property("metricIndex").toInt(), 8);
            QVERIFY((boxes() == std::array<bool, 3>{false, true, false}));
            QCOMPARE(viewModel.customRequestCount(), runsBefore);
        }

        // A larger font (the font size of the Preferences, owner 2026-12-03): every text of the
        // form 1.5 times larger. The period shortcuts, the period fields and labels and the chart
        // options keep the width of their texts inside their areas, and the shortcuts keep one
        // width, the widest. With 2.5 times in the narrowest window the chart commands go under
        // the options instead of past the border of the area.
        void custom_form_widths_follow_a_larger_font() {
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QVERIFY2(object != nullptr, qPrintable(error));
            auto* window = qobject_cast<QQuickWindow*>(object.get());
            QVERIFY(window != nullptr);
            QVERIFY(invoke(*object, "selectTab", 1));
            window->setGeometry(0, 0, 1180, 900);
            window->show();
            QVERIFY(waitForRenderedFrames(*window));
            auto* form =
                findVisualChild(*window->contentItem(), QStringLiteral("analyticsCustomAnalysis"));
            QVERIFY(form != nullptr);

            // Each text keeps its size before the first change: a text that follows the font of
            // its control gets the same size as the control, never grows twice. A list delegate
            // can be gone by the second change.
            struct Text final {
                QPointer<QQuickItem> item;
                QFont font;
            };
            QList<Text> texts;
            QList<QQuickItem*> pending{form};
            while (!pending.isEmpty()) {
                QQuickItem* next = pending.takeLast();
                const QVariant font = next->property("font");
                if (font.metaType() == QMetaType::fromType<QFont>()) {
                    texts.push_back({next, font.value<QFont>()});
                }
                pending.append(next->childItems());
            }
            const auto scaleFonts = [&texts](const qreal factor) {
                for (const Text& text : texts) {
                    if (text.item.isNull()) {
                        continue;
                    }
                    QFont font = text.font;
                    if (text.font.pixelSize() > 0) {
                        font.setPixelSize(qRound(text.font.pixelSize() * factor));
                    } else {
                        font.setPointSizeF(text.font.pointSizeF() * factor);
                    }
                    text.item->setProperty("font", font);
                }
            };
            const auto item = [window](const char* name) {
                return findVisualChild(*window->contentItem(), QString::fromLatin1(name));
            };
            const auto boxOf = [window](QQuickItem* inside) {
                return inside->mapRectToItem(window->contentItem(),
                                             QRectF{0, 0, inside->width(), inside->height()});
            };
            const auto label = [&texts](const char* text) -> QQuickItem* {
                for (const Text& entry : texts) {
                    if (!entry.item.isNull() && entry.item->inherits("QQuickLabel") &&
                        entry.item->property("text").toString() == QString::fromUtf8(text)) {
                        return entry.item;
                    }
                }
                return nullptr;
            };
            // Not cut: at least as wide as its text needs.
            const auto uncut = [](QQuickItem* inside) {
                return inside->width() + 0.5 >= inside->implicitWidth();
            };
            // Owner 2026-12-08 (questionnaire item 6): the four shortcuts are a bubble of their
            // own; the calendar stays with the period fields. Assumed reading (owner questionnaire
            // 2, block E3): the calendar has its own width; the year of the month has its label
            // "Ano".
            const QList<const char*> shortcuts{
                "analyticsCustomYearToDate", "analyticsCustomLastTwelveMonths",
                "analyticsCustomLastMonth", "analyticsCustomCurrentMonthToDate"};
            // [2026-12-09] Owner 2026-12-09: "Mes inicial" / "Mes final" in place of the month
            // line and its year; the two dates as the first line with the Enter button that
            // applies them, in place of the calendar button; the shortcuts in a box inside the
            // period box. UTF-8 escapes: MSVC reads the source without /utf-8.
            const QList<const char*> fields{"analyticsCustomFirstYear",  "analyticsCustomLastYear",
                                            "analyticsCustomMonthStart", "analyticsCustomMonthEnd",
                                            "analyticsCustomFirstWeek",  "analyticsCustomLastWeek",
                                            "analyticsCustomFirstDate",  "analyticsCustomLastDate",
                                            "analyticsCustomApplyDates"};
            const QList<const char*> fieldLabels{
                "Ano inicial",    "Ano final",    "M\xC3\xAAs inicial", "M\xC3\xAAs final",
                "Semana inicial", "Semana final", "Data inicial",       "Data final"};
            const QList<const char*> options{"analyticsHideZeroCategories",
                                             "analyticsIncludeEmptyPeople",
                                             "analyticsListZeroValues"};

            scaleFonts(1.5);
            for (const int width : {1180, 760}) {
                window->setGeometry(0, 0, width, 900);
                QVERIFY(waitForRenderedFrames(*window));
                const QRectF period = itemBox(*window, "analyticsCustomPeriodArea");
                const QRectF shortcutsArea = itemBox(*window, "analyticsCustomPeriodShortcutsArea");
                const QRectF chart = itemBox(*window, "analyticsCustomChartArea");
                qreal widest = 0;
                for (const char* name : shortcuts) {
                    QVERIFY2(item(name) != nullptr, name);
                    widest = std::max(widest, item(name)->implicitWidth());
                }
                for (const char* name : shortcuts) {
                    QVERIFY2(qAbs(item(name)->width() - widest) <= 0.5,
                             qPrintable(QStringLiteral("window %1: %2 is %3 wide, the widest "
                                                       "shortcut needs %4")
                                            .arg(width)
                                            .arg(QString::fromLatin1(name))
                                            .arg(item(name)->width())
                                            .arg(widest)));
                    QVERIFY2(shortcutsArea.contains(boxOf(item(name))), name);
                }
                for (const char* name : fields) {
                    QVERIFY2(item(name) != nullptr && uncut(item(name)), name);
                    QVERIFY2(period.contains(boxOf(item(name))), name);
                }
                for (const char* text : fieldLabels) {
                    QVERIFY2(label(text) != nullptr && uncut(label(text)), text);
                    QVERIFY2(period.contains(boxOf(label(text))), text);
                }
                for (const char* name : options) {
                    QVERIFY2(item(name) != nullptr && uncut(item(name)), name);
                    QVERIFY2(chart.contains(boxOf(item(name))), name);
                }
            }

            scaleFonts(2.5);
            window->setGeometry(0, 0, 760, 900);
            QVERIFY(waitForRenderedFrames(*window));
            const QRectF chart = itemBox(*window, "analyticsCustomChartArea");
            for (const char* name : {"analyticsHideZeroCategories", "analyticsIncludeEmptyPeople",
                                     "analyticsListZeroValues", "analyticsGenerateChart",
                                     "analyticsCancelCustomAnalysis"}) {
                QVERIFY2(item(name) != nullptr && uncut(item(name)), name);
                QVERIFY2(chart.contains(boxOf(item(name))), name);
            }
            const QRectF cancel = itemBox(*window, "analyticsCancelCustomAnalysis");
            QVERIFY(itemBox(*window, "analyticsGenerateChart").top() >=
                    itemBox(*window, "analyticsListZeroValues").bottom());
            QVERIFY(chart.right() - cancel.right() >= 8);
            QVERIFY(chart.bottom() - cancel.bottom() >= 8);
        }

        // Owner 2026-12-01 (P141 b): a year or a week typed by hand in any of the four fields
        // leaves the month combo showing no month; the older slot types only "Ano inicial".
        void typed_year_or_week_in_any_field_shows_no_month() {
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QVERIFY2(object != nullptr, qPrintable(error));
            auto* custom = object->findChild<QObject*>(QStringLiteral("analyticsCustomAnalysis"));
            // Owner 2026-12-09: "Mes inicial" / "Mes final" show the months of the typed weeks
            // (was: the month combo showed "-").
            auto* monthStart =
                object->findChild<QObject*>(QStringLiteral("analyticsCustomMonthStart"));
            auto* monthEnd = object->findChild<QObject*>(QStringLiteral("analyticsCustomMonthEnd"));
            QVERIFY(custom != nullptr && monthStart != nullptr && monthEnd != nullptr);
            QVERIFY(invoke(*object, "open"));
            QVERIFY(invoke(*custom, "applyLastMonth"));
            const int year = custom->property("lastYear").toInt();
            struct Typed final {
                const char* field;
                const char* property;
                int value;
            };
            const std::array<Typed, 4> typed{{{"analyticsCustomFirstYear", "firstYear", year - 1},
                                              {"analyticsCustomFirstWeek", "firstWeek", 2},
                                              {"analyticsCustomLastYear", "lastYear", year + 1},
                                              {"analyticsCustomLastWeek", "lastWeek", 3}}};
            for (const Typed& entry : typed) {
                QVERIFY(invoke(*custom, "applyLastMonth"));
                QVERIFY2(custom->property("periodScope").toInt() == 2, entry.field);
                auto* box = object->findChild<QObject*>(QString::fromLatin1(entry.field));
                QVERIFY2(box != nullptr, entry.field);
                QVERIFY(box->setProperty("value", entry.value));
                QVERIFY(QMetaObject::invokeMethod(box, "valueModified", Qt::DirectConnection));
                QVERIFY2(custom->property(entry.property).toInt() == entry.value, entry.field);
                QVERIFY2(custom->property("periodScope").toInt() == 0, entry.field);
                QVERIFY2(custom->property("periodMonth").toInt() == 0, entry.field);
                QTRY_VERIFY2_WITH_TIMEOUT(monthStart->property("value").toInt() ==
                                              custom->property("firstMonth").toInt(),
                                          entry.field, 1000);
                QTRY_VERIFY2_WITH_TIMEOUT(monthEnd->property("value").toInt() ==
                                              custom->property("lastMonth").toInt(),
                                          entry.field, 1000);
            }
        }

        // Audit 2026-12-03 of P141 b: a waiting quick report whose kept division is gone from the
        // lists of its metric, with nothing left chosen, starts on SMIN / IEE3 as a click with
        // nothing chosen does; before, it took every sector.
        // [2026-12-09: the default scope is gone (owner: a defect); the checks below follow
        // that; the name keeps the history.]
        void quick_report_that_lost_its_kept_scope_starts_on_the_default_scope() {
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QVERIFY2(object != nullptr, qPrintable(error));
            auto* custom = object->findChild<QObject*>(QStringLiteral("analyticsCustomAnalysis"));
            auto* byPerson =
                object->findChild<QObject*>(QStringLiteral("analyticsExecutedByPerson"));
            QVERIFY(custom != nullptr && byPerson != nullptr);
            QVERIFY(invoke(*object, "selectTab", 1));
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.loading(), 1000);
            viewModel.holdDimensionRequests();
            const int runsBefore = viewModel.customRequestCount();
            const auto chosen = [custom](const char* name) {
                return custom->property(name).toStringList();
            };
            const auto asked = [&viewModel](const char* name) {
                return viewModel.lastDimensionSelection()
                    .value(QString::fromLatin1(name))
                    .toStringList();
            };
            const QStringList sectors{QStringLiteral("IEE1"), QStringLiteral("IEE3")};
            const auto lists = [&sectors](const QStringList& divisions, const QStringList& people) {
                return QVariantMap{{QStringLiteral("divisions"), divisions},
                                   {QStringLiteral("sectors"), sectors},
                                   {QStringLiteral("people"), people}};
            };

            QVERIFY(invoke(*custom, "selectDivision", QStringLiteral("SMME")));
            viewModel.publishDimensionValues(
                lists({QStringLiteral("SMIN"), QStringLiteral("SMME")}, {QStringLiteral("Dora")}));
            QCOMPARE(chosen("selectedDivisions"), QStringList{QStringLiteral("SMME")});
            QVERIFY(QMetaObject::invokeMethod(byPerson, "click", Qt::DirectConnection));
            QCOMPARE(asked("divisions"), QStringList{QStringLiteral("SMME")});
            const int dimensionsBefore = viewModel.dimensionRequestCount();

            // [2026-12-09] Owner 2026-12-09: no default scope any more (a defect). The lists of
            // the metric no longer have SMME: SMME stays checked (owner item 4, it says it has no
            // data), nothing more is asked, and the sectors and people of the lists fill the
            // report by person. Before: SMME went and the default scope SMIN / IEE3 came in.
            viewModel.publishDimensionValues(
                lists({QStringLiteral("SMIN")}, {QStringLiteral("Ana")}));
            QCOMPARE(chosen("selectedDivisions"), QStringList{QStringLiteral("SMME")});
            QCOMPARE(chosen("selectedSectors"), sectors);
            QCOMPARE(chosen("selectedPeople"), QStringList{QStringLiteral("Ana")});
            QCOMPARE(viewModel.dimensionRequestCount(), dimensionsBefore);
            QCOMPARE(viewModel.customRequestCount(), runsBefore);
        }

        // Audit 2026-12-03 of P141 b: a quick report waits only for the dimensions it asked for.
        // Clicked before the form was ever opened it asks nothing, so a later result asked by
        // someone else does not fill its sectors and people; before, it waited whenever its
        // breakdown had people or something was loading.
        void quick_report_waits_only_for_the_dimensions_it_asked_for() {
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            QString error;
            auto object = loadWindow(engine, viewModel, error);
            QVERIFY2(object != nullptr, qPrintable(error));
            auto* custom = object->findChild<QObject*>(QStringLiteral("analyticsCustomAnalysis"));
            auto* bySectorPerson =
                object->findChild<QObject*>(QStringLiteral("analyticsExecutedBySectorPerson"));
            QVERIFY(custom != nullptr && bySectorPerson != nullptr);
            QVERIFY(!custom->property("active").toBool());

            QVERIFY(QMetaObject::invokeMethod(bySectorPerson, "click", Qt::DirectConnection));
            // Owner 2026-12-08 (questionnaire item 5): Setor and Pessoa (it was the combo index 3).
            QCOMPARE(custom->property("breakdownDivision").toBool(), false);
            QCOMPARE(custom->property("breakdownSector").toBool(), true);
            QCOMPARE(custom->property("breakdownPerson").toBool(), true);
            QCOMPARE(viewModel.dimensionRequestCount(), 0);
            QVERIFY(!custom->property("quickPresetWaitingForDimensions").toBool());
            viewModel.publishCurrentDimensionValues();
            QCOMPARE(custom->property("selectedSectors").toStringList(), QStringList{});
            QCOMPARE(custom->property("selectedPeople").toStringList(), QStringList{});

            // Opened, the same report asks for its dimensions and their result completes it.
            QVERIFY(invoke(*object, "selectTab", 1));
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.loading(), 1000);
            const int dimensionsBefore = viewModel.dimensionRequestCount();
            QVERIFY(QMetaObject::invokeMethod(bySectorPerson, "click", Qt::DirectConnection));
            QCOMPARE(viewModel.dimensionRequestCount(), dimensionsBefore + 1);
            QVERIFY(custom->property("quickPresetWaitingForDimensions").toBool());
            QTRY_VERIFY_WITH_TIMEOUT(!custom->property("selectedPeople").toStringList().isEmpty(),
                                     1000);
            QCOMPARE(viewModel.customRequestCount(), 0);
        }

        // Owner 2026-12-08 (item 18): created as Main.qml creates it, in a Loader of the main
        // window, the analytics window is no transient of that window nor modal. A transient
        // window stays above its parent on Windows: the main window never came in front of it.
        void window_hosted_by_the_main_window_is_neither_its_transient_nor_modal() {
            QQmlEngine engine;
            FakeAnalyticsViewModel viewModel;
            engine.rootContext()->setContextProperty(QStringLiteral("hostViewModel"), &viewModel);
            QQmlComponent component(&engine);
            component.setData(QByteArrayLiteral("import QtQuick\n"
                                                "import QtQuick.Window\n"
                                                "import SsaConsultaRapida\n"
                                                "Window {\n"
                                                "    width: 320\n"
                                                "    height: 240\n"
                                                "    visible: true\n"
                                                "    Loader {\n"
                                                "        objectName: \"analyticsWindowLoader\"\n"
                                                "        active: false\n"
                                                "        sourceComponent: AnalyticsWindow {\n"
                                                "            analyticsViewModel: hostViewModel\n"
                                                "        }\n"
                                                "    }\n"
                                                "}\n"),
                              QUrl(QStringLiteral("qrc:/test/AnalyticsWindowHost.qml")));
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));
            const std::unique_ptr<QObject> host(component.create());
            QVERIFY2(host != nullptr, qPrintable(component.errorString()));
            auto* loader = host->findChild<QObject*>(QStringLiteral("analyticsWindowLoader"));
            QVERIFY(qobject_cast<QQuickWindow*>(host.get()) != nullptr && loader != nullptr);

            QVERIFY(loader->setProperty("active", true));
            auto* window = qobject_cast<QQuickWindow*>(loader->property("item").value<QObject*>());
            QVERIFY(window != nullptr);
            QVERIFY(invoke(*window, "open"));
            QTRY_VERIFY_WITH_TIMEOUT(window->isVisible(), 1000);
            QVERIFY(window->transientParent() == nullptr);
            QCOMPARE(window->modality(), Qt::NonModal);
            QVERIFY(QGuiApplication::modalWindow() == nullptr);

            // A list request in flight changes none of it.
            viewModel.holdDimensionRequests();
            QVERIFY(invoke(*window, "selectTab", 1));
            QTRY_VERIFY_WITH_TIMEOUT(viewModel.dimensionValuesLoading(), 1000);
            QVERIFY(window->transientParent() == nullptr);
            QCOMPARE(window->modality(), Qt::NonModal);
            QVERIFY(QGuiApplication::modalWindow() == nullptr);
        }
    };

} // namespace

QTEST_MAIN(ActivityAnalyticsWindowQmlTest)

#include "ActivityAnalyticsWindowQmlTest.moc"
