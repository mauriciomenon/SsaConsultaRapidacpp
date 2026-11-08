#include "domain/SsaTypes.h"
#include "ports/ISsaRepository.h"
#include "presentation/AdvancedDerivationFilterViewModel.h"
#include "presentation/AdvancedTextFilterViewModel.h"
#include "presentation/DerivadasGraphModel.h"
#include "presentation/FilterPanelAdvancedViewModel.h"
#include "presentation/FilterPanelDistinctValueRequestBuilder.h"
#include "presentation/FilterPanelViewModel.h"
#include "presentation/SsaColumnDisplayCatalog.h"
#include "presentation/SsaTableModel.h"
#include "query/SsaQueryService.h"

#include <QColor>
#include <QDir>
#include <QFileInfo>
#include <QFont>
#include <QImage>
#include <QJSValue>
#include <QObject>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScopeGuard>
#include <QSet>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QtQml/qqml.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <memory>
#include <optional>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <string_view>
#include <vector>

namespace {

    class CountingRepository final : public ssa::ports::ISsaRepository {
      public:
        ssa::domain::SsaPageResult page(const ssa::domain::SsaPageRequest& request,
                                        std::stop_token = {}) const override {
            return {{}, 0, request.pageIndex, request.pageSize};
        }

        std::size_t count(const ssa::domain::SsaPageRequest&, std::stop_token = {}) const override {
            return 0;
        }

        std::optional<ssa::domain::SsaRecord>
        recordBySsaNumber(const ssa::domain::SsaNumber&, std::stop_token = {}) const override {
            return std::nullopt;
        }

        std::vector<ssa::domain::SsaDerivadaEntry>
        derivadasDiretas(const ssa::domain::SsaNumber&, std::stop_token = {}) const override {
            return {};
        }

        std::vector<std::string> distinctValues(const ssa::domain::DistinctValuesRequest& request,
                                                std::stop_token = {}) const override {
            if (request.limit == ssa::presentation::kAdvancedDistinctValuesLimit) {
                advancedRequests_.fetch_add(1, std::memory_order_relaxed);
                if (failNextAdvancedRequest_.exchange(false, std::memory_order_acq_rel)) {
                    throw std::runtime_error("advanced values failed once");
                }
            }
            if (request.columnKey == "num_reprogramacoes") {
                reprogrammingRequests_.fetch_add(1, std::memory_order_relaxed);
                return {"0", "1", "3"};
            }
            if (request.columnKey == "setor_executor") {
                quickSectorRequests_.fetch_add(1, std::memory_order_relaxed);
                if (failNextQuickSectorRequest_.exchange(false, std::memory_order_acq_rel)) {
                    throw std::runtime_error("quick sector failed once");
                }
                return {"MEG2"};
            }
            return {"APV"};
        }

        std::size_t maxValueLength(std::string_view, std::stop_token = {}) const override {
            return 3;
        }

        ssa::ports::SsaReadResult readAll(const ssa::domain::SsaPageRequest&,
                                          ssa::ports::SsaRecordConsumer,
                                          std::stop_token = {}) const override {
            return {};
        }

        [[nodiscard]] int advancedRequests() const {
            return advancedRequests_.load(std::memory_order_relaxed);
        }

        [[nodiscard]] int reprogrammingRequests() const {
            return reprogrammingRequests_.load(std::memory_order_relaxed);
        }

        [[nodiscard]] int quickSectorRequests() const {
            return quickSectorRequests_.load(std::memory_order_relaxed);
        }

        void failNextAdvancedRequest() {
            failNextAdvancedRequest_.store(true, std::memory_order_release);
        }

        void failNextQuickSectorRequest() {
            failNextQuickSectorRequest_.store(true, std::memory_order_release);
        }

      private:
        mutable std::atomic<int> advancedRequests_{0};
        mutable std::atomic<int> reprogrammingRequests_{0};
        mutable std::atomic<int> quickSectorRequests_{0};
        mutable std::atomic_bool failNextAdvancedRequest_{false};
        mutable std::atomic_bool failNextQuickSectorRequest_{false};
    };

    [[nodiscard]] QDir repositoryRoot() {
        QDir root = QFileInfo(QString::fromUtf8(__FILE__)).dir();
        if (!root.cdUp() || !root.cdUp()) {
            qFatal("test repository root could not be resolved");
        }
        return root;
    }

    [[nodiscard]] QQuickItem* findQuickItemByProperty(QQuickItem* parent, const char* propertyName,
                                                      const QString& expectedValue) {
        for (auto* child : parent->childItems()) {
            if (child->property(propertyName).toString() == expectedValue) {
                return child;
            }
            if (auto* match = findQuickItemByProperty(child, propertyName, expectedValue)) {
                return match;
            }
        }
        return nullptr;
    }

    [[nodiscard]] QQuickItem* findOwnedQuickItemByProperty(QObject* parent,
                                                           const char* propertyName,
                                                           const QString& expectedValue) {
        for (auto* object : parent->findChildren<QObject*>()) {
            auto* item = qobject_cast<QQuickItem*>(object);
            if (item != nullptr && item->property(propertyName).toString() == expectedValue) {
                return item;
            }
        }
        return nullptr;
    }

    // Finds a non-visual child (e.g. a Popup) declared inside a delegate anywhere under parent.
    [[nodiscard]] QObject* findObjectInItemTree(QQuickItem* parent, const QString& objectName) {
        for (auto* child : parent->childItems()) {
            if (auto* match = child->findChild<QObject*>(objectName, Qt::FindDirectChildrenOnly)) {
                return match;
            }
            if (auto* match = findObjectInItemTree(child, objectName)) {
                return match;
            }
        }
        return nullptr;
    }

    [[nodiscard]] QPoint clickPointInWindow(const QQuickItem& item) {
        return item.mapToScene(item.boundingRect().center()).toPoint();
    }

    [[nodiscard]] qreal linearChannel(const qreal channel) {
        return channel <= 0.04045 ? channel / 12.92 : std::pow((channel + 0.055) / 1.055, 2.4);
    }

    [[nodiscard]] qreal contrastRatio(const QColor& first, const QColor& second) {
        const auto luminance = [](const QColor& color) {
            return 0.2126 * linearChannel(color.redF()) + 0.7152 * linearChannel(color.greenF()) +
                   0.0722 * linearChannel(color.blueF());
        };
        const qreal lighter = std::max(luminance(first), luminance(second));
        const qreal darker = std::min(luminance(first), luminance(second));
        return (lighter + 0.05) / (darker + 0.05);
    }

    constexpr auto kReprogrammingHarness = R"QML(
        import QtQuick
        import QtQuick.Controls
        import SsaConsultaRapida

