// QtTest smoke tests of frozen search tabs and the cell menu in QML, and exit with a hidden report.
#include "DesktopSmokeObjectNames.h"
#include "MeasuredWait.h"
#include "PresentationSmokeFakes.h"

#include "domain/SsaTypes.h"
#include "ports/IFrozenSearchPort.h"
#include "presentation/ColumnSettingsModel.h"
#include "presentation/MainPreferenceFlowCoordinator.h"
#include "presentation/MainViewModel.h"
#include "presentation/SearchTabsViewModel.h"
#include "query/SsaQueryService.h"

#include <QDir>
#include <QFont>
#include <QQmlAbstractUrlInterceptor>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTest>

#include <algorithm>
#include <map>
#include <memory>
#include <string>

namespace {
    using namespace ssa::tests::presentation_smoke;

    class SourceQmlUrlInterceptor final : public QQmlAbstractUrlInterceptor {
      public:
        QUrl intercept(const QUrl& url, DataType) override {
            const QString prefix = QStringLiteral("qrc:/qt/qml/SsaConsultaRapida/app/desktop/qml/");
            if (!url.toString().startsWith(prefix)) {
                return url;
            }
            return QUrl::fromLocalFile(QDir(QStringLiteral(SSA_SOURCE_DIR))
                                           .filePath(QStringLiteral("app/desktop/qml/") +
                                                     url.toString().sliced(prefix.size())));
        }
    };

