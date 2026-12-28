// QtTest smoke tests of QML popups, filter cards, table drag, image exports, theme contrast.
#include "ChartImageExport.h"
#include "MeasuredWait.h"
#include "domain/ColumnCatalog.h"
#include "domain/SsaTypes.h"
#include "ports/ISsaRepository.h"
#include "presentation/AdvancedDerivationFilterViewModel.h"
#include "presentation/AdvancedTextFilterViewModel.h"
#include "presentation/BackgroundTask.h"
#include "presentation/DerivadasGraphModel.h"
#include "presentation/FilterPanelAdvancedViewModel.h"
#include "presentation/FilterPanelDistinctValueRequestBuilder.h"
#include "presentation/FilterPanelViewModel.h"
#include "presentation/SsaColumnDisplayCatalog.h"
#include "presentation/SsaTableModel.h"
#include "query/SsaQueryService.h"

#include <QColor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJSValue>
#include <QObject>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlExpression>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QXmlStreamReader>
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
                return {"0", "1", "3"};
            }
            if (request.columnKey == "setor_executor") {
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

        void failNextAdvancedRequest() {
            failNextAdvancedRequest_.store(true, std::memory_order_release);
        }

      private:
        mutable std::atomic<int> advancedRequests_{0};
        mutable std::atomic_bool failNextAdvancedRequest_{false};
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

    // A QML "property var" read from C++: a JS array or object arrives wrapped in a QJSValue.
    [[nodiscard]] QVariant jsProperty(const QObject& object, const char* name) {
        const auto value = object.property(name);
        return value.metaType() == QMetaType::fromType<QJSValue>()
                   ? value.value<QJSValue>().toVariant()
                   : value;
    }

    // The real text, week and derivation view models; the macro is a stand-in whose report
    // section is on screen, so the macro row is taller than the others.
    constexpr auto kAdvancedGridHarness = R"QML(
        import QtQuick
        import SsaConsultaRapida

        Item {
            id: harness
            width: 1000
            height: 600
            property var hidden: []

            QtObject {
                id: macroStandIn
                objectName: "macroStandIn"
                property string selectedMacro: ""
                property var options: []
                property bool reportGraphOnly: false
                property var reportRows: []
                property bool reportLoading: false
                property string reportError: "falha"
                property string reportTitle: ""
                property string reportText: ""
                property var reportChart: ({})
            }

            QtObject {
                id: advancedStandIn
                property var text: testFilterViewModel.advanced.text
                property var week: testFilterViewModel.advanced.week
                property var derivation: testFilterViewModel.advanced.derivation
                property var macro: macroStandIn
            }

            AdvancedTextFilterGrid {
                objectName: "advancedGrid"
                width: parent.width
                filterViewModel: testFilterViewModel
                textFilters: testFilterViewModel.advanced.text
                advanced: advancedStandIn
                hiddenCards: harness.hidden
            }
        }
    )QML";

    // The advanced filter grid on a window, with its cards in display order.
    struct AdvancedGridFixture final {
        std::shared_ptr<CountingRepository> repository = std::make_shared<CountingRepository>();
        std::shared_ptr<ssa::query::SsaQueryService> service =
            std::make_shared<ssa::query::SsaQueryService>(repository);
        ssa::presentation::FilterPanelViewModel filters{service};
        QQmlEngine engine;
        QQuickWindow window;
        std::unique_ptr<QObject> harness;
        QQuickItem* grid = nullptr;
        std::vector<QQuickItem*> cards;
        QString error;

        AdvancedGridFixture() {
            engine.rootContext()->setContextProperty(QStringLiteral("testFilterViewModel"),
                                                     &filters);
            QQmlComponent component(&engine);
            component.setData(kAdvancedGridHarness,
                              QUrl(QStringLiteral("inmemory:/AdvancedGridHarness.qml")));
            // Every early return leaves a non-empty error: an empty one let the slot go on to a
            // window that was never shown and fail on isExposed (P194, 2026-12-21).
            if (!QTest::qWaitFor([&] { return component.status() != QQmlComponent::Loading; },
                                 ssa::tests::qmlLoadWaitMs())) {
                error = QStringLiteral("advanced grid harness still loading after %1 ms")
                            .arg(ssa::tests::qmlLoadWaitMs());
                return;
            }
            if (!component.isReady()) {
                error = component.errorString();
                return;
            }
            window.setGeometry(0, 0, 1000, 600);
            harness.reset(component.create());
            auto* harnessItem = qobject_cast<QQuickItem*>(harness.get());
            if (harnessItem == nullptr) {
                error = QStringLiteral("advanced grid harness is not an Item: %1")
                            .arg(component.errorString());
                return;
            }
            harnessItem->setParentItem(window.contentItem());
            window.show();
            grid = harnessItem->findChild<QQuickItem*>(QStringLiteral("advancedGrid"));
            if (grid == nullptr || grid->childItems().isEmpty()) {
                error = QStringLiteral("advanced grid not found");
                return;
            }
            for (auto* item : grid->childItems().constFirst()->childItems()) {
                if (item->property("filterActive").isValid()) {
                    cards.push_back(item);
                }
            }
        }

        [[nodiscard]] QStringList cardKeys() const {
            QStringList keys;
            for (const auto* card : cards) {
                keys.push_back(card->property("key").toString());
            }
            return keys;
        }
    };

    class AdvancedPopupQmlTest final : public QObject {
        Q_OBJECT

      private slots:
        // A QML error in the log is a failure of the test that caused it.
        void init() {
            QTest::failOnWarning(QRegularExpression(QStringLiteral("TypeError|ReferenceError")));
        }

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
            QVERIFY(qmlRegisterType(QUrl::fromLocalFile(components.filePath("AppMenu.qml")),
                                    "SsaConsultaRapida", 1, 0, "AppMenu") >= 0);
            QVERIFY(qmlRegisterType(QUrl::fromLocalFile(components.filePath("AppScrollBar.qml")),
                                    "SsaConsultaRapida", 1, 0, "AppScrollBar") >= 0);
            QVERIFY(qmlRegisterType(QUrl::fromLocalFile(components.filePath("AppSpinBox.qml")),
                                    "SsaConsultaRapida", 1, 0, "AppSpinBox") >= 0);
            QVERIFY(qmlRegisterType(QUrl::fromLocalFile(components.filePath("FilterCard.qml")),
                                    "SsaConsultaRapida", 1, 0, "FilterCard") >= 0);
            // The first box of the advanced cards names its field (owner 2026-12-04).
            QVERIFY(qmlRegisterType(QUrl::fromLocalFile(components.filePath("FilterNameBox.qml")),
                                    "SsaConsultaRapida", 1, 0, "FilterNameBox") >= 0);
            // The cards, the transitions diagram and the macro card draw their commands with it.
            QVERIFY(qmlRegisterType(QUrl::fromLocalFile(components.filePath("IconButton.qml")),
                                    "SsaConsultaRapida", 1, 0, "IconButton") >= 0);
            QVERIFY(
                qmlRegisterType(QUrl::fromLocalFile(components.filePath("ValueOptionsStatus.qml")),
                                "SsaConsultaRapida", 1, 0, "ValueOptionsStatus") >= 0);
            QVERIFY(
                qmlRegisterType(QUrl::fromLocalFile(components.filePath("PopupWindowFollower.qml")),
                                "SsaConsultaRapida", 1, 0, "PopupWindowFollower") >= 0);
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
                 std::array<std::pair<const char*, const char*>, 7>{
                     {{"AnalyticsChart.qml", "AnalyticsChart"},
                      {"AnalyticsChartCanvas.qml", "AnalyticsChartCanvas"},
                      {"AnalyticsChartLegend.qml", "AnalyticsChartLegend"},
                      {"AnalyticsChartSnapshot.qml", "AnalyticsChartSnapshot"},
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
            // The details tabs draw their face with it.
            QVERIFY(qmlRegisterType(QUrl::fromLocalFile(components.filePath("TabFace.qml")),
                                    "SsaConsultaRapida", 1, 0, "TabFace") >= 0);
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
            QVERIFY(qmlRegisterType(QUrl::fromLocalFile(components.filePath("SsaTimelineView.qml")),
                                    "SsaConsultaRapida", 1, 0, "SsaTimelineView") >= 0);
            QVERIFY(qmlRegisterType(
                        QUrl::fromLocalFile(components.filePath("SsaTransitionsDiagram.qml")),
                        "SsaConsultaRapida", 1, 0, "SsaTransitionsDiagram") >= 0);
            QVERIFY(qmlRegisterType(
                        QUrl::fromLocalFile(components.filePath("ExportBackgroundMenu.qml")),
                        "SsaConsultaRapida", 1, 0, "ExportBackgroundMenu") >= 0);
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
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));
            QQuickWindow window;
            window.setGeometry(0, 0, 600, 500);
            std::unique_ptr<QObject> harness(component.create());
            QVERIFY2(harness != nullptr, qPrintable(component.errorString()));
            auto* harnessItem = qobject_cast<QQuickItem*>(harness.get());
            QVERIFY(harnessItem != nullptr);
            harnessItem->setParentItem(window.contentItem());
            window.show();
            QTRY_VERIFY_WITH_TIMEOUT(window.isExposed(), ssa::tests::windowExposeWaitMs());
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
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));

            QQuickWindow window;
            window.setGeometry(0, 0, 600, 500);
            std::unique_ptr<QObject> harness(component.create());
            QVERIFY2(harness != nullptr, qPrintable(component.errorString()));
            auto* harnessItem = qobject_cast<QQuickItem*>(harness.get());
            QVERIFY(harnessItem != nullptr);
            harnessItem->setParentItem(window.contentItem());
            window.show();

            QTRY_VERIFY_WITH_TIMEOUT(window.isExposed(), ssa::tests::windowExposeWaitMs());
            // 2026-12-03 (owner A16): "..." is now an icon button, found by its hint.
            auto* openButton =
                findQuickItemByProperty(harnessItem, "hint", QStringLiteral("Selecionar valores"));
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

        // External review 2026-12-28: with a value applied, "Todas com Reprog." of the box cleared
        // the value and filtered nothing.
        void reprogramming_box_all_replaces_an_applied_value() {
            auto service = std::make_shared<ssa::query::SsaQueryService>(
                std::make_shared<CountingRepository>());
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
                              QUrl(QStringLiteral("inmemory:/ReprogrammingBoxHarness.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
            std::unique_ptr<QObject> harness(component.create());
            QVERIFY2(harness != nullptr, qPrintable(component.errorString()));
            auto* box = harness->findChild<QObject*>(QStringLiteral("reprogrammingValueSelector"));
            QVERIFY(box != nullptr);
            box->setProperty("currentIndex", 0);
            QVERIFY(QMetaObject::invokeMethod(box, "activated", Q_ARG(int, 0)));
            QCOMPARE(derivation->onlyReprogrammed(), true);
            QVERIFY(derivation->reprogrammingValues().isEmpty());
            QCOMPARE(harness->property("applyCount").toInt(), 1);
        }

        void hidden_advanced_card_leaves_the_grid_and_the_macro_row_keeps_its_height() {
            AdvancedGridFixture fixture;
            QVERIFY2(fixture.error.isEmpty(), qPrintable(fixture.error));
            QTRY_VERIFY_WITH_TIMEOUT(fixture.window.isExposed(), ssa::tests::windowExposeWaitMs());
            auto* grid = fixture.grid;
            const auto& cards = fixture.cards;
            const auto keys = fixture.cardKeys();
            QStringList catalogKeys;
            for (const auto key : ssa::domain::ColumnCatalog::advancedFilterCardKeys()) {
                catalogKeys.push_back(QString::fromUtf8(key.data(), qsizetype(key.size())));
            }
            QCOMPARE(keys, catalogKeys);
            QCOMPARE(jsProperty(*grid, "cardChoices").toList().size(), keys.size());
            const auto tall = grid->property("macroCellHeight").toReal();
            QTRY_VERIFY_WITH_TIMEOUT(cards.at(1)->x() > 0, 1000);
            // 2026-12-03 (owner, one line per card): a card is its filter row inside its padding
            // (the grid no longer has textCellHeight), and the rows and the columns have their
            // own spacing.
            const auto compact = cards.front()->height();
            QCOMPARE(compact, cards.front()->property("contentHeight").toReal() +
                                  2 * cards.front()->property("padding").toReal());
            QVERIFY(tall > compact);
            const auto columns = static_cast<qsizetype>(std::ranges::count_if(
                cards, [](const QQuickItem* card) { return qFuzzyIsNull(card->y()); }));
            const auto cardWidth = cards.front()->width();
            const auto spacing = cards.at(1)->x() - cardWidth;
            const auto rowSpacing = cards.at(static_cast<std::size_t>(columns))->y() - compact;
            const auto macroIndex = keys.indexOf(QStringLiteral("macro"));
            QVERIFY(columns > 1 && macroIndex >= columns);

            // Every card on screen sits in its cell among the visible ones; only the macro
            // row is tall and the grid is exactly as high as its rows.
            const auto verifyLayout = [&](const QStringList& hidden) {
                QVERIFY(fixture.harness->setProperty("hidden", hidden));
                QStringList shown;
                for (const auto& key : keys) {
                    if (!hidden.contains(key)) {
                        shown.push_back(key);
                    }
                }
                QTRY_COMPARE_WITH_TIMEOUT(jsProperty(*grid, "shownKeys").toStringList(), shown,
                                          1000);
                const auto macroCell = shown.indexOf(QStringLiteral("macro"));
                const auto macroRow = macroCell < 0 ? -1 : macroCell / columns;
                const auto rows = (shown.size() + columns - 1) / columns;
                const auto rowTop = [&](const qsizetype row) {
                    return static_cast<qreal>(row) * (compact + rowSpacing) +
                           (macroRow >= 0 && row > macroRow ? tall - compact : 0);
                };
                QTRY_COMPARE_WITH_TIMEOUT(grid->height(), rowTop(rows) - rowSpacing, 1000);
                for (qsizetype index = 0; index < keys.size(); ++index) {
                    const auto* card = cards.at(static_cast<std::size_t>(index));
                    const auto cell = shown.indexOf(keys.at(index));
                    QVERIFY2(card->isVisible() == (cell >= 0), qPrintable(keys.at(index)));
                    if (cell < 0) {
                        continue;
                    }
                    const auto row = cell / columns;
                    QVERIFY2(qFuzzyCompare(card->height(), row == macroRow ? tall : compact),
                             qPrintable(QStringLiteral("%1 height %2 in row %3 (macro row %4)")
                                            .arg(keys.at(index))
                                            .arg(card->height())
                                            .arg(row)
                                            .arg(macroRow)));
                    const auto expectedX =
                        static_cast<qreal>(cell % columns) * (cardWidth + spacing);
                    // Waited for: hiding one card may keep the row count and the grid height (the
                    // height wait above returns at once), and the Grid moves its cards at its next
                    // polish. The key in the message names the card that left its cell.
                    QTRY_VERIFY2_WITH_TIMEOUT(
                        qFuzzyCompare(card->x() + 1, expectedX + 1),
                        qPrintable(QStringLiteral("%1 x %2, expected %3 (cell %4)")
                                       .arg(keys.at(index))
                                       .arg(card->x())
                                       .arg(expectedX)
                                       .arg(cell)),
                        1000);
                    QCOMPARE(card->y(), rowTop(row));
                }
                qInfo() << "advanced grid hidden" << hidden.size() << "columns" << columns << "rows"
                        << rows << "macro row" << macroRow << "height" << grid->height();
            };
            verifyLayout({});
            if (QTest::currentTestFailed()) {
                return;
            }

            // Hiding the cards before it pulls the macro card to the end of the row above.
            const auto hidden = keys.first(macroIndex % columns + 1);
            verifyLayout(hidden);
            if (QTest::currentTestFailed()) {
                return;
            }

            // The last card and the macro card itself: no row is tall and no gap is left.
            verifyLayout(hidden + QStringList{QStringLiteral("derivation")});
            if (QTest::currentTestFailed()) {
                return;
            }
            verifyLayout({QStringLiteral("macro"), QStringLiteral("situacao")});
            if (QTest::currentTestFailed()) {
                return;
            }
            verifyLayout({});
        }

        void advanced_card_with_an_active_filter_stays_visible_when_hidden() {
            AdvancedGridFixture fixture;
            QVERIFY2(fixture.error.isEmpty(), qPrintable(fixture.error));
            QTRY_VERIFY_WITH_TIMEOUT(fixture.window.isExposed(), ssa::tests::windowExposeWaitMs());
            auto* advanced = qobject_cast<ssa::presentation::FilterPanelAdvancedViewModel*>(
                fixture.filters.advanced());
            QVERIFY(advanced != nullptr);
            auto* text =
                qobject_cast<ssa::presentation::AdvancedTextFilterViewModel*>(advanced->text());
            auto* macro = fixture.harness->findChild<QObject*>(QStringLiteral("macroStandIn"));
            QVERIFY(text != nullptr && macro != nullptr);
            const auto keys = fixture.cardKeys();
            const auto visibleKeys = [&fixture] {
                QStringList visible;
                for (const auto* card : fixture.cards) {
                    if (card->isVisible()) {
                        visible.push_back(card->property("key").toString());
                    }
                }
                return visible;
            };

            // Every card marked hidden and no filter: the grid is empty.
            QVERIFY(fixture.harness->setProperty("hidden", keys));
            QTRY_COMPARE_WITH_TIMEOUT(visibleKeys(), QStringList{}, 1000);
            QTRY_COMPARE_WITH_TIMEOUT(fixture.grid->height(), 0.0, 1000);

            // A filter on a hidden card brings that card back, in card order.
            text->setTextFilter(QStringLiteral("situacao"), QStringLiteral("APG"));
            QTRY_COMPARE_WITH_TIMEOUT(visibleKeys(), QStringList{QStringLiteral("situacao")}, 1000);
            QVERIFY(macro->setProperty("selectedMacro", QStringLiteral("ssas_para_baixar")));
            QVERIFY(advanced->derivation()->setProperty("onlyReprogrammed", true));
            QVERIFY(
                advanced->week()->setProperty("issueWeekStartFilter", QStringLiteral("202601")));
            QVERIFY(
                advanced->week()->setProperty("executionWeekEndFilter", QStringLiteral("202610")));
            QVERIFY(advanced->derivation()->setProperty("derivationMode", QStringLiteral("root")));
            const QStringList active{
                QStringLiteral("situacao"),       QStringLiteral("macro"),
                QStringLiteral("reprogramming"),  QStringLiteral("week_emission"),
                QStringLiteral("week_execution"), QStringLiteral("derivation")};
            QTRY_COMPARE_WITH_TIMEOUT(visibleKeys(), active, 1000);
            QCOMPARE(jsProperty(*fixture.grid, "shownKeys").toStringList(), active);

            // Clearing the filter lets the card go again; the others stay.
            QVERIFY(advanced->derivation()->setProperty("derivationMode", QStringLiteral("all")));
            text->setTextFilter(QStringLiteral("situacao"), QString());
            QTRY_COMPARE_WITH_TIMEOUT(visibleKeys(), active.mid(1, 4), 1000);

            // Showing every card again does not depend on the filters.
            QVERIFY(fixture.harness->setProperty("hidden", QStringList{}));
            QTRY_COMPARE_WITH_TIMEOUT(visibleKeys(), keys, 1000);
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
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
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
            QTRY_VERIFY_WITH_TIMEOUT(window.isExposed(), ssa::tests::windowExposeWaitMs());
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

        void search_summary_shows_one_whole_tag_per_term_and_scrolls_when_full() {
            QQmlEngine engine;
            QQmlComponent component(&engine);
            component.setData(R"QML(
                import QtQuick
                import SsaConsultaRapida

                FilterSummaryBar {
                    id: bar
                    width: 420
                    height: 40
                    property int removedIndex: -1
                    filterViewModel: QtObject {
                        property var activeFilterEntries: []
                        property bool excludeScaSesSte: false
                        property bool hasExclusionFilter: false
                        property string excludedStatusCodesText: ""
                    }
                    searchText: "TRAFO, ^IEE, !SCA"
                    searchTerms: ["contem TRAFO", "comeca com IEE", "exclui SCA"]
                    onRemoveSearchTermRequested: index => bar.removedIndex = index
                }
            )QML",
                              QUrl(QStringLiteral("inmemory:/SearchSummaryHarness.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));
            QQuickWindow window;
            window.setGeometry(0, 0, 420, 40);
            std::unique_ptr<QObject> bar(component.create());
            QVERIFY2(bar != nullptr, qPrintable(component.errorString()));
            qobject_cast<QQuickItem*>(bar.get())->setParentItem(window.contentItem());
            window.show();
            QTRY_VERIFY_WITH_TIMEOUT(window.isExposed(), ssa::tests::windowExposeWaitMs());

            // Repeater delegates have a visual parent only, so walk the item tree.
            const auto tags = [&bar] {
                QList<QQuickItem*> found;
                QList<QQuickItem*> pending{qobject_cast<QQuickItem*>(bar.get())};
                while (!pending.isEmpty()) {
                    auto* item = pending.takeFirst();
                    if (item->objectName() == QStringLiteral("searchTermTag") &&
                        item->isVisible()) {
                        found.push_back(item);
                    }
                    pending.append(item->childItems());
                }
                return found;
            };
            QTRY_COMPARE_WITH_TIMEOUT(tags().size(), 3, 1000);
            for (auto* tag : tags()) {
                // A tag never shrinks below its text: the label is whole, the bar scrolls.
                QVERIFY(tag->width() >= tag->property("naturalWidth").toReal());
                QVERIFY(tag->property("text").toString().startsWith(QStringLiteral("Busca: ")));
            }
            QCOMPARE(bar->property("activeTagCount").toInt(), 3);
            QVERIFY(bar->property("compact").toBool());

            // With more terms than room the tags overflow into the horizontal scroll.
            QVERIFY(bar->setProperty(
                "searchTerms",
                QStringList({"contem TRANSFORMADOR DE CORRENTE", "comeca com IEE3", "exclui SCA",
                             "igual a APV", "termina com 01", "contem CAIXA, FILTRO"})));
            QTRY_COMPARE_WITH_TIMEOUT(tags().size(), 6, 1000);
            qreal total = 0;
            for (auto* tag : tags()) {
                QVERIFY(tag->width() >= tag->property("naturalWidth").toReal());
                total += tag->width();
            }
            QVERIFY(total > bar->property("width").toReal());

            // The "x" of a tag asks to remove that term only.
            const auto all = tags();
            const auto second = std::ranges::find_if(all, [](const QQuickItem* tag) {
                return tag->property("text").toString() == QStringLiteral("Busca: comeca com IEE3");
            });
            QVERIFY(second != all.end());
            auto* remove =
                (*second)->findChild<QQuickItem*>(QStringLiteral("summaryTagRemoveButton"));
            QVERIFY(remove != nullptr);
            QVERIFY(QMetaObject::invokeMethod(remove, "clicked"));
            QCOMPARE(bar->property("removedIndex").toInt(), 1);
        }

        void summary_tags_keep_the_width_of_their_text_in_a_wide_bar() {
            // Owner 2026-12-04: a tag never stretches to fill the bar; its "x" stays right after
            // the text and the tags sit side by side from the left.
            QQmlEngine engine;
            QQmlComponent component(&engine);
            component.setData(R"QML(
                import QtQuick
                import SsaConsultaRapida

                FilterSummaryBar {
                    width: 1200
                    height: 40
                    filterViewModel: QtObject {
                        property var activeFilterEntries: []
                        property bool excludeScaSesSte: false
                        property bool hasExclusionFilter: false
                        property string excludedStatusCodesText: ""
                    }
                    searchText: "TRAFO"
                    searchTerms: ["contem TRAFO"]
                }
            )QML",
                              QUrl(QStringLiteral("inmemory:/WideSummaryHarness.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));
            QQuickWindow window;
            window.setGeometry(0, 0, 1200, 40);
            std::unique_ptr<QObject> bar(component.create());
            QVERIFY2(bar != nullptr, qPrintable(component.errorString()));
            qobject_cast<QQuickItem*>(bar.get())->setParentItem(window.contentItem());
            window.show();
            QTRY_VERIFY_WITH_TIMEOUT(window.isExposed(), ssa::tests::windowExposeWaitMs());

            const auto tags = [&bar] {
                QList<QQuickItem*> found;
                QList<QQuickItem*> pending{qobject_cast<QQuickItem*>(bar.get())};
                while (!pending.isEmpty()) {
                    auto* item = pending.takeFirst();
                    if (item->objectName() == QStringLiteral("searchTermTag") &&
                        item->isVisible()) {
                        found.push_back(item);
                    }
                    pending.append(item->childItems());
                }
                std::ranges::sort(found, {}, &QQuickItem::x);
                return found;
            };
            const auto checkTag = [](QQuickItem* tag) {
                QCOMPARE(qRound(tag->width()), tag->property("naturalWidth").toInt());
                auto* remove =
                    tag->findChild<QQuickItem*>(QStringLiteral("summaryTagRemoveButton"));
                QVERIFY(remove != nullptr);
                // The theme margin after the "x", inside the tag.
                QCOMPARE(qRound(tag->width() - (remove->x() + remove->width())), 4);
            };
            QTRY_COMPARE_WITH_TIMEOUT(tags().size(), 1, 1000);
            QVERIFY(tags().first()->width() < 300);
            checkTag(tags().first());

            QVERIFY(
                bar->setProperty("searchTerms", QStringList({"contem TRAFO", "comeca com IEE3"})));
            QTRY_COMPARE_WITH_TIMEOUT(tags().size(), 2, 1000);
            // Theme.summaryTagSpacing between them, no spread. The new tags are placed in a later
            // polish: both start at x 0.
            const auto gap = [&tags] {
                const auto pair = tags();
                return qRound(pair.at(1)->x() - (pair.at(0)->x() + pair.at(0)->width()));
            };
            QTRY_COMPARE_WITH_TIMEOUT(gap(), 6, 1000);
            const auto pair = tags();
            checkTag(pair.at(0));
            checkTag(pair.at(1));
        }

        void timeline_and_transitions_without_data_show_only_the_message_at_the_top() {
            // Owner 2026-11-12: with no data nothing floats in the middle of the tab.
            QQmlEngine engine;
            QQmlComponent component(&engine);
            component.setData(R"QML(
                import QtQuick
                import QtQuick.Layouts
                import SsaConsultaRapida

                Item {
                    width: 600
                    height: 400
                    QtObject {
                        id: emptyTimeline
                        property var entries: []
                        property var transitions: []
                        property bool loading: false
                        property string error: ""
                        property string transitionsSvg: ""
                        function load(number) {}
                    }
                    SsaTimelineView {
                        objectName: "emptyTimeline"
                        width: 600
                        height: 400
                        viewModel: emptyTimeline
                    }
                    SsaTransitionsDiagram {
                        objectName: "emptyTransitions"
                        width: 600
                        height: 400
                        viewModel: emptyTimeline
                    }
                }
            )QML",
                              QUrl(QStringLiteral("inmemory:/EmptyTimelineHarness.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));
            QQuickWindow window;
            window.setGeometry(0, 0, 600, 400);
            std::unique_ptr<QObject> harness(component.create());
            QVERIFY2(harness != nullptr, qPrintable(component.errorString()));
            qobject_cast<QQuickItem*>(harness.get())->setParentItem(window.contentItem());
            window.show();
            QTRY_VERIFY_WITH_TIMEOUT(window.isExposed(), ssa::tests::windowExposeWaitMs());

            const auto visibleItems = [](QQuickItem* root) {
                QList<QQuickItem*> found;
                QList<QQuickItem*> pending{root};
                while (!pending.isEmpty()) {
                    auto* item = pending.takeFirst();
                    if (!item->isVisible()) {
                        continue;
                    }
                    found.push_back(item);
                    pending.append(item->childItems());
                }
                return found;
            };
            for (const auto* name : {"emptyTimeline", "emptyTransitions"}) {
                auto* view = harness->findChild<QQuickItem*>(QString::fromLatin1(name));
                QVERIFY(view != nullptr);
                const auto shown = visibleItems(view);
                const auto status = std::ranges::find_if(shown, [](QQuickItem* item) {
                    return item->objectName() == QStringLiteral("timelineStatus") ||
                           item->objectName() == QStringLiteral("transitionsStatus");
                });
                QVERIFY2(status != shown.end(), name);
                QVERIFY2((*status)->mapToItem(view, QPointF{0, 0}).y() < 30, name);
                // No button and no other text below the message.
                for (auto* item : shown) {
                    QVERIFY2(!item->inherits("QQuickAbstractButton"), name);
                    if (item->inherits("QQuickText") && item != *status) {
                        QVERIFY2(item->property("text").toString().isEmpty(), name);
                    }
                }
            }
        }

        void transitions_png_is_twice_the_size_with_the_chosen_background() {
            // Owner 2026-11-23: exports were low resolution and only in the current theme.
            QQmlEngine engine;
            QQmlComponent component(&engine);
            component.setData(R"QML(
                import QtQuick
                import SsaConsultaRapida

                Item {
                    width: 600
                    height: 400
                    function exportLight(fileUrl) {
                        transitions.exportColors = Theme.palettes["classico"];
                        transitions.savePng(fileUrl);
                    }
                    QtObject {
                        id: timeline
                        property var entries: []
                        property var transitions: [
                            {fromCode: "APG", fromName: "Aguardando", fromWhen: "23/07/2026",
                             toCode: "SPG", toName: "Programada", toWhen: "28/07/2026", elapsed: "5 d"},
                            {fromCode: "SPG", fromName: "Programada", fromWhen: "28/07/2026",
                             toCode: "SEE", toName: "Em execucao", toWhen: "29/07/2026", elapsed: "1 d"}]
                        property bool loading: false
                        property string error: ""
                        property string transitionsSvg: ""
                        function load(number) {}
                    }
                    SsaTransitionsDiagram {
                        id: transitions
                        objectName: "transitions"
                        anchors.fill: parent
                        viewModel: timeline
                    }
                }
            )QML",
                              QUrl(QStringLiteral("inmemory:/TransitionsExportHarness.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));
            QQuickWindow window;
            window.setGeometry(0, 0, 600, 400);
            std::unique_ptr<QObject> harness(component.create());
            QVERIFY2(harness != nullptr, qPrintable(component.errorString()));
            qobject_cast<QQuickItem*>(harness.get())->setParentItem(window.contentItem());
            window.show();
            QTRY_VERIFY_WITH_TIMEOUT(window.isExposed(), ssa::tests::windowExposeWaitMs());
            auto* transitions = harness->findChild<QObject*>(QStringLiteral("transitions"));
            auto* diagram = harness->findChild<QQuickItem*>(QStringLiteral("transitionsDiagram"));
            QVERIFY(transitions != nullptr && diagram != nullptr);
            QTRY_VERIFY_WITH_TIMEOUT(diagram->height() > 100, 1000); // both rows laid out
            const auto screenPanel = diagram->property("color").value<QColor>();

            const QTemporaryDir directory;
            QVERIFY(directory.isValid());
            const auto path = directory.filePath(QStringLiteral("transitions.png"));
            QVERIFY(QMetaObject::invokeMethod(harness.get(), "exportLight",
                                              Q_ARG(QVariant, QUrl::fromLocalFile(path))));
            QTRY_COMPARE_WITH_TIMEOUT(transitions->property("statusMessage").toString(),
                                      QStringLiteral("Diagrama exportado"), 3000);

            const QImage image(path);
            QCOMPARE(image.size(), (diagram->size() * 2).toSize());
            QCOMPARE(image.pixelColor(2, 2), QColor(QStringLiteral("#efeeec"))); // classico panel
            QVERIFY(image.pixelColor(2, 2) != screenPanel); // drawn in the light palette...
            QCOMPARE(diagram->property("color").value<QColor>(), screenPanel); // ...not the screen
        }

        void export_background_menu_opens_under_the_trigger_right_edge_and_emits_dark() {
            // Review 2026-11-23: the menu opened to the right of its button, and no test
            // opened it or chose "Fundo escuro".
            QQmlEngine engine;
            QQmlComponent component(&engine);
            component.setData(R"QML(
                import QtQuick
                import QtQuick.Controls
                import SsaConsultaRapida

                Item {
                    width: 600
                    height: 400
                    property string chosenPanel: ""
                    property bool inOverlay: false
                    property real menuX: 0
                    property real menuY: 0
                    property real menuWidth: 0
                    property real buttonRight: 0
                    property real buttonBottom: 0
                    property real overlayWidth: 0
                    function trigger(name) {
                        return name === "middle" ? middle : edge;
                    }
                    function openUnder(name) {
                        menu.openUnder(trigger(name));
                    }
                    function measure(name) {
                        const button = trigger(name);
                        const corner = button.mapToItem(Overlay.overlay, button.width, button.height);
                        inOverlay = menu.parent === Overlay.overlay;
                        menuX = menu.x;
                        menuY = menu.y;
                        menuWidth = menu.width;
                        buttonRight = corner.x;
                        buttonBottom = corner.y;
                        overlayWidth = Overlay.overlay.width;
                    }
                    ActionButton { id: middle; text: "PNG"; x: 400; y: 10 }
                    ActionButton { id: edge; text: "PNG"; x: 4; y: 10 }
                    ExportBackgroundMenu {
                        id: menu
                        objectName: "menu"
                        onChosen: colors => chosenPanel = colors.panel
                    }
                }
            )QML",
                              QUrl(QStringLiteral("inmemory:/ExportMenuHarness.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));
            QQuickWindow window;
            window.setGeometry(0, 0, 600, 400);
            std::unique_ptr<QObject> harness(component.create());
            QVERIFY2(harness != nullptr, qPrintable(component.errorString()));
            qobject_cast<QQuickItem*>(harness.get())->setParentItem(window.contentItem());
            window.show();
            QTRY_VERIFY_WITH_TIMEOUT(window.isExposed(), ssa::tests::windowExposeWaitMs());
            auto* menu = harness->findChild<QObject*>(QStringLiteral("menu"));
            QVERIFY(menu != nullptr);
            const auto real = [&harness](const char* name) {
                return harness->property(name).toReal();
            };
            constexpr qreal margin = 8; // Theme.popupMargin

            // First open on the middle button: the menu width is known before it is shown.
            for (const auto* name : {"middle", "edge"}) {
                QVERIFY(QMetaObject::invokeMethod(harness.get(), "openUnder",
                                                  Q_ARG(QVariant, QString::fromLatin1(name))));
                QTRY_VERIFY_WITH_TIMEOUT(menu->property("opened").toBool(), 1000);
                QVERIFY(QMetaObject::invokeMethod(harness.get(), "measure",
                                                  Q_ARG(QVariant, QString::fromLatin1(name))));
                qInfo("export menu %s: x=%.1f y=%.1f w=%.1f buttonRight=%.1f buttonBottom=%.1f",
                      name, real("menuX"), real("menuY"), real("menuWidth"), real("buttonRight"),
                      real("buttonBottom"));
                QVERIFY2(harness->property("inOverlay").toBool(), name);
                QVERIFY2(real("menuWidth") > 0, name);
                QVERIFY2(real("menuY") >= real("buttonBottom"), name);
                // Right edge on the trigger's right edge, clamped inside the window.
                QCOMPARE(real("menuX"),
                         std::clamp(real("buttonRight") - real("menuWidth"), margin,
                                    real("overlayWidth") - real("menuWidth") - margin));
                QVERIFY(QMetaObject::invokeMethod(menu, "close"));
                QTRY_VERIFY_WITH_TIMEOUT(!menu->property("visible").toBool(), 1000);
            }
            // The last measure is the edge button: right alignment would leave the window there.
            QVERIFY2(real("buttonRight") - real("menuWidth") < margin, "edge case not clamped");

            QVERIFY(QMetaObject::invokeMethod(harness.get(), "openUnder",
                                              Q_ARG(QVariant, QStringLiteral("middle"))));
            QTRY_VERIFY_WITH_TIMEOUT(menu->property("opened").toBool(), 1000);
            auto* dark =
                harness->findChild<QQuickItem*>(QStringLiteral("exportDarkBackgroundAction"));
            QVERIFY(dark != nullptr);
            QTRY_VERIFY_WITH_TIMEOUT(dark->isVisible() && dark->width() > 0, 1000);
            const auto center = dark->mapToScene(QPointF{dark->width() / 2, dark->height() / 2});
            QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier, center.toPoint());
            QTRY_COMPARE_WITH_TIMEOUT(harness->property("chosenPanel").toString(),
                                      QStringLiteral("#323b48"), 1000); // ssa-dark panel
            QTRY_VERIFY_WITH_TIMEOUT(!menu->property("visible").toBool(), 1000);
        }

        void macro_combo_shows_the_option_label_not_the_internal_key() {
            QQmlEngine engine;
            QQmlComponent component(&engine);
            component.setData(R"QML(
                import QtQuick
                import SsaConsultaRapida

                AdvancedMacroFilterCard {
                    cardWidth: 400
                    cardHeight: 60
                    macro: QtObject {
                        property string selectedMacro: "ssas_para_baixar"
                        property var options: [{ "label": "Baixar", "value": "ssas_para_baixar" }]
                        property bool reportGraphOnly: false
                        property var reportRows: []
                        property bool reportLoading: false
                        property string reportError: ""
                        property string reportTitle: ""
                        property string reportText: ""
                        property var reportChart: ({})
                    }
                }
            )QML",
                              QUrl(QStringLiteral("inmemory:/MacroLabelHarness.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));
            std::unique_ptr<QObject> card(component.create());
            QVERIFY2(card != nullptr, qPrintable(component.errorString()));
            auto* combo = card->findChild<QObject*>(QStringLiteral("macroSelector"));
            QVERIFY(combo != nullptr);
            // Owner 2026-12-04: the box names its field and the chosen macro goes to its tooltip,
            // still by its label, never by the internal key (was: displayText "Baixar").
            QCOMPARE(combo->property("displayText").toString(), QStringLiteral("Macro"));
            QCOMPARE(combo->property("appliedText").toString(), QStringLiteral("Baixar"));
        }

        void macro_chart_window_period_buttons_call_the_view_model() {
            QQmlEngine engine;
            QQmlComponent component(&engine);
            component.setData(R"QML(
                import QtQuick
                import SsaConsultaRapida

                AdvancedMacroFilterCard {
                    cardWidth: 400
                    cardHeight: 60
                    macro: QtObject {
                        property string selectedMacro: ""
                        property var options: []
                        property bool reportGraphOnly: false
                        property var reportRows: []
                        property bool reportLoading: false
                        property string reportError: ""
                        property string reportTitle: "SSA Executadas Setor"
                        property string reportText: "Mes atual"
                        property var reportChart: ({})
                        property var periods: []
                        function showReportPeriod(period) { periods = periods.concat([period]); }
                    }
                }
            )QML",
                              QUrl(QStringLiteral("inmemory:/MacroPeriodHarness.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));
            std::unique_ptr<QObject> card(component.create());
            QVERIFY2(card != nullptr, qPrintable(component.errorString()));
            auto* macro = card->property("macro").value<QObject*>();
            QVERIFY(macro != nullptr);
            auto* chartWindow =
                card->findChild<QQuickWindow*>(QStringLiteral("executadasReportWindow"));
            QVERIFY(chartWindow != nullptr);
            const auto periodButton = [chartWindow](const QString& name) {
                return findQuickItemByProperty(chartWindow->contentItem(), "objectName", name);
            };

            for (const auto* period : {"semana", "mes", "ano"}) {
                const auto name = QStringLiteral("macroReportPeriod_") + QLatin1String(period);
                auto* button = periodButton(name);
                QVERIFY2(button != nullptr, qPrintable(name));
                QVERIFY(button->property("enabled").toBool());
                QVERIFY(QMetaObject::invokeMethod(button, "clicked"));
            }
            QCOMPARE(macro->property("periods").toStringList(),
                     (QStringList{QStringLiteral("semana"), QStringLiteral("mes"),
                                  QStringLiteral("ano")}));

            // While a report loads the buttons wait for it.
            QVERIFY(macro->setProperty("reportLoading", true));
            auto* week = periodButton(QStringLiteral("macroReportPeriod_semana"));
            QVERIFY(week != nullptr);
            QVERIFY(!week->property("enabled").toBool());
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
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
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

        void week_cards_reload_drafts_when_the_tab_week_changes() {
            // Scan 2026-11-11: a typed draft survived a tab switch, and Enter
            // then wrote the other tab's range into this tab.
            auto repository = std::make_shared<CountingRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            ssa::presentation::FilterPanelViewModel liveFilters(service);
            ssa::presentation::FilterPanelViewModel frozenFilters(service);
            auto* liveWeek = qobject_cast<ssa::presentation::FilterPanelAdvancedViewModel*>(
                                 liveFilters.advanced())
                                 ->week();
            auto* frozenWeek = qobject_cast<ssa::presentation::FilterPanelAdvancedViewModel*>(
                                   frozenFilters.advanced())
                                   ->week();
            QVERIFY(frozenWeek->setProperty("issueWeekStartFilter", QStringLiteral("202640")));
            QVERIFY(frozenWeek->setProperty("issueWeekEndFilter", QStringLiteral("202642")));
            QVERIFY(frozenWeek->setProperty("executionWeekStartFilter", QStringLiteral("202641")));
            QVERIFY(frozenWeek->setProperty("executionWeekEndFilter", QStringLiteral("202643")));
            QQmlEngine engine;
            engine.rootContext()->setContextProperty(QStringLiteral("liveWeek"), liveWeek);
            QQmlComponent component(&engine);
            component.setData(R"QML(
                import QtQuick
                import SsaConsultaRapida
                Item {
                    id: harness
                    property var current: liveWeek
                    AdvancedWeekEmissionCard {
                        objectName: "emission"; week: harness.current; cardWidth: 360; cardHeight: 52
                    }
                    AdvancedWeekExecutionCard {
                        objectName: "execution"; week: harness.current; cardWidth: 360; cardHeight: 52
                    }
                }
            )QML",
                              QUrl(QStringLiteral("inmemory:/WeekCardsTabSwitchHarness.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));
            std::unique_ptr<QObject> harness(component.create());
            QVERIFY2(harness != nullptr, qPrintable(component.errorString()));
            auto* emission = harness->findChild<QObject*>(QStringLiteral("emission"));
            auto* execution = harness->findChild<QObject*>(QStringLiteral("execution"));
            QVERIFY(emission != nullptr && execution != nullptr);
            // A JS assignment, like onTextEdited, replaces the drafts' initial bindings (a
            // C++ setProperty would keep them and hide the bug).
            for (auto* card : {emission, execution}) {
                QQmlExpression typed(qmlContext(card), card,
                                     QStringLiteral("rangeStartDraft = '202620'; "
                                                    "rangeEndDraft = '202630'"));
                typed.evaluate();
                QVERIFY2(!typed.hasError(), qPrintable(typed.error().toString()));
            }

            QVERIFY(harness->setProperty("current", QVariant::fromValue<QObject*>(frozenWeek)));

            QCOMPARE(emission->property("rangeStartDraft").toString(), QStringLiteral("202640"));
            QCOMPARE(emission->property("rangeEndDraft").toString(), QStringLiteral("202642"));
            QCOMPARE(execution->property("rangeStartDraft").toString(), QStringLiteral("202641"));
            QCOMPARE(execution->property("rangeEndDraft").toString(), QStringLiteral("202643"));
        }

        void column_list_drag_handle_moves_the_column() {
            // Scan 2026-11-11: Drag.active false only sends a leave event, so the
            // drop handler never ran and the drag handle never reordered anything.
            // P181 (3): the rows of the list are OrderableListRow, registered with it.
            QVERIFY(qmlRegisterType(QUrl::fromLocalFile(repositoryRoot().filePath(
                                        "app/desktop/qml/components/OrderableListRow.qml")),
                                    "SsaConsultaRapida", 1, 0, "OrderableListRow") >= 0);
            QVERIFY(qmlRegisterType(QUrl::fromLocalFile(repositoryRoot().filePath(
                                        "app/desktop/qml/components/ColumnConfigList.qml")),
                                    "SsaConsultaRapida", 1, 0, "ColumnConfigList") >= 0);
            QQmlEngine engine;
            QQmlComponent component(&engine);
            component.setData(R"QML(
                import QtQuick
                import SsaConsultaRapida
                Item {
                    id: harness
                    width: 760
                    height: 320
                    property string moves: ""
                    ListModel {
                        id: columns
                        property int minColumnWidth: 40
                        property int maxColumnWidth: 600
                        function moveColumn(from, to) {
                            harness.moves += from + ">" + to + ";";
                            move(from, to, 1);
                            return true;
                        }
                        function setFilterText(text) {}
                        function setColumnVisibleByKey(key, visible) {}
                        function setColumnWidth(key, width) {}
                        ListElement { columnKey: "a"; columnLabel: "A"; columnWholeLabel: "Coluna A"; columnVisible: true; columnVisibilityChangeEnabled: true; columnWidth: 100; columnDefaultWidth: 132 }
                        ListElement { columnKey: "b"; columnLabel: "B"; columnWholeLabel: "Coluna B"; columnVisible: true; columnVisibilityChangeEnabled: true; columnWidth: 100; columnDefaultWidth: 132 }
                        ListElement { columnKey: "c"; columnLabel: "C"; columnWholeLabel: "Coluna C"; columnVisible: true; columnVisibilityChangeEnabled: true; columnWidth: 100; columnDefaultWidth: 132 }
                    }
                    ColumnConfigList {
                        anchors.fill: parent
                        viewModel: columns
                    }
                }
            )QML",
                              QUrl(QStringLiteral("inmemory:/ColumnListDragHarness.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));
            QQuickWindow window;
            window.setGeometry(0, 0, 760, 320);
            std::unique_ptr<QObject> harness(component.create());
            QVERIFY2(harness != nullptr, qPrintable(component.errorString()));
            auto* harnessItem = qobject_cast<QQuickItem*>(harness.get());
            harnessItem->setParentItem(window.contentItem());
            window.show();
            QTRY_VERIFY_WITH_TIMEOUT(window.isExposed(), ssa::tests::windowExposeWaitMs());

            QQuickItem* handle = nullptr;
            QTRY_VERIFY_WITH_TIMEOUT(
                (handle = findQuickItemByProperty(harnessItem, "objectName",
                                                  QStringLiteral("columnDragHandle"))) != nullptr,
                1000);
            const QPoint start = clickPointInWindow(*handle);
            const QPoint target = start + QPoint(0, 2 * 38);
            QTest::mousePress(&window, Qt::LeftButton, Qt::NoModifier, start);
            for (int step = 1; step <= 8; ++step) {
                QTest::mouseMove(&window, start + (target - start) * step / 8, 10);
            }
            QTest::mouseRelease(&window, Qt::LeftButton, Qt::NoModifier, target, 10);

            QTRY_COMPARE_WITH_TIMEOUT(harness->property("moves").toString(), QString("0>2;"), 1000);
        }

        void table_header_drag_moves_the_column() {
            // Scan 2026-11-11: the header handle had no drag target and never dropped.
            QQmlEngine engine;
            QQmlComponent component(&engine);
            component.setData(R"QML(
                import QtQuick
                import SsaConsultaRapida
                Item {
                    id: harness
                    width: 600
                    height: 200
                    property string moves: ""
                    QtObject {
                        id: flow
                        function moveVisibleColumnAndApply(from, to) {
                            harness.moves += from + ">" + to + ";";
                            return true;
                        }
                        function canHideColumn(key) { return true; }
                        function setColumnVisibleAndApply(key, visible) {}
                    }
                    QtObject {
                        id: viewModel
                        property var tableHeaders: [
                            { key: "situacao", label: "Situacao", labelFull: "Situacao", width: 160, sorted: false, filtered: false, opensSam: false },
                            { key: "setor_executor", label: "Executor", labelFull: "Executor", width: 160, sorted: false, filtered: false, opensSam: false },
                            { key: "localizacao_codigo", label: "Local", labelFull: "Local", width: 160, sorted: false, filtered: false, opensSam: false }
                        ]
                        property var tableModel: null
                        property int currentRow: -1
                        property int totalRows: 0
                        property bool canSelectNextRow: false
                        property bool canSelectPreviousRow: false
                        property var details: QtObject {
                            property var graphModel: QtObject { property int nodeCount: 0 }
                        }
                        function selectRow(row) {}
                        function sortByColumn(column) {}
                        function setFilterPanelFocusColumn(key) {}
                    }
                    SsaTable {
                        id: table
                        anchors.fill: parent
                        viewModel: viewModel
                        columnFlow: flow
                        density: "compact"
                    }
                    function headerCell(key) { return table.headerCellForSmoke(key); }
                }
            )QML",
                              QUrl(QStringLiteral("inmemory:/SsaTableHeaderDragHarness.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));
            QQuickWindow window;
            window.setGeometry(0, 0, 600, 200);
            std::unique_ptr<QObject> harness(component.create());
            QVERIFY2(harness != nullptr, qPrintable(component.errorString()));
            auto* harnessItem = qobject_cast<QQuickItem*>(harness.get());
            harnessItem->setParentItem(window.contentItem());
            window.show();
            QTRY_VERIFY_WITH_TIMEOUT(window.isExposed(), ssa::tests::windowExposeWaitMs());

            const auto cellFor = [&](const char* key) {
                QVariant cell;
                QMetaObject::invokeMethod(harness.get(), "headerCell", Q_RETURN_ARG(QVariant, cell),
                                          Q_ARG(QVariant, QString::fromLatin1(key)));
                return qvariant_cast<QQuickItem*>(cell);
            };
            QQuickItem* source = nullptr;
            QTRY_VERIFY_WITH_TIMEOUT((source = cellFor("situacao")) != nullptr, 1000);
            QQuickItem* last = cellFor("localizacao_codigo");
            QVERIFY(last != nullptr);
            const QPoint start = source->mapToScene(QPointF(7, source->height() / 2)).toPoint();
            const QPoint target = clickPointInWindow(*last);
            QTest::mousePress(&window, Qt::LeftButton, Qt::NoModifier, start);
            for (int step = 1; step <= 8; ++step) {
                QTest::mouseMove(&window, start + (target - start) * step / 8, 10);
            }
            QTest::mouseRelease(&window, Qt::LeftButton, Qt::NoModifier, target, 10);

            QTRY_COMPARE_WITH_TIMEOUT(harness->property("moves").toString(), QString("0>2;"), 1000);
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
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));

            QQuickWindow window;
            window.setGeometry(0, 0, 600, 500);
            std::unique_ptr<QObject> harness(component.create());
            QVERIFY2(harness != nullptr, qPrintable(component.errorString()));
            auto* harnessItem = qobject_cast<QQuickItem*>(harness.get());
            QVERIFY(harnessItem != nullptr);
            harnessItem->setParentItem(window.contentItem());
            window.show();

            QTRY_VERIFY_WITH_TIMEOUT(window.isExposed(), ssa::tests::windowExposeWaitMs());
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
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));

            QQuickWindow window;
            window.setGeometry(0, 0, 400, 240);
            std::unique_ptr<QObject> harness(component.create());
            QVERIFY2(harness != nullptr, qPrintable(component.errorString()));
            auto* harnessItem = qobject_cast<QQuickItem*>(harness.get());
            QVERIFY(harnessItem != nullptr);
            harnessItem->setParentItem(window.contentItem());
            window.show();

            QTRY_VERIFY_WITH_TIMEOUT(window.isExposed(), ssa::tests::windowExposeWaitMs());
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

        void analytics_chart_png_is_twice_the_card_with_the_chosen_background() {
            // Owner 2026-11-23: chart exports were low resolution and only in the current theme.
            // Both paths: the QML grab and the C++ ChartImageExport the analytics window uses.
            QQmlEngine engine;
            ssa::app::desktop::ChartImageExport exporter;
            engine.rootContext()->setContextProperty(QStringLiteral("chartExporter"), &exporter);
            QQmlComponent component(&engine);
            component.setData(R"QML(
                import QtQuick
                import SsaConsultaRapida

                Item {
                    width: 560
                    height: 420
                    function exportLight(fileUrl, throughCpp) {
                        chart.imageWriter = throughCpp ? (item, image, path, done) => chartExporter.writePng(item, image, path, done) : null;
                        chart.exportColors = Theme.palettes["classico"];
                        chart.savePng(fileUrl);
                    }
                    AnalyticsChart {
                        id: chart
                        objectName: "chart"
                        anchors.fill: parent
                        title: "Executadas por semana"
                        categories: ["202645", "202646", "202647"]
                        series: [{"name": "SSAs", "values": [4, 9, 6]}]
                    }
                }
            )QML",
                              QUrl(QStringLiteral("inmemory:/ChartExportHarness.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));
            std::unique_ptr<QObject> harness(component.create());
            QVERIFY2(harness != nullptr, qPrintable(component.errorString()));
            QQuickWindow window;
            window.setGeometry(0, 0, 560, 420);
            qobject_cast<QQuickItem*>(harness.get())->setParentItem(window.contentItem());
            window.show();
            QTRY_VERIFY_WITH_TIMEOUT(window.isExposed(), ssa::tests::windowExposeWaitMs());
            auto* chart = harness->findChild<QObject*>(QStringLiteral("chart"));
            auto* snapshot =
                harness->findChild<QQuickItem*>(QStringLiteral("analyticsChartSnapshot"));
            QVERIFY(chart != nullptr && snapshot != nullptr);
            QTRY_VERIFY_WITH_TIMEOUT(chart->property("hasData").toBool(), 1000);
            const auto screenColor = snapshot->property("color").value<QColor>();
            QSignalSpy exportSpy(chart, SIGNAL(exportFinished(bool)));

            const QTemporaryDir directory;
            QVERIFY(directory.isValid());
            for (const bool throughCpp : {false, true}) {
                const auto path = directory.filePath(throughCpp ? QStringLiteral("cpp.png")
                                                                : QStringLiteral("qml.png"));
                const auto finished = exportSpy.count();
                QVERIFY(QMetaObject::invokeMethod(harness.get(), "exportLight",
                                                  Q_ARG(QVariant, QUrl::fromLocalFile(path)),
                                                  Q_ARG(QVariant, throughCpp)));
                QTRY_COMPARE_WITH_TIMEOUT(exportSpy.count(), finished + 1, 3000);
                QVERIFY2(exportSpy.back().at(0).toBool(), qPrintable(path));

                const QImage image(path);
                QCOMPARE(image.size(), (snapshot->size() * 2).toSize());
                const QColor panel(QStringLiteral("#efeeec")); // classico panel
                // Top right: the title starts at the left, so this corner is always background.
                QCOMPARE(image.pixelColor(image.width() - 3, 2), panel);
                // The bars are in the image: a grab before the canvas painted had an empty plot.
                int drawn = 0;
                for (int x = 0; x < image.width(); x += 4) {
                    drawn += image.pixelColor(x, image.height() / 2) != panel ? 1 : 0;
                }
                QVERIFY2(drawn > image.width() / 16, qPrintable(path + " has an empty plot"));
            }
            QCOMPARE(snapshot->property("color").value<QColor>(), screenColor);
        }

        void analytics_chart_cpp_export_follows_the_chart_export_scale() {
            // Review 2026-12-01: the custom analysis asks exportScale 3, but ChartImageExport
            // grabbed at a fixed 2x, so the saved PNG stayed at 2x.
            QQmlEngine engine;
            ssa::app::desktop::ChartImageExport exporter;
            engine.rootContext()->setContextProperty(QStringLiteral("chartExporter"), &exporter);
            QQmlComponent component(&engine);
            component.setData(R"QML(
                import QtQuick
                import SsaConsultaRapida

                AnalyticsChart {
                    width: 400
                    height: 380
                    exportScale: 3
                    imageWriter: (item, image, path, done) => chartExporter.writePng(item, image, path, done)
                    categories: ["202645", "202646"]
                    series: [{"name": "SSAs", "values": [4, 9]}]
                }
            )QML",
                              QUrl(QStringLiteral("inmemory:/ChartExportScaleHarness.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));
            std::unique_ptr<QObject> chart(component.create());
            QVERIFY2(chart != nullptr, qPrintable(component.errorString()));
            QQuickWindow window;
            window.setGeometry(0, 0, 400, 380);
            qobject_cast<QQuickItem*>(chart.get())->setParentItem(window.contentItem());
            window.show();
            QTRY_VERIFY_WITH_TIMEOUT(window.isExposed(), ssa::tests::windowExposeWaitMs());
            QTRY_VERIFY_WITH_TIMEOUT(chart->property("hasData").toBool(), 1000);
            auto* snapshot =
                chart->findChild<QQuickItem*>(QStringLiteral("analyticsChartSnapshot"));
            QVERIFY(snapshot != nullptr);
            QSignalSpy exportSpy(chart.get(), SIGNAL(exportFinished(bool)));

            const QTemporaryDir directory;
            QVERIFY(directory.isValid());
            const auto path = directory.filePath(QStringLiteral("scale3.png"));
            QVERIFY(QMetaObject::invokeMethod(chart.get(), "savePng",
                                              Q_ARG(QVariant, QUrl::fromLocalFile(path))));
            QTRY_COMPARE_WITH_TIMEOUT(exportSpy.count(), 1, 3000);
            QVERIFY2(exportSpy.front().at(0).toBool(), qPrintable(path));
            QCOMPARE(QImage(path).size(), (snapshot->size() * 3).toSize());
        }

        // Owner 2026-12-04 (P148 o9): the title of a chart is centered over its plot; it sat at
        // the left edge of the panel.
        void analytics_chart_title_is_centered_over_the_plot() {
            QQmlEngine engine;
            QQmlComponent component(&engine);
            component.setData(R"QML(
                import QtQuick
                import SsaConsultaRapida

                AnalyticsChart {
                    width: 600
                    height: 380
                    title: "Emitidas por semana"
                    categories: ["202645", "202646"]
                    series: [{"name": "SSAs", "values": [4, 9]}]
                }
            )QML",
                              QUrl(QStringLiteral("inmemory:/ChartTitleHarness.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));
            std::unique_ptr<QObject> chart(component.create());
            QVERIFY2(chart != nullptr, qPrintable(component.errorString()));
            QQuickWindow window;
            window.setGeometry(0, 0, 600, 380);
            qobject_cast<QQuickItem*>(chart.get())->setParentItem(window.contentItem());
            window.show();
            QTRY_VERIFY_WITH_TIMEOUT(window.isExposed(), ssa::tests::windowExposeWaitMs());
            QTRY_VERIFY_WITH_TIMEOUT(chart->property("hasData").toBool(), 1000);
            auto* snapshot =
                chart->findChild<QQuickItem*>(QStringLiteral("analyticsChartSnapshot"));
            QVERIFY(snapshot != nullptr);
            auto* title = snapshot->findChild<QQuickItem*>(QStringLiteral("analyticsChartTitle"));
            auto* canvas = snapshot->findChild<QQuickItem*>(QStringLiteral("analyticsChartCanvas"));
            QVERIFY(title != nullptr && canvas != nullptr);
            QCOMPARE(title->property("horizontalAlignment").toInt(), int{Qt::AlignHCenter});
            const qreal plotLeft = canvas->property("leftMargin").toReal();
            const qreal plotRight = canvas->width() - canvas->property("rightMargin").toReal();
            QVERIFY(plotLeft > 0);
            const auto left = [&] { return qRound(title->mapToItem(canvas, QPointF{}).x()); };
            QTRY_COMPARE_WITH_TIMEOUT(left(), qRound(plotLeft), 1000);
            QCOMPARE(qRound(title->mapToItem(canvas, QPointF{title->width(), 0}).x()),
                     qRound(plotRight));
        }

        void analytics_chart_cpp_svg_export_embeds_the_chart_export_scale() {
            // Audit 2026-12-01 night (N7): the 3x export was tested for the PNG only.
            QQmlEngine engine;
            ssa::app::desktop::ChartImageExport exporter;
            engine.rootContext()->setContextProperty(QStringLiteral("chartExporter"), &exporter);
            QQmlComponent component(&engine);
            component.setData(R"QML(
                import QtQuick
                import SsaConsultaRapida

                AnalyticsChart {
                    width: 400
                    height: 380
                    exportScale: 3
                    svgWriter: (item, image, shownSize, path, done) => chartExporter.writeSvg(item, image, shownSize, path, done)
                    categories: ["202645", "202646"]
                    series: [{"name": "SSAs", "values": [4, 9]}]
                }
            )QML",
                              QUrl(QStringLiteral("inmemory:/ChartSvgScaleHarness.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));
            std::unique_ptr<QObject> chart(component.create());
            QVERIFY2(chart != nullptr, qPrintable(component.errorString()));
            QQuickWindow window;
            window.setGeometry(0, 0, 400, 380);
            qobject_cast<QQuickItem*>(chart.get())->setParentItem(window.contentItem());
            window.show();
            QTRY_VERIFY_WITH_TIMEOUT(window.isExposed(), ssa::tests::windowExposeWaitMs());
            QTRY_VERIFY_WITH_TIMEOUT(chart->property("hasData").toBool(), 1000);
            auto* snapshot =
                chart->findChild<QQuickItem*>(QStringLiteral("analyticsChartSnapshot"));
            QVERIFY(snapshot != nullptr);
            QSignalSpy exportSpy(chart.get(), SIGNAL(exportFinished(bool)));

            const QTemporaryDir directory;
            QVERIFY(directory.isValid());
            const auto path = directory.filePath(QStringLiteral("scale3.svg"));
            QVERIFY(QMetaObject::invokeMethod(chart.get(), "saveSvg",
                                              Q_ARG(QVariant, QUrl::fromLocalFile(path))));
            QTRY_COMPARE_WITH_TIMEOUT(exportSpy.count(), 1, 3000);
            QVERIFY2(exportSpy.front().at(0).toBool(), qPrintable(path));
            QFile file(path);
            QVERIFY(file.open(QIODevice::ReadOnly));
            const QByteArray svg = file.readAll();
            const QByteArray prefix("data:image/png;base64,");
            const auto start = svg.indexOf(prefix);
            QVERIFY(start >= 0);
            const auto end = svg.indexOf('"', start);
            const auto image = QImage::fromData(
                QByteArray::fromBase64(svg.mid(start + prefix.size(), end - start - prefix.size())),
                "PNG");
            QCOMPARE(image.size(), (snapshot->size() * 3).toSize());
        }

        void analytics_chart_export_grows_to_fit_separate_legend_when_screen_hides_it() {
            // Audit 2026-12-02 (N1): when showLegend is false (separate legend on screen), the
            // export copy still renders the legend and must grow beyond chartSnapshot.height.
            QQmlEngine engine;
            ssa::app::desktop::ChartImageExport exporter;
            engine.rootContext()->setContextProperty(QStringLiteral("chartExporter"), &exporter);
            QQmlComponent component(&engine);
            component.setData(R"QML(
                import QtQuick
                import SsaConsultaRapida

                AnalyticsChart {
                    width: 400
                    height: 380
                    title: "SSAs executadas de 202645 a 202646"
                    subtitle: "Divisao SMIN - periodo semanal com legenda separada"
                    qualityText: "Amostra completa para verificacao de altura no export"
                    showLegend: false
                    exportScale: 2
                    imageWriter: (item, image, path, done) => chartExporter.writePng(item, image, path, done)
                    categories: ["202645", "202646"]
                    series: [
                        {"name": "IEE1 / Pessoa Numero Um", "values": [2, 1]},
                        {"name": "IEE2 / Pessoa Numero Dois", "values": [1, 2]},
                        {"name": "IEE3 / Pessoa Numero Tres", "values": [3, 1]},
                        {"name": "IEE4 / Pessoa Numero Quatro", "values": [1, 3]},
                        {"name": "MEL1 / Pessoa Numero Cinco", "values": [2, 2]},
                        {"name": "MEL2 / Pessoa Numero Seis", "values": [1, 1]},
                        {"name": "MEL3 / Pessoa Numero Sete", "values": [2, 1]},
                        {"name": "MEL4 / Pessoa Numero Oito", "values": [1, 2]},
                        {"name": "IEQ1 / Pessoa Numero Nove", "values": [3, 2]},
                        {"name": "IEQ2 / Pessoa Numero Dez", "values": [2, 3]},
                        {"name": "IEQ3 / Pessoa Numero Onze", "values": [1, 4]},
                        {"name": "IEQ4 / Pessoa Numero Doze", "values": [4, 1]}
                    ]
                }
            )QML",
                              QUrl(QStringLiteral("inmemory:/ChartSeparateLegendExport.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));
            std::unique_ptr<QObject> chart(component.create());
            QVERIFY2(chart != nullptr, qPrintable(component.errorString()));
            QQuickWindow window;
            window.setGeometry(0, 0, 400, 380);
            qobject_cast<QQuickItem*>(chart.get())->setParentItem(window.contentItem());
            window.show();
            QTRY_VERIFY_WITH_TIMEOUT(window.isExposed(), ssa::tests::windowExposeWaitMs());
            QTRY_VERIFY_WITH_TIMEOUT(chart->property("hasData").toBool(), 1000);
            auto* snapshot =
                chart->findChild<QQuickItem*>(QStringLiteral("analyticsChartSnapshot"));
            QVERIFY(snapshot != nullptr);
            QCOMPARE(chart->property("legendOverflowHeight").toReal(), 0.0);
            QSignalSpy exportSpy(chart.get(), SIGNAL(exportFinished(bool)));

            const QTemporaryDir directory;
            QVERIFY(directory.isValid());
            const auto path = directory.filePath(QStringLiteral("separate-legend.png"));
            QVERIFY(QMetaObject::invokeMethod(chart.get(), "savePng",
                                              Q_ARG(QVariant, QUrl::fromLocalFile(path))));
            QTRY_COMPARE_WITH_TIMEOUT(exportSpy.count(), 1, 3000);
            QVERIFY2(exportSpy.front().at(0).toBool(), qPrintable(path));
            const QSize exported = QImage(path).size();
            const QSize screenScaled = (snapshot->size() * 2).toSize();
            QCOMPARE(exported.width(), screenScaled.width());
            QVERIFY2(exported.height() > screenScaled.height() + 80,
                     qPrintable(QStringLiteral("exported=%1x%2 screenScaled=%3x%4")
                                    .arg(exported.width())
                                    .arg(exported.height())
                                    .arg(screenScaled.width())
                                    .arg(screenScaled.height())));
        }

        void analytics_chart_svg_embeds_a_2x_png_and_blocks_a_second_export() {
            // Review 2026-11-23: no test wrote an SVG, and a second export while one ran
            // replaced the pending one.
            QQmlEngine engine;
            ssa::app::desktop::ChartImageExport exporter;
            engine.rootContext()->setContextProperty(QStringLiteral("chartExporter"), &exporter);
            QQmlComponent component(&engine);
            component.setData(R"QML(
                import QtQuick
                import SsaConsultaRapida

                Item {
                    width: 560
                    height: 420
                    function exportLightSvg(fileUrl) {
                        chart.svgWriter = (item, image, shownSize, path, done) => chartExporter.writeSvg(item, image, shownSize, path, done);
                        chart.exportColors = Theme.palettes["classico"];
                        chart.saveSvg(fileUrl);
                    }
                    AnalyticsChart {
                        id: chart
                        objectName: "chart"
                        anchors.fill: parent
                        showExportActions: true
                        title: "Executadas por semana"
                        categories: ["202645", "202646", "202647"]
                        series: [{"name": "SSAs", "values": [4, 9, 6]}]
                    }
                }
            )QML",
                              QUrl(QStringLiteral("inmemory:/ChartSvgExportHarness.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));
            std::unique_ptr<QObject> harness(component.create());
            QVERIFY2(harness != nullptr, qPrintable(component.errorString()));
            QQuickWindow window;
            window.setGeometry(0, 0, 560, 420);
            qobject_cast<QQuickItem*>(harness.get())->setParentItem(window.contentItem());
            window.show();
            QTRY_VERIFY_WITH_TIMEOUT(window.isExposed(), ssa::tests::windowExposeWaitMs());
            auto* chart = harness->findChild<QObject*>(QStringLiteral("chart"));
            auto* snapshot =
                harness->findChild<QQuickItem*>(QStringLiteral("analyticsChartSnapshot"));
            auto* pngButton =
                harness->findChild<QQuickItem*>(QStringLiteral("analyticsChartExportPng"));
            auto* svgButton =
                harness->findChild<QQuickItem*>(QStringLiteral("analyticsChartExportSvg"));
            QVERIFY(chart != nullptr && snapshot != nullptr && pngButton != nullptr &&
                    svgButton != nullptr);
            QTRY_VERIFY_WITH_TIMEOUT(chart->property("hasData").toBool(), 1000);
            QVERIFY(pngButton->isEnabled() && svgButton->isEnabled());
            const auto screenColor = snapshot->property("color").value<QColor>();
            QSignalSpy exportSpy(chart, SIGNAL(exportFinished(bool)));

            const QTemporaryDir directory;
            QVERIFY(directory.isValid());
            const auto path = directory.filePath(QStringLiteral("chart.svg"));
            QVERIFY(QMetaObject::invokeMethod(harness.get(), "exportLightSvg",
                                              Q_ARG(QVariant, QUrl::fromLocalFile(path))));
            // One export at a time: both triggers stay off until this one ends.
            QVERIFY(!pngButton->isEnabled() && !svgButton->isEnabled());
            QTRY_COMPARE_WITH_TIMEOUT(exportSpy.count(), 1, 3000);
            QVERIFY2(exportSpy.front().at(0).toBool(), qPrintable(path));
            QVERIFY(pngButton->isEnabled() && svgButton->isEnabled());

            QFile file(path);
            QVERIFY(file.open(QIODevice::ReadOnly));
            QXmlStreamReader xml(&file);
            QSize declared;
            QByteArray href;
            while (!xml.atEnd()) {
                xml.readNext();
                if (!xml.isStartElement()) {
                    continue;
                }
                const auto attributes = xml.attributes();
                if (xml.name() == u"svg") {
                    declared = QSize(attributes.value(u"width").toInt(),
                                     attributes.value(u"height").toInt());
                } else if (xml.name() == u"image") {
                    href = attributes.value(u"http://www.w3.org/1999/xlink", u"href").toLatin1();
                }
            }
            QVERIFY2(!xml.hasError(), qPrintable(xml.errorString()));
            // Shown at the card size, with twice the pixels inside.
            QCOMPARE(declared, snapshot->size().toSize());
            const QByteArray prefix("data:image/png;base64,");
            QVERIFY(href.startsWith(prefix));
            const auto image =
                QImage::fromData(QByteArray::fromBase64(href.mid(prefix.size())), "PNG");
            QCOMPARE(image.size(), (snapshot->size() * 2).toSize());
            // Top right: the title starts at the left, so this corner is always background.
            QCOMPARE(image.pixelColor(image.width() - 3, 2), QColor(QStringLiteral("#efeeec")));
            QCOMPARE(snapshot->property("color").value<QColor>(), screenColor);
        }

        // Owner 2026-12-04 (P148 o7): no file work on the GUI thread. The exporter answers later,
        // from the event loop; a failed write answers false; a context gone before the end drops
        // the answer, and the file is written anyway.
        void chart_image_export_answers_later_and_drops_the_answer_of_a_gone_context() {
            QQmlEngine engine;
            ssa::app::desktop::ChartImageExport exporter;
            const QJSValue makeDone = engine.evaluate(QStringLiteral(
                "(function () { const done = ok => done.answers.push(ok); done.answers = [];"
                " return done; })"));
            QVERIFY2(makeDone.isCallable(), qPrintable(makeDone.toString()));
            const auto answers = [](const QJSValue& done) {
                return done.property(QStringLiteral("answers"));
            };
            QImage image(40, 20, QImage::Format_ARGB32);
            image.fill(Qt::darkCyan);
            const QTemporaryDir directory;
            QVERIFY(directory.isValid());

            QObject context;
            const auto path = directory.filePath(QStringLiteral("written.png"));
            const QJSValue written = makeDone.call();
            exporter.writePng(&context, image, QUrl::fromLocalFile(path).toString(), written);
            QCOMPARE(answers(written).property(QStringLiteral("length")).toInt(), 0);
            QTRY_COMPARE_WITH_TIMEOUT(answers(written).property(QStringLiteral("length")).toInt(),
                                      1, 5000);
            QVERIFY(answers(written).property(0).toBool());
            QCOMPARE(QImage(path).pixelColor(3, 3), QColor(Qt::darkCyan));

            const QJSValue failed = makeDone.call();
            exporter.writePng(&context, image,
                              directory.filePath(QStringLiteral("missing/folder/x.png")), failed);
            QTRY_COMPARE_WITH_TIMEOUT(answers(failed).property(QStringLiteral("length")).toInt(), 1,
                                      5000);
            QVERIFY(!answers(failed).property(0).toBool());

            auto gone = std::make_unique<QObject>();
            const auto orphanPath = directory.filePath(QStringLiteral("orphan.png"));
            const QJSValue dropped = makeDone.call();
            exporter.writePng(gone.get(), image, orphanPath, dropped);
            gone.reset();
            QTRY_VERIFY_WITH_TIMEOUT(!QImage(orphanPath).isNull(), 5000);
            QTest::qWait(200);
            QCOMPARE(answers(dropped).property(QStringLiteral("length")).toInt(), 0);
        }

        // Review 2026-12-24: the window only says that the export failed; the log says why.
        void chart_image_export_logs_why_the_file_was_not_written() {
            const QTemporaryDir directory;
            QVERIFY(directory.isValid());
            const auto missing = directory.filePath(QStringLiteral("missing/x"));
            ssa::app::desktop::ChartImageExport exporter;
            QImage image(4, 4, QImage::Format_ARGB32);
            image.fill(Qt::darkCyan);

            QTest::ignoreMessage(
                QtWarningMsg, QRegularExpression("Image file not written: .*missing.x\\.png .+"));
            exporter.writePng(nullptr, image, missing + QStringLiteral(".png"), {});
            QTRY_COMPARE_WITH_TIMEOUT(ssa::presentation::backgroundTasksRunning().load(), 0, 5000);

            QTest::ignoreMessage(QtWarningMsg,
                                 QRegularExpression("Text file not written: .*missing.x\\.svg .+"));
            exporter.writeSvg(nullptr, image, image.size(), missing + QStringLiteral(".svg"), {});
            QTRY_COMPARE_WITH_TIMEOUT(ssa::presentation::backgroundTasksRunning().load(), 0, 5000);
        }

        // Review of pull request 25: a suffix with no image format fails in the encoder, and the
        // file has no error to tell then ("Unknown error" was the whole reason in the log).
        void chart_image_export_logs_the_reason_of_the_image_encoder() {
            const QTemporaryDir directory;
            QVERIFY(directory.isValid());
            ssa::app::desktop::ChartImageExport exporter;
            QImage image(4, 4, QImage::Format_ARGB32);
            image.fill(Qt::darkCyan);

            QTest::ignoreMessage(
                QtWarningMsg,
                QRegularExpression(
                    "Image file not written: .*x\\.noformat Unsupported image format$"));
            exporter.writePng(nullptr, image, directory.filePath(QStringLiteral("x.noformat")), {});
            QTRY_COMPARE_WITH_TIMEOUT(ssa::presentation::backgroundTasksRunning().load(), 0, 5000);

            // A file that does not open never reaches the encoder: the reason is still the file's.
            QTest::ignoreMessage(
                QtWarningMsg,
                QRegularExpression("Image file not written: .*gone.x\\.png (?!Unknown error$).+"));
            exporter.writePng(nullptr, image, directory.filePath(QStringLiteral("gone/x.png")), {});
            QTRY_COMPARE_WITH_TIMEOUT(ssa::presentation::backgroundTasksRunning().load(), 0, 5000);
        }

        // A name the user typed without the extension gets it: the encoder needs it (2026-12-26).
        void graph_and_transitions_png_go_through_the_cpp_writer_data() {
            QTest::addColumn<QString>("typedExtension");
            QTest::newRow("with extension") << QStringLiteral(".png");
            QTest::newRow("without extension") << QString{};
        }

        // Owner 2026-12-04: the derivadas graph and the transitions diagram give their grabbed
        // image to the C++ writer the app passes; the pixels match the QML-only path.
        void graph_and_transitions_png_go_through_the_cpp_writer() {
            QFETCH(const QString, typedExtension);
            ssa::presentation::DerivadasGraphModel graphModel;
            graphModel.buildFromRelations(
                QStringLiteral("202600001"),
                {QVariantMap{{"role", "current"}, {"ssa", "202600001"}},
                 QVariantMap{{"role", "child"}, {"ssa", "202600002"}, {"status", "STE"}}});
            QQmlEngine engine;
            ssa::app::desktop::ChartImageExport exporter;
            engine.rootContext()->setContextProperty(QStringLiteral("chartExporter"), &exporter);
            QQmlComponent component(&engine);
            component.setData(R"QML(
                import QtQuick
                import SsaConsultaRapida

                Item {
                    required property var testGraphModel
                    width: 600
                    height: 520
                    function exportBoth(graphUrl, transitionsUrl) {
                        graph.exportColors = Theme.palettes["classico"];
                        transitions.exportColors = Theme.palettes["classico"];
                        graph.savePng(graphUrl);
                        transitions.savePng(transitionsUrl);
                    }
                    QtObject {
                        id: timeline
                        property var entries: []
                        property var transitions: [
                            {fromCode: "APG", fromName: "Aguardando", fromWhen: "23/07/2026",
                             toCode: "SPG", toName: "Programada", toWhen: "28/07/2026", elapsed: "5 d"}]
                        property bool loading: false
                        property string error: ""
                        property string transitionsSvg: ""
                        function load(number) {}
                    }
                    DerivadasGraph {
                        id: graph
                        objectName: "graph"
                        width: 520
                        height: 260
                        graphModel: parent.testGraphModel
                        imageWriter: (item, image, path, done) => chartExporter.writePng(item, image, path, done)
                    }
                    SsaTransitionsDiagram {
                        id: transitions
                        objectName: "transitions"
                        y: 260
                        width: 600
                        height: 260
                        viewModel: timeline
                        imageWriter: (item, image, path, done) => chartExporter.writePng(item, image, path, done)
                    }
                }
            )QML",
                              QUrl(QStringLiteral("inmemory:/CppWriterExportHarness.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));
            std::unique_ptr<QObject> harness(component.createWithInitialProperties(
                {{QStringLiteral("testGraphModel"), QVariant::fromValue<QObject*>(&graphModel)}}));
            QVERIFY2(harness != nullptr, qPrintable(component.errorString()));
            QQuickWindow window;
            window.setGeometry(0, 0, 600, 520);
            qobject_cast<QQuickItem*>(harness.get())->setParentItem(window.contentItem());
            window.show();
            QTRY_VERIFY_WITH_TIMEOUT(window.isExposed(), ssa::tests::windowExposeWaitMs());
            auto* graph = harness->findChild<QQuickItem*>(QStringLiteral("graph"));
            auto* canvas = harness->findChild<QQuickItem*>(QStringLiteral("derivadasGraphCanvas"));
            auto* transitions = harness->findChild<QObject*>(QStringLiteral("transitions"));
            auto* diagram = harness->findChild<QQuickItem*>(QStringLiteral("transitionsDiagram"));
            QVERIFY(graph != nullptr && canvas != nullptr && transitions != nullptr &&
                    diagram != nullptr);
            QTRY_VERIFY_WITH_TIMEOUT(diagram->height() > 50, 1000);
            QSignalSpy graphSpy(graph, SIGNAL(exportFinished(bool)));

            const QTemporaryDir directory;
            QVERIFY(directory.isValid());
            const auto graphPath = directory.filePath(QStringLiteral("graph.png"));
            const auto transitionsPath = directory.filePath(QStringLiteral("transitions.png"));
            const auto typedUrl = [&](const char* name) {
                return QUrl::fromLocalFile(directory.filePath(name + typedExtension));
            };
            QVERIFY(QMetaObject::invokeMethod(harness.get(), "exportBoth",
                                              Q_ARG(QVariant, typedUrl("graph")),
                                              Q_ARG(QVariant, typedUrl("transitions"))));
            QTRY_COMPARE_WITH_TIMEOUT(graphSpy.count(), 1, 5000);
            QVERIFY(graphSpy.front().at(0).toBool());
            QTRY_COMPARE_WITH_TIMEOUT(transitions->property("statusMessage").toString(),
                                      QStringLiteral("Diagrama exportado"), 5000);

            const QImage graphImage(graphPath);
            QCOMPARE(graphImage.size(), (canvas->size() * 2).toSize());
            QCOMPARE(graphImage.pixelColor(1, 1), QColor(QStringLiteral("#efeeec")));
            const QImage transitionsImage(transitionsPath);
            QCOMPARE(transitionsImage.size(), (diagram->size() * 2).toSize());
            QCOMPARE(transitionsImage.pixelColor(2, 2), QColor(QStringLiteral("#efeeec")));
        }

        void derivation_graph_png_is_twice_the_canvas_with_the_chosen_background() {
            // Owner 2026-11-23: exports were low resolution and only in the current theme.
            ssa::presentation::DerivadasGraphModel graphModel;
            graphModel.buildFromRelations(
                QStringLiteral("202600001"),
                {QVariantMap{{"role", "current"}, {"ssa", "202600001"}},
                 QVariantMap{{"role", "child"}, {"ssa", "202600002"}, {"status", "STE"}}});
            QQmlEngine engine;
            QQmlComponent component(&engine);
            component.setData(R"QML(
                import QtQuick
                import SsaConsultaRapida

                Item {
                    required property var testGraphModel
                    width: 520
                    height: 260
                    function exportLight(fileUrl) {
                        graph.exportColors = Theme.palettes["classico"];
                        graph.savePng(fileUrl);
                    }
                    DerivadasGraph {
                        id: graph
                        objectName: "graph"
                        anchors.fill: parent
                        graphModel: parent.testGraphModel
                    }
                }
            )QML",
                              QUrl(QStringLiteral("inmemory:/GraphExportHarness.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));
            std::unique_ptr<QObject> harness(component.createWithInitialProperties(
                {{QStringLiteral("testGraphModel"), QVariant::fromValue<QObject*>(&graphModel)}}));
            QVERIFY2(harness != nullptr, qPrintable(component.errorString()));
            QQuickWindow window;
            window.setGeometry(0, 0, 520, 260);
            qobject_cast<QQuickItem*>(harness.get())->setParentItem(window.contentItem());
            window.show();
            QTRY_VERIFY_WITH_TIMEOUT(window.isExposed(), ssa::tests::windowExposeWaitMs());
            auto* graph = harness->findChild<QQuickItem*>(QStringLiteral("graph"));
            auto* canvas = harness->findChild<QQuickItem*>(QStringLiteral("derivadasGraphCanvas"));
            QVERIFY(graph != nullptr && canvas != nullptr);
            QSignalSpy exportSpy(graph, SIGNAL(exportFinished(bool)));

            const QTemporaryDir directory;
            QVERIFY(directory.isValid());
            const auto path = directory.filePath(QStringLiteral("graph.png"));
            QVERIFY(QMetaObject::invokeMethod(harness.get(), "exportLight",
                                              Q_ARG(QVariant, QUrl::fromLocalFile(path))));
            QTRY_COMPARE_WITH_TIMEOUT(exportSpy.count(), 1, 3000);
            QCOMPARE(exportSpy.at(0).at(0).toBool(), true);

            const QImage image(path);
            QCOMPARE(image.size(), (canvas->size() * 2).toSize());
            QCOMPARE(image.pixelColor(1, 1), QColor(QStringLiteral("#efeeec"))); // classico panel
            // The export canvas is gone; the screen canvas kept its theme.
            QTRY_VERIFY_WITH_TIMEOUT(harness->findChild<QQuickItem*>(
                                         QStringLiteral("derivadasGraphExportCanvas")) == nullptr,
                                     1000);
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
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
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
            QTRY_VERIFY_WITH_TIMEOUT(window.isExposed(), ssa::tests::windowExposeWaitMs());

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
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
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
            QTRY_VERIFY_WITH_TIMEOUT(paletteComponent.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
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
