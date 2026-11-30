// QtTest smoke tests of frozen search tabs and the cell menu in QML, and exit with a hidden report.
#include "DesktopSmokeObjectNames.h"
#include "PresentationSmokeFakes.h"

#include "ports/IFrozenSearchPort.h"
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
#include <QSignalSpy>
#include <QTest>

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

    // The real Main.qml over fake ports.
    struct MainWindowHarness {
        std::shared_ptr<FakeCommands> commands = std::make_shared<FakeCommands>();
        ssa::presentation::MainViewModel viewModel{
            std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>()),
            commands,
            std::make_shared<FakePreferences>(),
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
            QTRY_VERIFY_WITH_TIMEOUT(window->isExposed(), 5000);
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
            for (const auto* name :
                 {"mainImportXlsxButton", "mainPreferencesButton", "savePreferencesMenuItem"}) {
                auto* action = window->findChild<QObject*>(name);
                QVERIFY(action != nullptr);
                QVERIFY2(!action->property("enabled").toBool(), name);
            }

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
            auto* reset = window->findChild<QQuickItem*>("unfreezeSearchButton");
            QVERIFY(reset != nullptr);
            QCOMPARE(reset->property("text").toString(),
                     QStringLiteral("Fechar aba (voltar a pesquisa atual)"));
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
            QTRY_VERIFY_WITH_TIMEOUT(window->isExposed(), 5000);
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
            QCOMPARE(plus->property("text").toString(), QStringLiteral("+"));
            QCOMPARE(plus->isEnabled(), menu->property("enabled").toBool());
            QCOMPARE(plus->height(), import->height());
            QVERIFY(count->mapToScene({count->width(), 0}).x() < plus->mapToScene({0, 0}).x());
            QVERIFY(plus->mapToScene({plus->width(), 0}).x() < import->mapToScene({0, 0}).x());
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
            QTRY_VERIFY_WITH_TIMEOUT(window->isExposed(), 5000);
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
            QCOMPARE(equals->property("text").toString(), QString("Filtrar igual a 202500001"));
            QCOMPARE(different->property("text").toString(),
                     QString("Filtrar diferente de 202500001"));
            QVERIFY(different->isEnabled());
            QTRY_VERIFY_WITH_TIMEOUT(equals->isVisible() && equals->isEnabled(), 5000);
            clickItem(*window, *equals);
            QTRY_COMPARE_WITH_TIMEOUT(
                viewModel.browse()->displayedRequest().columnFilters,
                (std::map<std::string, std::string>{{"numero_ssa", "=202500001"}}), 5000);
            QTRY_VERIFY_WITH_TIMEOUT(!menu->property("visible").toBool(), 5000);

            // The label shortens a long value and shows "&"; the filter keeps the whole value.
            const QString longValue = QStringLiteral("BOMBA & MOTOR, CASA DE FORCA UNIDADE 01");
            table->setProperty("contextColumnKey", QStringLiteral("descricao_ssa"));
            table->setProperty("contextCellText", longValue);
            QCOMPARE(different->property("text").toString(),
                     QString("Filtrar diferente de BOMBA && MOTOR, CASA DE FORCA U..."));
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
            QTRY_VERIFY_WITH_TIMEOUT(window->isExposed(), 5000);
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
            QTRY_VERIFY_WITH_TIMEOUT(window->isExposed(), 5000);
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

        void closing_main_window_exits_even_with_a_hidden_import_report() {
            MainWindowHarness harness({{"width", 1180}, {"height", 760}});
            QVERIFY2(harness.window != nullptr, qPrintable(harness.error));
            QTRY_VERIFY_WITH_TIMEOUT(harness.window->isExposed(), 5000);
            QTRY_VERIFY_WITH_TIMEOUT(!harness.viewModel.browse()->status()->loading(), 5000);
            // P49: the import report refuses close (it only hides). Once shown it keeps a
            // platform window, so QCoreApplication::quit() asks it to close and is cancelled.
            auto* report = harness.window->findChild<QQuickWindow*>("workflowProgressDialog");
            QVERIFY(report != nullptr);
            report->show();
            QTRY_VERIFY_WITH_TIMEOUT(report->isExposed(), 5000);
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
            QTRY_VERIFY_WITH_TIMEOUT(harness.window->isExposed(), 5000);
            QTRY_VERIFY_WITH_TIMEOUT(!harness.viewModel.browse()->status()->loading(), 5000);
            auto* report = harness.window->findChild<QQuickWindow*>("workflowProgressDialog");
            QVERIFY(report != nullptr);
            report->show();
            QTRY_VERIFY_WITH_TIMEOUT(report->isExposed(), 5000);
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
    };
} // namespace

QTEST_MAIN(FrozenSearchQmlTest)
#include "FrozenSearchQmlTest.moc"