    class FakeFrozenSearchPort final : public ssa::ports::IFrozenSearchPort {
      public:
        ssa::ports::FrozenSearchSnapshot capture(const ssa::domain::SsaPageRequest&,
                                                 std::stop_token) const override {
            ssa::ports::FrozenSearchSnapshot result;
            result.browsePort =
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>());
            result.rowCount = 1;
            result.capturedAt = std::chrono::system_clock::now();
            return result;
        }
    };

    void clickItem(QQuickWindow& window, QQuickItem& item) {
        QTest::mouseClick(&window, Qt::LeftButton, Qt::NoModifier,
                          item.mapToScene(QPointF(item.width() / 2, item.height() / 2)).toPoint());
    }

    void rightClickFirstCell(QQuickWindow& window, QQuickItem& table) {
        QVariant center;
        QTRY_VERIFY_WITH_TIMEOUT(QMetaObject::invokeMethod(&table, "firstCellCenterForSmoke",
                                                           Q_RETURN_ARG(QVariant, center)) &&
                                     center.toPointF().x() >= 0.0,
                                 5000);
        QTest::mouseClick(&window, Qt::RightButton, Qt::NoModifier,
                          table.mapToScene(center.toPointF()).toPoint());
    }

    QQuickItem* visualItem(QQuickItem& root, const QString& name) {
        if (root.objectName() == name) {
            return &root;
        }
        for (auto* child : root.childItems()) {
            if (auto* found = visualItem(*child, name)) {
                return found;
            }
        }
        return nullptr;
    }

    // A header cell the main table has loaded, from SsaTable.headerCellForSmoke: a cell back in
    // the reuse pool keeps its old object name, so a search by name could return it.
    QQuickItem* loadedHeaderCell(QQuickWindow& window, const std::string& key) {
        auto* table = visualItem(*window.contentItem(), QStringLiteral("mainSsaTable"));
        QVariant cell;
        if (table == nullptr ||
            !QMetaObject::invokeMethod(table, "headerCellForSmoke", Q_RETURN_ARG(QVariant, cell),
                                       Q_ARG(QVariant, QString::fromStdString(key)))) {
            return nullptr;
        }
        return qobject_cast<QQuickItem*>(qvariant_cast<QObject*>(cell));
    }

    // Puts the table at its first or last column as the scroll bar does: the end is originX +
    // contentWidth - width. The table lays a jump out on a later frame, and laying the last
    // columns out can move the end, so the position is set again until the table is there with
    // that edge column laid out. Two sets with a fixed wait of 100 ms each ran before that layout
    // once on the macOS CI (2026-12-25): the resize edge of the last column stayed 148 px past
    // the table.
    // A change of the columns also makes every header cell again when relayoutTimer ends: a cell
    // taken before that is gone when the test uses it (a crash on the macOS CI, 2026-12-31).
    [[nodiscard]] bool scrollTable(QQuickItem& body, const bool toTheEnd) {
        constexpr int kLayoutBaseMs = 5000; // the default wait of QTRY_VERIFY and QTest::qWaitFor
        constexpr qreal kPositionTolerancePx = 0.5;
        const auto* relayout = body.findChild<QObject*>(QStringLiteral("ssaTableRelayoutTimer"));
        // True when the table is already there; else it moves the table, to be asked again.
        const auto arrived = [&body, relayout, toTheEnd] {
            if (relayout == nullptr || relayout->property("running").toBool()) {
                return false;
            }
            const qreal end = body.property("contentWidth").toReal() - body.width();
            const qreal target = body.property("originX").toReal() + (toTheEnd ? end : 0.0);
            const int columns = body.property("columns").toInt();
            const int edgeColumn = body.property(toTheEnd ? "rightColumn" : "leftColumn").toInt();
            const int wantedColumn = toTheEnd ? columns - 1 : 0;
            // A table with no column yet has no edge column: -1 is no column, not the last one.
            if (columns > 0 && edgeColumn == wantedColumn &&
                qAbs(body.property("contentX").toReal() - target) < kPositionTolerancePx) {
                return true;
            }
            body.setProperty("contentX", target);
            return false;
        };
        return QTest::qWaitFor(arrived, ssa::tests::measuredWaitMs(kLayoutBaseMs));
    }

    // The real Main.qml over fake ports.
    struct MainWindowHarness {
        std::shared_ptr<FakeCommands> commands = std::make_shared<FakeCommands>();
        std::shared_ptr<FakePreferences> preferences = std::make_shared<FakePreferences>();
        ssa::presentation::MainViewModel viewModel{
            std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>()),
            commands,
            preferences,
            nullptr,
            nullptr,
            nullptr,
            nullptr,
            nullptr,
            nullptr,
            nullptr,
            nullptr,
            {},
            true,
            std::make_shared<FakeFrozenSearchPort>()};
        SourceQmlUrlInterceptor interceptor;
        QQmlEngine engine;
        QString error;
        std::unique_ptr<QObject> object;
        QQuickWindow* window = nullptr;

        explicit MainWindowHarness(QVariantMap properties) {
            engine.addUrlInterceptor(&interceptor);
            engine.addImportPath(QStringLiteral(SSA_BUILD_DIR));
            QQmlComponent component(
                &engine,
                QUrl::fromLocalFile(
                    QDir(QStringLiteral(SSA_SOURCE_DIR)).filePath("app/desktop/qml/Main.qml")));
            properties.insert(QStringLiteral("mainViewModel"), QVariant::fromValue(&viewModel));
            object.reset(component.createWithInitialProperties(properties));
            error = component.errorString();
            window = qobject_cast<QQuickWindow*>(object.get());
        }
    };

    class FrozenSearchQmlTest final : public QObject {
        Q_OBJECT

      private slots:
        // A QML error in the log is a failure of the test that caused it.
        void init() {
            QTest::failOnWarning(QRegularExpression(QStringLiteral("TypeError|ReferenceError")));
        }

        void initTestCase() {
            QVERIFY(qmlRegisterSingletonType<ssa::app::desktop::DesktopSmokeObjectNames>(
                        "SsaConsultaRapida", 1, 0, "DesktopSmokeObjectNames",
                        [](QQmlEngine*, QJSEngine*) -> QObject* {
                            return new ssa::app::desktop::DesktopSmokeObjectNames;
                        }) >= 0);
            QVERIFY(
                qmlRegisterSingletonType(
                    QUrl::fromLocalFile(
                        QDir(QStringLiteral(SSA_SOURCE_DIR)).filePath("app/desktop/qml/Theme.qml")),
                    "SsaConsultaRapida", 1, 0, "Theme") >= 0);
        }

        void freeze_switch_reset_and_close_data() {
            QTest::addColumn<QSize>("viewport");
            QTest::newRow("1280x650") << QSize(1280, 650);
            QTest::newRow("1580x940") << QSize(1580, 940);
        }

        void freeze_switch_reset_and_close() {
            QFETCH(QSize, viewport);
            MainWindowHarness harness({{"minimumHeight", 650},
                                       {"width", viewport.width()},
                                       {"height", viewport.height()}});
            QVERIFY2(harness.window != nullptr, qPrintable(harness.error));
            auto& viewModel = harness.viewModel;
            const auto& commands = harness.commands;
            auto* window = harness.window;
            QTRY_VERIFY_WITH_TIMEOUT(window->isExposed(), ssa::tests::windowExposeWaitMs());
            auto* bar = window->findChild<QQuickItem*>("frozenSearchTabBar");
            QVERIFY(bar != nullptr);
            QVERIFY(!bar->isVisible());
            QTRY_VERIFY_WITH_TIMEOUT(viewModel.tabs()->canFreeze(), 5000);
            auto* freeze = window->findChild<QObject*>("freezeSearchMenuItem");
            QVERIFY(freeze != nullptr);
            QVERIFY(freeze->property("enabled").toBool());
            QVERIFY(QMetaObject::invokeMethod(freeze, "triggered"));
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.tabs()->activeIndex(), 1, 5000);
            QTRY_VERIFY_WITH_TIMEOUT(bar->isVisible(), 5000);
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.tabs()->activeBrowse()->status()->loading(), 5000);
            QCOMPARE(viewModel.tabs()->entries().size(), 2);
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.tabs()->activeBrowse()->totalRows(), 1, 5000);

            auto* liveButton = visualItem(*window->contentItem(), "frozenTabButton_0");
            auto* frozenButton = visualItem(*window->contentItem(), "frozenTabButton_1");
            QVERIFY(liveButton != nullptr);
            QVERIFY(frozenButton != nullptr);
            QCOMPARE(frozenButton->property("text").toString(), QStringLiteral("Pesquisa 1"));
            QVERIFY(frozenButton->property("checked").toBool());
            QVERIFY(!liveButton->property("checked").toBool());
            // "Salvar preferencias" left the Filtros menu (owner 2026-12-17, P189 i): the import of
            // new spreadsheets is the second live-only action checked here.
            for (const auto* name : {"mainImportXlsxButton", "rescanIncrementalMenuItem"}) {
                auto* action = window->findChild<QObject*>(name);
                QVERIFY(action != nullptr);
                QVERIFY2(!action->property("enabled").toBool(), name);
            }
            // Owner 2026-12-03 (A12): Preferencias opens with a search tab in front.
            auto* preferencesButton = window->findChild<QObject*>("mainPreferencesButton");
            QVERIFY(preferencesButton != nullptr);
            QVERIFY(preferencesButton->property("enabled").toBool());

            QSignalSpy frames(window, &QQuickWindow::frameSwapped);
            window->requestUpdate();
            QTRY_VERIFY_WITH_TIMEOUT(!frames.isEmpty(), 5000);
            const auto image = window->grabWindow();
            QVERIFY(!image.isNull());
            QCOMPARE(image.size(), viewport);
            const QDir shots(
                qEnvironmentVariable("SSA_P34_SHOTS", QDir::tempPath() + "/p34_shots"));
            QVERIFY(QDir().mkpath(shots.path()));
            QVERIFY(image.save(shots.filePath(
                QStringLiteral("frozen-%1x%2.png").arg(viewport.width()).arg(viewport.height()))));

            clickItem(*window, *liveButton);
            QTRY_COMPARE(viewModel.tabs()->activeIndex(), 0);
            QCOMPARE(viewModel.tabs()->activeBrowse(), viewModel.browse());
            frozenButton = visualItem(*window->contentItem(), "frozenTabButton_1");
            QVERIFY(frozenButton != nullptr);
            QVERIFY(liveButton->property("checked").toBool());
            QVERIFY(!frozenButton->property("checked").toBool());
            clickItem(*window, *frozenButton);
            QTRY_COMPARE(viewModel.tabs()->activeIndex(), 1);
            QVERIFY(frozenButton->property("checked").toBool());
            QVERIFY(!liveButton->property("checked").toBool());
            // Owner 2026-12-03 (A13, A14): the long close button is gone; the close mark inside
            // the tab in front closes it.
            QVERIFY(window->findChild<QQuickItem*>("unfreezeSearchButton") == nullptr);
            auto* reset = visualItem(*window->contentItem(), "closeFrozenTabButton_1");
            QVERIFY(reset != nullptr);
            clickItem(*window, *reset);
            QTRY_COMPARE(viewModel.tabs()->activeIndex(), 0);
            QTRY_COMPARE(viewModel.tabs()->entries().size(), 1);
            QVERIFY(!bar->isVisible());

            QVERIFY(QMetaObject::invokeMethod(freeze, "triggered"));
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.tabs()->activeIndex(), 1, 5000);
            frames.clear();
            window->requestUpdate();
            QTRY_VERIFY_WITH_TIMEOUT(!frames.isEmpty(), 5000);
            auto* close = visualItem(*window->contentItem(), "closeFrozenTabButton_1");
            QVERIFY(close != nullptr);
            QVERIFY(close->isVisible());
            QVERIFY(close->isEnabled());
            QVERIFY(close->width() > 0);
            QVERIFY(close->height() > 0);
            QVERIFY(window->contentItem()->contains(close->mapToItem(
                window->contentItem(), QPointF(close->width() / 2, close->height() / 2))));
            clickItem(*window, *close);
            QTRY_COMPARE(viewModel.tabs()->activeIndex(), 0);
            QTRY_COMPARE(viewModel.tabs()->entries().size(), 1);
            QVERIFY(!bar->isVisible());
            QVERIFY(commands->commands().empty());
            window->hide();
        }

        void toolbar_plus_opens_current_search_in_new_tab() {
            MainWindowHarness harness({{"width", 1180}, {"height", 760}});
            QVERIFY2(harness.window != nullptr, qPrintable(harness.error));
            auto& viewModel = harness.viewModel;
            auto* window = harness.window;
            QTRY_VERIFY_WITH_TIMEOUT(window->isExposed(), ssa::tests::windowExposeWaitMs());
            QTRY_VERIFY_WITH_TIMEOUT(viewModel.tabs()->canFreeze(), 5000);
            viewModel.browse()->search()->setText(QStringLiteral("Pesquisa C1"));
            viewModel.browse()->search()->apply();
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.browse()->displayedRequest().searchText,
                                      std::string("Pesquisa C1"), 5000);
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.browse()->status()->loading(), 5000);

            auto* plus = window->findChild<QQuickItem*>("mainNewSearchTabButton");
            QVERIFY2(plus != nullptr, "The main toolbar must expose the new-search-tab button");
            auto* count = window->findChild<QQuickItem*>("mainSsaCountSuffixLabel");
            auto* import = window->findChild<QQuickItem*>("mainImportXlsxButton");
            auto* menu = window->findChild<QObject*>("freezeSearchMenuItem");
            auto* bar = window->findChild<QQuickItem*>("frozenSearchTabBar");
            QVERIFY(count != nullptr);
            QVERIFY(import != nullptr);
            QVERIFY(menu != nullptr);
            QVERIFY(bar != nullptr);
            QVERIFY(plus->isVisible());
            QVERIFY(plus->isEnabled());
            // 2026-12-03 (owner A08): "+ Aba" moved from beside the count to the right of the
            // theme button.
            QCOMPARE(plus->property("text").toString(), QStringLiteral("+ Aba"));
            QCOMPARE(plus->isEnabled(), menu->property("enabled").toBool());
            QCOMPARE(plus->height(), import->height());
            QVERIFY(count->mapToScene({count->width(), 0}).x() < plus->mapToScene({0, 0}).x());
            auto* theme = window->findChild<QQuickItem*>("mainThemeButton");
            QVERIFY(theme != nullptr);
            QVERIFY(theme->mapToScene({theme->width(), 0}).x() < plus->mapToScene({0, 0}).x());
            QVERIFY(window->contentItem()->contains(plus->mapToItem(
                window->contentItem(), QPointF(plus->width() / 2, plus->height() / 2))));
            QCOMPARE(viewModel.tabs()->entries().size(), 1);

            clickItem(*window, *plus);
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.tabs()->entries().size(), 2, 5000);
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.tabs()->activeIndex(), 1, 5000);
            QTRY_VERIFY_WITH_TIMEOUT(bar->isVisible(), 5000);
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.tabs()->activeBrowse()->status()->loading(), 5000);
            QCOMPARE(viewModel.tabs()->activeBrowse()->search()->text(),
                     QStringLiteral("Pesquisa C1"));
            QCOMPARE(viewModel.tabs()->activeBrowse()->tableModel()->rowCount(), 1);
            QCOMPARE(viewModel.tabs()->activeBrowse()->tableModel()->ssaNumberAt(0),
                     QStringLiteral("202500001"));
            QTRY_VERIFY_WITH_TIMEOUT(!plus->isEnabled(), 5000);
            QCOMPARE(plus->isEnabled(), menu->property("enabled").toBool());

            viewModel.tabs()->select(0);
            QTRY_VERIFY_WITH_TIMEOUT(plus->isEnabled(), 5000);
            QCOMPARE(plus->isEnabled(), menu->property("enabled").toBool());
            viewModel.tabs()->close(1);
            QCOMPARE(viewModel.tabs()->entries().size(), 1);
            window->hide();
        }

        // Control list item 17: right click on a cell filters its column by the cell value.
        void cell_context_menu_filters_by_cell_value() {
            MainWindowHarness harness({{"width", 1180}, {"height", 760}});
            QVERIFY2(harness.window != nullptr, qPrintable(harness.error));
            auto& viewModel = harness.viewModel;
            auto* window = harness.window;
            QTRY_VERIFY_WITH_TIMEOUT(window->isExposed(), ssa::tests::windowExposeWaitMs());
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.browse()->tableModel()->rowCount(), 1, 5000);
            auto* table = window->findChild<QQuickItem*>("mainSsaTable");
            auto* menu = window->findChild<QObject*>("cellContextMenu");
            auto* equals = window->findChild<QQuickItem*>("filterEqualsCellAction");
            auto* different = window->findChild<QQuickItem*>("filterDifferentCellAction");
            QVERIFY(table != nullptr);
            QVERIFY(menu != nullptr);
            QVERIFY(equals != nullptr);
            QVERIFY(different != nullptr);
            QCOMPARE(equals->property("actionId").toString(), QString("filter_equals_cell"));
            QCOMPARE(different->property("actionId").toString(), QString("filter_different_cell"));
            QVERIFY(!equals->isEnabled());
            QVERIFY(!different->isEnabled());

            rightClickFirstCell(*window, *table);
            QTRY_VERIFY_WITH_TIMEOUT(menu->property("visible").toBool(), 5000);
            QCOMPARE(table->property("contextColumnKey").toString(), QString("numero_ssa"));
            // 2026-12-03 (owner A20): the entries no longer carry the cell value in their text.
            QCOMPARE(equals->property("text").toString(), QString("Filtrar igual"));
            QCOMPARE(different->property("text").toString(), QString("Filtrar diferente"));
            QVERIFY(different->isEnabled());
            QTRY_VERIFY_WITH_TIMEOUT(equals->isVisible() && equals->isEnabled(), 5000);
            clickItem(*window, *equals);
            QTRY_COMPARE_WITH_TIMEOUT(
                viewModel.browse()->displayedRequest().columnFilters,
                (std::map<std::string, std::string>{{"numero_ssa", "=202500001"}}), 5000);
            QTRY_VERIFY_WITH_TIMEOUT(!menu->property("visible").toBool(), 5000);

            // A long value with "&": the label stays short (owner A20, 2026-12-03) and the filter
            // keeps the whole value.
            const QString longValue = QStringLiteral("BOMBA & MOTOR, CASA DE FORCA UNIDADE 01");
            table->setProperty("contextColumnKey", QStringLiteral("descricao_ssa"));
            table->setProperty("contextCellText", longValue);
            QCOMPARE(different->property("text").toString(), QString("Filtrar diferente"));
            QVERIFY(QMetaObject::invokeMethod(menu, "popup"));
            QTRY_VERIFY_WITH_TIMEOUT(different->isVisible() && different->isEnabled(), 5000);
            clickItem(*window, *different);
            QTRY_COMPARE_WITH_TIMEOUT(
                viewModel.browse()->displayedRequest().columnFilters,
                (std::map<std::string, std::string>{
                    {"descricao_ssa", R"(!=BOMBA & MOTOR\, CASA DE FORCA UNIDADE 01)"},
                    {"numero_ssa", "=202500001"}}),
                5000);

            // Owner decision Q4=A: nothing to filter on an empty cell or a column without filter.
            table->setProperty("contextCellText", QString());
            QVERIFY(!equals->isEnabled());
            QVERIFY(!different->isEnabled());
            table->setProperty("contextCellText", QStringLiteral("3"));
            QVERIFY(equals->isEnabled());
            table->setProperty("contextColumnKey", QStringLiteral("qtd_derivadas"));
            QVERIFY(!equals->isEnabled());
            QVERIFY(!different->isEnabled());
            window->hide();
        }

        // Owner decision Q5=A: the cell filter works on a frozen tab and stays inside it.
        void cell_filter_applies_inside_a_frozen_tab() {
            MainWindowHarness harness({{"width", 1180}, {"height", 760}});
            QVERIFY2(harness.window != nullptr, qPrintable(harness.error));
            auto& viewModel = harness.viewModel;
            auto* window = harness.window;
            QTRY_VERIFY_WITH_TIMEOUT(window->isExposed(), ssa::tests::windowExposeWaitMs());
            QTRY_VERIFY_WITH_TIMEOUT(viewModel.tabs()->canFreeze(), 5000);
            viewModel.tabs()->freeze();
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.tabs()->activeIndex(), 1, 5000);
            auto* frozen = viewModel.tabs()->activeBrowse();
            QVERIFY(frozen != viewModel.browse());
            QTRY_COMPARE_WITH_TIMEOUT(frozen->tableModel()->rowCount(), 1, 5000);
            QTRY_VERIFY_WITH_TIMEOUT(!frozen->status()->loading(), 5000);
            auto* table = window->findChild<QQuickItem*>("mainSsaTable");
            auto* menu = window->findChild<QObject*>("cellContextMenu");
            auto* equals = window->findChild<QQuickItem*>("filterEqualsCellAction");
            QVERIFY(table != nullptr);
            QVERIFY(menu != nullptr);
            QVERIFY(equals != nullptr);

            rightClickFirstCell(*window, *table);
            QTRY_VERIFY_WITH_TIMEOUT(menu->property("visible").toBool(), 5000);
            QTRY_VERIFY_WITH_TIMEOUT(equals->isVisible() && equals->isEnabled(), 5000);
            clickItem(*window, *equals);
            QTRY_COMPARE_WITH_TIMEOUT(
                frozen->displayedRequest().columnFilters,
                (std::map<std::string, std::string>{{"numero_ssa", "=202500001"}}), 5000);
            QVERIFY(viewModel.browse()->filters()->columnFilters().empty());
            QVERIFY(viewModel.browse()->displayedRequest().columnFilters.empty());
            QCOMPARE(viewModel.tabs()->activeIndex(), 1);
            window->hide();
        }

        // Control list D1: the glyph-only search buttons (undo, clear, apply) are drawn
        // larger than body text and the glyph is never elided or taller than the button.
        void search_bar_glyph_buttons_are_larger_than_body_text_and_fit() {
            MainWindowHarness harness({{"width", 1180}, {"height", 760}});
            QVERIFY2(harness.window != nullptr, qPrintable(harness.error));
            auto* window = harness.window;
            QTRY_VERIFY_WITH_TIMEOUT(window->isExposed(), ssa::tests::windowExposeWaitMs());
            auto* input = window->findChild<QQuickItem*>("mainSearchInput");
            auto* group = window->findChild<QQuickItem*>("mainSearchGroup");
            QVERIFY(input != nullptr);
            QVERIFY(group != nullptr);
            const int bodyPixelSize = qvariant_cast<QFont>(input->property("font")).pixelSize();
            QVERIFY(bodyPixelSize > 0);

            for (const auto* name : {"mainUndoButton", "mainClearButton", "mainApplyButton"}) {
                auto* button = window->findChild<QQuickItem*>(name);
                QVERIFY2(button != nullptr, name);
                QVERIFY2(button->isVisible(), name);
                auto* glyph = qvariant_cast<QQuickItem*>(button->property("contentItem"));
                QVERIFY2(glyph != nullptr, name);
                QVERIFY2(qvariant_cast<QFont>(glyph->property("font")).pixelSize() > bodyPixelSize,
                         name);
                QVERIFY2(!glyph->property("truncated").toBool(), name);
                QVERIFY2(glyph->implicitWidth() <= button->property("availableWidth").toReal(),
                         name);
                QVERIFY2(glyph->implicitHeight() <= button->property("availableHeight").toReal(),
                         name);
                QVERIFY2(button->height() <= group->height(), name);
            }
            window->hide();
        }

        // Owner 2026-12-16 (P180 (1)): the import report is not a transient of the main window (the
        // main window can come in front during an import) and Main.qml hands itself over as the
        // window it opens centered on (review: the wiring had no test).
        void the_import_report_is_no_transient_and_centers_on_the_main_window() {
            MainWindowHarness harness({{"width", 1180}, {"height", 760}});
            QVERIFY2(harness.window != nullptr, qPrintable(harness.error));
            auto* report = harness.window->findChild<QQuickWindow*>("workflowProgressDialog");
            QVERIFY(report != nullptr);
            QCOMPARE(report->transientParent(), nullptr);
            QCOMPARE(report->property("centerWindow").value<QObject*>(),
                     static_cast<QObject*>(harness.window));
        }

        void closing_main_window_exits_even_with_a_hidden_import_report() {
            MainWindowHarness harness({{"width", 1180}, {"height", 760}});
            QVERIFY2(harness.window != nullptr, qPrintable(harness.error));
            QTRY_VERIFY_WITH_TIMEOUT(harness.window->isExposed(), ssa::tests::windowExposeWaitMs());
            QTRY_VERIFY_WITH_TIMEOUT(!harness.viewModel.browse()->status()->loading(), 5000);
            // P49: the import report refuses close (it only hides). Once shown it keeps a
            // platform window, so QCoreApplication::quit() asks it to close and is cancelled.
            auto* report = harness.window->findChild<QQuickWindow*>("workflowProgressDialog");
            QVERIFY(report != nullptr);
            report->show();
            QTRY_VERIFY_WITH_TIMEOUT(report->isExposed(), ssa::tests::windowExposeWaitMs());
            QVERIFY(!report->close());
            QVERIFY(!report->isVisible());
            QVERIFY(report->handle() != nullptr);

            QSignalSpy quit(&harness.engine, &QQmlEngine::quit);
            QSignalSpy exit(&harness.engine, &QQmlEngine::exit);
            QVERIFY(!harness.window->close());
            QTRY_VERIFY_WITH_TIMEOUT(harness.viewModel.shutdownReady(), 5000);
            QTRY_COMPARE_WITH_TIMEOUT(exit.count(), 1, 5000);
            QCOMPARE(exit.front().front().toInt(), 0);
            QCOMPARE(quit.count(), 0);
            QVERIFY(!harness.window->isVisible());
        }

        void database_replacement_exits_even_with_a_hidden_import_report_data() {
            QTest::addColumn<bool>("dataSetup");
            QTest::newRow("database switch") << false;
            QTest::newRow("data setup") << true;
        }

        void database_replacement_exits_even_with_a_hidden_import_report() {
            QFETCH(bool, dataSetup);
            MainWindowHarness harness({{"width", 1180}, {"height", 760}});
            QVERIFY2(harness.window != nullptr, qPrintable(harness.error));
            QTRY_VERIFY_WITH_TIMEOUT(harness.window->isExposed(), ssa::tests::windowExposeWaitMs());
            QTRY_VERIFY_WITH_TIMEOUT(!harness.viewModel.browse()->status()->loading(), 5000);
            auto* report = harness.window->findChild<QQuickWindow*>("workflowProgressDialog");
            QVERIFY(report != nullptr);
            report->show();
            QTRY_VERIFY_WITH_TIMEOUT(report->isExposed(), ssa::tests::windowExposeWaitMs());
            QVERIFY(!report->close());

            QSignalSpy quit(&harness.engine, &QQmlEngine::quit);
            QSignalSpy exit(&harness.engine, &QQmlEngine::exit);
            // P49: the replacement instance already runs; this one must drain and end.
            if (dataSetup) {
                emit harness.viewModel.dataSetup()->replacementStarted();
            } else {
                emit harness.viewModel.databaseSwitch()->replacementStarted();
            }
            QTRY_VERIFY_WITH_TIMEOUT(harness.viewModel.shutdownReady(), 5000);
            QTRY_COMPARE_WITH_TIMEOUT(exit.count(), 1, 5000);
            QCOMPARE(exit.front().front().toInt(), 0);
            QCOMPARE(quit.count(), 0);
        }

        // Owner 2026-12-03 (A05, A12): Preferencias is a menu bar entry of its own, right of
        // Ajuda, and it opens the dialog with the current search or a search tab in front.
        // Owner 2026-12-10: left of Ajuda; Ajuda stays the last entry.
        void preferences_entry_sits_after_help_and_opens_the_dialog_in_every_tab() {
            MainWindowHarness harness({{"width", 1180}, {"height", 760}});
            QVERIFY2(harness.window != nullptr, qPrintable(harness.error));
            auto& viewModel = harness.viewModel;
            auto* window = harness.window;
            QTRY_VERIFY_WITH_TIMEOUT(window->isExposed(), ssa::tests::windowExposeWaitMs());
            auto* entry = window->findChild<QQuickItem*>("openPreferencesMenuItem");
            auto* helpMenu = window->findChild<QObject*>("helpMenu");
            auto* dialog = window->findChild<QQuickWindow*>("ssaSmokePreferencesDialog");
            auto* button = window->findChild<QQuickItem*>("mainPreferencesButton");
            QVERIFY(entry != nullptr && helpMenu != nullptr && dialog != nullptr &&
                    button != nullptr);
            QCOMPARE(entry->property("text").toString(), QStringLiteral("Prefer\u00EAncias"));
            QVERIFY(qvariant_cast<QObject*>(entry->property("menu")) == nullptr);
            auto* menuBar = qvariant_cast<QObject*>(entry->property("menuBar"));
            QVERIFY(menuBar != nullptr);
            const int count = menuBar->property("count").toInt();
            QQuickItem* last = nullptr;
            QQuickItem* beforeLast = nullptr;
            QVERIFY(QMetaObject::invokeMethod(menuBar, "itemAt", Q_RETURN_ARG(QQuickItem*, last),
                                              Q_ARG(int, count - 1)));
            QVERIFY(QMetaObject::invokeMethod(
                menuBar, "itemAt", Q_RETURN_ARG(QQuickItem*, beforeLast), Q_ARG(int, count - 2)));
            QCOMPARE(beforeLast, entry);
            QVERIFY(last != nullptr);
            QCOMPARE(qvariant_cast<QObject*>(last->property("menu")), helpMenu);
            QVERIFY(entry->mapToScene({entry->width(), 0}).x() <= last->mapToScene({0, 0}).x());

            // One click on the entry opens the dialog: there is no menu in between.
            QVERIFY(entry->isVisible() && entry->isEnabled());
            clickItem(*window, *entry);
            QTRY_VERIFY_WITH_TIMEOUT(dialog->isVisible(), 5000);
            QVERIFY(QMetaObject::invokeMethod(dialog, "close"));
            QTRY_VERIFY_WITH_TIMEOUT(!dialog->isVisible(), 5000);

            QTRY_VERIFY_WITH_TIMEOUT(viewModel.tabs()->canFreeze(), 5000);
            viewModel.tabs()->freeze();
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.tabs()->activeIndex(), 1, 5000);
            QVERIFY(entry->isEnabled());
            QVERIFY(QMetaObject::invokeMethod(entry, "triggered"));
            QTRY_VERIFY_WITH_TIMEOUT(dialog->isVisible(), 5000);
            QVERIFY(QMetaObject::invokeMethod(dialog, "close"));
            QTRY_VERIFY_WITH_TIMEOUT(!dialog->isVisible(), 5000);
            QVERIFY(button->isEnabled());
            clickItem(*window, *button);
            QTRY_VERIFY_WITH_TIMEOUT(dialog->isVisible(), 5000);
            QVERIFY(QMetaObject::invokeMethod(dialog, "close"));
            QTRY_VERIFY_WITH_TIMEOUT(!dialog->isVisible(), 5000);
            window->hide();
        }

        // Owner 2026-12-09: the window loads without "MenuBar: cannot insert menu: menu is null"
        // (Main.qml:167 in the log since 0.9.108), the warning of the Preferencias entry while it
        // was declared inside the MenuBar.
        void menu_bar_loads_without_a_null_menu_warning() {
            QTest::failOnWarning(QRegularExpression(QStringLiteral("cannot insert menu")));
            MainWindowHarness harness({{"width", 1180}, {"height", 760}});
            QVERIFY2(harness.window != nullptr, qPrintable(harness.error));
            QTRY_VERIFY_WITH_TIMEOUT(harness.window->isExposed(), ssa::tests::windowExposeWaitMs());
            QVERIFY(harness.window->findChild<QQuickItem*>("openPreferencesMenuItem") != nullptr);
            harness.window->hide();
        }

        // Owner 2026-12-04 (P148 o8, o10): the table section of Preferencias acts on the search
        // tab on screen. Saving the user default keeps the column list as Preferencias shows it,
        // applied or not; on a search tab a restore changes that tab only, and the current search
        // and the saved options keep theirs. Owner 2026-12-08 (item 25): the calls for the table
        // section alone are gone, so this goes through the user default of every section (the
        // restore was the program default of the table section).
        void table_section_defaults_act_on_the_search_tab_on_screen() {
            MainWindowHarness harness({{"width", 1180}, {"height", 760}});
            QVERIFY2(harness.window != nullptr, qPrintable(harness.error));
            auto& viewModel = harness.viewModel;
            const auto& preferences = harness.preferences;
            QTRY_VERIFY_WITH_TIMEOUT(harness.window->isExposed(), ssa::tests::windowExposeWaitMs());
            auto* flow = qobject_cast<ssa::presentation::MainPreferenceFlowCoordinator*>(
                viewModel.preferenceFlow());
            QVERIFY(flow != nullptr);

            const auto applied = viewModel.browse()->visibleColumns();
            QVERIFY(applied.size() >= 2);
            auto draft = applied;
            draft.pop_back();
            QVERIFY(viewModel.tabs()->activeColumns()->setColumnVisibleByKey(
                QString::fromStdString(applied.back()), false));
            const int savedPageSize = viewModel.browse()->pageSize();
            QVERIFY(savedPageSize != 100);
            flow->saveAllAsUserDefault();
            QCOMPARE(flow->defaultsMessage(), QString("Padr\xC3\xA3o do usu\xC3\xA1rio salvo"));
            QCOMPARE(viewModel.browse()->visibleColumns(), applied);
            QTRY_VERIFY_WITH_TIMEOUT(preferences->snapshot().userDefaults.contains("table"), 1000);
            QCOMPARE(preferences->snapshot().userDefaults.at("table")->visibleColumns, draft);

            viewModel.browse()->setPageSize(100);
            QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().pageSize, 100, 2000);
            // A new tab copies the page on screen: wait for the 100-row page to be shown (the
            // macOS runner froze the 50-row page while the new one was still loading).
            QTRY_VERIFY_WITH_TIMEOUT(viewModel.browse()->publishedState().has_value() &&
                                         viewModel.browse()->publishedState()->pageSize == 100,
                                     5000);
            QTRY_VERIFY_WITH_TIMEOUT(viewModel.tabs()->canFreeze(), 5000);
            viewModel.tabs()->freeze();
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.tabs()->activeIndex(), 1, 5000);
            auto* frozen = viewModel.tabs()->activeBrowse();
            QVERIFY(frozen != viewModel.browse());
            QCOMPARE(frozen->pageSize(), 100);

            flow->restoreAllUserDefaults();
            QCOMPARE(flow->defaultsMessage(), QString("Padr\xC3\xA3o do usu\xC3\xA1rio carregado"));
            QCOMPARE(frozen->pageSize(), savedPageSize);
            QCOMPARE(viewModel.browse()->pageSize(), 100);
            QTest::qWait(700);
            QCOMPARE(preferences->snapshot().pageSize, 100);
        }

        // Review 2026-12-28: Preferencias opened on a search tab took the table of that tab for
        // the one of the current search: a save wrote it, and "Descartar" after a change of tab
        // put it on the current search.
        void preferences_of_a_search_tab_never_change_the_table_of_the_current_search() {
            MainWindowHarness harness({{"width", 1180}, {"height", 760}});
            QVERIFY2(harness.window != nullptr, qPrintable(harness.error));
            auto& viewModel = harness.viewModel;
            const auto& preferences = harness.preferences;
            QTRY_VERIFY_WITH_TIMEOUT(harness.window->isExposed(), ssa::tests::windowExposeWaitMs());
            auto* flow = qobject_cast<ssa::presentation::MainPreferenceFlowCoordinator*>(
                viewModel.preferenceFlow());
            QVERIFY(flow != nullptr);
            QTRY_VERIFY_WITH_TIMEOUT(viewModel.tabs()->canFreeze(), 5000);
            viewModel.tabs()->freeze();
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.tabs()->activeIndex(), 1, 5000);
            auto* frozen = viewModel.tabs()->activeBrowse();
            const int livePageSize = viewModel.browse()->pageSize();
            constexpr int kTabPageSize = 100;
            constexpr int kEditedPageSize = 200;
            QVERIFY(livePageSize != kTabPageSize && livePageSize != kEditedPageSize);
            frozen->setPageSize(kTabPageSize);

            flow->beginOptionsEdit();
            frozen->setPageSize(kEditedPageSize);
            flow->saveAllAsUserDefault();
            QTRY_VERIFY_WITH_TIMEOUT(preferences->snapshot().userDefaults.contains("table"), 1000);
            QCOMPARE(preferences->snapshot().pageSize, livePageSize);

            viewModel.tabs()->select(0);
            flow->discardOptionsEdit();
            QCOMPARE(viewModel.browse()->pageSize(), livePageSize);
            QCOMPARE(frozen->pageSize(), kTabPageSize);

            // A copy that ends with Preferencias open comes to the front: its table is edited.
            QTRY_VERIFY_WITH_TIMEOUT(viewModel.tabs()->canFreeze(), 5000);
            flow->beginOptionsEdit();
            viewModel.tabs()->freeze();
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.tabs()->activeIndex(), 2, 5000);
            auto* copied = viewModel.tabs()->activeBrowse();
            copied->setPageSize(kEditedPageSize);
            flow->discardOptionsEdit();
            QCOMPARE(copied->pageSize(), livePageSize);
            QCOMPARE(frozen->pageSize(), kTabPageSize);
            harness.window->hide();
        }

        // Owner 2026-12-03 (A12): with a search tab in front the actions that only read work and
        // open the SSA of that tab; importing, maintenance, the SAM refresh and every write of
        // the filters of the current search stay off, as before.
        void search_tab_turns_on_the_reading_actions_and_keeps_the_writes_off() {
            MainWindowHarness harness({{"width", 1180}, {"height", 760}});
            QVERIFY2(harness.window != nullptr, qPrintable(harness.error));
            auto& viewModel = harness.viewModel;
            const auto& commands = harness.commands;
            auto* window = harness.window;
            QTRY_VERIFY_WITH_TIMEOUT(window->isExposed(), ssa::tests::windowExposeWaitMs());
            QTRY_VERIFY_WITH_TIMEOUT(viewModel.tabs()->canFreeze(), 5000);
            viewModel.tabs()->freeze();
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.tabs()->activeIndex(), 1, 5000);
            auto* frozen = viewModel.tabs()->activeBrowse();
            QVERIFY(frozen != viewModel.browse());
            QTRY_COMPARE_WITH_TIMEOUT(frozen->tableModel()->rowCount(), 1, 5000);
            QTRY_VERIFY_WITH_TIMEOUT(!frozen->status()->loading(), 5000);
            frozen->selectRow(0);
            QTRY_COMPARE_WITH_TIMEOUT(frozen->details()->selectedSsaNumber(),
                                      QStringLiteral("202500001"), 5000);
            // Only the tab has a selection: an action reading the current search opens nothing.
            // The current search selects its first row when its page loads, the same SSA here,
            // so its selection is cleared to tell the two apart.
            viewModel.browse()->details()->clearRecord();
            QVERIFY(viewModel.browse()->details()->selectedSsaNumber().isEmpty());

            const auto menuOf = [window](const char* entryName) {
                auto* entry = window->findChild<QObject*>(entryName);
                return entry != nullptr ? qvariant_cast<QObject*>(entry->property("menu"))
                                        : nullptr;
            };
            const auto entryOf = [](QObject* menu, const QString& text) {
                for (int index = 0; menu != nullptr && index < menu->property("count").toInt();
                     ++index) {
                    QQuickItem* item = nullptr;
                    QMetaObject::invokeMethod(menu, "itemAt", Q_RETURN_ARG(QQuickItem*, item),
                                              Q_ARG(int, index));
                    if (item != nullptr && item->property("text").toString() == text) {
                        return static_cast<QObject*>(item);
                    }
                }
                return static_cast<QObject*>(nullptr);
            };
            auto* fileMenu = menuOf("exportResultsMenuItem");
            auto* samMenu = window->findChild<QObject*>("samMenu");
            auto* filtersMenu = menuOf("exportFiltersMenuItem");
            auto* importMenu = menuOf("openImportDataMenuItem");
            auto* maintenanceMenu = window->findChild<QObject*>("maintenanceMenu");
            QVERIFY(fileMenu != nullptr && samMenu != nullptr && filtersMenu != nullptr &&
                    importMenu != nullptr && maintenanceMenu != nullptr);
            const auto named = [window](const char* name) {
                return window->findChild<QObject*>(name);
            };
            // Owner 2026-12-07 (P153): with the SAM tabs the browser entries name the browser.
            const bool samTabs = viewModel.actions()->samPage()->available();
            const QString openSamText = samTabs ? QStringLiteral("Abrir SAM no navegador externo")
                                                : QStringLiteral("Abrir SAM");
            const QString openSsaText =
                samTabs ? QStringLiteral("Abrir SSA selecionada no navegador externo")
                        : QStringLiteral("Abrir SSA selecionada");

            QVERIFY(samMenu->property("enabled").toBool());
            for (auto* action : {named("mainPreferencesButton"), named("mainThemeButton"),
                                 named("openPreferencesMenuItem"), named("toggleDetailsMenuItem"),
                                 named("toggleFiltersMenuItem"),
                                 entryOf(fileMenu, QStringLiteral("Abrir pasta de entrada")),
                                 entryOf(fileMenu, QStringLiteral("Abrir pasta de processados")),
                                 entryOf(fileMenu, QStringLiteral("Abrir pasta de redundantes")),
                                 named("installationGuideMenuItem"), entryOf(samMenu, openSamText),
                                 entryOf(samMenu, openSsaText), named("exportResultsMenuItem"),
                                 entryOf(filtersMenu, QStringLiteral("Exportar lista"))}) {
                QVERIFY(action != nullptr);
                QVERIFY2(action->property("enabled").toBool(),
                         qPrintable(action->objectName() + action->property("text").toString()));
            }
            QVERIFY(!importMenu->property("enabled").toBool());
            // Owner 2026-12-17 (P189 b, f, h, i): the import entries live only in Importacao; the
            // SAM menu has no auto-refresh entry and its refresh entry says when refresh is off;
            // "Salvar preferencias" left the Filtros menu.
            const QString refreshNowText =
                viewModel.actions()->workflows()->samRefreshEnabled()
                    ? QStringLiteral("Atualizar agora")
                    : QStringLiteral("Atualizar agora (desligado em Prefer\u00EAncias > SAM)");
            for (auto* action :
                 {named("rescanIncrementalMenuItem"), named("rescanFullMenuItem"),
                  named("cleanOrphanDerivationsMenuItem"), named("compactDatabaseMenuItem"),
                  named("cancelAllMenuItem"), entryOf(samMenu, refreshNowText),
                  entryOf(samMenu, QStringLiteral("Configurar atualiza\u00E7\u00E3o")),
                  named("exportFiltersMenuItem"), named("importFiltersMenuItem"),
                  named("mainFiltersButton"), named("mainImportXlsxButton")}) {
                QVERIFY(action != nullptr);
                QVERIFY2(!action->property("enabled").toBool(),
                         qPrintable(action->objectName() + action->property("text").toString()));
            }

            // The browser entry of the SAM menu and the browser cell entry open the SSA selected
            // in the frozen tab in the system browser.
            const auto opened = commands->commands().size();
            QVERIFY(QMetaObject::invokeMethod(entryOf(samMenu, openSsaText), "triggered"));
            QTRY_COMPARE_WITH_TIMEOUT(commands->commands().size(), opened + 1, 5000);
            QCOMPARE(commands->commands().back().kind, ssa::ports::ExternalCommandKind::OpenSsa);
            QCOMPARE(commands->commands().back().parameters.at("ssa_number"),
                     std::string("202500001"));
            // One command at a time: the next waits for the first to finish.
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.actions()->commands()->running(), 5000);
            // 2026-12-04: a build with the SAM tabs opens "Abrir no SAM" in a tab of the program;
            // its browser entry reads the same selection.
            auto* openCell = window->findChild<QObject*>(viewModel.actions()->samPage()->available()
                                                             ? "openSamExternalAction"
                                                             : "openSamAction");
            QVERIFY(openCell != nullptr);
            QVERIFY(QMetaObject::invokeMethod(openCell, "triggered"));
            QTRY_COMPARE_WITH_TIMEOUT(commands->commands().size(), opened + 2, 5000);
            QCOMPARE(commands->commands().back().kind, ssa::ports::ExternalCommandKind::OpenSsa);
            QCOMPARE(commands->commands().back().parameters.at("ssa_number"),
                     std::string("202500001"));
            QCOMPARE(viewModel.tabs()->activeIndex(), 1);
            window->hide();
        }

        // The filters entry of Exibir is one choice for the window: changing the search tab
        // neither shows nor hides the filters.
        void switching_search_tabs_keeps_the_filters_choice() {
            MainWindowHarness harness({{"width", 1180}, {"height", 760}});
            QVERIFY2(harness.window != nullptr, qPrintable(harness.error));
            auto& viewModel = harness.viewModel;
            auto* window = harness.window;
            QTRY_VERIFY_WITH_TIMEOUT(window->isExposed(), ssa::tests::windowExposeWaitMs());
            QTRY_VERIFY_WITH_TIMEOUT(viewModel.tabs()->canFreeze(), 5000);
            viewModel.ui()->setFiltersVisible(false);
            viewModel.tabs()->freeze();
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.tabs()->activeIndex(), 1, 5000);
            QVERIFY(!viewModel.ui()->filtersVisible());

            auto* liveTab = visualItem(*window->contentItem(), "frozenTabButton_0");
            auto* frozenTab = visualItem(*window->contentItem(), "frozenTabButton_1");
            QVERIFY(liveTab != nullptr && frozenTab != nullptr);
            // As in freeze_switch_reset_and_close: click once the tab has loaded and drawn.
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.tabs()->activeBrowse()->status()->loading(), 5000);
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.tabs()->activeBrowse()->totalRows(), 1, 5000);
            QSignalSpy frames(window, &QQuickWindow::frameSwapped);
            window->requestUpdate();
            QTRY_VERIFY_WITH_TIMEOUT(!frames.isEmpty(), 5000);
            clickItem(*window, *liveTab);
            QTRY_COMPARE(viewModel.tabs()->activeIndex(), 0);
            QVERIFY(!viewModel.ui()->filtersVisible());
            clickItem(*window, *frozenTab);
            QTRY_COMPARE(viewModel.tabs()->activeIndex(), 1);
            QVERIFY(!viewModel.ui()->filtersVisible());

            viewModel.ui()->setFiltersVisible(true);
            clickItem(*window, *liveTab);
            QTRY_COMPARE(viewModel.tabs()->activeIndex(), 0);
            QVERIFY(viewModel.ui()->filtersVisible());
            window->hide();
        }

        // Review 2026-12-28: a search tab that opened while the columns window was open put its own
        // columns in that window, and the choice made for the tab before stayed staged.
        void a_new_search_tab_closes_the_columns_window_and_drops_its_choice() {
            MainWindowHarness harness({{"width", 1180}, {"height", 760}});
            QVERIFY2(harness.window != nullptr, qPrintable(harness.error));
            auto& viewModel = harness.viewModel;
            QTRY_VERIFY_WITH_TIMEOUT(harness.window->isExposed(), ssa::tests::windowExposeWaitMs());
            QTRY_VERIFY_WITH_TIMEOUT(viewModel.tabs()->canFreeze(), 5000);
            auto* columnsWindow = harness.window->findChild<QQuickWindow*>("columnSelectorPopup");
            QVERIFY(columnsWindow != nullptr);
            QVERIFY(QMetaObject::invokeMethod(columnsWindow, "open"));
            QTRY_VERIFY(columnsWindow->isVisible());

            auto* columns = viewModel.tabs()->activeColumns();
            const auto shownCount = [columns] {
                int shown = 0;
                for (int row = 0; row < columns->rowCount(); ++row) {
                    shown += columns->index(row, 0)
                                     .data(ssa::presentation::ColumnSettingsModel::VisibleRole)
                                     .toBool()
                                 ? 1
                                 : 0;
                }
                return shown;
            };
            const int shownBefore = shownCount();
            QVERIFY(shownBefore >= 2);
            QVERIFY(columns->setColumnVisibleByKey(
                QString::fromStdString(viewModel.browse()->visibleColumns().back()), false));
            QCOMPARE(shownCount(), shownBefore - 1);

            viewModel.tabs()->freeze();
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.tabs()->activeIndex(), 1, 5000);
            QTRY_VERIFY(!columnsWindow->isVisible());
            QCOMPARE(shownCount(), shownBefore);
            harness.window->hide();
        }

        // Owner rule 40: one option moves every letter. The menus and the texts with no size of
        // their own kept the size of the system (review 2026-12-28).
        void the_letter_option_moves_the_menus_too() {
            MainWindowHarness harness({{"width", 1180}, {"height", 760}});
            QVERIFY2(harness.window != nullptr, qPrintable(harness.error));
            QTRY_VERIFY_WITH_TIMEOUT(harness.window->isExposed(), ssa::tests::windowExposeWaitMs());
            auto* entry = harness.window->findChild<QQuickItem*>("freezeSearchMenuItem");
            QVERIFY(entry != nullptr);
            const auto letter = [entry] {
                return qvariant_cast<QFont>(entry->property("font")).pixelSize();
            };
            const auto windowLetter = [&harness] {
                return qvariant_cast<QFont>(harness.window->property("font")).pixelSize();
            };
            const int normal = windowLetter();
            QTRY_COMPARE(letter(), normal);
            harness.viewModel.ui()->setFontSize(QStringLiteral("largest"));
            QTRY_VERIFY(windowLetter() > normal);
            QTRY_COMPARE(letter(), windowLetter());
            harness.window->hide();
        }

        // Review 2026-12-28: an XLS waiting for the converter check asked its question after
        // another file had already been chosen.
        void a_later_file_choice_drops_the_xls_that_waits_for_the_converter() {
            MainWindowHarness harness({{"width", 1180}, {"height", 760}});
            QVERIFY2(harness.window != nullptr, qPrintable(harness.error));
            auto* dialogs = harness.window->findChild<QObject*>("fileWorkflowDialogs");
            QVERIFY(dialogs != nullptr);
            const auto choose = [dialogs](const QString& name) {
                const QVariant files = QVariant::fromValue(
                    QVariantList{QUrl::fromLocalFile(QDir::temp().filePath(name))});
                return QMetaObject::invokeMethod(dialogs, "requestDerivadasImport",
                                                 Q_ARG(QVariant, files));
            };
            QVERIFY(choose(QStringLiteral("relations.xls")));
            QCOMPARE(dialogs->property("pendingDerivadasFiles").toList().size(), 1);
            QVERIFY(choose(QStringLiteral("relations.csv")));
            QCOMPARE(dialogs->property("pendingDerivadasFiles").toList().size(), 0);
        }

        // Owner 2026-12-18: in the real main window a drag on the right edge of a header cell
        // resizes that column, also with the table scrolled to the end. Cause: the header cells
        // took their column from "column", which a HorizontalHeaderView over a list sets to 0 in
        // every cell, so the live preview widened the first column; and after a jump to the end the
        // last column ended past the exact content width, out of reach.
        void dragging_a_header_edge_resizes_the_column_data() {
            QTest::addColumn<bool>("scrolledToTheEnd");
            QTest::newRow("second column") << false;
            QTest::newRow("last column, table scrolled to the end") << true;
        }

        void dragging_a_header_edge_resizes_the_column() {
            QFETCH(bool, scrolledToTheEnd);
            constexpr int kDragStepPx = 15;
            constexpr int kDragSteps = 4;
            constexpr qreal kHandleInsetPx = 4.0;
            constexpr qreal kTolerancePx = 2.0;
            constexpr qreal kNoCellWidth = -1.0;
            auto& harness = headerWindow();
            QVERIFY2(harness.window != nullptr, qPrintable(harness.error));
            auto& viewModel = harness.viewModel;
            auto* window = harness.window;
            QTRY_VERIFY_WITH_TIMEOUT(window->isExposed(), ssa::tests::windowExposeWaitMs());
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.browse()->status()->loading(), 5000);
            // Not loading is also true before the load starts. The page that arrives makes every
            // header cell again, which ends a drag, so the drag starts with the page on screen.
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.browse()->totalRows(), 1, 5000);
            const auto& visible = viewModel.browse()->visibleColumns();
            QVERIFY(visible.size() > 2);
            auto* body = visualItem(*window->contentItem(), QStringLiteral("ssaTableBodyView"));
            QVERIFY(body != nullptr);
            if (scrolledToTheEnd) {
                QTRY_VERIFY_WITH_TIMEOUT(body->property("contentWidth").toReal() > body->width(),
                                         5000);
            }
            // The shared window may come scrolled from another slot (as tst_SsaTableHeader.qml).
            QVERIFY2(scrollTable(*body, scrolledToTheEnd), "the table did not reach the column");
            const auto key = scrolledToTheEnd ? visible.back() : visible.at(1);
            const auto cellWidth = [&window, &key] {
                const auto* loaded = loadedHeaderCell(*window, key);
                return loaded != nullptr ? loaded->width() : kNoCellWidth;
            };
            QQuickItem* cell = nullptr;
            QTRY_VERIFY2_WITH_TIMEOUT((cell = loadedHeaderCell(*window, key)) != nullptr,
                                      key.c_str(), 5000);
            QTRY_VERIFY_WITH_TIMEOUT(cellWidth() > 0, 5000);
            QSignalSpy frames(window, &QQuickWindow::frameSwapped);
            window->requestUpdate();
            QTRY_VERIFY_WITH_TIMEOUT(!frames.isEmpty(), 5000);
            // Asked for again: a wait can replace the header cells.
            QTRY_VERIFY2_WITH_TIMEOUT((cell = loadedHeaderCell(*window, key)) != nullptr,
                                      key.c_str(), 5000);
            const qreal startWidth = cell->width();
            const QPointF edge =
                cell->mapToScene(QPointF(cell->width() - kHandleInsetPx, cell->height() / 2));
            // The whole resize edge is on screen, inside the table.
            QVERIFY2(
                edge.x() < body->mapToScene(QPointF(body->width(), 0)).x(),
                qPrintable(QStringLiteral("resize edge at x %1 is past the table").arg(edge.x())));
            // The width a drag gives is kept between the narrowest and the widest column allowed.
            const int minWidth = viewModel.columns()->property("minColumnWidth").toInt();
            const int maxWidth = viewModel.columns()->property("maxColumnWidth").toInt();
            QVERIFY(minWidth > 0 && maxWidth > minWidth);
            const auto dragged = [&](const int steps) {
                return std::clamp(qRound(startWidth) + steps * kDragStepPx, minWidth, maxWidth);
            };
            QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, edge.toPoint());
            for (int step = 1; step <= kDragSteps; ++step) {
                QTest::mouseMove(window, (edge + QPointF(step * kDragStepPx, 0)).toPoint());
                QTRY_VERIFY2_WITH_TIMEOUT(qAbs(cellWidth() - dragged(step)) <= kTolerancePx,
                                          qPrintable(QStringLiteral("live width %1, expected %2")
                                                         .arg(cellWidth())
                                                         .arg(dragged(step))),
                                          1000);
            }
            QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier,
                                (edge + QPointF(kDragSteps * kDragStepPx, 0)).toPoint());
            const int expected = dragged(kDragSteps);
            QTRY_VERIFY2_WITH_TIMEOUT(
                viewModel.browse()->columnWidths().contains(key) &&
                    qAbs(viewModel.browse()->columnWidths().at(key) - expected) <= kTolerancePx,
                qPrintable(QStringLiteral("saved width %1, expected %2")
                               .arg(viewModel.browse()->columnWidths().contains(key)
                                        ? viewModel.browse()->columnWidths().at(key)
                                        : -1)
                               .arg(expected)),
                5000);
        }

        // 2026-12-18, same cause: a click on the title of a column other than the first sorts by
        // that column (it sorted by the first).
        void clicking_a_header_title_sorts_by_that_column() {
            auto& harness = headerWindow();
            QVERIFY2(harness.window != nullptr, qPrintable(harness.error));
            auto& viewModel = harness.viewModel;
            auto* window = harness.window;
            QTRY_VERIFY_WITH_TIMEOUT(window->isExposed(), ssa::tests::windowExposeWaitMs());
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.browse()->status()->loading(), 5000);
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.browse()->totalRows(), 1, 5000);
            const auto& visible = viewModel.browse()->visibleColumns();
            QVERIFY(visible.size() > 2);
            auto* body = visualItem(*window->contentItem(), QStringLiteral("ssaTableBodyView"));
            QVERIFY(body != nullptr);
            QVERIFY2(scrollTable(*body, false), "the table did not reach the column");
            const auto key = visible.at(2);
            QQuickItem* cell = nullptr;
            QTRY_VERIFY_WITH_TIMEOUT((cell = loadedHeaderCell(*window, key)) != nullptr, 5000);
            QSignalSpy frames(window, &QQuickWindow::frameSwapped);
            window->requestUpdate();
            QTRY_VERIFY_WITH_TIMEOUT(!frames.isEmpty(), 5000);
            // Asked for again after the wait, as in the drag above.
            QTRY_VERIFY_WITH_TIMEOUT((cell = loadedHeaderCell(*window, key)) != nullptr, 5000);
            clickItem(*window, *cell);
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.browse()->property("sortColumnKey").toString(),
                                      QString::fromStdString(key), 5000);
        }

        void cleanupTestCase() {
            headerWindow_.reset();
        }

      private:
        // The three header slots share one main window (measured in Debug: 16.2 and 16.6 s for
        // the three, 23.1 s with a window each); every slot scrolls the table to where it needs
        // it, so any one also runs alone.
        MainWindowHarness& headerWindow() {
            if (!headerWindow_) {
                headerWindow_ = std::make_unique<MainWindowHarness>(
                    QVariantMap{{"width", 1180}, {"height", 760}});
            }
            return *headerWindow_;
        }

        std::unique_ptr<MainWindowHarness> headerWindow_;
    };
} // namespace

QTEST_MAIN(FrozenSearchQmlTest)
#include "FrozenSearchQmlTest.moc"