        Item {
            id: harness
            width: 600
            height: 500
            property int applyCount: 0

            AdvancedReprogrammingFilterCard {
                x: 100
                y: 100
                filterViewModel: testFilterViewModel
                derivation: testFilterViewModel.advanced.derivation
                cardWidth: 360
                cardHeight: 52
                onApplyRequested: harness.applyCount += 1
            }
        }
    )QML";

    constexpr auto kMacroReportHarness = R"QML(
        import QtQuick
        import QtQuick.Controls
        import SsaConsultaRapida

        Item {
            id: harness
            width: 420
            height: 160

            QtObject {
                id: macroModel
                objectName: "macroReportModel"
                property var options: []
                property string selectedMacro: ""
                property string reportTitle: "SSA Executadas Setor"
                property string reportText: "5000 linhas"
                property var reportRows: []
                property var reportChart: ({
                    categories: ["202631"],
                    series: [{ name: "ANA", values: [3] }],
                    available: true,
                    subtitle: "Mes atual",
                    qualityText: ""
                })
                property bool reportGraphOnly: false
                property bool reportLoading: false
                property string reportError: ""
            }

            AdvancedMacroFilterCard {
                objectName: "macroReportCard"
                anchors.fill: parent
                macro: macroModel
                cardWidth: width
                cardHeight: height
            }

            Component.onCompleted: {
                const rows = [];
                for (let index = 0; index < 5000; ++index) {
                    rows.push({
                        group: "MEG",
                        week: "202601",
                        person: "Pessoa " + index,
                        count: 1
                    });
                }
                macroModel.reportRows = rows;
            }
        }
    )QML";

    constexpr auto kAdvancedTextHarness = R"QML(
        import QtQuick
        import QtQuick.Controls
        import SsaConsultaRapida

        Item {
            width: 600
            height: 500

            AdvancedTextFilterCard {
                id: card
                objectName: "advancedTextFilterCard"
                x: 100
                y: 100
                property var loadedValues: []
                property bool loadedValuesLoading: false
                property int loadedMaxValueLength: 0
                property string loadedValuesError: ""

                key: "situacao"
                label: "Situacao"
                operatorModes: [{ label: "=", mode: "equals" }]
                allValues: loadedValues
                visibleValues: loadedValues
                valuesLoading: loadedValuesLoading
                valuesError: loadedValuesError
                maxValueLength: loadedMaxValueLength
                textFilter: ""
                includeValues: []
                excludeValues: []
                operatorIndex: 0
                operatorLabel: "="
                cardWidth: 360
                cardHeight: 52

                function reloadOptionState() {
                    loadedValues = filterViewModel.columnValueOptionsFor(key);
                    loadedValuesLoading = filterViewModel.columnValueOptionsLoadingFor(key);
                    loadedMaxValueLength = filterViewModel.columnValueMaxLengthFor(key);
                    loadedValuesError = filterViewModel.columnValueOptionsErrorFor(key);
                }

                Connections {
                    target: filterViewModel
                    function onColumnValueOptionsChangedFor(key) {
                        if (key === card.key)
                            card.reloadOptionState();
                    }
                }

                onOptionsRequested: {
                    if (loadedValues.length === 0 && !loadedValuesLoading)
                        filterViewModel.refreshColumnValueOptionsFor(key);
                }
            }
        }
    )QML";

    constexpr auto kAdvancedGridHarness = R"QML(
        import QtQuick
        import SsaConsultaRapida

        Item {
            width: 1400
            height: 700

            AdvancedTextFilterGrid {
                objectName: "advancedTextFilterGrid"
                width: parent.width
                filterViewModel: testFilterViewModel
                textFilters: testFilterViewModel.advanced.text
                advanced: testFilterViewModel.advanced
            }
        }
    )QML";

    class AdvancedPopupQmlTest final : public QObject {
        Q_OBJECT

      private slots:
        void initTestCase() {
            const QDir root = repositoryRoot();
            const QUrl themeUrl = QUrl::fromLocalFile(root.filePath("app/desktop/qml/Theme.qml"));
            QVERIFY(qmlRegisterSingletonType(themeUrl, "SsaConsultaRapida", 1, 0, "Theme") >= 0);
            const QDir components(root.filePath("app/desktop/qml/components"));
            QVERIFY(qmlRegisterType(QUrl::fromLocalFile(components.filePath("ActionButton.qml")),
                                    "SsaConsultaRapida", 1, 0, "ActionButton") >= 0);
            QVERIFY(qmlRegisterType(QUrl::fromLocalFile(components.filePath("SummaryTag.qml")),
                                    "SsaConsultaRapida", 1, 0, "SummaryTag") >= 0);
            QVERIFY(
                qmlRegisterType(QUrl::fromLocalFile(components.filePath("FilterSummaryBar.qml")),
                                "SsaConsultaRapida", 1, 0, "FilterSummaryBar") >= 0);
            QVERIFY(qmlRegisterType(QUrl::fromLocalFile(components.filePath("AppTextField.qml")),
                                    "SsaConsultaRapida", 1, 0, "AppTextField") >= 0);
            QVERIFY(qmlRegisterType(QUrl::fromLocalFile(components.filePath("AppCheckBox.qml")),
                                    "SsaConsultaRapida", 1, 0, "AppCheckBox") >= 0);
            QVERIFY(qmlRegisterType(QUrl::fromLocalFile(components.filePath("AppComboBox.qml")),
                                    "SsaConsultaRapida", 1, 0, "AppComboBox") >= 0);
            QVERIFY(qmlRegisterType(QUrl::fromLocalFile(components.filePath("AppSpinBox.qml")),
                                    "SsaConsultaRapida", 1, 0, "AppSpinBox") >= 0);
            QVERIFY(qmlRegisterType(QUrl::fromLocalFile(components.filePath("FilterCard.qml")),
                                    "SsaConsultaRapida", 1, 0, "FilterCard") >= 0);
            QVERIFY(
                qmlRegisterType(QUrl::fromLocalFile(components.filePath("ValueOptionsStatus.qml")),
                                "SsaConsultaRapida", 1, 0, "ValueOptionsStatus") >= 0);
            QVERIFY(qmlRegisterType(
                        QUrl::fromLocalFile(components.filePath("AdvancedTextValuePopup.qml")),
                        "SsaConsultaRapida", 1, 0, "AdvancedTextValuePopup") >= 0);
            QVERIFY(qmlRegisterType(
                        QUrl::fromLocalFile(components.filePath("AdvancedTextFilterCard.qml")),
                        "SsaConsultaRapida", 1, 0, "AdvancedTextFilterCard") >= 0);
            QVERIFY(qmlRegisterType(
                        QUrl::fromLocalFile(components.filePath("ReprogrammingValuePopup.qml")),
                        "SsaConsultaRapida", 1, 0, "ReprogrammingValuePopup") >= 0);
            QVERIFY(
                qmlRegisterType(
                    QUrl::fromLocalFile(components.filePath("AdvancedReprogrammingFilterCard.qml")),
                    "SsaConsultaRapida", 1, 0, "AdvancedReprogrammingFilterCard") >= 0);
            QVERIFY(qmlRegisterType(
                        QUrl::fromLocalFile(components.filePath("AdvancedMacroFilterCard.qml")),
                        "SsaConsultaRapida", 1, 0, "AdvancedMacroFilterCard") >= 0);
            QVERIFY(qmlRegisterType(
                        QUrl::fromLocalFile(components.filePath("AdvancedWeekEmissionCard.qml")),
                        "SsaConsultaRapida", 1, 0, "AdvancedWeekEmissionCard") >= 0);
            QVERIFY(qmlRegisterType(
                        QUrl::fromLocalFile(components.filePath("AdvancedWeekExecutionCard.qml")),
                        "SsaConsultaRapida", 1, 0, "AdvancedWeekExecutionCard") >= 0);
            QVERIFY(
                qmlRegisterType(
                    QUrl::fromLocalFile(components.filePath("AdvancedDerivationFilterCard.qml")),
                    "SsaConsultaRapida", 1, 0, "AdvancedDerivationFilterCard") >= 0);
            QVERIFY(qmlRegisterType(
                        QUrl::fromLocalFile(components.filePath("AdvancedTextFilterGrid.qml")),
                        "SsaConsultaRapida", 1, 0, "AdvancedTextFilterGrid") >= 0);
            const QDir analytics(root.filePath("app/desktop/qml/analytics"));
            for (const auto& [fileName, typeName] :
                 std::array<std::pair<const char*, const char*>, 6>{
                     {{"AnalyticsChart.qml", "AnalyticsChart"},
                      {"AnalyticsChartCanvas.qml", "AnalyticsChartCanvas"},
                      {"AnalyticsChartLegend.qml", "AnalyticsChartLegend"},
                      {"AnalyticsChartTable.qml", "AnalyticsChartTable"},
                      {"AnalyticsChartTooltip.qml", "AnalyticsChartTooltip"},
                      {"AnalyticsChartCard.qml", "AnalyticsChartCard"}}}) {
                QVERIFY(qmlRegisterType(QUrl::fromLocalFile(analytics.filePath(fileName)),
                                        "SsaConsultaRapida", 1, 0, typeName) >= 0);
            }
            QVERIFY(qmlRegisterType(
                        QUrl::fromLocalFile(components.filePath("DetailsRelationNavigator.qml")),
                        "SsaConsultaRapida", 1, 0, "DetailsRelationNavigator") >= 0);
            QVERIFY(qmlRegisterType(QUrl::fromLocalFile(components.filePath("DetailsPanel.qml")),
                                    "SsaConsultaRapida", 1, 0, "DetailsPanel") >= 0);
            QVERIFY(
                qmlRegisterType(QUrl::fromLocalFile(components.filePath("SavedFilterControls.qml")),
                                "SsaConsultaRapida", 1, 0, "SavedFilterControls") >= 0);
            QVERIFY(qmlRegisterType(QUrl::fromLocalFile(components.filePath("SearchAndPager.qml")),
                                    "SsaConsultaRapida", 1, 0, "SearchAndPager") >= 0);
            QVERIFY(qmlRegisterType(QUrl::fromLocalFile(components.filePath("DerivadasGraph.qml")),
                                    "SsaConsultaRapida", 1, 0, "DerivadasGraph") >= 0);
            QVERIFY(qmlRegisterType(QUrl::fromLocalFile(components.filePath("SsaTable.qml")),
                                    "SsaConsultaRapida", 1, 0, "SsaTable") >= 0);
            QVERIFY(
                qmlRegisterType(QUrl::fromLocalFile(components.filePath("PagerQuickFilters.qml")),
                                "SsaConsultaRapida", 1, 0, "PagerQuickFilters") >= 0);
            QVERIFY(qmlRegisterType(QUrl::fromLocalFile(components.filePath("FilterTabButton.qml")),
                                    "SsaConsultaRapida", 1, 0, "FilterTabButton") >= 0);
        }

        void combo_near_the_window_bottom_opens_upward() {
            QQmlEngine engine;
            QQmlComponent component(&engine);
            component.setData(R"QML(
                import QtQuick
                import SsaConsultaRapida

                Item {
                    width: 600
                    height: 500
                    AppComboBox {
                        objectName: "bottomCombo"
                        x: 100
                        y: 430
                        width: 200
                        model: 20
                    }
                }
            )QML",
                              QUrl(QStringLiteral("inmemory:/BottomComboHarness.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading, 1000);
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));
            QQuickWindow window;
            window.setGeometry(0, 0, 600, 500);
            std::unique_ptr<QObject> harness(component.create());
            QVERIFY2(harness != nullptr, qPrintable(component.errorString()));
            auto* harnessItem = qobject_cast<QQuickItem*>(harness.get());
            QVERIFY(harnessItem != nullptr);
            harnessItem->setParentItem(window.contentItem());
            window.show();
            QTRY_VERIFY_WITH_TIMEOUT(window.isExposed(), 1000);
            auto* combo = harnessItem->findChild<QQuickItem*>(QStringLiteral("bottomCombo"));
            QVERIFY(combo != nullptr);
            auto* popup = combo->property("popup").value<QObject*>();
            QVERIFY(popup != nullptr);

            QVERIFY(QMetaObject::invokeMethod(popup, "open"));
            QTRY_VERIFY_WITH_TIMEOUT(popup->property("opened").toBool(), 1000);

            // 40 px below the combo would show a sliver of one row: flip up instead.
            const auto comboTop = combo->mapToScene(QPointF{0, 0}).y();
            const auto popupY = popup->property("y").toReal();
            const auto popupHeight = popup->property("height").toReal();
            qInfo() << "bottom combo top" << comboTop << "popup y" << popupY << "height"
                    << popupHeight;
            QVERIFY(popupHeight >= 3 * 30);
            QVERIFY(popupY + popupHeight <= comboTop);
        }

        void reprogramming_only_checkbox_commits_only_when_apply_is_clicked() {
            auto repository = std::make_shared<CountingRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            ssa::presentation::FilterPanelViewModel filters(service);
            auto* advanced =
                qobject_cast<ssa::presentation::FilterPanelAdvancedViewModel*>(filters.advanced());
            QVERIFY(advanced != nullptr);
            auto* derivation = qobject_cast<ssa::presentation::AdvancedDerivationFilterViewModel*>(
                advanced->derivation());
            QVERIFY(derivation != nullptr);
            derivation->setReprogrammingValues({QStringLiteral("1")});
            QQmlEngine engine;
            engine.rootContext()->setContextProperty(QStringLiteral("testFilterViewModel"),
                                                     &filters);
            QQmlComponent component(&engine);
            component.setData(kReprogrammingHarness,
                              QUrl(QStringLiteral("inmemory:/ReprogrammingPopupHarness.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading, 1000);
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));

            QQuickWindow window;
            window.setGeometry(0, 0, 600, 500);
            std::unique_ptr<QObject> harness(component.create());
            QVERIFY2(harness != nullptr, qPrintable(component.errorString()));
            auto* harnessItem = qobject_cast<QQuickItem*>(harness.get());
            QVERIFY(harnessItem != nullptr);
            harnessItem->setParentItem(window.contentItem());
            window.show();

            QTRY_VERIFY_WITH_TIMEOUT(window.isExposed(), 1000);
            auto* openButton = findQuickItemByProperty(harnessItem, "text", QStringLiteral("..."));
            QVERIFY(openButton != nullptr);
            QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier,
                              clickPointInWindow(*openButton));
            auto* onlyReprogrammed = findQuickItemByProperty(window.contentItem(), "text",
                                                             QStringLiteral("Todas com Reprog."));
            QTRY_VERIFY_WITH_TIMEOUT(onlyReprogrammed != nullptr && onlyReprogrammed->isVisible(),
                                     1000);
            QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier,
                              clickPointInWindow(*onlyReprogrammed));
            auto* card = findOwnedQuickItemByProperty(harness.get(), "reprogrammingColumnKey",
                                                      QStringLiteral("num_reprogramacoes"));
            QVERIFY(card != nullptr);
            QVERIFY(card->property("selectedReprogrammingValues").toStringList().isEmpty());
            QTest::keyClick(&window, Qt::Key_Escape);

            QTRY_VERIFY_WITH_TIMEOUT(!onlyReprogrammed->isVisible(), 1000);
            QCOMPARE(derivation->onlyReprogrammed(), false);
            QCOMPARE(derivation->reprogrammingValues(), QStringList({QStringLiteral("1")}));
            QCOMPARE(harness->property("applyCount").toInt(), 0);

            QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier,
                              clickPointInWindow(*openButton));
            QTRY_VERIFY_WITH_TIMEOUT(onlyReprogrammed->isVisible(), 1000);
            QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier,
                              clickPointInWindow(*onlyReprogrammed));
            auto* applyButton =
                findQuickItemByProperty(window.contentItem(), "text", QStringLiteral("Aplicar"));
            QVERIFY(applyButton != nullptr);
            QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier,
                              clickPointInWindow(*applyButton));

            QTRY_COMPARE_WITH_TIMEOUT(harness->property("applyCount").toInt(), 1, 1000);
            QCOMPARE(derivation->onlyReprogrammed(), true);
            QVERIFY(derivation->reprogrammingValues().isEmpty());
        }

        void open_value_lists_reload_after_data_source_reset() {
            auto repository = std::make_shared<CountingRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            ssa::presentation::FilterPanelViewModel filters(service);
            QQmlEngine engine;
            engine.rootContext()->setContextProperty(QStringLiteral("testFilterViewModel"),
                                                     &filters);
            QQmlComponent component(&engine);
            component.setData(kAdvancedGridHarness,
                              QUrl(QStringLiteral("inmemory:/AdvancedGridResetHarness.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading, 1000);
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));

            QQuickWindow window;
            window.setGeometry(0, 0, 1400, 700);
            std::unique_ptr<QObject> harness(component.create());
            QVERIFY2(harness != nullptr, qPrintable(component.errorString()));
            auto* harnessItem = qobject_cast<QQuickItem*>(harness.get());
            QVERIFY(harnessItem != nullptr);
            harnessItem->setParentItem(window.contentItem());
            window.show();
            QTRY_VERIFY_WITH_TIMEOUT(window.isExposed(), 1000);
            auto* textPopup = findObjectInItemTree(
                harnessItem, QStringLiteral("advancedTextValuePopup_situacao"));
            auto* reprogrammingPopup =
                findObjectInItemTree(harnessItem, QStringLiteral("reprogrammingValuePopup"));
            QVERIFY(textPopup != nullptr);
            QVERIFY(reprogrammingPopup != nullptr);

            // A reset with every list closed does not query the database.
            filters.invalidateDataSourceOptions();
            QCoreApplication::processEvents();
            QCOMPARE(repository->advancedRequests(), 0);

            QVERIFY(QMetaObject::invokeMethod(textPopup, "openForCurrentFilter"));
            const QStringList textValues{QStringLiteral("APV")};
            QTRY_COMPARE_WITH_TIMEOUT(textPopup->property("allValues").toStringList(), textValues,
                                      1000);
            QCOMPARE(repository->advancedRequests(), 1);

            // "Carregar dados" or an import resets the options while the popup is open.
            filters.invalidateDataSourceOptions();

            QTRY_COMPARE_WITH_TIMEOUT(repository->advancedRequests(), 2, 1000);
            QTRY_COMPARE_WITH_TIMEOUT(textPopup->property("allValues").toStringList(), textValues,
                                      1000);
            QVERIFY(textPopup->property("visible").toBool());
            QVERIFY(QMetaObject::invokeMethod(textPopup, "close"));
            QTRY_VERIFY_WITH_TIMEOUT(!textPopup->property("visible").toBool(), 1000);

            // The single-value combo list of the same card reloads too.
            auto* valueSelector = findQuickItemByProperty(
                harnessItem, "objectName", QStringLiteral("advancedValueSelector_situacao"));
            QVERIFY(valueSelector != nullptr);
            auto* valueSelectorPopup = valueSelector->property("popup").value<QObject*>();
            QVERIFY(valueSelectorPopup != nullptr);
            QVERIFY(QMetaObject::invokeMethod(valueSelectorPopup, "open"));
            QTRY_VERIFY_WITH_TIMEOUT(valueSelectorPopup->property("visible").toBool(), 1000);
            filters.invalidateDataSourceOptions();
            QTRY_COMPARE_WITH_TIMEOUT(repository->advancedRequests(), 3, 1000);
            QTRY_COMPARE_WITH_TIMEOUT(valueSelector->property("count").toInt(), 1, 1000);
            QVERIFY(QMetaObject::invokeMethod(valueSelectorPopup, "close"));
            QTRY_VERIFY_WITH_TIMEOUT(!valueSelectorPopup->property("visible").toBool(), 1000);

            QVERIFY(QMetaObject::invokeMethod(reprogrammingPopup, "open"));
            QTRY_COMPARE_WITH_TIMEOUT(repository->reprogrammingRequests(), 1, 1000);
            QTRY_COMPARE_WITH_TIMEOUT(
                reprogrammingPopup->property("optionValues").toStringList().size(), 3, 1000);

            filters.invalidateDataSourceOptions();

            QTRY_COMPARE_WITH_TIMEOUT(repository->reprogrammingRequests(), 2, 1000);
            QTRY_COMPARE_WITH_TIMEOUT(
                reprogrammingPopup->property("optionValues").toStringList().size(), 3, 1000);
            // 3 text + 2 reprogramming requests: the closed text lists did not query again.
            QCOMPARE(repository->advancedRequests(), 5);
        }

        void spin_box_shows_the_value_its_model_keeps_data() {
            QTest::addColumn<int>("initial");
            QTest::addColumn<QString>("typed");
            QTest::addColumn<int>("expected");
            // The model rounds to its step and clamps, like the preferences setters.
            QTest::newRow("below minimum") << 10 << QStringLiteral("5") << 10;
            QTest::newRow("rounded to the same value") << 25 << QStringLiteral("27") << 25;
            QTest::newRow("rounded to a new value") << 25 << QStringLiteral("33") << 35;
        }

        void spin_box_shows_the_value_its_model_keeps() {
            QFETCH(int, initial);
            QFETCH(QString, typed);
            QFETCH(int, expected);
            QQmlEngine engine;
            QQmlComponent component(&engine);
            component.setData(R"QML(
                import QtQuick
                import SsaConsultaRapida

                Item {
                    id: harness
                    width: 300
                    height: 120
                    property int modelValue: 10
                    AppSpinBox {
                        objectName: "modelSpinBox"
                        x: 20
                        y: 20
                        from: 10
                        to: 500
                        stepSize: 5
                        modelValue: harness.modelValue
                        onValueModified: harness.modelValue = Math.max(10, Math.round(value / 5) * 5)
                    }
                }
            )QML",
                              QUrl(QStringLiteral("inmemory:/SpinBoxModelHarness.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading, 1000);
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));
            QQuickWindow window;
            window.setGeometry(0, 0, 300, 120);
            std::unique_ptr<QObject> harness(component.create());
            QVERIFY2(harness != nullptr, qPrintable(component.errorString()));
            QVERIFY(harness->setProperty("modelValue", initial));
            auto* harnessItem = qobject_cast<QQuickItem*>(harness.get());
            QVERIFY(harnessItem != nullptr);
            harnessItem->setParentItem(window.contentItem());
            window.show();
            QTRY_VERIFY_WITH_TIMEOUT(window.isExposed(), 1000);
            auto* spinBox = harness->findChild<QQuickItem*>(QStringLiteral("modelSpinBox"));
            QVERIFY(spinBox != nullptr);
            auto* input = qvariant_cast<QQuickItem*>(spinBox->property("contentItem"));
            QVERIFY(input != nullptr);
            window.requestActivate();
            QTRY_VERIFY_WITH_TIMEOUT(window.isActive(), 1000);
            input->forceActiveFocus();
            QTRY_VERIFY_WITH_TIMEOUT(input->hasActiveFocus(), 1000);
            QVERIFY(QMetaObject::invokeMethod(input, "selectAll"));
            for (const QChar digit : typed) {
                QTest::keyClick(&window, digit.toLatin1());
            }
            QTest::keyClick(&window, Qt::Key_Return);

            // What the field shows is what the model kept (re-synced after the handler ran).
            QTRY_COMPARE_WITH_TIMEOUT(spinBox->property("value").toInt(), expected, 1000);
            QCOMPARE(harness->property("modelValue").toInt(), expected);
            QCOMPARE(input->property("text").toString(), QString::number(expected));

            // A later programmatic change (preferences load, reset) still reaches the field.
            QVERIFY(harness->setProperty("modelValue", 100));
            QCOMPARE(spinBox->property("value").toInt(), 100);
            QCOMPARE(input->property("text").toString(), QStringLiteral("100"));
        }

        void week_cards_apply_both_typed_bounds() {
            auto repository = std::make_shared<CountingRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            ssa::presentation::FilterPanelViewModel filters(service);
            auto* advanced =
                qobject_cast<ssa::presentation::FilterPanelAdvancedViewModel*>(filters.advanced());
            QVERIFY(advanced != nullptr);
            auto* week = advanced->week();
            QQmlEngine engine;
            engine.rootContext()->setContextProperty(QStringLiteral("weekViewModel"), week);
            QQmlComponent component(&engine);
            component.setData(R"QML(
                import QtQuick
                import SsaConsultaRapida
                Item {
                    AdvancedWeekEmissionCard {
                        objectName: "emission"; week: weekViewModel; cardWidth: 360; cardHeight: 52
                    }
                    AdvancedWeekExecutionCard {
                        objectName: "execution"; week: weekViewModel; cardWidth: 360; cardHeight: 52
                    }
                }
            )QML",
                              QUrl(QStringLiteral("inmemory:/WeekCardsHarness.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading, 1000);
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));
            std::unique_ptr<QObject> harness(component.create());
            QVERIFY2(harness != nullptr, qPrintable(component.errorString()));
            const QString current = QString::number(
                ssa::presentation::AdvancedWeekFilterViewModel::isoYearWeek(QDate::currentDate()));

            for (const auto& [name, startKey, endKey] : std::array<std::array<const char*, 3>, 2>{
                     {{"emission", "issueWeekStartFilter", "issueWeekEndFilter"},
                      {"execution", "executionWeekStartFilter", "executionWeekEndFilter"}}}) {
                auto* card = harness->findChild<QObject*>(QString::fromLatin1(name));
                QVERIFY(card != nullptr);
                QVERIFY(card->setProperty("rangeStartDraft", QStringLiteral("202601")));
                QVERIFY(card->setProperty("rangeEndDraft", QStringLiteral("202610")));
                QVERIFY(QMetaObject::invokeMethod(card, "submit"));
                QCOMPARE(week->property(startKey).toString(), QStringLiteral("202601"));
                QCOMPARE(week->property(endKey).toString(), QStringLiteral("202610"));

                QVERIFY(card->setProperty("rangeStartDraft", QStringLiteral("202602")));
                QVERIFY(card->setProperty("rangeEndDraft", QString()));
                QVERIFY(QMetaObject::invokeMethod(card, "submit"));
                QCOMPARE(week->property(startKey).toString(), QStringLiteral("202602"));
                QCOMPARE(week->property(endKey).toString(), current);
            }
        }

        void distinct_value_error_is_visible_and_retryable_in_qml() {
            auto repository = std::make_shared<CountingRepository>();
            repository->failNextAdvancedRequest();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            ssa::presentation::FilterPanelViewModel filters(service);
            QQmlEngine engine;
            engine.rootContext()->setContextProperty(QStringLiteral("filterViewModel"), &filters);
            QQmlComponent component(&engine);
            component.setData(kAdvancedTextHarness,
                              QUrl(QStringLiteral("inmemory:/AdvancedPopupRetryHarness.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading, 1000);
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));

            QQuickWindow window;
            window.setGeometry(0, 0, 600, 500);
            std::unique_ptr<QObject> harness(component.create());
            QVERIFY2(harness != nullptr, qPrintable(component.errorString()));
            auto* harnessItem = qobject_cast<QQuickItem*>(harness.get());
            QVERIFY(harnessItem != nullptr);
            harnessItem->setParentItem(window.contentItem());
            window.show();

            QTRY_VERIFY_WITH_TIMEOUT(window.isExposed(), 1000);
            auto* popup =
                harness->findChild<QObject*>(QStringLiteral("advancedTextValuePopup_situacao"));
            QVERIFY(popup != nullptr);
            QTest::ignoreMessage(QtWarningMsg,
                                 "Column value query failed: advanced values failed once");
            QVERIFY(QMetaObject::invokeMethod(popup, "openForCurrentFilter"));
            QTRY_COMPARE_WITH_TIMEOUT(repository->advancedRequests(), 1, 1000);
            QTRY_COMPARE_WITH_TIMEOUT(popup->property("valuesError").toString(),
                                      QString("Falha ao consultar valores"), 1000);

            auto* retryButton = findOwnedQuickItemByProperty(
                popup, "objectName", QStringLiteral("advancedTextValueRetryButton_situacao"));
            QTRY_VERIFY_WITH_TIMEOUT(retryButton != nullptr && retryButton->isVisible(), 1000);
            auto* optionList = findOwnedQuickItemByProperty(
                popup, "objectName", QStringLiteral("advancedTextValueOptionList_situacao"));
            QVERIFY(optionList != nullptr);
            QVERIFY(!optionList->isVisible());
            QVERIFY(QMetaObject::invokeMethod(retryButton, "click"));

            QTRY_COMPARE_WITH_TIMEOUT(repository->advancedRequests(), 2, 1000);
            QTRY_COMPARE_WITH_TIMEOUT(popup->property("valuesError").toString(), QString(), 1000);
            QTRY_COMPARE_WITH_TIMEOUT(popup->property("allValues").toStringList().size(), 1, 1000);
        }

        void macro_graph_only_opens_a_real_chart_window() {
            QQmlEngine engine;
            QQmlComponent component(&engine);
            component.setData(kMacroReportHarness,
                              QUrl(QStringLiteral("inmemory:/MacroGraphHarness.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading, 3000);
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));

            std::unique_ptr<QObject> harness(component.create());
            QVERIFY2(harness != nullptr, qPrintable(component.errorString()));
            auto* macroModel = harness->findChild<QObject*>(QStringLiteral("macroReportModel"));
            QVERIFY(macroModel != nullptr);
            QVERIFY(macroModel->setProperty("reportGraphOnly", true));

            QQuickWindow* graphWindow = nullptr;
            QObject* graphChart = nullptr;
            QTRY_VERIFY_WITH_TIMEOUT(([&] {
                                         graphWindow = harness->findChild<QQuickWindow*>(
                                             QStringLiteral("executadasReportWindow"));
                                         graphChart = harness->findChild<QObject*>(
                                             QStringLiteral("executadasReportChart"));
                                         return graphWindow != nullptr && graphChart != nullptr &&
                                                graphWindow->isVisible();
                                     })(),
                                     1000);
            QCOMPARE(graphChart->property("chartType").toString(), QStringLiteral("stackedBar"));
        }

        void table_double_click_selects_row_and_opens_details_once() {
            ssa::presentation::SsaTableModel tableModel("numero_ssa");
            ssa::domain::SsaPageResult page;
            page.rows.push_back(
                ssa::domain::SsaRecord{{{"numero_ssa", "202600001"}, {"situacao", "APV"}}});
            page.totalRows = 1;
            page.pageSize = 1;
            std::vector<std::string> keys{"situacao"};
            auto columns = ssa::presentation::SsaColumnDisplayCatalog{}.resolveAll(keys);
            ssa::presentation::SsaTableDisplayValues displayValues;
            displayValues.values.emplace_back(QStringLiteral("APV"));
            displayValues.rowCount = 1;
            displayValues.columnCount = 1;
            tableModel.setPage(std::move(page), std::move(keys), std::move(columns),
                               std::move(displayValues));
            QQmlEngine engine;
            engine.rootContext()->setContextProperty(QStringLiteral("testTableModel"), &tableModel);
            QQmlComponent component(&engine);
            component.setData(R"QML(
                import QtQuick
                import QtQuick.Controls
                import SsaConsultaRapida

                Item {
                    id: harness
                    width: 400
                    height: 240
                    property int selectionCount: 0
                    property int detailsCount: 0
                    property alias currentRow: viewModel.currentRow

                    QtObject {
                        id: graphModel
                        property int nodeCount: 0
                    }

                    QtObject {
                        id: detailsObject
                        property var graphModel: graphModel
                    }

                    QtObject {
                        id: viewModel
                        property var tableHeaders: [{
                            key: "situacao",
                            label: "Situacao",
                            labelFull: "Situacao",
                            width: 160,
                            sorted: false,
                            filtered: false,
                            opensSam: false
                        }]
                        property var tableModel: testTableModel
                        property int currentRow: -1
                        property int totalRows: 2
                        property bool canSelectNextRow: currentRow >= 0 && currentRow < 1
                        property bool canSelectPreviousRow: currentRow > 0
                        property var details: detailsObject

                        function selectRow(row) {
                            currentRow = row;
                            harness.selectionCount += 1;
                        }

                        function sortByColumn(column) {}
                        function setFilterPanelFocusColumn(key) {}
                        function selectNextRow() {
                            selectRow(currentRow + 1);
                        }
                        function selectPreviousRow() {
                            selectRow(currentRow - 1);
                        }
                    }

                    SsaTable {
                        id: table
                        objectName: "keyboardTable"
                        anchors.fill: parent
                        viewModel: viewModel
                        density: "compact"
                        onDetailsWindowRequested: harness.detailsCount += 1
                    }

                    function firstCellCenter() {
                        return table.firstCellCenterForSmoke();
                    }
                }
            )QML",
                              QUrl(QStringLiteral("inmemory:/SsaTableDoubleClickHarness.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading, 1000);
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));

            QQuickWindow window;
            window.setGeometry(0, 0, 400, 240);
            std::unique_ptr<QObject> harness(component.create());
            QVERIFY2(harness != nullptr, qPrintable(component.errorString()));
            auto* harnessItem = qobject_cast<QQuickItem*>(harness.get());
            QVERIFY(harnessItem != nullptr);
            harnessItem->setParentItem(window.contentItem());
            window.show();

            QTRY_VERIFY_WITH_TIMEOUT(window.isExposed(), 1000);
            QVariant firstCellCenter;
            QTRY_VERIFY_WITH_TIMEOUT(([&] {
                                         firstCellCenter.clear();
                                         return QMetaObject::invokeMethod(
                                                    harness.get(), "firstCellCenter",
                                                    Q_RETURN_ARG(QVariant, firstCellCenter)) &&
                                                firstCellCenter.toPointF().x() >= 0;
                                     })(),
                                     1000);
            const auto cellCenter = harnessItem->mapToScene(firstCellCenter.toPointF());
            QTest::mouseDClick(&window, Qt::LeftButton, Qt::NoModifier, cellCenter.toPoint(), 10);

            QTRY_COMPARE_WITH_TIMEOUT(harness->property("detailsCount").toInt(), 1, 1000);
            QCOMPARE(harness->property("selectionCount").toInt(), 1);
            QCOMPARE(harness->property("currentRow").toInt(), 0);

            auto* table = harness->findChild<QQuickItem*>(QStringLiteral("keyboardTable"));
            QVERIFY(table != nullptr);
            table->forceActiveFocus();
            QTRY_VERIFY_WITH_TIMEOUT(table->hasActiveFocus(), 1000);
            QTest::keyClick(&window, Qt::Key_Down);
            QCOMPARE(harness->property("currentRow").toInt(), 1);
            QTest::keyClick(&window, Qt::Key_Up);
            QCOMPARE(harness->property("currentRow").toInt(), 0);
            QTest::keyClick(&window, Qt::Key_Return);
            QCOMPARE(harness->property("selectionCount").toInt(), 3);
            QCOMPARE(harness->property("detailsCount").toInt(), 2);
        }

        void ssa_table_cell_text_forces_normal_weight() {
            QFile source(repositoryRoot().filePath("app/desktop/qml/components/SsaTable.qml"));
            QVERIFY2(source.open(QIODevice::ReadOnly | QIODevice::Text),
                     qPrintable(source.errorString()));
            const QString text = QString::fromUtf8(source.readAll());
            QVERIFY(text.contains(QStringLiteral("font.weight: Font.Normal")));
            QVERIFY(text.contains(QStringLiteral("font.underline: false")));
            QVERIFY(text.contains(
                QStringLiteral("color: Theme.readableText(cellDelegate.color, Theme.text)")));
            QVERIFY(!text.contains(
                QStringLiteral("cellDelegate.opensSam || cellDelegate.isDerivationLink || "
                               "cellDelegate.opensDerivationGraph ? "
                               "Theme.readableText(cellDelegate.color, Theme.accentStrong)")));
            QVERIFY(!text.contains(QStringLiteral(
                "font.underline: cellDelegate.opensSam || cellDelegate.isDerivationLink || "
                "cellDelegate.opensDerivationGraph")));
        }

        void search_and_pager_keeps_search_actions_before_summary_controls() {
            QQmlEngine engine;
            QQmlComponent component(&engine);
            component.setData(R"QML(
                import QtQuick
                import SsaConsultaRapida

                Item {
                    width: 1500
                    height: 160

                    QtObject {
                        id: search
                        property string text: ""
                        function clear() {}
                        function apply() {}
                    }
                    QtObject {
                        id: sector
                        property var selectorValues: []
                        property int selectorIndex: -1
                        property string quickSector: ""
                        property bool hasMultipleSectorSelections: false
                        property string optionsError: ""
                    }
                    QtObject {
                        id: filters
                        property var activeFilterEntries: []
                        property bool excludeScaSesSte: false
                        property bool hasExclusionFilter: false
                        property var statusShortcutValues: []
                        property string activeFilterSummary: ""
                        property var sector: sector
                        function removeActiveFilter(entry) {}
                        function resetFilters() {}
                    }
                    QtObject {
                        id: browse
                        property var filters: filters
                        property var search: search
                        property bool canUndoFilters: true
                        property int pageNumber: 1
                        property int pageCount: 1
                        property int pageSize: 50
                        function undoFilters() {}
                        function previousPage() {}
                        function nextPage() {}
                        function apply() {}
                    }
                    QtObject {
                        id: preferences
                        property var savedFilters: []
                        function hasActiveFilter() { return false; }
                        function notifyNoActiveFilter() {}
                        function suggestedFilterName() { return ""; }
                        function applySavedFilter(name) {}
                        function removeSavedFilter(name) {}
                        function saveCurrentFilter(name) {}
                    }

                    SearchAndPager {
                        objectName: "searchAndPager"
                        anchors.fill: parent
                        viewModel: browse
                        preferenceFlow: preferences
                        currentWeekText: "Semana ISO 31"
                        ssaCountText: "10/20"
                    }
                }
            )QML",
                              QUrl(QStringLiteral("inmemory:/SearchAndPagerLayoutHarness.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading, 1000);
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));

            QQuickWindow window;
            window.setGeometry(0, 0, 1500, 160);
            std::unique_ptr<QObject> harness(component.create());
            QVERIFY2(harness != nullptr, qPrintable(component.errorString()));
            auto* harnessItem = qobject_cast<QQuickItem*>(harness.get());
            QVERIFY(harnessItem != nullptr);
            harnessItem->setParentItem(window.contentItem());
            window.show();

            QTRY_VERIFY_WITH_TIMEOUT(window.isExposed(), 1000);
            auto* searchGroup = harness->findChild<QQuickItem*>(QStringLiteral("mainSearchGroup"));
            auto* undo = harness->findChild<QQuickItem*>(QStringLiteral("mainUndoButton"));
            auto* searchInput = harness->findChild<QQuickItem*>(QStringLiteral("mainSearchInput"));
            auto* clear = harness->findChild<QQuickItem*>(QStringLiteral("mainClearButton"));
            auto* apply = harness->findChild<QQuickItem*>(QStringLiteral("mainApplyButton"));
            auto* week = harness->findChild<QQuickItem*>(QStringLiteral("mainWeekLabel"));
            auto* count = harness->findChild<QQuickItem*>(QStringLiteral("mainSsaCountLabel"));
            auto* countSuffix =
                harness->findChild<QQuickItem*>(QStringLiteral("mainSsaCountSuffixLabel"));
            auto* import = harness->findChild<QQuickItem*>(QStringLiteral("mainImportXlsxButton"));
            auto* preferences =
                harness->findChild<QQuickItem*>(QStringLiteral("mainPreferencesButton"));
            auto* theme = harness->findChild<QQuickItem*>(QStringLiteral("mainThemeButton"));
            QVERIFY(searchGroup != nullptr);
            QVERIFY(undo != nullptr);
            QVERIFY(searchInput != nullptr);
            QVERIFY(clear != nullptr);
            QVERIFY(apply != nullptr);
            QVERIFY(week != nullptr);
            QVERIFY(count != nullptr);
            QVERIFY(countSuffix != nullptr);
            QVERIFY(import != nullptr);
            QVERIFY(preferences != nullptr);
            QVERIFY(theme != nullptr);

            const auto left = [](const QQuickItem* item) { return item->mapToScene({0, 0}).x(); };
            const auto right = [](const QQuickItem* item) {
                return item->mapToScene({item->width(), 0}).x();
            };
            QVERIFY(left(searchGroup) <= left(undo));
            QVERIFY(left(undo) < left(searchInput));
            QVERIFY(left(searchInput) < left(clear));
            QVERIFY(left(clear) < left(apply));
            QVERIFY(left(apply) < left(week));
            QVERIFY(left(week) < left(count));
            QVERIFY(left(count) < left(import));
            QVERIFY(left(import) < left(preferences));
            QVERIFY(left(preferences) < left(theme));
            // Owner 2026-11-04: week and count gaps 40 -> 38 give 4 px more before the "+"
            // button (8 px after "SSAs", button 32 px, 4 px before import); import keeps its
            // original position.
            QCOMPARE(qRound(left(week) - right(searchGroup)), 38);
            QCOMPARE(qRound(left(count) - right(week)), 38);
            QCOMPARE(qRound(left(import) - right(countSuffix)), 44);
            QCOMPARE(week->property("font").value<QFont>().pixelSize(), 16);
            QCOMPARE(count->property("font").value<QFont>().pixelSize(), 14);
            QCOMPARE(count->property("font").value<QFont>().weight(), QFont::DemiBold);
            QCOMPARE(countSuffix->property("font").value<QFont>().pixelSize(), 14);
            QCOMPARE(countSuffix->property("font").value<QFont>().weight(), QFont::Normal);
            QCOMPARE(count->property("text").toString(), QString("10/20"));
            QCOMPARE(countSuffix->property("text").toString(), QString("SSAs"));
            QVERIFY(qvariant_cast<QQuickItem*>(week->property("background")) == nullptr);
            QVERIFY(qvariant_cast<QQuickItem*>(count->property("background")) == nullptr);
            QVERIFY(theme->mapToScene({theme->width(), 0}).x() <=
                    harnessItem->mapToScene({harnessItem->width(), 0}).x());
        }

        void advanced_filter_command_buttons_are_compact_and_regular_weight() {
            const QStringList componentFiles{
                QStringLiteral("AdvancedTextFilterCard.qml"),
                QStringLiteral("AdvancedMacroFilterCard.qml"),
                QStringLiteral("AdvancedReprogrammingFilterCard.qml"),
                QStringLiteral("AdvancedWeekEmissionCard.qml"),
                QStringLiteral("AdvancedWeekExecutionCard.qml"),
            };
            const QDir components(
                repositoryRoot().filePath(QStringLiteral("app/desktop/qml/components")));
            for (const QString& fileName : componentFiles) {
                QFile source(components.filePath(fileName));
                QVERIFY2(source.open(QIODevice::ReadOnly | QIODevice::Text),
                         qPrintable(source.errorString()));
                const QString text = QString::fromUtf8(source.readAll());
                QVERIFY2(text.contains(QStringLiteral("Theme.filterCommandWidth")),
                         qPrintable(fileName + " must use the compact command width"));
                QVERIFY2(text.contains(QStringLiteral("font.pixelSize: Theme.fontSizeMicro")),
                         qPrintable(fileName + " must use the compact command font"));
                QVERIFY2(!text.contains(QStringLiteral("text: \"X\"")),
                         qPrintable(fileName + " must not render an uppercase clear command"));
            }
        }

        void derivation_graph_exports_a_decodable_png_from_the_real_model() {
            ssa::presentation::DerivadasGraphModel graphModel;
            graphModel.buildFromRelations(
                QStringLiteral("202600001"),
                {QVariantMap{{"role", "current"}, {"ssa", "202600001"}},
                 QVariantMap{{"role", "child"}, {"ssa", "202600002"}, {"status", "STE"}}});

            QQmlEngine engine;
            QQmlComponent component(&engine);
            component.setData(R"QML(
                import QtQuick
                import QtQuick.Controls
                import SsaConsultaRapida

                Item {
                    required property var testGraphModel
                    width: 520
                    height: 260

                    DerivadasGraph {
                        objectName: "pngGraph"
                        anchors.fill: parent
                        graphModel: parent.testGraphModel
                    }
                }
            )QML",
                              QUrl(QStringLiteral("inmemory:/GraphPngHarness.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading, 1000);
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));

            QVariantMap initialProperties;
            initialProperties.insert(QStringLiteral("testGraphModel"),
                                     QVariant::fromValue<QObject*>(&graphModel));
            std::unique_ptr<QObject> harness(
                component.createWithInitialProperties(initialProperties));
            QVERIFY2(harness != nullptr, qPrintable(component.errorString()));

            QQuickWindow window;
            window.setGeometry(0, 0, 520, 260);
            auto* harnessItem = qobject_cast<QQuickItem*>(harness.get());
            QVERIFY(harnessItem != nullptr);
            harnessItem->setParentItem(window.contentItem());
            window.show();
            QTRY_VERIFY_WITH_TIMEOUT(window.isExposed(), 1000);

            auto* graph = harness->findChild<QQuickItem*>(QStringLiteral("pngGraph"));
            QVERIFY(graph != nullptr);
            QTemporaryDir outputDirectory;
            QVERIFY(outputDirectory.isValid());
            const auto outputPath = outputDirectory.filePath(QStringLiteral("graph.png"));
            QSignalSpy exportSpy(graph, SIGNAL(exportFinished(bool)));
            const QUrl outputUrl = QUrl::fromLocalFile(outputPath);
            const QVariant outputValue = outputUrl;

            QString localPath;
            QVERIFY(QMetaObject::invokeMethod(&graphModel, "localFilePath",
                                              Q_RETURN_ARG(QString, localPath),
                                              Q_ARG(QUrl, outputUrl)));
            QCOMPARE(localPath, outputPath);

            QVERIFY(QMetaObject::invokeMethod(graph, "savePng", Q_ARG(QVariant, outputValue)));

            QTRY_COMPARE_WITH_TIMEOUT(exportSpy.count(), 1, 3000);
            QCOMPARE(exportSpy.at(0).at(0).toBool(), true);
            const QImage image(outputPath);
            QVERIFY(!image.isNull());
            QVERIFY(image.width() > 0);
            QVERIFY(image.height() > 0);

            const auto unicodePath =
                outputDirectory.filePath(QStringLiteral("graph space \u00E7.png"));
            const QVariant unicodeUrl = QUrl::fromLocalFile(unicodePath);
            QVERIFY(QMetaObject::invokeMethod(graph, "savePng", Q_ARG(QVariant, unicodeUrl)));
            QTRY_COMPARE_WITH_TIMEOUT(exportSpy.count(), 2, 3000);
            QCOMPARE(exportSpy.at(1).at(0).toBool(), true);
            QVERIFY(!QImage(unicodePath).isNull());

            const std::array<QUrl, 4> nonLocalUrls = {
                QUrl{},
                QUrl(QStringLiteral("relative.png")),
                QUrl(QStringLiteral("qrc:/graph.png")),
                QUrl(QStringLiteral("https://example.invalid/graph.png")),
            };
            const QDir outputFiles(outputDirectory.path());
            const auto filesBefore = outputFiles.entryList(QDir::Files, QDir::Name);
            for (const auto& nonLocalUrl : nonLocalUrls) {
                QVERIFY(QMetaObject::invokeMethod(&graphModel, "localFilePath",
                                                  Q_RETURN_ARG(QString, localPath),
                                                  Q_ARG(QUrl, nonLocalUrl)));
                QVERIFY(localPath.isEmpty());

                const int expectedSignals = exportSpy.count() + 1;
                const QVariant nonLocalValue = nonLocalUrl;
                QVERIFY(
                    QMetaObject::invokeMethod(graph, "savePng", Q_ARG(QVariant, nonLocalValue)));
                QTRY_COMPARE_WITH_TIMEOUT(exportSpy.count(), expectedSignals, 3000);
                QCOMPARE(exportSpy.last().at(0).toBool(), false);
                QCOMPARE(outputFiles.entryList(QDir::Files, QDir::Name), filesBefore);
            }
        }

        void derivation_graph_model_delegates_windows_file_urls_to_qt() {
            ssa::presentation::DerivadasGraphModel graphModel;
            const std::array<QUrl, 2> localUrls = {
                QUrl(QStringLiteral("file:///C:/SSA/graph.png")),
                QUrl(QStringLiteral("file://server/share/graph.png")),
            };

            for (const auto& url : localUrls) {
                QVERIFY(url.isLocalFile());
                QCOMPARE(graphModel.localFilePath(url), url.toLocalFile());
            }
        }

        void filter_summary_restores_previous_surplus_distribution() {
            QQmlEngine engine;
            QQmlComponent component(&engine);
            component.setData(R"QML(
                import QtQuick
                import QtQuick.Controls
                import SsaConsultaRapida

                Item {
                    width: 900
                    height: 44

                    QtObject {
                        id: filters
                        property bool excludeScaSesSte: false
                        property bool hasExclusionFilter: false
                        property var activeFilterEntries: [
                            { text: "Exec: IEE3, MEL4", kind: "column", key: "setor_executor" },
                            { text: "Sit: SEE", kind: "column", key: "situacao" }
                        ]

                        function removeActiveFilter(entry) {}
                    }

                    FilterSummaryBar {
                        id: summary
                        objectName: "filterSummaryBar"
                        anchors.fill: parent
                        filterViewModel: filters
                        searchText: "!G097"
                    }
                }
            )QML",
                              QUrl(QStringLiteral("inmemory:/FilterSummaryBarHarness.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading, 1000);
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));

            QQuickWindow window;
            window.setGeometry(0, 0, 900, 44);
            std::unique_ptr<QObject> harness(component.create());
            QVERIFY2(harness != nullptr, qPrintable(component.errorString()));
            auto* harnessItem = qobject_cast<QQuickItem*>(harness.get());
            QVERIFY(harnessItem != nullptr);
            harnessItem->setParentItem(window.contentItem());
            window.show();

            QTRY_VERIFY_WITH_TIMEOUT(window.isExposed(), 1000);
            auto* summary = harness->findChild<QQuickItem*>(QStringLiteral("filterSummaryBar"));
            QVERIFY(summary != nullptr);

            const auto visibleTags = [&]() {
                QList<QQuickItem*> tags;
                QList<QQuickItem*> pending{summary};
                while (!pending.isEmpty()) {
                    auto* item = pending.takeLast();
                    pending.append(item->childItems());
                    if (item != summary && item->isVisible() &&
                        item->property("naturalWidth").isValid()) {
                        tags.append(item);
                    }
                }
                std::ranges::sort(tags, [](const QQuickItem* left, const QQuickItem* right) {
                    return left->mapToScene({0, 0}).x() < right->mapToScene({0, 0}).x();
                });
                return tags;
            };

            QTRY_COMPARE_WITH_TIMEOUT(visibleTags().size(), 3, 1000);
            const auto wideTags = visibleTags();
            QList<QQuickItem*> removeButtons;
            QList<QQuickItem*> pending{summary};
            while (!pending.isEmpty()) {
                auto* item = pending.takeLast();
                pending.append(item->childItems());
                if (item != summary && item->isVisible() &&
                    item->property("text").toString() == QStringLiteral("x") &&
                    item->property("hovered").isValid()) {
                    removeButtons.append(item);
                }
            }
            QTRY_COMPARE_WITH_TIMEOUT(removeButtons.size(), 4, 1000);
            // Tags and their remove controls share the area above the scroll-bar reserve.
            const qreal summaryCenterY =
                summary->mapToScene({0, summary->property("tagAreaHeight").toReal() / 2}).y();
            for (const auto* button : removeButtons) {
                const qreal buttonCenterY = button->mapToScene(button->boundingRect().center()).y();
                QVERIFY2(std::abs(buttonCenterY - summaryCenterY) <= 0.5,
                         qPrintable(QStringLiteral("filter remove control vertical offset: %1 px")
                                        .arg(buttonCenterY - summaryCenterY)));
            }

            qreal totalNaturalWidth = 0;
            qreal minimumTagWidth = wideTags.front()->width();
            qreal maximumTagWidth = minimumTagWidth;
            for (const auto* tag : wideTags) {
                const qreal naturalWidth = tag->property("naturalWidth").toReal();
                QVERIFY2(tag->property("compact").toBool(),
                         "multiple applied filters must retain compact presentation");
                QVERIFY2(tag->width() > naturalWidth + 1.0,
                         "wide summary must distribute available width across applied filters");
                minimumTagWidth = (std::min)(minimumTagWidth, tag->width());
                maximumTagWidth = (std::max)(maximumTagWidth, tag->width());
                totalNaturalWidth += naturalWidth;
            }
            QVERIFY2(maximumTagWidth - minimumTagWidth <= 1.0,
                     "wide summary must retain equal applied-filter widths when they fit");

            const auto narrowWidth =
                (std::max)(1, static_cast<int>(std::floor(totalNaturalWidth)) - 1);
            harnessItem->setWidth(narrowWidth);
            window.setWidth(narrowWidth);
            QTRY_COMPARE_WITH_TIMEOUT(summary->width(), narrowWidth, 1000);
            const auto narrowTags = visibleTags();
            QCOMPARE(narrowTags.size(), 3);
            qreal narrowContentWidth = 0;
            for (const auto* tag : narrowTags) {
                const qreal naturalWidth = tag->property("naturalWidth").toReal();
                QVERIFY2(tag->width() + 1.0 >= naturalWidth,
                         "narrow summary compressed a tag below its natural width");
                narrowContentWidth += tag->width();
            }
            QVERIFY2(narrowContentWidth > summary->width(),
                     "narrow summary did not preserve overflowing natural widths");
        }

        void theme_semantic_foreground_pairs_meet_wcag_aa() {
            QQmlEngine engine;
            QQmlComponent component(&engine);
            component.setData(R"QML(
                import QtQuick
                import SsaConsultaRapida

                QtObject {
                    id: harness
                    property string selectedTheme: Theme.themeName
                    property string backgroundRole: "window"
                    property string foregroundRole: "text"
                    property string preferredRole: ""
                    property bool usesReadableText: true
                    readonly property string activeTheme: Theme.themeName
                    readonly property color resolvedForeground: {
                        const selectedPalette = Theme.palette;
                        if (!usesReadableText)
                            return Qt.color(selectedPalette[foregroundRole]);
                        const preferred = preferredRole.length > 0 ? Qt.color(selectedPalette[preferredRole]) : undefined;
                        return Theme.readableText(Qt.color(selectedPalette[backgroundRole]), preferred);
                    }

                    onSelectedThemeChanged: Theme.themeName = selectedTheme
                }
            )QML",
                              QUrl(QStringLiteral("inmemory:/ThemeForegroundHarness.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading, 1000);
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));

            std::unique_ptr<QObject> harness(component.create());
            QVERIFY2(harness != nullptr, qPrintable(component.errorString()));
            const QString initialTheme = harness->property("activeTheme").toString();
            QVERIFY(!initialTheme.isEmpty());
            const auto restoreTheme =
                qScopeGuard([&] { harness->setProperty("selectedTheme", initialTheme); });

            QQmlComponent paletteComponent(&engine);
            paletteComponent.setData(R"QML(
                import QtQuick
                import SsaConsultaRapida

                QtObject {
                    readonly property var allPalettes: Theme.palettes
                    readonly property var allOptions: Theme.themeOptions
                }
            )QML",
                                     QUrl(QStringLiteral("inmemory:/ThemePaletteHarness.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(paletteComponent.status() != QQmlComponent::Loading, 1000);
            QVERIFY2(paletteComponent.isReady(), qPrintable(paletteComponent.errorString()));

            std::unique_ptr<QObject> paletteHarness(paletteComponent.create());
            QVERIFY2(paletteHarness != nullptr, qPrintable(paletteComponent.errorString()));
            const QVariantMap palettes =
                paletteHarness->property("allPalettes").value<QJSValue>().toVariant().toMap();
            const QVariantList options =
                paletteHarness->property("allOptions").value<QJSValue>().toVariant().toList();
            QCOMPARE(palettes.size(), 39);
            QVERIFY(options.contains(QStringLiteral("system")));
            QCOMPARE(options.size(), palettes.size() + 1);

            struct TextForegroundBinding {
                QString component;
                QString backgroundRole;
                QString foregroundRole;
                QString preferredRole;
                bool usesReadableText;
            };
            const std::array bindings{
                TextForegroundBinding{QStringLiteral("AppComboBox enabled"),
                                      QStringLiteral("panelRaised"),
                                      QStringLiteral("text"),
                                      {},
                                      false},
                TextForegroundBinding{QStringLiteral("ActionButton normal"),
                                      QStringLiteral("accent"),
                                      {},
                                      QStringLiteral("accentText"),
                                      true},
                TextForegroundBinding{QStringLiteral("FilterTabButton checked"),
                                      QStringLiteral("accent"),
                                      {},
                                      QStringLiteral("accentText"),
                                      true},
                TextForegroundBinding{QStringLiteral("PagerQuickFilters hover"),
                                      QStringLiteral("accentSoft"),
                                      {},
                                      QStringLiteral("text"),
                                      true},
                TextForegroundBinding{QStringLiteral("ThemeDialog selected theme"),
                                      QStringLiteral("accentSoft"),
                                      {},
                                      QStringLiteral("accentText"),
                                      true},
                TextForegroundBinding{QStringLiteral("SsaTable reorder target"),
                                      QStringLiteral("accentSoft"),
                                      {},
                                      QStringLiteral("accentStrong"),
                                      true},
                TextForegroundBinding{QStringLiteral("AnalyticsChart table link"),
                                      QStringLiteral("panel"),
                                      {},
                                      QStringLiteral("link"),
                                      true},
                TextForegroundBinding{QStringLiteral("AnalyticsChartTable header"),
                                      QStringLiteral("tableHeader"),
                                      QStringLiteral("text"),
                                      {},
                                      false},
                TextForegroundBinding{QStringLiteral("AboutDialog version"),
                                      QStringLiteral("panel"),
                                      {},
                                      QStringLiteral("accent"),
                                      true},
            };

            int paletteCount = 0;
            int pythonThemeCount = 0;
            QStringList failures;
            for (const QVariant& option : options) {
                const QString themeName = option.toString();
                if (themeName == QStringLiteral("system")) {
                    continue;
                }
                ++paletteCount;
                if (themeName.endsWith(QStringLiteral("py"))) {
                    ++pythonThemeCount;
                }
                QVERIFY2(palettes.contains(themeName), qPrintable("missing palette: " + themeName));
                const QVariantMap palette = palettes.value(themeName).toMap();

                harness->setProperty("selectedTheme", themeName);
                QTRY_COMPARE_WITH_TIMEOUT(harness->property("activeTheme").toString(), themeName,
                                          1000);
                for (const TextForegroundBinding& binding : bindings) {
                    const QColor background{palette.value(binding.backgroundRole).toString()};
                    QVERIFY2(background.isValid(),
                             qPrintable(themeName + " invalid role: " + binding.backgroundRole));
                    QColor preferred;
                    if (!binding.preferredRole.isEmpty()) {
                        preferred = QColor{palette.value(binding.preferredRole).toString()};
                        QVERIFY2(preferred.isValid(),
                                 qPrintable(themeName +
                                            " invalid preferred role: " + binding.preferredRole));
                    }
                    harness->setProperty("backgroundRole", binding.backgroundRole);
                    harness->setProperty("preferredRole", binding.preferredRole);
                    if (binding.usesReadableText) {
                        harness->setProperty("usesReadableText", true);
                        harness->setProperty("foregroundRole", binding.foregroundRole);
                    } else {
                        harness->setProperty("foregroundRole", binding.foregroundRole);
                        harness->setProperty("usesReadableText", false);
                    }
                    const QColor foreground{
                        harness->property("resolvedForeground").value<QColor>()};
                    if (!foreground.isValid()) {
                        failures.append(themeName + " invalid foreground for " + binding.component);
                        continue;
                    }
                    const qreal ratio = contrastRatio(foreground, background);
                    if (ratio < 4.5) {
                        failures.append(
                            QStringLiteral("%1: %2 uses %3 on %4 (%5:1)")
                                .arg(themeName, binding.component,
                                     binding.usesReadableText ? QStringLiteral("Theme.readableText")
                                                              : binding.foregroundRole,
                                     binding.backgroundRole, QString::number(ratio, 'f', 2)));
                    }
                    if (binding.usesReadableText && preferred.isValid() &&
                        contrastRatio(preferred, background) >= 4.5 && foreground != preferred) {
                        failures.append(themeName + " did not preserve preferred foreground for " +
                                        binding.component);
                    }
                }
            }
            QCOMPARE(paletteCount, 39);
            QCOMPARE(pythonThemeCount, 13);

            if (!failures.isEmpty()) {
                QFAIL(qPrintable(QStringLiteral("text contrast below AA (4.5:1):\n%1")
                                     .arg(failures.join('\n'))));
            }

            harness->setProperty("selectedTheme", initialTheme);
            QTRY_COMPARE_WITH_TIMEOUT(harness->property("activeTheme").toString(), initialTheme,
                                      1000);
        }
    };

} // namespace

QTEST_MAIN(AdvancedPopupQmlTest)

#include "AdvancedPopupQmlTest.moc"
