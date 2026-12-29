// QtTest smoke tests of the theme gallery: shared controls fit and new themes render at two widths.
#include "MeasuredWait.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QFont>
#include <QGuiApplication>
#include <QImage>
#include <QJSValue>
#include <QList>
#include <QObject>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRect>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QStringList>
#include <QTest>
#include <QVariantMap>
#include <QtGlobal>
#include <QtQml/qqml.h>

#include <memory>
#include <utility>

namespace {

    QDir repositoryRoot() {
        QDir root = QFileInfo(QString::fromUtf8(__FILE__)).dir();
        if (!root.cdUp() || !root.cdUp()) {
            qFatal("test repository root could not be resolved");
        }
        return root;
    }

    QQuickItem* findVisualChild(QQuickItem& root, const QString& objectName) {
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

    QQuickItem* findFontBearingChild(QQuickItem& root) {
        for (auto* child : root.childItems()) {
            if (child->property("font").isValid()) {
                return child;
            }
            if (auto* found = findFontBearingChild(*child)) {
                return found;
            }
        }
        return nullptr;
    }

    class ThemeGallerySmokeTest final : public QObject {
        Q_OBJECT

      private slots:
        void initTestCase() {
            const QDir root = repositoryRoot();
            const QUrl themeUrl =
                QUrl::fromLocalFile(root.filePath(QStringLiteral("app/desktop/qml/Theme.qml")));
            QVERIFY(qmlRegisterSingletonType(themeUrl, "SsaConsultaRapida", 1, 0, "Theme") >= 0);
            const QDir components(root.filePath(QStringLiteral("app/desktop/qml/components")));
            QVERIFY(qmlRegisterType(QUrl::fromLocalFile(components.filePath("ActionButton.qml")),
                                    "SsaConsultaRapida", 1, 0, "ActionButton") >= 0);
            QVERIFY(qmlRegisterType(QUrl::fromLocalFile(components.filePath("AppTextField.qml")),
                                    "SsaConsultaRapida", 1, 0, "AppTextField") >= 0);
            QVERIFY(qmlRegisterType(QUrl::fromLocalFile(components.filePath("AppComboBox.qml")),
                                    "SsaConsultaRapida", 1, 0, "AppComboBox") >= 0);
            QVERIFY(qmlRegisterType(QUrl::fromLocalFile(components.filePath("AppSpinBox.qml")),
                                    "SsaConsultaRapida", 1, 0, "AppSpinBox") >= 0);
            QVERIFY(qmlRegisterType(QUrl::fromLocalFile(components.filePath("AppCheckBox.qml")),
                                    "SsaConsultaRapida", 1, 0, "AppCheckBox") >= 0);
            // The gallery pages also draw these; every tab bar takes its face from TabFace.
            for (const char* name : {"IconButton", "FilterTabButton", "FrozenSearchTabBar",
                                     "SummaryTag", "SamTabBar", "TabFace", "PopupWindowFollower"}) {
                const QString file = QString::fromLatin1(name) + QStringLiteral(".qml");
                QVERIFY(qmlRegisterType(QUrl::fromLocalFile(components.filePath(file)),
                                        "SsaConsultaRapida", 1, 0, name) >= 0);
            }
        }

        void shared_controls_use_pixel_sizes_and_fit_content() {
            QTest::failOnWarning("Both point size and pixel size set. Using pixel size.");
            static constexpr auto kHarness = R"QML(
import QtQuick
import QtQuick.Controls
import SsaConsultaRapida

ApplicationWindow {
    width: 420
    height: 340
    visible: true

    ActionButton {
        objectName: "typeScaleActionButton"
        x: 16
        y: 16
        width: 180
        text: "Agypq"
    }

    AppComboBox {
        objectName: "typeScaleComboBox"
        x: 16
        y: 76
        width: 180
        model: ["Agypq"]
        currentIndex: 0
    }

    AppSpinBox {
        objectName: "typeScaleSpinBox"
        x: 16
        y: 136
        width: 180
        from: 0
        to: 999
        modelValue: 888
    }

    AppTextField {
        objectName: "typeScaleTextField"
        x: 216
        y: 16
        width: 180
        height: Theme.controlHeight
        text: "Agypq"
    }

    AppCheckBox {
        objectName: "typeScaleCheckBox"
        x: 216
        y: 76
        width: 180
        height: Theme.controlHeight
        text: "Agypq"
        checked: true
    }

    ActionButton {
        objectName: "compactGraphButton"
        x: 16
        y: 196
        implicitWidth: 42
        implicitHeight: 19
        padding: 0
        font.pixelSize: Theme.fontSizeCaption
        text: "Grafo"
    }

    ActionButton {
        objectName: "compactEllipsisButton"
        x: 76
        y: 196
        implicitWidth: Theme.commandWidth
        implicitHeight: Theme.filterRowHeight
        padding: 0
        font.pixelSize: Theme.fontSizeBody
        text: "..."
    }

    ActionButton {
        objectName: "compactClearButton"
        x: 124
        y: 196
        implicitWidth: 28
        implicitHeight: Theme.filterRowHeight
        padding: 0
        font.bold: true
        font.pixelSize: Theme.fontSizeBody
        text: "X"
    }
}
)QML";

            QQmlEngine engine;
            QQmlComponent component(&engine);
            component.setData(kHarness, QUrl(QStringLiteral("inmemory:/TypeScaleHarness.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));

            std::unique_ptr<QObject> object(component.create());
            QVERIFY2(object != nullptr, qPrintable(component.errorString()));
            auto* window = qobject_cast<QQuickWindow*>(object.get());
            QVERIFY(window != nullptr);
            window->show();

            const auto usesPixelSize = [](const QObject& item) {
                const QFont font = qvariant_cast<QFont>(item.property("font"));
                return font.pixelSize() > 0 && font.pointSizeF() == -1.0;
            };
            const auto contentItem = [](QQuickItem& control) {
                if (auto* content = qvariant_cast<QQuickItem*>(control.property("contentItem"))) {
                    return content;
                }
                return findFontBearingChild(control);
            };
            const auto contentFits = [&contentItem](QQuickItem& control) {
                const auto* content = contentItem(control);
                if (content == nullptr) {
                    return false;
                }
                const auto availableWidth = control.property("availableWidth").toReal();
                const auto width = availableWidth > 0.0 ? availableWidth : control.width();
                const auto availableHeight = control.property("availableHeight").toReal();
                const auto height = availableHeight > 0.0 ? availableHeight : control.height();
                return width >= content->implicitWidth() && height >= content->implicitHeight();
            };

            auto* actionButton =
                window->findChild<QQuickItem*>(QStringLiteral("typeScaleActionButton"));
            auto* comboBox = window->findChild<QQuickItem*>(QStringLiteral("typeScaleComboBox"));
            auto* spinBox = window->findChild<QQuickItem*>(QStringLiteral("typeScaleSpinBox"));
            auto* textField = window->findChild<QQuickItem*>(QStringLiteral("typeScaleTextField"));
            auto* checkBox = window->findChild<QQuickItem*>(QStringLiteral("typeScaleCheckBox"));
            auto* graphButton =
                window->findChild<QQuickItem*>(QStringLiteral("compactGraphButton"));
            auto* ellipsisButton =
                window->findChild<QQuickItem*>(QStringLiteral("compactEllipsisButton"));
            auto* clearButton =
                window->findChild<QQuickItem*>(QStringLiteral("compactClearButton"));
            auto* comboPopup = window->findChild<QObject*>(QStringLiteral("appComboBoxPopup"));
            QVERIFY(actionButton != nullptr);
            QVERIFY(comboBox != nullptr);
            QVERIFY(spinBox != nullptr);
            QVERIFY(textField != nullptr);
            QVERIFY(checkBox != nullptr);
            QVERIFY(graphButton != nullptr);
            QVERIFY(ellipsisButton != nullptr);
            QVERIFY(clearButton != nullptr);
            QVERIFY(comboPopup != nullptr);
            QVERIFY(QMetaObject::invokeMethod(comboPopup, "open"));
            auto* popupContent = qvariant_cast<QQuickItem*>(comboPopup->property("contentItem"));
            QVERIFY(popupContent != nullptr);
            QTRY_VERIFY_WITH_TIMEOUT(
                findVisualChild(*popupContent, QStringLiteral("appComboBoxDelegate")) != nullptr,
                1000);
            auto* comboDelegate =
                findVisualChild(*popupContent, QStringLiteral("appComboBoxDelegate"));
            QVERIFY(comboDelegate != nullptr);
            QVERIFY(usesPixelSize(*actionButton));
            const auto* actionContent = contentItem(*actionButton);
            QVERIFY(actionContent != nullptr);
            QVERIFY(usesPixelSize(*actionContent));
            QVERIFY(contentFits(*actionButton));

            for (QQuickItem* control : {comboBox, spinBox, comboDelegate}) {
                QVERIFY(usesPixelSize(*control));
                const auto* content = contentItem(*control);
                QVERIFY(content != nullptr);
                QVERIFY(usesPixelSize(*content));
                QVERIFY(contentFits(*control));
            }

            for (QQuickItem* control : {textField, checkBox}) {
                QVERIFY(usesPixelSize(*control));
                const auto* content = contentItem(*control);
                QVERIFY2(
                    content != nullptr,
                    qPrintable(
                        QStringLiteral("missing content item: %1").arg(control->objectName())));
                QVERIFY(usesPixelSize(*content));
                QVERIFY2(
                    contentFits(*control),
                    qPrintable(QStringLiteral("content does not fit: %1 available=%2 implicit=%3")
                                   .arg(control->objectName())
                                   .arg(control->property("availableHeight").toReal())
                                   .arg(content->implicitHeight())));
            }

            for (QQuickItem* control : {graphButton, ellipsisButton, clearButton}) {
                QCOMPARE(control->property("leftPadding").toReal(), 0.0);
                QCOMPARE(control->property("rightPadding").toReal(), 0.0);
                QVERIFY(usesPixelSize(*control));
                QVERIFY2(contentFits(*control),
                         qPrintable(QStringLiteral("compact content does not fit: %1")
                                        .arg(control->objectName())));
            }
            window->hide();
        }

        void new_themes_render_at_normal_and_narrow_widths() {
            static const QStringList themes{
                QStringLiteral("ayu-light"),      QStringLiteral("ayu-mirage"),
                QStringLiteral("flexoki-dark"),   QStringLiteral("flexoki-light"),
                QStringLiteral("kanagawa"),       QStringLiteral("kanagawa-dragon"),
                QStringLiteral("rose-pine"),      QStringLiteral("rose-pine-moon"),
                QStringLiteral("rose-pine-dawn"), QStringLiteral("primer-dark"),
                QStringLiteral("primer-light"),   QStringLiteral("oxocarbon-light"),
            };
            const QDir root = repositoryRoot();
            QQmlEngine engine;
            QQmlComponent component(&engine, QUrl::fromLocalFile(root.filePath(
                                                 QStringLiteral("tests/smoke/ThemeLab.qml"))));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));

            std::unique_ptr<QObject> object(component.create());
            QVERIFY2(object != nullptr, qPrintable(component.errorString()));
            auto* window = qobject_cast<QQuickWindow*>(object.get());
            QVERIFY(window != nullptr);
            auto* content = window->findChild<QQuickItem*>(QStringLiteral("galleryContent"));
            QVERIFY(content != nullptr);

            const QString outputRoot = QDir(QCoreApplication::applicationDirPath())
                                           .filePath(QStringLiteral("theme-gallery"));
            QVERIFY(QDir().mkpath(outputRoot));
            for (const int width : {960, 720}) {
                window->setWidth(width);
                window->setHeight(720);
                window->show();
                for (const QString& theme : themes) {
                    QSignalSpy frameSpy(window, &QQuickWindow::frameSwapped);
                    QVERIFY(window->setProperty("selectedTheme", theme));
                    window->requestUpdate();
                    QTRY_COMPARE_WITH_TIMEOUT(window->property("renderedTheme").toString(), theme,
                                              1000);
                    QTRY_VERIFY_WITH_TIMEOUT(frameSpy.count() > 0, 1000);

                    QVERIFY(content->x() >= 0.0);
                    QVERIFY(content->y() >= 0.0);
                    QVERIFY(content->x() + content->width() <= window->width());
                    QVERIFY(content->y() + content->height() <= window->height());
                    const QImage image = window->grabWindow();
                    QVERIFY(!image.isNull());
                    QCOMPARE(image.size(), QSize(width, 720));
                    const QString directory = QDir(outputRoot).filePath(QString::number(width));
                    QVERIFY(QDir().mkpath(directory));
                    QVERIFY(image.save(QDir(directory).filePath(theme + QStringLiteral(".png"))));
                }
            }
            window->hide();
        }

        // Owner 2026-12-03: one icon button for the whole application. The gallery page shows it
        // under today's buttons, and this renders the page per theme for the owner to compare.
        void controls_gallery_draws_every_icon_button_in_the_theme_box() {
            QTest::failOnWarning(QRegularExpression(QStringLiteral("Cannot open|Binding loop")));
            QQmlEngine engine;
            std::unique_ptr<QObject> page;
            drawGalleryPage(engine, QStringLiteral("ControlsLab.qml"), QStringLiteral("controls"),
                            page);
            if (QTest::currentTestFailed()) {
                return;
            }
            auto* window = qobject_cast<QQuickWindow*>(page.get());
            auto* content = window->findChild<QQuickItem*>(QStringLiteral("galleryContent"));
            const auto* theme = engine.singletonInstance<QObject*>("SsaConsultaRapida", "Theme");

            int boxes = 0;
            for (const char* prefix : {"labIcon_", "labSmallIcon_"}) {
                const char* token = qstrcmp(prefix, "labIcon_") == 0 ? "iconBox" : "iconBoxSmall";
                for (const QString& symbol : window->property("symbols").toStringList()) {
                    const auto* button =
                        findVisualChild(*content, QString::fromLatin1(prefix) + symbol);
                    if (button == nullptr) {
                        continue; // the small row shows only some of the drawings
                    }
                    QCOMPARE(button->width(), theme->property(token).toReal());
                    QCOMPARE(button->height(), theme->property(token).toReal());
                    ++boxes;
                }
            }
            QCOMPARE(boxes, 17);
            window->hide();
        }

        // Owner 2026-12-03: the detail tabs, the SAM browser bar and the two filter panels as they
        // are today and as proposed, for him to compare before any of those screens changes.
        void areas_gallery_draws_every_proposed_icon_button_in_the_theme_box() {
            // "Cannot open" is a drawing the page names and the icons folder does not have.
            QTest::failOnWarning(QRegularExpression(QStringLiteral("Cannot open|Binding loop")));
            QQmlEngine engine;
            std::unique_ptr<QObject> page;
            drawGalleryPage(engine, QStringLiteral("AreasLab.qml"), QStringLiteral("areas"), page);
            if (QTest::currentTestFailed()) {
                return;
            }
            auto* window = qobject_cast<QQuickWindow*>(page.get());
            const auto* theme = engine.singletonInstance<QObject*>("SsaConsultaRapida", "Theme");

            int boxes = 0;
            QList<QQuickItem*> pending{window->contentItem()};
            while (!pending.isEmpty()) {
                const auto* item = pending.takeLast();
                pending.append(item->childItems());
                if (!item->property("symbol").isValid() || !item->property("small").isValid()) {
                    continue; // not an icon button
                }
                const char* token = item->property("small").toBool() ? "iconBoxSmall" : "iconBox";
                QCOMPARE(item->width(), theme->property(token).toReal());
                QCOMPARE(item->height(), theme->property(token).toReal());
                ++boxes;
            }
            // 7 in the browser bar, 2 in each of the 4 column filters and of the 6 advanced
            // filters.
            QCOMPARE(boxes, 27);
            window->hide();
        }

        // Owner 2026-12-03: other ways to split the main window than the table over details and
        // filters, drawn to scale for him to choose from. The numbers under each drawing come
        // from its panes, so the panes are checked: inside the work area, none over another.
        void layout_gallery_draws_today_and_five_options_with_their_table_rows() {
            // Whole 30 px rows under the 30 px header; today is the 392 px table of the capture.
            drawLayoutStudy(QStringLiteral("LayoutLab.qml"), QStringLiteral("layout"),
                            {{QStringLiteral("today"), 12},
                             {QStringLiteral("a"), 14},
                             {QStringLiteral("b"), 16},
                             {QStringLiteral("c"), 15},
                             {QStringLiteral("d"), 23},
                             {QStringLiteral("e"), 14}});
        }

        // Owner 2026-12-03, after the first page: splits that mix the details column with the
        // filter drawer, with the SAM browser of the program open, and splits that join details,
        // filters and indicators in one pane. Today's window with the SAM open is the reference.
        void layout_gallery_draws_the_mixed_splits_with_the_sam_browser() {
            drawLayoutStudy(QStringLiteral("LayoutMixLab.qml"), QStringLiteral("layout-mix"),
                            {{QStringLiteral("today"), 12},
                             {QStringLiteral("f"), 20},
                             {QStringLiteral("g"), 20},
                             {QStringLiteral("h"), 20},
                             {QStringLiteral("i"), 23},
                             {QStringLiteral("j"), 14}});
        }

      private:
        // Draws a page of the layout study and checks what its numbers stand on: the table rows
        // of each drawing, and its panes inside the work area with none over another.
        static void drawLayoutStudy(const QString& file, const QString& folder,
                                    const QList<std::pair<QString, int>>& expectedRows) {
            QTest::failOnWarning(QRegularExpression(QStringLiteral("Cannot open|Binding loop")));
            QQmlEngine engine;
            std::unique_ptr<QObject> page;
            drawGalleryPage(engine, file, folder, page);
            if (QTest::currentTestFailed()) {
                return;
            }
            auto* window = qobject_cast<QQuickWindow*>(page.get());

            for (const auto& [key, rows] : expectedRows) {
                const auto* scheme =
                    findVisualChild(*window->contentItem(), QStringLiteral("layoutScheme_") + key);
                QVERIFY2(scheme != nullptr, qPrintable(key));
                QCOMPARE(scheme->property("tableRows").toInt(), rows);
            }

            QVariant schemes = window->property("schemes");
            if (schemes.userType() == qMetaTypeId<QJSValue>()) {
                schemes = schemes.value<QJSValue>().toVariant();
            }
            QCOMPARE(schemes.toList().size(), expectedRows.size());
            const QRect work(QPoint{}, window->property("workArea").toRectF().size().toSize());
            QCOMPARE(work.size(), QSize(1564, 722));
            for (const QVariant& schemeEntry : schemes.toList()) {
                const QVariantMap scheme = schemeEntry.toMap();
                const QByteArray key = scheme.value(QStringLiteral("key")).toString().toLatin1();
                QList<QRect> placed;
                for (const QVariant& paneEntry : scheme.value(QStringLiteral("panes")).toList()) {
                    const QVariantMap pane = paneEntry.toMap();
                    const QRect rect(pane.value(QStringLiteral("x")).toInt(),
                                     pane.value(QStringLiteral("y")).toInt(),
                                     pane.value(QStringLiteral("w")).toInt(),
                                     pane.value(QStringLiteral("h")).toInt());
                    QVERIFY2(work.contains(rect), key.constData());
                    // The drawer opens over the table; every other pane has its own place.
                    if (pane.value(QStringLiteral("kind")).toString() == QStringLiteral("drawer")) {
                        continue;
                    }
                    for (const QRect& other : placed) {
                        QVERIFY2(!rect.intersects(other), key.constData());
                    }
                    placed.append(rect);
                }
                QVERIFY2(!placed.isEmpty(), key.constData());
            }
            window->hide();
        }

        // Loads a gallery page of tests/smoke, draws it in both themes and saves one image per
        // theme under theme-gallery/<folder>. The caller returns when QTest::currentTestFailed().
        static void drawGalleryPage(QQmlEngine& engine, const QString& file, const QString& folder,
                                    std::unique_ptr<QObject>& page) {
            const auto* theme = engine.singletonInstance<QObject*>("SsaConsultaRapida", "Theme");
            QVERIFY(theme != nullptr);
            // The application sets its family in main() and Windows gives it 9 pt; without both
            // the page of today's controls would be drawn in another family and size.
            QFont applicationFont(theme->property("fontFamily").toString());
            applicationFont.setPointSize(9);
            QGuiApplication::setFont(applicationFont);
            QQmlComponent component(&engine, QUrl::fromLocalFile(repositoryRoot().filePath(
                                                 QStringLiteral("tests/smoke/") + file)));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));

            page.reset(component.create());
            QVERIFY2(page != nullptr, qPrintable(component.errorString()));
            auto* window = qobject_cast<QQuickWindow*>(page.get());
            QVERIFY(window != nullptr);
            const auto* content = window->findChild<QQuickItem*>(QStringLiteral("galleryContent"));
            QVERIFY(content != nullptr);

            const QString output = QDir(QCoreApplication::applicationDirPath())
                                       .filePath(QStringLiteral("theme-gallery/") + folder);
            QVERIFY(QDir().mkpath(output));
            window->show();
            for (const QString& name : {QStringLiteral("paper"), QStringLiteral("ssa-dark")}) {
                QSignalSpy frameSpy(window, &QQuickWindow::frameSwapped);
                QVERIFY(window->setProperty("selectedTheme", name));
                window->requestUpdate();
                QTRY_COMPARE_WITH_TIMEOUT(window->property("renderedTheme").toString(), name, 1000);
                // ActionButton animates its color for 90 ms: the image is of the settled page.
                QTest::qWait(250);
                QTRY_VERIFY_WITH_TIMEOUT(frameSpy.count() > 0, 1000);
                // The page is one column: taller than the window means a cut section.
                QVERIFY(content->childItems().constFirst()->implicitHeight() <= content->height());
                const QImage image = window->grabWindow();
                QVERIFY(!image.isNull());
                QVERIFY(image.save(QDir(output).filePath(name + QStringLiteral(".png"))));
            }
        }
    };

} // namespace

QTEST_MAIN(ThemeGallerySmokeTest)

#include "ThemeGallerySmokeTest.moc"
