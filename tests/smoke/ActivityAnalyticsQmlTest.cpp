// QtTest smoke test of the simple bar chart QML: missing values and the accessible table.
#include "MeasuredWait.h"

#include <QAccessible>
#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QImage>
#include <QJSValue>
#include <QObject>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQmlError>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QStringList>
#include <QTest>
#include <QTimer>
#include <QtQml/qqml.h>

#include <array>
#include <memory>
#include <utility>

namespace {

    struct QmlTypeRegistration {
        const char* fileName;
        const char* typeName;
    };

    constexpr std::array<QmlTypeRegistration, 10> kAnalyticsTypes{{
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
    }};

    constexpr auto kSimpleBarHarness = R"QML(
        import QtQuick
        import SsaConsultaRapida

        SimpleBarChart {
            objectName: "simpleChart"
            width: 640
            height: 420
            title: "Executadas"
            tableVisible: true
            categories: ["SEE", ""]
            series: [{
                name: "SSAs",
                values: [5, null]
            }]

        }
    )QML";

    [[nodiscard]] QDir repositoryRoot() {
        QDir root = QFileInfo(QString::fromUtf8(__FILE__)).dir();
        if (!root.cdUp() || !root.cdUp()) {
            qFatal("test repository root could not be resolved");
        }
        return root;
    }

    [[nodiscard]] std::unique_ptr<QObject> loadQml(QQmlEngine& engine, const char* source,
                                                   QString& error) {
        QStringList diagnostics;
        const QMetaObject::Connection warningConnection =
            QObject::connect(&engine, &QQmlEngine::warnings, &engine,
                             [&diagnostics](const QList<QQmlError>& warnings) {
                                 for (const auto& warning : warnings) {
                                     diagnostics.push_back(warning.toString());
                                 }
                             });
        QQmlComponent component(&engine);
        component.setData(source, QUrl(QStringLiteral("inmemory:/ActivityAnalyticsHarness.qml")));
        if (component.isLoading()) {
            QEventLoop loop;
            QTimer timeout;
            timeout.setSingleShot(true);
            QObject::connect(&component, &QQmlComponent::statusChanged, &loop,
                             [&loop](QQmlComponent::Status status) {
                                 if (status != QQmlComponent::Loading) {
                                     loop.quit();
                                 }
                             });
            QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
            timeout.start(ssa::tests::qmlLoadWaitMs());
            loop.exec();
        }
        if (!component.isReady()) {
            error = component.isLoading() ? QStringLiteral("QML component load timed out")
                                          : component.errorString();
            QObject::disconnect(warningConnection);
            return nullptr;
        }
        auto object = std::unique_ptr<QObject>(component.create());
        if (!object) {
            for (const auto& componentError : component.errors()) {
                diagnostics.push_back(componentError.toString());
            }
            error = diagnostics.join(QLatin1Char('\n'));
        }
        QObject::disconnect(warningConnection);
        return object;
    }

    [[nodiscard]] QVariantList variantList(const QVariant& value) {
        if (value.metaType() == QMetaType::fromType<QJSValue>()) {
            return value.value<QJSValue>().toVariant().toList();
        }
        return value.toList();
    }

    [[nodiscard]] QAccessibleInterface* accessibleByName(QQuickItem& root, const QString& name) {
        auto* interface = QAccessible::queryAccessibleInterface(&root);
        if (interface != nullptr && interface->text(QAccessible::Name) == name) {
            return interface;
        }
        for (auto* child : root.childItems()) {
            if (auto* match = accessibleByName(*child, name)) {
                return match;
            }
        }
        return nullptr;
    }

    class ActivityAnalyticsQmlTest final : public QObject {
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
            QVERIFY(qmlRegisterType(QUrl::fromLocalFile(root.filePath(QStringLiteral(
                                        "app/desktop/qml/components/ExportBackgroundMenu.qml"))),
                                    "SsaConsultaRapida", 1, 0, "ExportBackgroundMenu") >= 0);
            // Owner 2026-12-17 (P189 g): ExportBackgroundMenu is an AppMenu.
            QVERIFY(qmlRegisterType(QUrl::fromLocalFile(root.filePath(
                                        QStringLiteral("app/desktop/qml/components/AppMenu.qml"))),
                                    "SsaConsultaRapida", 1, 0, "AppMenu") >= 0);
            // Owner 2026-12-07: the chart commands are icon buttons.
            QVERIFY(qmlRegisterType(QUrl::fromLocalFile(root.filePath(QStringLiteral(
                                        "app/desktop/qml/components/IconButton.qml"))),
                                    "SsaConsultaRapida", 1, 0, "IconButton") >= 0);
            QAccessible::setActive(true);
        }

        void cleanupTestCase() {
            QAccessible::setActive(false);
        }

        void simple_bars_preserve_missing_values_and_expose_accessible_table() {
            QQuickWindow window;
            window.setGeometry(0, 0, 640, 420);
            QQmlEngine engine;
            QString error;
            auto chart = loadQml(engine, kSimpleBarHarness, error);
            QVERIFY2(chart != nullptr, qPrintable(error));
            auto* chartItem = qobject_cast<QQuickItem*>(chart.get());
            QVERIFY(chartItem != nullptr);
            chartItem->setParentItem(window.contentItem());

            QSignalSpy frameSpy(&window, &QQuickWindow::frameSwapped);
            window.show();
            window.requestUpdate();
            QTRY_VERIFY_WITH_TIMEOUT(window.isExposed(), ssa::tests::windowExposeWaitMs());
            QTRY_VERIFY_WITH_TIMEOUT(!frameSpy.isEmpty(), 1000);
            const QImage image = window.grabWindow();
            QVERIFY(!image.isNull());

            QCOMPARE(chart->property("chartType").toString(), QStringLiteral("bar"));
            QCOMPARE(chart->property("hasData").toBool(), true);
            QCOMPARE(chart->property("axisMinimum").toDouble(), 0.0);
            QCOMPARE(chart->property("axisMaximum").toDouble(), 5.0);

            const QVariantList rows = variantList(chart->property("tableRows"));
            QCOMPARE(rows.size(), 2);
            const QVariantMap firstRow = rows.at(0).toMap();
            const QVariantMap secondRow = rows.at(1).toMap();
            QCOMPARE(firstRow.value(QStringLiteral("category")).toString(), QStringLiteral("SEE"));
            QCOMPARE(variantList(firstRow.value(QStringLiteral("values"))).at(0).toString(),
                     QStringLiteral("5"));
            QCOMPARE(secondRow.value(QStringLiteral("category")).toString(),
                     QStringLiteral("Nao atribuido"));
            QCOMPARE(variantList(secondRow.value(QStringLiteral("values"))).at(0).toString(),
                     QStringLiteral("Sem dado"));

            auto* table = accessibleByName(
                *chartItem, QStringLiteral("Tabela textual dos dados do gr\u00E1fico"));
            QVERIFY(table != nullptr);
            QCOMPARE(table->role(), QAccessible::Pane);
            QVERIFY(accessibleByName(*chartItem, QStringLiteral("SEE: 5")) != nullptr);
            QVERIFY(accessibleByName(*chartItem, QStringLiteral("Nao atribuido: Sem dado")) !=
                    nullptr);
        }

        void hidden_chart_table_skips_row_delegates_until_shown() {
            // P144: dashboard charts keep AnalyticsChartTable hidden by default; do not instantiate
            // table row delegates until tableVisible turns true.
            QQuickWindow window;
            window.setGeometry(0, 0, 640, 420);
            QQmlEngine engine;
            QString error;
            auto chart = loadQml(engine, kSimpleBarHarness, error);
            QVERIFY2(chart != nullptr, qPrintable(error));
            chart->setProperty("tableVisible", false);
            auto* chartItem = qobject_cast<QQuickItem*>(chart.get());
            QVERIFY(chartItem != nullptr);
            chartItem->setParentItem(window.contentItem());

            window.show();
            QTRY_VERIFY_WITH_TIMEOUT(window.isExposed(), ssa::tests::windowExposeWaitMs());
            auto* tableItem =
                chartItem->findChild<QQuickItem*>(QStringLiteral("analyticsChartTable"));
            QVERIFY(tableItem != nullptr);
            QTRY_VERIFY_WITH_TIMEOUT(!tableItem->isVisible(), 1000);
            QVERIFY(accessibleByName(*chartItem, QStringLiteral("SEE: 5")) == nullptr);

            chart->setProperty("tableVisible", true);
            QTRY_VERIFY_WITH_TIMEOUT(tableItem->isVisible(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(
                accessibleByName(*chartItem, QStringLiteral("SEE: 5")) != nullptr, 1000);
        }
    };

} // namespace

QTEST_MAIN(ActivityAnalyticsQmlTest)

#include "ActivityAnalyticsQmlTest.moc"
