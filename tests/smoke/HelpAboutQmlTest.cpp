// QtTest smoke tests of the main window QML: help, theme, details pane and window, menus, settings.
#include "BuildInfo.h"
#include "HelpText.h"
#include "MeasuredWait.h"
#include "PresentationSmokeFakes.h"

#include "DesktopSmokeObjectNames.h"

#include "application/ActivityAnalyticsService.h"
#include "domain/ColumnCatalog.h"
#include "ports/IActivityAnalyticsPort.h"
#include "ports/ISamSavedFilesPort.h"
#include "ports/ISamSitePort.h"
#include "presentation/DetailsFieldsModel.h"
#include "presentation/MainViewModel.h"
#include "presentation/RecentLogModel.h"
#include "query/SsaQueryService.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFont>
#include <QGuiApplication>
#include <QJSValue>
#include <QObject>
#include <QPointer>
#include <QQmlAbstractUrlInterceptor>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlProperty>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRegularExpression>
// 2026-12-03 (owner A21): the column selector window stays in the work area of the screen.
#include <QScopeGuard>
#include <QScreen>
#include <QSignalSpy>
#include <QTest>
#include <QThread>
#include <QWindow>
#include <QtQml/qqml.h>
#include <QtQuickTest/quicktest.h>

#include <algorithm>
#include <atomic>
#include <memory>
#include <optional>
#include <stop_token>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

namespace {

    QDir repositoryRoot() {
        return {QStringLiteral(SSA_SOURCE_DIR)};
    }

    class SourceQmlUrlInterceptor final : public QQmlAbstractUrlInterceptor {
      public:
        QUrl intercept(const QUrl& url, DataType) override {
            const QString prefix = QStringLiteral("qrc:/qt/qml/SsaConsultaRapida/app/desktop/qml/");
            const QString value = url.toString();
            if (!value.startsWith(prefix)) {
                return url;
            }
            return QUrl::fromLocalFile(repositoryRoot().filePath(
                QStringLiteral("app/desktop/qml/") + value.sliced(prefix.size())));
        }
    };

    // Follows the visual tree, which also reaches Repeater delegates and popup contents.
    QQuickItem* findVisualChild(const QQuickItem& parent, const QString& objectName) {
        for (auto* child : parent.childItems()) {
            if (child->objectName() == objectName) {
                return child;
            }
            if (auto* match = findVisualChild(*child, objectName)) {
                return match;
            }
        }
        return nullptr;
    }

    // Stands in for SamArea.qml, which needs Qt WebEngine: it records the tabs asked for and
    // stays behind "Consulta" (no tab in front), so the layout does not change.
    constexpr const char* kRecordingSamAreaQml = R"QML(
                import QtQuick
                import QtQml.Models
                Item {
                    property int count: 0
                    property int currentIndex: -1
                    property var tabModel: ListModel {}
                    property int openCount: 0
                    property string lastOpened: ""
                    function openTab(url, request) {
                        lastOpened = url.toString();
                        openCount += 1;
                    }
                    function closeTab(index) {}
                }
            )QML";

    QWindow* waitForVisibleWindow(const QString& title) {
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() < 1000) {
            QCoreApplication::processEvents();
            for (auto* window : QGuiApplication::topLevelWindows()) {
                if (window->isVisible() && window->title() == title) {
                    return window;
                }
            }
            QTest::qWait(10);
        }
        return nullptr;
    }

    bool waitForDestruction(const QPointer<QWindow>& window) {
        QElapsedTimer timer;
        timer.start();
        while (timer.elapsed() < 1000 && window) {
            QCoreApplication::processEvents();
            QTest::qWait(10);
        }
        return window.isNull();
    }

    QString captureDialogScreenshot(QObject& dialog, const QString& fileName) {
        auto* window = qobject_cast<QQuickWindow*>(&dialog);
        if (window == nullptr) {
            return QStringLiteral(
                       "screenshot target is not a QQuickWindow: objectName='%1' title='%2'")
                .arg(dialog.objectName(), dialog.property("title").toString());
        }
        const auto outputPath = QDir(QCoreApplication::applicationDirPath()).filePath(fileName);
        QSignalSpy frameSpy(window, &QQuickWindow::frameSwapped);
        window->show();
        window->requestUpdate();
        if (frameSpy.isEmpty() && !frameSpy.wait(1000)) {
            window->hide();
            return QStringLiteral("frameSwapped timed out after 1000ms: outputPath='%1'")
                .arg(outputPath);
        }
        const auto image = window->grabWindow();
        window->hide();
        if (image.isNull()) {
            return QStringLiteral("grabWindow returned a null image: outputPath='%1'")
                .arg(outputPath);
        }
        if (!image.save(outputPath)) {
            return QStringLiteral("failed to save screenshot: outputPath='%1'").arg(outputPath);
        }
        return {};
    }

    // Saves a picture of a shown window in menus/ next to the test, for the owner's eye (P168 5).
    bool saveMenuPicture(QQuickWindow& window, const QString& name) {
        QDir folder(QCoreApplication::applicationDirPath());
        const auto image = window.grabWindow();
        return folder.mkpath(QStringLiteral("menus")) && !image.isNull() &&
               image.save(folder.filePath(QStringLiteral("menus/") + name));
    }

    // Opens a window of the menus through the main window, saves its picture and closes it;
    // empty when all went well, else what failed.
    QString openSaveAndClose(QObject& mainWindow, const char* openMethod, const QString& title,
                             const QString& file) {
        if (!QMetaObject::invokeMethod(&mainWindow, openMethod)) {
            return QStringLiteral("cannot call %1").arg(QLatin1StringView{openMethod});
        }
        auto* dialog = qobject_cast<QQuickWindow*>(waitForVisibleWindow(title));
        if (dialog == nullptr ||
            !QTest::qWaitFor([dialog] { return dialog->isExposed(); },
                             ssa::tests::windowExposeWaitMs()) ||
            !QQuickTest::qWaitForPolish(dialog)) {
            return QStringLiteral("window %1 did not show").arg(title);
        }
        if (!saveMenuPicture(*dialog, file)) {
            return QStringLiteral("picture of %1 not saved").arg(title);
        }
        const QPointer<QWindow> guard(dialog);
        dialog->close();
        if (!QTest::qWaitFor([&guard] { return guard.isNull() || !guard->isVisible(); }, 1000)) {
            return QStringLiteral("window %1 did not close").arg(title);
        }
        return {};
    }

    bool dialogCanOpenCloseAndReopen(QObject& mainWindow, const char* openMethod,
                                     const QString& title) {
        for (int attempt = 0; attempt < 2; ++attempt) {
            if (!QMetaObject::invokeMethod(&mainWindow, openMethod)) {
                return false;
            }
            auto* dialog = waitForVisibleWindow(title);
            if (!dialog) {
                return false;
            }
            QPointer<QWindow> guard(dialog);
            dialog->close();
            if (!waitForDestruction(guard)) {
                return false;
            }
        }
        return true;
    }

    class PassiveAnalyticsPort final : public ssa::ports::IActivityAnalyticsPort {
      public:
        ssa::domain::AnalyticsSeriesResult series(const ssa::domain::AnalyticsRequest&,
                                                  std::stop_token) const override {
            return {};
        }

        ssa::domain::AnalyticsDimensionValues dimensionValues(const ssa::domain::AnalyticsRequest&,
                                                              std::stop_token) const override {
            return {};
        }

        std::vector<ssa::domain::AnalyticsPoint> personAreas(const ssa::domain::AnalyticsRequest&,
                                                             std::stop_token) const override {
            return {};
        }

        std::vector<ssa::domain::AnalyticsMetricAvailability>
        availability(std::stop_token) const override {
            return {};
        }
    };

    // A SAM site that has a page for every number: with it and the saved files port the view
    // model reports the SAM tabs as available.
    class EverySsaSamSite final : public ssa::ports::ISamSitePort {
      public:
        [[nodiscard]] std::string homeUrl() const override {
            return "https://sam.example/SAM_SMA/";
        }
        [[nodiscard]] std::optional<std::string>
        ssaUrl(const std::string_view ssaNumber) const override {
            return "https://sam.example/SAM_SMA/SSAPublicView.aspx?SerialNumber=" +
                   std::string{ssaNumber};
        }
        [[nodiscard]] bool isSamPage(const std::string_view url) const override {
            return url.starts_with("https://sam.example/");
        }
        [[nodiscard]] bool canOpenFile(const std::string_view) const override {
            return false;
        }
        [[nodiscard]] std::string fileNameStem(const std::string_view title) const override {
            return std::string{title};
        }
    };

    class DiscardingSamSavedFiles final : public ssa::ports::ISamSavedFilesPort {
      public:
        void append(const ssa::ports::SamSavedFile&) override {}
    };

    // Main.qml from the source tree over a view model the test built. Members are destroyed in
    // reverse order: the window, then the engine, then the interceptor it uses.
    struct MainWindowHarness {
        SourceQmlUrlInterceptor interceptor;
        QQmlEngine engine;
        std::unique_ptr<QObject> mainWindow;
        QString error;

        explicit MainWindowHarness(ssa::presentation::MainViewModel& viewModel,
                                   QVariantMap initialProperties = {}) {
            engine.addUrlInterceptor(&interceptor);
            engine.addImportPath(QStringLiteral(SSA_BUILD_DIR));
            QQmlComponent component(&engine, QUrl::fromLocalFile(repositoryRoot().filePath(
                                                 QStringLiteral("app/desktop/qml/Main.qml"))));
            initialProperties.insert(QStringLiteral("mainViewModel"),
                                     QVariant::fromValue<QObject*>(&viewModel));
            mainWindow.reset(component.createWithInitialProperties(initialProperties));
            error = component.errorString();
        }

        // The main window shown and exposed, or null; an empty size keeps the Main.qml size.
        QQuickWindow* show(const QSize size = {}) const {
            auto* window = qobject_cast<QQuickWindow*>(mainWindow.get());
            if (window == nullptr) {
                return nullptr;
            }
            if (size.isValid()) {
                window->resize(size);
            }
            window->show();
            return QTest::qWaitFor([window] { return window->isExposed(); },
                                   ssa::tests::windowExposeWaitMs())
                       ? window
                       : nullptr;
        }
    };

    class HelpAboutQmlTest final : public QObject {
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
            const QUrl themeUrl = QUrl::fromLocalFile(
                repositoryRoot().filePath(QStringLiteral("app/desktop/qml/Theme.qml")));
            QVERIFY(qmlRegisterSingletonType(themeUrl, "SsaConsultaRapida", 1, 0, "Theme") >= 0);
        }

        void help_dialog_shows_the_help_text_given_to_the_main_window() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            ssa::presentation::MainViewModel viewModel(service, commands, preferences);
            const auto helpText = QStringLiteral("VISAO GERAL\n\nhelp text from the runtime");
            const MainWindowHarness harness(viewModel, {{QStringLiteral("helpText"), helpText}});
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            const auto& mainWindow = harness.mainWindow;

            QVERIFY(QMetaObject::invokeMethod(mainWindow.get(), "openHelpDialog"));
            auto* dialog =
                qobject_cast<QQuickWindow*>(waitForVisibleWindow(QStringLiteral("Ajuda")));
            QVERIFY(dialog != nullptr);
            auto* textArea = dialog->findChild<QQuickItem*>(QStringLiteral("helpTextArea"));
            QVERIFY(textArea != nullptr);
            QCOMPARE(textArea->property("text").toString(), helpText);
            QPointer<QWindow> guard(dialog);
            dialog->close();
            QVERIFY(waitForDestruction(guard));
        }

        // Owner 2026-12-14 15h13 ("prints em testes de QML") and P168 (5): the windows the menus
        // open, every Preferences tab and every menu of the bar open and are saved in menus/ next
        // to this test, for the owner's eye (fake data; Analises and the progress dialog have
        // their own pictures in other tests; the SAM page needs Qt WebEngine).
        void menu_windows_tabs_and_menus_open_and_are_saved() {
            // The letter main() sets, as in theme_window_opens_with_every_color_whole, so the
            // pictures look like the program; restored for the next tests.
            const auto restoreFont =
                qScopeGuard([font = QGuiApplication::font()] { QGuiApplication::setFont(font); });
            QFont applicationFont;
            applicationFont.setFamilies({QStringLiteral("Segoe UI"), QStringLiteral("DejaVu Sans"),
                                         QStringLiteral("Arial")});
            applicationFont.setPointSize(9);
            QGuiApplication::setFont(applicationFont);
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            ssa::presentation::MainViewModel viewModel(service, commands, preferences);
            // The texts the program gives Ajuda and Sobre
            // (DesktopApplicationRuntime::loadMainWindow).
            const MainWindowHarness harness(
                viewModel, {{QStringLiteral("helpText"), ssa::app::helpText()},
                            {QStringLiteral("buildCompiler"), ssa::app::buildCompilerDescription()},
                            {QStringLiteral("buildInformation"), ssa::app::buildInformation()}});
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            const auto& mainWindow = harness.mainWindow;
            auto* window = harness.show({1580, 940});
            QVERIFY(window != nullptr);

            QCOMPARE(openSaveAndClose(*mainWindow, "openHelpDialog", QStringLiteral("Ajuda"),
                                      QStringLiteral("ajuda.png")),
                     QString{});
            QCOMPARE(openSaveAndClose(*mainWindow, "openAboutDialog", QStringLiteral("Sobre"),
                                      QStringLiteral("sobre.png")),
                     QString{});
            QCOMPARE(openSaveAndClose(
                         *mainWindow, "openSamRefreshDialog",
                         QStringLiteral("Atualiza%1%2o SAM").arg(QChar{0xE7}).arg(QChar{0xE3}),
                         QStringLiteral("atualizacao-sam.png")),
                     QString{});

            auto* preferencesDialog =
                mainWindow->findChild<QQuickWindow*>(QStringLiteral("ssaSmokePreferencesDialog"));
            QVERIFY(preferencesDialog != nullptr);
            QVERIFY(QMetaObject::invokeMethod(preferencesDialog, "open"));
            QTRY_VERIFY_WITH_TIMEOUT(preferencesDialog->isExposed(),
                                     ssa::tests::windowExposeWaitMs());
            auto* tabs = findVisualChild(*preferencesDialog->contentItem(),
                                         QStringLiteral("preferencesTabs"));
            QVERIFY(tabs != nullptr);
            const int tabCount = tabs->property("count").toInt();
            QVERIFY(tabCount > 1);
            for (int index = 0; index < tabCount; ++index) {
                QVERIFY(tabs->setProperty("currentIndex", index));
                QTRY_COMPARE_WITH_TIMEOUT(tabs->property("currentIndex").toInt(), index, 1000);
                QVERIFY(QQuickTest::qWaitForPolish(preferencesDialog));
                QVERIFY(saveMenuPicture(*preferencesDialog,
                                        QStringLiteral("preferencias-%1.png").arg(index + 1)));
            }
            QVERIFY(QMetaObject::invokeMethod(preferencesDialog, "close"));
            QTRY_VERIFY_WITH_TIMEOUT(!preferencesDialog->isVisible(), 1000);

            // Every item of the menu bar that holds a menu, left to right (Arquivo ... Ajuda;
            // "Preferencias" opens the window above and holds no menu).
            std::vector<QQuickItem*> barItems;
            for (auto* item : window->findChildren<QQuickItem*>()) {
                if (item->isVisible() && item->inherits("QQuickMenuBarItem") &&
                    item->property("menu").value<QObject*>() != nullptr) {
                    barItems.push_back(item);
                }
            }
            std::ranges::sort(barItems, {}, [window](const QQuickItem* item) {
                return item->mapToItem(window->contentItem(), QPointF{}).x();
            });
            QVERIFY2(barItems.size() >= 8, qPrintable(QString::number(barItems.size())));
            for (auto* barItem : barItems) {
                const auto title = barItem->property("text").toString();
                auto* menu = barItem->property("menu").value<QObject*>();
                const auto center =
                    barItem->mapToItem(window->contentItem(),
                                       QPointF{barItem->width() / 2.0, barItem->height() / 2.0});
                QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, center.toPoint());
                QTRY_VERIFY2_WITH_TIMEOUT(menu->property("opened").toBool(), qPrintable(title),
                                          1000);
                QVERIFY(QQuickTest::qWaitForPolish(window));
                // ASCII file names: "Importacao", not the screen title with its accents.
                const auto fileName = title.normalized(QString::NormalizationForm_D)
                                          .toLower()
                                          .remove(QRegularExpression(QStringLiteral("[^a-z]")));
                QVERIFY2(saveMenuPicture(*window, QStringLiteral("menu-%1.png").arg(fileName)),
                         qPrintable(title));
                QVERIFY(QMetaObject::invokeMethod(menu, "close"));
                QTRY_VERIFY_WITH_TIMEOUT(!menu->property("visible").toBool(), 1000);
            }
        }

        void closing_column_editors_without_applying_discards_the_draft() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            ssa::presentation::MainViewModel viewModel(service, commands, preferences);
            const MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            const auto& mainWindow = harness.mainWindow;
            auto* window = harness.show({1180, 760});
            QVERIFY(window != nullptr);
            QTRY_VERIFY_WITH_TIMEOUT(viewModel.browse()->visibleColumns().size() > 1, 1000);
            const auto applied = viewModel.browse()->visibleColumns();
            const auto hiddenKey = QString::fromStdString(applied.at(1));
            auto* popup = window->findChild<QObject*>(QStringLiteral("columnSelectorPopup"));
            auto* preferencesDialog =
                mainWindow->findChild<QObject*>(QStringLiteral("ssaSmokePreferencesDialog"));
            QVERIFY(popup != nullptr);
            QVERIFY(preferencesDialog != nullptr);

            // gui-behavior.md: closing without applying discards the pending column edits.
            for (auto* editor : {popup, preferencesDialog}) {
                QVERIFY(QMetaObject::invokeMethod(editor, "open"));
                QTRY_VERIFY_WITH_TIMEOUT(editor->property("visible").toBool(), 1000);
                QVERIFY(viewModel.columns()->setColumnVisibleByKey(hiddenKey, false));
                QVERIFY(viewModel.columns()->visibleKeys() != applied);

                QVERIFY(QMetaObject::invokeMethod(editor, "close"));

                QTRY_VERIFY_WITH_TIMEOUT(!editor->property("visible").toBool(), 1000);
                QTRY_VERIFY_WITH_TIMEOUT(viewModel.columns()->visibleKeys() == applied, 1000);
                QCOMPARE(viewModel.browse()->visibleColumns(), applied);
            }
        }

        void theme_button_opens_theme_dialog_without_changing_theme() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            ssa::presentation::MainViewModel viewModel(service, commands, preferences);
            const MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            const auto& mainWindow = harness.mainWindow;
            auto* window = harness.show({1180, 760});
            QVERIFY(window != nullptr);
            auto* button = window->findChild<QQuickItem*>(QStringLiteral("mainThemeButton"));
            auto* dialog = mainWindow->findChild<QObject*>(QStringLiteral("ssaSmokeThemeDialog"));
            QVERIFY(button != nullptr);
            QVERIFY(dialog != nullptr);
            QTRY_VERIFY_WITH_TIMEOUT(button->isVisible() && button->width() > 0, 1000);
            const auto themeBefore = viewModel.ui()->theme();

            // gui-behavior.md: the theme button opens the theme dialog; one click never
            // switches or persists the theme.
            const auto center = button->mapToItem(
                window->contentItem(), QPointF{button->width() / 2.0, button->height() / 2.0});
            QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, center.toPoint());

            QTRY_VERIFY_WITH_TIMEOUT(dialog->property("visible").toBool(), 1000);
            QCOMPARE(viewModel.ui()->theme(), themeBefore);
            QVERIFY(QMetaObject::invokeMethod(dialog, "reject"));
            QTRY_VERIFY_WITH_TIMEOUT(!dialog->property("visible").toBool(), 1000);
            QCOMPARE(viewModel.ui()->theme(), themeBefore);
        }

        // Owner 2026-12-10 ("a tela de mudanca de tema esta menor do que o necessario"): opened
        // by its button in the main window, the theme window shows every color whole where the
        // screen has room. Its picture is saved for the owner's check (theme-window-opened.png
        // next to this test).
        void theme_window_opens_with_every_color_whole() {
            // The family main() sets and the 9 pt Windows gives it; restored for the next tests.
            const auto restoreFont =
                qScopeGuard([font = QGuiApplication::font()] { QGuiApplication::setFont(font); });
            QFont applicationFont;
            applicationFont.setFamilies({QStringLiteral("Segoe UI"), QStringLiteral("DejaVu Sans"),
                                         QStringLiteral("Arial")});
            applicationFont.setPointSize(9);
            QGuiApplication::setFont(applicationFont);
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            ssa::presentation::MainViewModel viewModel(service, commands, preferences);
            MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            auto* window = harness.show({1180, 760});
            QVERIFY(window != nullptr);
            const auto* theme =
                harness.engine.singletonInstance<QObject*>("SsaConsultaRapida", "Theme");
            auto* button = window->findChild<QQuickItem*>(QStringLiteral("mainThemeButton"));
            auto* dialog = qobject_cast<QQuickWindow*>(
                harness.mainWindow->findChild<QObject*>(QStringLiteral("ssaSmokeThemeDialog")));
            QVERIFY(theme != nullptr);
            QVERIFY(button != nullptr);
            QVERIFY(dialog != nullptr);
            QTRY_VERIFY_WITH_TIMEOUT(button->isVisible() && button->width() > 0, 1000);
            const auto center = button->mapToItem(
                window->contentItem(), QPointF{button->width() / 2.0, button->height() / 2.0});
            QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, center.toPoint());
            QTRY_VERIFY_WITH_TIMEOUT(dialog->isExposed(), ssa::tests::windowExposeWaitMs());

            // The column of the colors box: the title row and the grid of colors.
            const auto* grid = dialog->findChild<QQuickItem*>(QStringLiteral("themeColorsGrid"));
            QVERIFY(grid != nullptr);
            const auto* column = grid->parentItem();
            QTRY_VERIFY_WITH_TIMEOUT(column->width() > 0, 1000);
            const int edge = theme->property("windowEdgeMargin").toInt();
            const auto room =
                dialog->screen()->availableGeometry().size() - QSize{2 * edge, 2 * edge};
            const auto measured = QStringLiteral("window %1x%2, colors %3x%4 of %5x%6")
                                      .arg(dialog->width())
                                      .arg(dialog->height())
                                      .arg(column->width())
                                      .arg(column->height())
                                      .arg(column->implicitWidth())
                                      .arg(column->implicitHeight());
            QVERIFY2(dialog->width() >= room.width() || column->width() >= column->implicitWidth(),
                     qPrintable(measured));
            QVERIFY2(dialog->height() >= room.height() ||
                         column->height() >= column->implicitHeight(),
                     qPrintable(measured));
            const auto image = dialog->grabWindow();
            QVERIFY(!image.isNull());
            QVERIFY(image.save(QDir(QCoreApplication::applicationDirPath())
                                   .filePath(QStringLiteral("theme-window-opened.png"))));
            QVERIFY(QMetaObject::invokeMethod(dialog, "reject"));
            QTRY_VERIFY_WITH_TIMEOUT(!dialog->isVisible(), 1000);
        }

        void details_pane_width_follows_the_saved_width_and_the_split_handle() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            constexpr qreal handleWidth = 7;
            constexpr qreal filterMinimumWidth = 520;
            constexpr int dragDistance = 100;
            struct SavedWidthCase {
                int savedWidth;
                qreal widthAtMinimumWindow;
                qreal widthAtDefaultWindow;
            };
            // The default width keeps the layout as it was (560 at both sizes); a saved width
            // is applied, and the details never take more than half of the window.
            for (const auto& saved :
                 {SavedWidthCase{ssa::ports::kDefaultDetailsPanelWidth, 560, 560},
                  SavedWidthCase{700, 590, 700}}) {
                ssa::ports::UserPreferencesSnapshot snapshot;
                snapshot.detailsPanelWidth = saved.savedWidth;
                auto preferences =
                    std::make_shared<ssa::tests::presentation_smoke::FakePreferences>(snapshot);
                ssa::presentation::MainViewModel viewModel(service, commands, preferences);
                const MainWindowHarness harness(viewModel);
                QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
                auto* window = harness.show();
                QVERIFY(window != nullptr);
                auto* bottomPane = window->findChild<QQuickItem*>(QStringLiteral("mainBottomPane"));
                auto* detailsPane =
                    window->findChild<QQuickItem*>(QStringLiteral("mainDetailsPane"));
                QVERIFY(bottomPane != nullptr && detailsPane != nullptr);
                const auto resizeTo = [window](const QSize size) {
                    window->resize(size);
                    return QTest::qWaitFor(
                        [&] { return window->contentItem()->size() == QSizeF{size}; }, 1000);
                };

                for (const auto& [size, expectedWidth] :
                     {std::pair{QSize{1180, 760}, saved.widthAtMinimumWindow},
                      std::pair{QSize{1580, 940}, saved.widthAtDefaultWindow}}) {
                    QVERIFY(resizeTo(size));
                    QTRY_COMPARE_WITH_TIMEOUT(detailsPane->width(), expectedWidth, 1000);
                    const auto filterWidth =
                        bottomPane->width() - detailsPane->width() - handleWidth;
                    qInfo() << "details pane saved width" << saved.savedWidth << "window" << size
                            << "bottom pane" << bottomPane->width() << "details"
                            << detailsPane->width() << "filters" << filterWidth;
                    QVERIFY(filterWidth >= filterMinimumWidth);
                }

                // Dragging the handle between the details and the filters saves the new width,
                // and the width survives the next window resize.
                const auto draggedWidth = saved.widthAtDefaultWindow - dragDistance;
                const auto handleCenter =
                    detailsPane
                        ->mapToScene(QPointF{detailsPane->width() + handleWidth / 2,
                                             bottomPane->height() / 2})
                        .toPoint();
                const auto dropPoint = handleCenter - QPoint{dragDistance, 0};
                QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, handleCenter);
                QTest::mouseMove(window, handleCenter - QPoint{dragDistance / 2, 0});
                QTest::mouseMove(window, dropPoint);
                QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, dropPoint);
                QTRY_COMPARE_WITH_TIMEOUT(detailsPane->width(), draggedWidth, 1000);
                QTRY_COMPARE_WITH_TIMEOUT(viewModel.ui()->detailsPanelWidth(),
                                          static_cast<int>(draggedWidth), 1000);
                QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().detailsPanelWidth,
                                          static_cast<int>(draggedWidth), 1000);
                constexpr qreal halfOfMinimumWindow = 590;
                QVERIFY(resizeTo(QSize{1180, 760}));
                QTRY_COMPARE_WITH_TIMEOUT(detailsPane->width(),
                                          std::min(draggedWidth, halfOfMinimumWindow), 1000);
                QCOMPARE(viewModel.ui()->detailsPanelWidth(), static_cast<int>(draggedWidth));
                QVERIFY(resizeTo(QSize{1580, 940}));
                QTRY_COMPARE_WITH_TIMEOUT(detailsPane->width(), draggedWidth, 1000);
                qInfo() << "details pane after drag" << detailsPane->width() << "saved"
                        << preferences->snapshot().detailsPanelWidth;
            }
        }

        void details_pane_width_share_follows_the_window_and_the_width_has_a_tooltip() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            constexpr qreal handleWidth = 7;
            constexpr qreal filterMinimumWidth = 520;
            ssa::ports::UserPreferencesSnapshot snapshot;
            snapshot.detailsPanelWidthPercent = 40;
            auto preferences =
                std::make_shared<ssa::tests::presentation_smoke::FakePreferences>(snapshot);
            ssa::presentation::MainViewModel viewModel(service, commands, preferences);
            const MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            auto* window = harness.show();
            QVERIFY(window != nullptr);
            auto* bottomPane = window->findChild<QQuickItem*>(QStringLiteral("mainBottomPane"));
            auto* detailsPane = window->findChild<QQuickItem*>(QStringLiteral("mainDetailsPane"));
            QVERIFY(bottomPane != nullptr && detailsPane != nullptr);
            const auto resizeTo = [window](const QSize size) {
                window->resize(size);
                return QTest::qWaitFor(
                    [&] { return window->contentItem()->size() == QSizeF{size}; }, 1000);
            };

            // Owner item 15 (a): the saved share of the window, at any window width.
            for (const auto& [size, expectedWidth] :
                 {std::pair{QSize{1580, 940}, 632.0}, std::pair{QSize{1180, 760}, 472.0}}) {
                QVERIFY(resizeTo(size));
                QTRY_COMPARE_WITH_TIMEOUT(detailsPane->width(), expectedWidth, 1000);
                qInfo() << "details pane share 40% window" << size << "details"
                        << detailsPane->width();
                QVERIFY(bottomPane->width() - detailsPane->width() - handleWidth >=
                        filterMinimumWidth);
            }

            // A drag of the handle becomes the new share (378 px is 32% of 1180), saved and
            // followed when the window grows.
            const auto handleCenter =
                detailsPane
                    ->mapToScene(
                        QPointF{detailsPane->width() + handleWidth / 2, bottomPane->height() / 2})
                    .toPoint();
            const auto dropPoint = handleCenter - QPoint{100, 0};
            QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, handleCenter);
            QTest::mouseMove(window, handleCenter - QPoint{50, 0});
            QTest::mouseMove(window, dropPoint);
            QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, dropPoint);
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.ui()->detailsPanelWidthPercent(), 32, 1000);
            QTRY_COMPARE_WITH_TIMEOUT(detailsPane->width(), 378.0, 1000);
            QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().detailsPanelWidthPercent, 32, 1000);
            QVERIFY(resizeTo(QSize{1580, 940}));
            QTRY_COMPARE_WITH_TIMEOUT(detailsPane->width(), 506.0, 1000);

            // Item 15 (c): "Largura detalhes" in Preferences explains the width when hovered.
            auto* preferencesDialog =
                qobject_cast<QQuickWindow*>(harness.mainWindow->findChild<QObject*>(
                    QStringLiteral("ssaSmokePreferencesDialog")));
            QVERIFY(preferencesDialog != nullptr);
            QVERIFY(QMetaObject::invokeMethod(preferencesDialog, "open"));
            QTRY_VERIFY_WITH_TIMEOUT(preferencesDialog->isExposed(),
                                     ssa::tests::windowExposeWaitMs());
            auto* tabs =
                preferencesDialog->findChild<QQuickItem*>(QStringLiteral("preferencesTabs"));
            QVERIFY(tabs != nullptr);
            QVERIFY(tabs->setProperty("currentIndex", 1));
            auto* label =
                preferencesDialog->findChild<QQuickItem*>(QStringLiteral("detailsWidthLabel"));
            QVERIFY(label != nullptr);
            QTRY_VERIFY_WITH_TIMEOUT(label->isVisible(), 1000);
            const QQmlProperty toolTipText(label, QStringLiteral("ToolTip.text"),
                                           qmlContext(label));
            const QQmlProperty toolTipVisible(label, QStringLiteral("ToolTip.visible"),
                                              qmlContext(label));
            QVERIFY(toolTipText.isValid() && toolTipVisible.isValid());
            qInfo() << "details width tooltip:" << toolTipText.read().toString();
            QVERIFY(toolTipText.read().toString().contains(QStringLiteral("pixels")));
            // Shown on hover only (offscreen windows get no hover events, so not driven here).
            QVERIFY(!toolTipVisible.read().toBool());

            // "Acompanhar a janela" off: back to the fixed width the drag left (372 px). Owner
            // 2026-12-10 (P158 h, H3): "Largura dos detalhes" in "Fixa em px"; the share box
            // stays open.
            auto* follow =
                preferencesDialog->findChild<QQuickItem*>(QStringLiteral("detailsWidthModeCombo"));
            auto* percent = preferencesDialog->findChild<QQuickItem*>(
                QStringLiteral("detailsWidthPercentInput"));
            QVERIFY(follow != nullptr && percent != nullptr);
            QVERIFY(follow->property("currentIndex").toInt() == 1 && percent->isEnabled());
            QCOMPARE(percent->property("value").toInt(), 32);
            // Chosen as a click does: a test mouse click on this dialog did not toggle it.
            QVERIFY(QMetaObject::invokeMethod(follow, "activated", Q_ARG(int, 0)));
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.ui()->detailsWidthFollowsWindow(), 1000);
            QTRY_COMPARE_WITH_TIMEOUT(detailsPane->width(), 372.0, 1000);
            QVERIFY(percent->isEnabled());
            QVERIFY(QMetaObject::invokeMethod(preferencesDialog, "close"));
        }

        void details_window_graph_pane_grows_to_show_the_whole_diagram() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            ssa::presentation::MainViewModel viewModel(
                service, std::make_shared<ssa::tests::presentation_smoke::FakeCommands>(),
                std::make_shared<ssa::tests::presentation_smoke::FakePreferences>());
            const MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            auto* window = harness.show({1180, 760});
            QVERIFY(window != nullptr);
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.browse()->totalRows(), 1, 1000);
            QVERIFY(QMetaObject::invokeMethod(window, "openDetailsWindow"));
            auto* detailsWindow = qobject_cast<QQuickWindow*>(
                waitForVisibleWindow(QStringLiteral("Detalhes da SSA")));
            QVERIFY(detailsWindow != nullptr);
            const auto closeWindow =
                qScopeGuard([detailsWindow] { QMetaObject::invokeMethod(detailsWindow, "close"); });
            auto* windowDetails = qobject_cast<ssa::presentation::DetailsViewModel*>(
                detailsWindow->property("detailsViewModel").value<QObject*>());
            QVERIFY(windowDetails != nullptr);
            QTRY_VERIFY_WITH_TIMEOUT(!windowDetails->relationLoading(), 1000);
            auto* graphModel = windowDetails->graphModel();
            auto* pane =
                detailsWindow->findChild<QQuickItem*>(QStringLiteral("detailsWindowGraphPane"));
            auto* graph =
                detailsWindow->findChild<QQuickItem*>(QStringLiteral("detailsWindowGraph"));
            QVERIFY(pane != nullptr && graph != nullptr);
            // 2026-12-03 (owner A15-A17): "PNG" of the graph header is a square icon button.
            auto* pngButton =
                detailsWindow->findChild<QQuickItem*>(QStringLiteral("graphPngButton"));
            QVERIFY(pngButton != nullptr);
            QCOMPARE(pngButton->property("symbol").toString(), QStringLiteral("download"));
            QCOMPARE(pngButton->property("hint").toString(), QStringLiteral("Salvar PNG"));
            QCOMPARE(pngButton->width(), pngButton->height());
            const auto relations = [](const int childCount) {
                QVariantList list{QVariantMap{{QStringLiteral("ssa"), QStringLiteral("202600000")},
                                              {QStringLiteral("role"), QStringLiteral("parent")}}};
                for (int index = 1; index <= childCount; ++index) {
                    list.push_back(
                        QVariantMap{{QStringLiteral("ssa"), QString::number(202600001 + index)},
                                    {QStringLiteral("role"), QStringLiteral("child")}});
                }
                return list;
            };
            const auto splitHeight = [pane] { return pane->parentItem()->height(); };

            // A small diagram keeps the old 290 px pane.
            graphModel->buildFromRelations(QStringLiteral("202600001"), relations(1));
            QTRY_COMPARE_WITH_TIMEOUT(pane->height(), 290.0, 1000);
            QTRY_VERIFY_WITH_TIMEOUT(graph->height() >= graphModel->graphHeight(), 1000);

            // Owner item 12 (d): four children no longer need the scroll bar; the pane grows.
            graphModel->buildFromRelations(QStringLiteral("202600001"), relations(4));
            QTRY_VERIFY_WITH_TIMEOUT(graph->height() >= graphModel->graphHeight(), 1000);
            qInfo() << "graph pane" << pane->height() << "graph" << graph->height() << "of"
                    << graphModel->graphHeight() << graphModel->orientation() << "split"
                    << splitHeight();
            QVERIFY(pane->height() > 290);

            // A huge diagram takes the pane up to the 180 px minimum of the SSA information (under
            // the 7 px handle) and scrolls the rest.
            graphModel->buildFromRelations(QStringLiteral("202600001"), relations(40));
            QTRY_COMPARE_WITH_TIMEOUT(pane->height(), splitHeight() - 180 - 7, 1000);
            QVERIFY(graph->height() < graphModel->graphHeight());
            qInfo() << "graph pane with 40 children" << pane->height() << "split" << splitHeight();
        }

        // Owner 2026-12-17 (P183): the node menu shows its whole texts with the SSA number, and
        // the graph header opens the SSA of the window in the SAM (program and browser).
        void details_window_graph_opens_the_ssa_and_the_node_menu_is_not_cut() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            ssa::presentation::MainViewModel viewModel(
                service, std::make_shared<ssa::tests::presentation_smoke::FakeCommands>(),
                std::make_shared<ssa::tests::presentation_smoke::FakePreferences>());
            const MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            auto* window = harness.show({1180, 760});
            QVERIFY(window != nullptr);
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.browse()->totalRows(), 1, 1000);
            QVERIFY(QMetaObject::invokeMethod(window, "openDetailsWindow"));
            auto* detailsWindow = qobject_cast<QQuickWindow*>(
                waitForVisibleWindow(QStringLiteral("Detalhes da SSA")));
            QVERIFY(detailsWindow != nullptr);
            const auto closeWindow =
                qScopeGuard([detailsWindow] { QMetaObject::invokeMethod(detailsWindow, "close"); });
            auto* windowDetails = qobject_cast<ssa::presentation::DetailsViewModel*>(
                detailsWindow->property("detailsViewModel").value<QObject*>());
            QVERIFY(windowDetails != nullptr);
            QTRY_VERIFY_WITH_TIMEOUT(!windowDetails->relationLoading(), 1000);
            // The window opened without a row; show one SSA, as a double click does.
            windowDetails->setRecord(ssa::domain::SsaRecord{
                {{"numero_ssa", "202617866"}, {"situacao", "SPG"}, {"descricao_ssa", "Teste"}}});
            QTRY_COMPARE_WITH_TIMEOUT(windowDetails->selectedSsaNumber(),
                                      QStringLiteral("202617866"), 1000);
            const auto number = windowDetails->selectedSsaNumber();

            auto* openSam =
                detailsWindow->findChild<QQuickItem*>(QStringLiteral("graphOpenSamButton"));
            auto* openExternal =
                detailsWindow->findChild<QQuickItem*>(QStringLiteral("graphOpenExternalButton"));
            auto* pngButton =
                detailsWindow->findChild<QQuickItem*>(QStringLiteral("graphPngButton"));
            QVERIFY(openSam != nullptr && openExternal != nullptr && pngButton != nullptr);
            QCOMPARE(openSam->property("symbol").toString(), QStringLiteral("globe"));
            QCOMPARE(openExternal->property("symbol").toString(), QStringLiteral("external"));
            QCOMPARE(openExternal->width(), pngButton->width());
            QSignalSpy samRequests(detailsWindow, SIGNAL(openSsaRequested(QString)));
            QSignalSpy externalRequests(detailsWindow, SIGNAL(openSsaExternalRequested(QString)));
            // The node menu drops its browser item when the window opens without the internal
            // browser; the menu check below counts its items from this.
            const bool browserAtCreation =
                detailsWindow->property("internalBrowserAvailable").toBool();

            // With the internal browser both open, each in its place.
            QVERIFY(detailsWindow->setProperty("internalBrowserAvailable", true));
            QTRY_VERIFY_WITH_TIMEOUT(openSam->isVisible() && openSam->isEnabled(), 1000);
            QCOMPARE(openSam->property("hint").toString(),
                     QStringLiteral("Abrir SSA %1 no programa").arg(number));
            QCOMPARE(openExternal->property("hint").toString(),
                     QStringLiteral("Abrir SSA %1 no navegador externo").arg(number));
            QVERIFY(QMetaObject::invokeMethod(openSam, "clicked"));
            QVERIFY(QMetaObject::invokeMethod(openExternal, "clicked"));
            QCOMPARE(samRequests.count(), 1);
            QCOMPARE(samRequests.front().front().toString(), number);
            QCOMPARE(externalRequests.count(), 1);
            QCOMPARE(externalRequests.front().front().toString(), number);
            // Without it only the browser one shows, named as the node menu names it.
            QVERIFY(detailsWindow->setProperty("internalBrowserAvailable", false));
            QTRY_VERIFY_WITH_TIMEOUT(!openSam->isVisible(), 1000);
            QVERIFY(openExternal->isVisible());
            QCOMPARE(openExternal->property("hint").toString(),
                     QStringLiteral("Abrir SSA %1 no SAM").arg(number));

            // The node menu is as wide as its longest text with the SSA number in it. With the
            // internal browser on, its first item carries the longer "no programa" text.
            QVERIFY(detailsWindow->setProperty("internalBrowserAvailable", true));
            auto* nodeMenu =
                detailsWindow->findChild<QObject*>(QStringLiteral("detailsGraphNodeMenu"));
            QVERIFY(nodeMenu != nullptr);
            QCOMPARE(nodeMenu->property("count").toInt(), browserAtCreation ? 2 : 1);
            QVERIFY(nodeMenu->setProperty("ssaNumber", QStringLiteral("202617866")));
            QVERIFY(QMetaObject::invokeMethod(nodeMenu, "open"));
            QTRY_VERIFY_WITH_TIMEOUT(nodeMenu->property("opened").toBool(), 1000);
            const auto menuWidth = nodeMenu->property("width").toReal();
            const auto padding = nodeMenu->property("leftPadding").toReal() +
                                 nodeMenu->property("rightPadding").toReal();
            const int count = nodeMenu->property("count").toInt();
            for (int index = 0; index < count; ++index) {
                QQuickItem* item = nullptr;
                QVERIFY(QMetaObject::invokeMethod(
                    nodeMenu, "itemAt", Q_RETURN_ARG(QQuickItem*, item), Q_ARG(int, index)));
                QVERIFY(item != nullptr);
                QVERIFY2(menuWidth >= item->implicitWidth() + padding,
                         qPrintable(item->property("text").toString() + " " +
                                    QString::number(item->implicitWidth()) + " > " +
                                    QString::number(menuWidth)));
            }
            QVERIFY(QMetaObject::invokeMethod(nodeMenu, "close"));
        }

        void database_switch_menus_wait_for_a_running_workflow() {
            // A rescan that runs until the test releases it.
            class HeldRescanPort final : public ssa::ports::IImportWorkflowPort {
              public:
                ssa::ports::WorkflowResult
                importExternalFiles(const ssa::ports::ImportExternalFilesRequest&,
                                    std::stop_token = {}) override {
                    return {ssa::ports::WorkflowStatus::Succeeded, "import staged"};
                }
                ssa::ports::WorkflowResult rescan(const ssa::ports::RescanRequest&,
                                                  std::stop_token = {}) override {
                    while (!released.load()) {
                        QThread::msleep(1);
                    }
                    return {ssa::ports::WorkflowStatus::NoChanges, "rescan unchanged"};
                }
                std::atomic_bool released{false};
            };
            auto port = std::make_shared<HeldRescanPort>();
            struct ReleaseOnExit final {
                std::atomic_bool& flag;
                ~ReleaseOnExit() {
                    flag = true;
                }
            } releaseOnExit{port->released};
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(port);
            ssa::presentation::MainViewModel viewModel(service, commands, preferences, nullptr,
                                                       workflows);
            const MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            const auto& mainWindow = harness.mainWindow;
            auto* openDatabase =
                mainWindow->findChild<QObject*>(QStringLiteral("openDatabaseMenuItem"));
            auto* configureData =
                mainWindow->findChild<QObject*>(QStringLiteral("configureDataMenuItem"));
            QVERIFY(openDatabase != nullptr);
            QVERIFY(configureData != nullptr);
            QVERIFY(openDatabase->property("enabled").toBool());
            QVERIFY(configureData->property("enabled").toBool());

            // Switching databases relaunches the app, and closing cancels the running rescan.
            viewModel.actions()->workflows()->rescanIncremental();
            QTRY_VERIFY_WITH_TIMEOUT(viewModel.actions()->workflows()->running(), 1000);
            const bool openEnabledWhileRunning = openDatabase->property("enabled").toBool();
            const bool configureEnabledWhileRunning = configureData->property("enabled").toBool();
            port->released = true;
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.actions()->workflows()->running(), 2000);

            QVERIFY(!openEnabledWhileRunning);
            QVERIFY(!configureEnabledWhileRunning);
            QTRY_VERIFY_WITH_TIMEOUT(openDatabase->property("enabled").toBool(), 1000);
            QVERIFY(configureData->property("enabled").toBool());
        }

        void log_history_action_lives_in_the_maintenance_menu_not_in_help() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            ssa::presentation::MainViewModel viewModel(service, commands, preferences);
            const MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            const auto& mainWindow = harness.mainWindow;
            auto* logHistory =
                mainWindow->findChild<QQuickItem*>(QStringLiteral("openLogHistoryMenuItem"));
            auto* maintenanceMenu =
                mainWindow->findChild<QObject*>(QStringLiteral("maintenanceMenu"));
            auto* helpMenu = mainWindow->findChild<QObject*>(QStringLiteral("helpMenu"));
            QVERIFY(logHistory != nullptr);
            QVERIFY(maintenanceMenu != nullptr);
            QVERIFY(helpMenu != nullptr);
            QCOMPARE(logHistory->property("text").toString(),
                     QStringLiteral("Hist\u00F3rico de logs e erros"));

            const auto menuHolds = [](QObject& menu, const QQuickItem& wanted) {
                for (int index = 0; index < menu.property("count").toInt(); ++index) {
                    QQuickItem* item = nullptr;
                    QMetaObject::invokeMethod(&menu, "itemAt", Q_RETURN_ARG(QQuickItem*, item),
                                              Q_ARG(int, index));
                    if (item == &wanted) {
                        return true;
                    }
                }
                return false;
            };
            QCOMPARE(maintenanceMenu->property("title").toString(),
                     QStringLiteral("Manuten\u00E7\u00E3o"));
            QCOMPARE(helpMenu->property("title").toString(), QStringLiteral("Ajuda"));
            QVERIFY(menuHolds(*maintenanceMenu, *logHistory));
            QVERIFY(!menuHolds(*helpMenu, *logHistory));
        }

        void details_window_opens_with_timeline_and_transition_tabs() {
            class TimelinePort final : public ssa::ports::ISsaTimelinePort {
              public:
                [[nodiscard]] ssa::ports::SsaTimelineData timeline(const std::string&,
                                                                   std::stop_token) const override {
                    return {{{"2026-07-27 09:00:00", "SPG"},
                             {"2026-07-29 09:40:00", "SEE"},
                             {"2026-07-29 10:05:00", "STE"}},
                            {}};
                }
            };
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            ssa::presentation::MainViewModel viewModel(
                service, std::make_shared<ssa::tests::presentation_smoke::FakeCommands>(),
                std::make_shared<ssa::tests::presentation_smoke::FakePreferences>(), nullptr,
                nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, {}, true, nullptr,
                std::make_shared<TimelinePort>());
            const MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            auto* window = harness.show({1180, 760});
            QVERIFY(window != nullptr);
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.browse()->totalRows(), 1, 1000);

            // Owner 2026-11-12 (item 10): the window opens with Detalhes, Linha do tempo and
            // Transicoes tabs; the window has a timeline of its own, not the panel one.
            QVERIFY(QMetaObject::invokeMethod(window, "openDetailsWindow"));
            auto* detailsWindow = qobject_cast<QQuickWindow*>(
                waitForVisibleWindow(QStringLiteral("Detalhes da SSA")));
            QVERIFY(detailsWindow != nullptr);
            const auto closeWindow =
                qScopeGuard([detailsWindow] { QMetaObject::invokeMethod(detailsWindow, "close"); });
            auto* timeline = qobject_cast<ssa::presentation::SsaTimelineViewModel*>(
                detailsWindow->property("timelineViewModel").value<QObject*>());
            QVERIFY(timeline != nullptr);
            QVERIFY(timeline != viewModel.timeline());
            auto* windowDetails = qobject_cast<ssa::presentation::DetailsViewModel*>(
                detailsWindow->property("detailsViewModel").value<QObject*>());
            QVERIFY(windowDetails != nullptr);
            windowDetails->setRecord(
                ssa::domain::SsaRecord{{{"numero_ssa", "202600001"}, {"situacao", "STE"}}});
            auto* tabs = detailsWindow->findChild<QQuickItem*>(QStringLiteral("detailsWindowTabs"));
            QVERIFY(tabs != nullptr);
            QVERIFY(tabs->isVisible());
            QCOMPARE(tabs->property("count").toInt(), 3);
            // Owner 2026-12-03 (AreasLab section 6): browser-style tabs, as the search tabs.
            QCOMPARE(tabs->property("titles").value<QJSValue>().toVariant().toStringList(),
                     QStringList({QStringLiteral("Campos"), QStringLiteral("Linha do tempo"),
                                  QStringLiteral("Transi\u00E7\u00F5es")}));
            QVERIFY(findVisualChild(*tabs, QStringLiteral("detailsWindowTimelineTab")) != nullptr);
            QVERIFY(findVisualChild(*tabs, QStringLiteral("detailsWindowTransitionsTab")) !=
                    nullptr);
            QCOMPARE(tabs->property("currentIndex").toInt(), 0);
            // Owner 2026-12-15 (questionnaire item 2, "8 px nos dois"): the field names start
            // Theme.gap from the border of the information pane, as in the details panel.
            auto* infoPane =
                detailsWindow->findChild<QQuickItem*>(QStringLiteral("detailsWindowInfoPane"));
            QVERIFY(infoPane != nullptr);
            const int gap = qmlEngine(infoPane)
                                ->singletonInstance<QObject*>("SsaConsultaRapida", "Theme")
                                ->property("gap")
                                .toInt();
            const auto fieldLabels = [infoPane] {
                QList<QQuickItem*> found;
                QList<QQuickItem*> pending{infoPane};
                while (!pending.isEmpty()) {
                    auto* item = pending.takeFirst();
                    if (item->objectName() == QStringLiteral("detailsWindowFieldLabel") &&
                        item->isVisible()) {
                        found.append(item);
                    }
                    pending.append(item->childItems());
                }
                return found;
            };
            QTRY_COMPARE_WITH_TIMEOUT(fieldLabels().size(), 2, 1000);
            for (const auto* label : fieldLabels()) {
                QCOMPARE(label->mapToItem(infoPane, QPointF{0, 0}).x(), qreal(gap));
            }
            // Second review: the tabs belong to the SSA information, under the derivadas
            // diagram (its pane is at least 210 px tall), not above it.
            QVERIFY(tabs->mapToScene(QPointF{0, 0}).y() >= 210);
            QVERIFY(timeline->ssaNumber().isEmpty());

            // The Transicoes tab loads the window timeline and draws one row per change.
            QVERIFY(tabs->setProperty("currentIndex", 2));
            QTRY_COMPARE_WITH_TIMEOUT(timeline->transitions().size(), 2, 3000);
            QCOMPARE(timeline->entries().value(0).toMap().value("title").toString(),
                     QStringLiteral("Situa\u00E7\u00E3o STE"));
            const auto transitionRows = [detailsWindow] {
                int count = 0;
                QList<QQuickItem*> pending{detailsWindow->contentItem()};
                while (!pending.isEmpty()) {
                    auto* item = pending.takeFirst();
                    if (item->objectName() == QStringLiteral("transitionRow") &&
                        item->isVisible()) {
                        ++count;
                    }
                    pending.append(item->childItems());
                }
                return count;
            };
            QTRY_COMPARE_WITH_TIMEOUT(transitionRows(), 2, 1000);
            QCOMPARE(timeline->ssaNumber(), QStringLiteral("202600001"));
        }

        void details_panel_shows_the_transitions_of_the_selected_ssa_in_a_tab() {
            class TimelinePort final : public ssa::ports::ISsaTimelinePort {
              public:
                [[nodiscard]] ssa::ports::SsaTimelineData timeline(const std::string&,
                                                                   std::stop_token) const override {
                    return {{{"2026-07-27 09:00:00", "SPG"},
                             {"2026-07-29 09:40:00", "SEE"},
                             {"2026-07-29 10:05:00", "STE"}},
                            {}};
                }
            };
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            ssa::presentation::MainViewModel viewModel(
                service, std::make_shared<ssa::tests::presentation_smoke::FakeCommands>(),
                std::make_shared<ssa::tests::presentation_smoke::FakePreferences>(), nullptr,
                nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, {}, true, nullptr,
                std::make_shared<TimelinePort>());
            const MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            auto* window = harness.show({1180, 760});
            QVERIFY(window != nullptr);
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.browse()->totalRows(), 1, 1000);
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.browse()->details()->selectedSsaNumber().isEmpty(),
                                     1000);
            auto* detailsPane = window->findChild<QQuickItem*>(QStringLiteral("mainDetailsPane"));
            QVERIFY(detailsPane != nullptr);
            auto* tabs = findVisualChild(*detailsPane, QStringLiteral("detailsTabs"));
            QVERIFY(tabs != nullptr);
            QVERIFY(tabs->isVisible());

            // Owner item 10 (a): the panel has the Transicoes tab of the details window, with
            // the panel timeline (loaded only when one of its tabs is shown).
            QCOMPARE(tabs->property("count").toInt(), 3);
            QVERIFY(viewModel.timeline()->ssaNumber().isEmpty());
            QVERIFY(tabs->setProperty("currentIndex", 2));
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.timeline()->transitions().size(), 2, 3000);
            QCOMPARE(viewModel.timeline()->ssaNumber(),
                     viewModel.browse()->details()->selectedSsaNumber());
            auto* transitions =
                findVisualChild(*detailsPane, QStringLiteral("detailsTransitionsLoader"));
            auto* timeline = findVisualChild(*detailsPane, QStringLiteral("detailsTimelineLoader"));
            QVERIFY(transitions != nullptr && timeline != nullptr);
            QVERIFY(transitions->isVisible());
            QVERIFY(!timeline->isVisible());
            const auto visibleRows = [transitions] {
                int count = 0;
                QList<QQuickItem*> pending{transitions};
                while (!pending.isEmpty()) {
                    auto* item = pending.takeFirst();
                    if (item->objectName() == QStringLiteral("transitionRow") &&
                        item->isVisible()) {
                        ++count;
                    }
                    pending.append(item->childItems());
                }
                return count;
            };
            QTRY_COMPARE_WITH_TIMEOUT(visibleRows(), 2, 1000);

            // Back on the fields, the transitions are hidden again.
            QVERIFY(tabs->setProperty("currentIndex", 0));
            QTRY_VERIFY_WITH_TIMEOUT(!transitions->isVisible(), 1000);
        }

        void saved_details_field_order_reaches_the_panel_the_window_and_the_settings() {
            using ssa::presentation::DetailsFieldsModel;
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            ssa::ports::UserPreferencesSnapshot initial;
            initial.detailsFieldOrder = {"descricao_ssa", "situacao", "numero_ssa"};
            auto preferences =
                std::make_shared<ssa::tests::presentation_smoke::FakePreferences>(initial);
            ssa::presentation::MainViewModel viewModel(service, commands, preferences);
            const MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            const auto& mainWindow = harness.mainWindow;
            auto* window = harness.show({1180, 760});
            QVERIFY(window != nullptr);
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.browse()->totalRows(), 1, 1000);
            const auto firstKey = [](DetailsFieldsModel* fields) {
                return fields->data(fields->index(0, 0), DetailsFieldsModel::KeyRole).toString();
            };

            // Details panel of the main window: the selected row follows the saved order.
            auto* panelFields = viewModel.browse()->details()->fields();
            QTRY_COMPARE_WITH_TIMEOUT(panelFields->rowCount(), 3, 1000);
            QTRY_COMPARE_WITH_TIMEOUT(firstKey(panelFields), QStringLiteral("descricao_ssa"), 1000);

            // Details window (double click): same saved order.
            QVERIFY(QMetaObject::invokeMethod(window, "openDetailsWindow"));
            auto* detailsWindow = waitForVisibleWindow(QStringLiteral("Detalhes da SSA"));
            QVERIFY(detailsWindow != nullptr);
            auto* windowDetails = qobject_cast<ssa::presentation::DetailsViewModel*>(
                detailsWindow->property("detailsViewModel").value<QObject*>());
            QVERIFY(windowDetails != nullptr);
            auto* windowFields = windowDetails->fields();
            QVERIFY(windowFields != panelFields);
            QTRY_COMPARE_WITH_TIMEOUT(windowFields->fieldOrder().value(0),
                                      QStringLiteral("descricao_ssa"), 1000);
            windowDetails->setRecord(ssa::domain::SsaRecord{
                {{"numero_ssa", "202500009"}, {"situacao", "APV"}, {"descricao_ssa", "Janela"}}});
            QCOMPARE(firstKey(windowFields), QStringLiteral("descricao_ssa"));

            // Settings: the list holds every field and a change reaches both views at once.
            // 2026-12-03 (owner A24): the order list sits in the Detalhes tab of Preferences in
            // place of its own dialog.
            auto* orderDialog =
                mainWindow->findChild<QQuickWindow*>(QStringLiteral("ssaSmokePreferencesDialog"));
            QVERIFY(orderDialog != nullptr);
            QVERIFY(QMetaObject::invokeMethod(orderDialog, "open"));
            QTRY_VERIFY_WITH_TIMEOUT(orderDialog->isExposed(), ssa::tests::windowExposeWaitMs());
            auto* preferencesTabs =
                findVisualChild(*orderDialog->contentItem(), QStringLiteral("preferencesTabs"));
            QVERIFY(preferencesTabs != nullptr);
            QVERIFY(preferencesTabs->setProperty("currentIndex", 1));
            auto* orderPane = findVisualChild(*orderDialog->contentItem(),
                                              QStringLiteral("preferencesFieldOrderList"));
            QVERIFY(orderPane != nullptr);
            auto* orderList = findVisualChild(*orderPane, QStringLiteral("detailsFieldOrderList"));
            QVERIFY(orderList != nullptr);
            auto* order = viewModel.ui()->detailsFieldOrder();
            QCOMPARE(orderList->property("count").toInt(), order->rowCount());
            viewModel.ui()->moveDetailsField(1, 0);
            QTRY_COMPARE_WITH_TIMEOUT(firstKey(panelFields), QStringLiteral("situacao"), 1000);
            QTRY_COMPARE_WITH_TIMEOUT(firstKey(windowFields), QStringLiteral("situacao"), 1000);

            // "Restaurar padrao" brings back the order the views always had; Preferencias persists
            // the change only when "Aplicar" is clicked (not while open).
            auto* resetButton =
                findVisualChild(*orderPane, QStringLiteral("detailsFieldOrderResetButton"));
            QVERIFY(resetButton != nullptr);
            QVERIFY(QMetaObject::invokeMethod(resetButton, "clicked"));
            // Owner 2026-12-08 (questionnaire 21): the reset asks first; nothing changes until
            // "Restaurar" is clicked.
            auto* resetConfirm =
                orderPane->findChild<QObject*>(QStringLiteral("detailsFieldOrderResetConfirm"));
            QVERIFY(resetConfirm != nullptr);
            QTRY_VERIFY_WITH_TIMEOUT(resetConfirm->property("opened").toBool(), 1000);
            QCOMPARE(firstKey(panelFields), QStringLiteral("situacao"));
            auto* resetAccept =
                resetConfirm->findChild<QObject*>(QStringLiteral("restoreListAccept"));
            QVERIFY(resetAccept != nullptr);
            QVERIFY(QMetaObject::invokeMethod(resetAccept, "clicked"));
            const auto defaults = ssa::domain::ColumnCatalog::defaultDetailsFieldKeys();
            QCOMPARE(order->order(), defaults);
            QTRY_COMPARE_WITH_TIMEOUT(firstKey(panelFields), QStringLiteral("numero_ssa"), 1000);
            QTRY_COMPARE_WITH_TIMEOUT(firstKey(windowFields), QStringLiteral("numero_ssa"), 1000);
            auto* applyButton =
                findVisualChild(*orderDialog->contentItem(), QStringLiteral("preferencesApply"));
            QVERIFY(applyButton != nullptr);
            QVERIFY(QMetaObject::invokeMethod(applyButton, "clicked"));
            QTRY_VERIFY_WITH_TIMEOUT(!orderDialog->isVisible(), 1000);
            QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().detailsFieldOrder, defaults, 2000);
            detailsWindow->close();
        }

        // Owner 2026-12-03 (A26): the compact grid of the panel keeps an order of its own; the
        // details window keeps the standard order.
        void compact_field_order_reaches_the_compact_panel_and_not_the_window() {
            using ssa::presentation::DetailsFieldsModel;
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            ssa::ports::UserPreferencesSnapshot initial;
            initial.detailsCompactFields = true;
            initial.detailsFieldOrder = {"descricao_ssa", "situacao", "numero_ssa"};
            initial.detailsCompactFieldOrder = {"situacao", "numero_ssa", "descricao_ssa"};
            auto preferences =
                std::make_shared<ssa::tests::presentation_smoke::FakePreferences>(initial);
            ssa::presentation::MainViewModel viewModel(service, commands, preferences);
            const MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            auto* window = harness.show({1180, 760});
            QVERIFY(window != nullptr);
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.browse()->totalRows(), 1, 1000);
            const auto firstKey = [](DetailsFieldsModel* fields) {
                return fields->data(fields->index(0, 0), DetailsFieldsModel::KeyRole).toString();
            };

            auto* panelFields = viewModel.browse()->details()->fields();
            QTRY_COMPARE_WITH_TIMEOUT(firstKey(panelFields), QStringLiteral("situacao"), 1000);
            QVERIFY(QMetaObject::invokeMethod(window, "openDetailsWindow"));
            auto* detailsWindow = waitForVisibleWindow(QStringLiteral("Detalhes da SSA"));
            QVERIFY(detailsWindow != nullptr);
            auto* windowDetails = qobject_cast<ssa::presentation::DetailsViewModel*>(
                detailsWindow->property("detailsViewModel").value<QObject*>());
            QVERIFY(windowDetails != nullptr);
            auto* windowFields = windowDetails->fields();
            QTRY_COMPARE_WITH_TIMEOUT(windowFields->fieldOrder().value(0),
                                      QStringLiteral("descricao_ssa"), 1000);

            // A change of the compact order moves the panel only.
            viewModel.ui()->moveDetailsCompactField(1, 0);
            QTRY_COMPARE_WITH_TIMEOUT(firstKey(panelFields), QStringLiteral("numero_ssa"), 1000);
            QCOMPARE(windowFields->fieldOrder().value(0), QStringLiteral("descricao_ssa"));
            QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().detailsCompactFieldOrder.front(),
                                      std::string{"numero_ssa"}, 2000);
            detailsWindow->close();
        }

        void details_labels_are_never_cut_in_the_panel_or_the_window() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            // The owner's panel width (924 px saved); the label column may take 40% of it.
            ssa::ports::UserPreferencesSnapshot initial;
            initial.detailsPanelWidth = 900;
            // Compact (12 px, old fixed column 104 px): offscreen FreeType text is narrower than
            // on the Windows screen, where "normal" already cut at 116 px.
            initial.density = "compact";
            auto preferences =
                std::make_shared<ssa::tests::presentation_smoke::FakePreferences>(initial);
            ssa::presentation::MainViewModel viewModel(service, commands, preferences);
            const MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            auto* window = harness.show({1600, 900});
            QVERIFY(window != nullptr);
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.browse()->totalRows(), 1, 1000);
            const ssa::domain::SsaRecord record{{{"numero_ssa", "202500003"},
                                                 {"responsavel_programacao", "DANILO NADAL"},
                                                 {"responsavel_execucao", "DANILO NADAL"},
                                                 {"descricao_execucao", "REALIZADO"},
                                                 {"grau_prioridade_planejamento", "Programavel"},
                                                 {"data_planilha", "2026-11-20"},
                                                 {"arquivo_origem", "SSAs.xlsx"}}};
            // Every visible label on one line at its full width (the 0.9.101 panel cut
            // "Resp. Programacao" and "Descricao Execucao" at a fixed 116 px).
            const auto cutLabels = [](QQuickItem* root, const QString& name) {
                QStringList cut;
                int seen = 0;
                QList<QQuickItem*> pending{root};
                while (!pending.isEmpty()) {
                    auto* item = pending.takeFirst();
                    if (item->objectName() == name && item->isVisible()) {
                        ++seen;
                        if (item->property("lineCount").toInt() != 1 ||
                            item->property("implicitWidth").toReal() > item->width() + 0.5) {
                            cut.push_back(QStringLiteral("%1 lines=%2 implicit=%3 width=%4")
                                              .arg(item->property("text").toString())
                                              .arg(item->property("lineCount").toInt())
                                              .arg(item->property("implicitWidth").toReal())
                                              .arg(item->width()));
                        }
                    }
                    pending.append(item->childItems());
                }
                return seen == 7 ? cut.join(u'|') : QStringLiteral("seen %1").arg(seen);
            };

            viewModel.browse()->details()->setRecord(record);
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.browse()->details()->fields()->rowCount(), 7, 1000);
            QTRY_COMPARE_WITH_TIMEOUT(cutLabels(window->contentItem(), "detailsFieldLabel"),
                                      QString{}, 1000);

            QVERIFY(QMetaObject::invokeMethod(window, "openDetailsWindow"));
            auto* detailsWindow = qobject_cast<QQuickWindow*>(
                waitForVisibleWindow(QStringLiteral("Detalhes da SSA")));
            QVERIFY(detailsWindow != nullptr);
            auto* windowDetails = qobject_cast<ssa::presentation::DetailsViewModel*>(
                detailsWindow->property("detailsViewModel").value<QObject*>());
            QVERIFY(windowDetails != nullptr);
            windowDetails->setRecord(record);
            QTRY_COMPARE_WITH_TIMEOUT(
                cutLabels(detailsWindow->contentItem(), "detailsWindowFieldLabel"), QString{},
                1000);
            detailsWindow->close();
        }

        // Owner 2026-12-08 (questionnaire 13 and 15): in the compact grid of the real panel, at
        // the owner's panel width, every label stays whole on one line and all share one width.
        // Assumed reading of item 15: a field hidden in the compact list leaves the panel and
        // "copiar tudo", while the details window follows the standard list.
        void compact_details_keep_every_label_whole_and_drop_the_hidden_fields() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            ssa::ports::UserPreferencesSnapshot initial;
            initial.detailsCompactFields = true;
            initial.detailsPanelWidth = 790;
            initial.detailsCompactHiddenFields = {"situacao"};
            auto preferences =
                std::make_shared<ssa::tests::presentation_smoke::FakePreferences>(initial);
            ssa::presentation::MainViewModel viewModel(service, commands, preferences);
            const MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            auto* window = harness.show({1600, 900});
            QVERIFY(window != nullptr);
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.browse()->totalRows(), 1, 1000);
            const ssa::domain::SsaRecord record{{{"numero_ssa", "202500003"},
                                                 {"situacao", "APV"},
                                                 {"derivada_de", "202500001"},
                                                 {"responsavel_programacao", "DANILO NADAL"},
                                                 {"responsavel_execucao", "DANILO NADAL"},
                                                 {"descricao_execucao", "REALIZADO"}}};
            auto* panelFields = viewModel.browse()->details()->fields();
            viewModel.browse()->details()->setRecord(record);
            QTRY_COMPARE_WITH_TIMEOUT(panelFields->rowCount(), 5, 1000);
            QVERIFY(!panelFields->keys().contains(QStringLiteral("situacao")));
            QVERIFY(!panelFields->allText().contains(QString::fromUtf8("Situa\xC3\xA7\xC3\xA3o")));

            // The five labels on screen ("Derivada da SSA" and "Resp. Programacao" wrapped at this
            // width under the 40% cap): the faulty ones, or how many were seen when not five.
            const auto labelFaults = [window] {
                QStringList faults;
                QList<qreal> widths;
                QList<QQuickItem*> pending{window->contentItem()};
                while (!pending.isEmpty()) {
                    auto* item = pending.takeFirst();
                    pending.append(item->childItems());
                    if (item->objectName() != QStringLiteral("detailsFieldLabel") ||
                        !item->isVisible()) {
                        continue;
                    }
                    widths.push_back(item->width());
                    if (item->property("lineCount").toInt() != 1 ||
                        item->property("implicitWidth").toReal() > item->width() + 0.5 ||
                        item->width() != widths.front()) {
                        faults.push_back(item->property("text").toString());
                    }
                }
                return widths.size() == 5 ? faults.join(u'|')
                                          : QStringLiteral("seen %1").arg(widths.size());
            };
            QTRY_COMPARE_WITH_TIMEOUT(labelFaults(), QString{}, 1000);

            // The details window follows the standard list: it keeps the field hidden in the
            // compact one and drops a field hidden in its own list, which the panel keeps.
            QVERIFY(QMetaObject::invokeMethod(window, "openDetailsWindow"));
            auto* detailsWindow = waitForVisibleWindow(QStringLiteral("Detalhes da SSA"));
            QVERIFY(detailsWindow != nullptr);
            auto* windowDetails = qobject_cast<ssa::presentation::DetailsViewModel*>(
                detailsWindow->property("detailsViewModel").value<QObject*>());
            QVERIFY(windowDetails != nullptr);
            windowDetails->setRecord(record);
            QTRY_COMPARE_WITH_TIMEOUT(windowDetails->fields()->rowCount(), 6, 1000);
            QVERIFY(windowDetails->fields()->keys().contains(QStringLiteral("situacao")));
            viewModel.ui()->setDetailsFieldShown(QStringLiteral("derivada_de"), false);
            QTRY_COMPARE_WITH_TIMEOUT(windowDetails->fields()->rowCount(), 5, 1000);
            QVERIFY(!windowDetails->fields()->keys().contains(QStringLiteral("derivada_de")));
            QCOMPARE(panelFields->rowCount(), 5);
            QVERIFY(panelFields->keys().contains(QStringLiteral("derivada_de")));
            detailsWindow->close();
        }

        void details_fields_right_click_copies_with_feedback_in_the_panel_and_the_window() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            ssa::presentation::MainViewModel viewModel(service, commands, preferences);
            const MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            auto* window = harness.show({1600, 900});
            QVERIFY(window != nullptr);
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.browse()->totalRows(), 1, 1000);
            const ssa::domain::SsaRecord record{{{"numero_ssa", "202500003"},
                                                 {"responsavel_execucao", "DANILO NADAL"},
                                                 {"descricao_execucao", "REALIZADO"}}};
            const auto findValue = [](QQuickItem* root, const QString& name,
                                      const QString& text) -> QQuickItem* {
                QList<QQuickItem*> pending{root};
                while (!pending.isEmpty()) {
                    auto* item = pending.takeFirst();
                    if (item->objectName() == name && item->isVisible() &&
                        item->property("text").toString() == text) {
                        return item;
                    }
                    pending.append(item->childItems());
                }
                return nullptr;
            };
            const auto rightClick = [](QQuickWindow* target, QQuickItem* item) {
                const auto center = item->mapToItem(target->contentItem(),
                                                    QPointF{item->width() / 2, item->height() / 2});
                QTest::mouseClick(target, Qt::RightButton, Qt::NoModifier, center.toPoint());
            };
            const auto clickAction = [](QQuickWindow* target, QObject* menu, const char* name) {
                auto* action = menu->findChild<QQuickItem*>(QString::fromLatin1(name));
                QVERIFY2(action != nullptr, name);
                QTRY_VERIFY_WITH_TIMEOUT(action->isVisible(), 1000);
                const auto center = action->mapToItem(
                    target->contentItem(), QPointF{action->width() / 2, action->height() / 2});
                QTest::mouseClick(target, Qt::LeftButton, Qt::NoModifier, center.toPoint());
            };
            auto* status = viewModel.browse()->status();
            auto* fields = viewModel.browse()->details()->fields();
            const auto fieldText =
                ssa::presentation::DetailsFieldsModel::labelFor("responsavel_execucao") +
                QStringLiteral(": DANILO NADAL");

            viewModel.browse()->details()->setRecord(record);
            QTRY_COMPARE_WITH_TIMEOUT(fields->rowCount(), 3, 1000);
            QQuickItem* value = nullptr;
            QTRY_VERIFY_WITH_TIMEOUT(
                (value = findValue(window->contentItem(), QStringLiteral("detailsFieldValue"),
                                   QStringLiteral("DANILO NADAL"))) != nullptr,
                1000);
            auto* menu = window->findChild<QObject*>(QStringLiteral("detailsFieldMenu"));
            QVERIFY(menu != nullptr);
            // 2026-12-04: rows built by the record change get their height when the layout runs,
            // before the frame is drawn; read right away the value was 135-165 px high and its
            // center fell under the status bar. Click once it has the height of its text.
            QTRY_VERIFY_WITH_TIMEOUT(
                value->height() < 2 * value->property("contentHeight").toReal(), 1000);

            // Right-click on the value opens the menu (the TextEdit keeps the left button).
            QGuiApplication::clipboard()->clear();
            status->setMessage(QStringLiteral("antes"));
            rightClick(window, value);
            QTRY_VERIFY_WITH_TIMEOUT(menu->property("visible").toBool(), 1000);
            clickAction(window, menu, "detailsCopyFieldAction");
            QTRY_COMPARE_WITH_TIMEOUT(QGuiApplication::clipboard()->text(), fieldText, 1000);
            QCOMPARE(status->message(), QStringLiteral("Texto copiado"));
            auto* tip = menu->property("copiedTip").value<QObject*>();
            QVERIFY(tip != nullptr);
            QTRY_VERIFY_WITH_TIMEOUT(tip->property("visible").toBool(), 1000);

            rightClick(window, value);
            QTRY_VERIFY_WITH_TIMEOUT(menu->property("visible").toBool(), 1000);
            clickAction(window, menu, "detailsCopyAllAction");
            QTRY_COMPARE_WITH_TIMEOUT(QGuiApplication::clipboard()->text(), fields->allText(),
                                      1000);
            QCOMPARE(fields->allText().count(u'\n'), 2);
            QVERIFY(fields->allText().contains(fieldText));

            // Ctrl+C on a selection copies with the same feedback (it was silent before).
            QGuiApplication::clipboard()->clear();
            status->setMessage(QStringLiteral("antes"));
            value->forceActiveFocus();
            QVERIFY(QMetaObject::invokeMethod(value, "selectAll"));
            QTest::keyClick(window, Qt::Key_C, Qt::ControlModifier);
            QTRY_COMPARE_WITH_TIMEOUT(QGuiApplication::clipboard()->text(),
                                      QStringLiteral("DANILO NADAL"), 1000);
            QCOMPARE(status->message(), QStringLiteral("Texto copiado"));

            QVERIFY(QMetaObject::invokeMethod(window, "openDetailsWindow"));
            auto* detailsWindow = qobject_cast<QQuickWindow*>(
                waitForVisibleWindow(QStringLiteral("Detalhes da SSA")));
            QVERIFY(detailsWindow != nullptr);
            auto* windowDetails = qobject_cast<ssa::presentation::DetailsViewModel*>(
                detailsWindow->property("detailsViewModel").value<QObject*>());
            QVERIFY(windowDetails != nullptr);
            windowDetails->setRecord(record);
            QQuickItem* windowValue = nullptr;
            QTRY_VERIFY_WITH_TIMEOUT(
                (windowValue = findValue(detailsWindow->contentItem(),
                                         QStringLiteral("detailsWindowFieldValue"),
                                         QStringLiteral("202500003"))) != nullptr,
                1000);
            auto* windowMenu =
                detailsWindow->findChild<QObject*>(QStringLiteral("detailsFieldMenu"));
            QVERIFY(windowMenu != nullptr);
            QGuiApplication::clipboard()->clear();
            rightClick(detailsWindow, windowValue);
            QTRY_VERIFY_WITH_TIMEOUT(windowMenu->property("visible").toBool(), 1000);
            clickAction(detailsWindow, windowMenu, "detailsCopyValueAction");
            QTRY_COMPARE_WITH_TIMEOUT(QGuiApplication::clipboard()->text(),
                                      QStringLiteral("202500003"), 1000);
            auto* windowTip = windowMenu->property("copiedTip").value<QObject*>();
            QVERIFY(windowTip != nullptr);
            QTRY_VERIFY_WITH_TIMEOUT(windowTip->property("visible").toBool(), 1000);
            detailsWindow->close();
        }

        void column_name_filter_belongs_to_each_column_editor() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            ssa::presentation::MainViewModel viewModel(service, commands, preferences);
            const MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            const auto& mainWindow = harness.mainWindow;
            auto* window = harness.show({1180, 760});
            QVERIFY(window != nullptr);
            auto* popup = window->findChild<QObject*>(QStringLiteral("columnSelectorPopup"));
            auto* preferencesDialog =
                mainWindow->findChild<QObject*>(QStringLiteral("ssaSmokePreferencesDialog"));
            QVERIFY(popup != nullptr);
            QVERIFY(preferencesDialog != nullptr);
            auto* columns = viewModel.columns();
            const int allColumns = columns->rowCount();
            QVERIFY(allColumns > 1);

            QVERIFY(QMetaObject::invokeMethod(popup, "open"));
            QTRY_VERIFY_WITH_TIMEOUT(popup->property("visible").toBool(), 1000);
            auto* popupFilter = popup->findChild<QObject*>(QStringLiteral("columnFilterField"));
            QVERIFY(popupFilter != nullptr);
            QVERIFY(popupFilter->setProperty("text", QStringLiteral("data")));
            QTRY_VERIFY_WITH_TIMEOUT(columns->rowCount() < allColumns, 1000);
            QVERIFY(QMetaObject::invokeMethod(popup, "close"));
            QTRY_VERIFY_WITH_TIMEOUT(!popup->property("visible").toBool(), 1000);

            // Preferences shows its own (empty) filter, not the popup's "data".
            QVERIFY(QMetaObject::invokeMethod(preferencesDialog, "open"));
            QTRY_VERIFY_WITH_TIMEOUT(preferencesDialog->property("visible").toBool(), 1000);
            QTRY_COMPARE_WITH_TIMEOUT(columns->rowCount(), allColumns, 1000);
            QVERIFY(QMetaObject::invokeMethod(preferencesDialog, "close"));
            QTRY_VERIFY_WITH_TIMEOUT(!preferencesDialog->property("visible").toBool(), 1000);

            // Reopening the popup brings its own filter back.
            QVERIFY(QMetaObject::invokeMethod(popup, "open"));
            QTRY_VERIFY_WITH_TIMEOUT(columns->rowCount() < allColumns, 1000);
            const int popupRows = columns->rowCount();
            QVERIFY(QMetaObject::invokeMethod(popup, "close"));
            QTRY_VERIFY_WITH_TIMEOUT(!popup->property("visible").toBool(), 1000);

            // A keystroke in Preferences still inside its debounce when the dialog closes must
            // not reach the popup that opens next.
            QVERIFY(QMetaObject::invokeMethod(preferencesDialog, "open"));
            QTRY_VERIFY_WITH_TIMEOUT(preferencesDialog->property("visible").toBool(), 1000);
            auto* preferencesFilter =
                preferencesDialog->findChild<QObject*>(QStringLiteral("columnFilterField"));
            QVERIFY(preferencesFilter != nullptr);
            QVERIFY(preferencesFilter->setProperty("text", QStringLiteral("zzz-no-column")));
            QVERIFY(QMetaObject::invokeMethod(preferencesDialog, "close"));
            QVERIFY(QMetaObject::invokeMethod(popup, "open"));
            QTRY_VERIFY_WITH_TIMEOUT(popup->property("visible").toBool(), 1000);
            QTest::qWait(300);
            QCOMPARE(columns->rowCount(), popupRows);
        }

        void advanced_card_selector_sits_right_as_tall_as_the_tabs_and_shrinks_to_an_icon() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            ssa::presentation::MainViewModel viewModel(service, commands, preferences);
            const MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            auto* window = harness.show();
            QVERIFY(window != nullptr);
            auto* button =
                window->findChild<QQuickItem*>(QStringLiteral("advancedCardSelectorButton"));
            QVERIFY(button != nullptr);
            auto* header = button->parentItem();
            QQuickItem* tabs = nullptr;
            for (auto* control : header->childItems()) {
                if (control->inherits("QQuickTabBar")) {
                    tabs = control;
                }
            }
            QVERIFY(tabs != nullptr);

            // Owner 2026-11-12 (item 7): an option, not a tab: right corner, as tall as the tabs
            // and on their line; an icon when the text would leave the header tight.
            // Owner 2026-12-04: the size and the font of the state buttons (24 px high),
            // centered on the line of the tabs.
            constexpr qreal stateButtonHeight = 24;
            for (const QSize size : {QSize{1580, 940}, QSize{1180, 760}}) {
                window->resize(size);
                QTRY_COMPARE_WITH_TIMEOUT(window->contentItem()->size(), QSizeF{size}, 1000);
                QTRY_VERIFY_WITH_TIMEOUT(button->isVisible() && button->width() > 0, 1000);
                QCOMPARE(button->height(), stateButtonHeight);
                QVERIFY(qAbs(button->y() + button->height() / 2 -
                             (tabs->y() + tabs->height() / 2)) <= 1);
                QCOMPARE(button->x() + button->width(), header->width());
                // The header stays inside the filter panel (which clips): the button is
                // reachable, not drawn past the panel edge.
                const auto* panel = header->parentItem()->parentItem();
                QVERIFY(header->mapToItem(panel, QPointF{header->width(), 0}).x() <=
                        panel->width());
                const bool iconOnly = button->property("iconOnly").toBool();
                qInfo() << "card selector" << size << "free with text"
                        << button->property("freeWithText").toReal() << "icon" << iconOnly;
                QCOMPARE(iconOnly, button->property("freeWithText").toReal() < tabs->height());
                // Owner 2026-12-09: "Campos" without the "...".
                QCOMPARE(button->property("text").toString(),
                         iconOnly ? QStringLiteral("☰") : QStringLiteral("Campos"));
                if (!iconOnly) {
                    const auto* label = button->property("contentItem").value<QQuickItem*>();
                    QVERIFY(label != nullptr);
                    QVERIFY(!label->property("truncated").toBool());
                }
                qreal previousRight = 0;
                for (const auto* control : header->childItems()) {
                    if (control->isVisible() && control->width() > 0) {
                        QVERIFY(control->x() >= previousRight);
                        previousRight = control->x() + control->width();
                    }
                }
            }
            // Owner 2026-12-04: without the "Excluir SCA, SES, STE" box beside it the text fits
            // also in the smallest window (was: an icon at 1180x760).
            QCOMPARE(button->property("iconOnly").toBool(), false);
            window->resize(1580, 940);
            QTRY_COMPARE_WITH_TIMEOUT(button->property("iconOnly").toBool(), false, 1000);
        }

        void advanced_card_selector_opens_under_its_button_and_hides_a_card() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            ssa::presentation::MainViewModel viewModel(service, commands, preferences);
            const MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            auto* window = harness.show({1180, 760});
            QVERIFY(window != nullptr);
            auto* button =
                window->findChild<QQuickItem*>(QStringLiteral("advancedCardSelectorButton"));
            auto* popup = window->findChild<QObject*>(QStringLiteral("advancedCardSelectorPopup"));
            QVERIFY(button != nullptr && popup != nullptr);
            const auto click = [window](const QQuickItem& item) {
                QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                                  item.mapToScene(item.boundingRect().center()).toPoint());
            };

            // The header keeps its controls: tabs on the left, the button after them, the
            // exclusion check box on the right, none overlapping.
            QTRY_VERIFY_WITH_TIMEOUT(button->isVisible() && button->width() > 0, 1000);
            qreal previousRight = 0;
            for (const auto* control : button->parentItem()->childItems()) {
                qInfo() << "filter header" << control->metaObject()->className() << "x"
                        << control->x() << "width" << control->width() << "implicit width"
                        << control->implicitWidth();
                if (control->width() > 0) {
                    QVERIFY(control->x() >= previousRight);
                    previousRight = control->x() + control->width();
                }
            }
            QVERIFY(previousRight <= button->parentItem()->width());

            // The popup opens against the button, right edges aligned and inside the window, at
            // the minimum and at the default window size. The panel is at the bottom of the
            // window, so the list goes above the button unless it fits whole under it.
            const qreal margin = 8;
            const qreal gap = 2;
            for (const QSize size : {QSize{1180, 760}, QSize{1580, 940}}) {
                window->resize(size);
                QTRY_COMPARE_WITH_TIMEOUT(window->contentItem()->size(), QSizeF{size}, 1000);
                click(*button);
                QTRY_VERIFY_WITH_TIMEOUT(popup->property("opened").toBool(), 1000);
                const auto origin = button->mapToScene(QPointF{0, 0});
                const QRectF popupRect{popup->property("x").toReal(), popup->property("y").toReal(),
                                       popup->property("width").toReal(),
                                       popup->property("height").toReal()};
                const auto contentHeight = popup->property("implicitHeight").toReal();
                qInfo() << "advanced card selector window" << size << "button x" << origin.x()
                        << "y" << origin.y() << "width" << button->width() << "height"
                        << button->height() << "popup" << popupRect << "content height"
                        << contentHeight;
                QVERIFY(popupRect.width() > 0 && popupRect.height() > 0);
                QVERIFY(popupRect.left() >= margin && popupRect.top() >= margin);
                QVERIFY(popupRect.right() <= size.width() - margin);
                QVERIFY(popupRect.bottom() <= size.height() - margin);
                QCOMPARE(popupRect.right(), origin.x() + button->width());
                // As high as its content, or as the room on that side (the list scrolls).
                const auto below = origin.y() + button->height() + gap;
                const auto roomBelow = size.height() - below - margin;
                const auto roomAbove = origin.y() - gap - margin;
                if (contentHeight <= roomBelow || roomBelow >= roomAbove) {
                    QCOMPARE(popupRect.top(), below);
                    QCOMPARE(popupRect.height(), std::min(contentHeight, roomBelow));
                } else {
                    QCOMPARE(popupRect.bottom(), origin.y() - gap);
                    QCOMPARE(popupRect.height(), std::min(contentHeight, roomAbove));
                }
                // Owner 2026-12-09: "Todos" is the first box of the list (was the "Mostrar
                // todos" button under it); it starts inside the popup.
                auto* allBox = findVisualChild(*popup->property("contentItem").value<QQuickItem*>(),
                                               QStringLiteral("advancedCardChoiceAll"));
                QVERIFY(allBox != nullptr && allBox->isVisible());
                const auto* textButton =
                    findVisualChild(*popup->property("contentItem").value<QQuickItem*>(),
                                    QStringLiteral("advancedCardShowAllButton"));
                QVERIFY(textButton == nullptr || !textButton->isVisible());
                QVERIFY(allBox->mapToScene(QPointF{}).y() >= popupRect.top());
                QVERIFY(allBox->mapToScene(QPointF{0, allBox->height()}).y() <= popupRect.bottom());
                QTest::keyClick(window, Qt::Key_Escape);
                QTRY_VERIFY_WITH_TIMEOUT(!popup->property("visible").toBool(), 1000);
            }

            // One check box per card; unchecking one hides the card at once and saves it.
            click(*button);
            QTRY_VERIFY_WITH_TIMEOUT(popup->property("opened").toBool(), 1000);
            auto* popupContent = popup->property("contentItem").value<QQuickItem*>();
            QVERIFY(popupContent != nullptr);
            for (const auto key : ssa::domain::ColumnCatalog::advancedFilterCardKeys()) {
                const auto name = QStringLiteral("advancedCardChoice-") +
                                  QString::fromUtf8(key.data(), qsizetype(key.size()));
                auto* choice = findVisualChild(*popupContent, name);
                QVERIFY2(choice != nullptr, qPrintable(name));
                QVERIFY2(choice->property("checked").toBool(), qPrintable(name));
            }
            auto* anomaliaChoice =
                findVisualChild(*popupContent, QStringLiteral("advancedCardChoice-anomalia"));
            auto* anomaliaCard = findVisualChild(*window->contentItem(),
                                                 QStringLiteral("advancedValueSelector_anomalia"));
            QVERIFY(anomaliaChoice != nullptr && anomaliaCard != nullptr);
            QVERIFY(anomaliaCard->isVisible());
            click(*anomaliaChoice);
            const QStringList hidden{QStringLiteral("anomalia")};
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.ui()->advancedFilterHiddenCards(), hidden, 1000);
            QVERIFY(!anomaliaChoice->property("checked").toBool());
            QTRY_VERIFY_WITH_TIMEOUT(!anomaliaCard->isVisible(), 1000);
            QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().advancedFilterHiddenCards,
                                      std::vector<std::string>{"anomalia"}, 2000);

            // A filter typed elsewhere on the hidden column brings the card back, and the
            // selector says why.
            auto* filters = viewModel.browse()->property("filters").value<QObject*>();
            QVERIFY(filters != nullptr);
            auto* advanced = filters->property("advanced").value<QObject*>();
            QVERIFY(advanced != nullptr);
            auto* text = advanced->property("text").value<QObject*>();
            QVERIFY(text != nullptr);
            QVERIFY(QMetaObject::invokeMethod(text, "setTextFilter",
                                              Q_ARG(QString, QStringLiteral("anomalia")),
                                              Q_ARG(QString, QStringLiteral("A1"))));
            QTRY_VERIFY_WITH_TIMEOUT(anomaliaCard->isVisible(), 1000);
            QVERIFY(anomaliaChoice->property("text").toString().endsWith(
                QStringLiteral("(filtro ativo)")));
            QVERIFY(QMetaObject::invokeMethod(text, "setTextFilter",
                                              Q_ARG(QString, QStringLiteral("anomalia")),
                                              Q_ARG(QString, QString())));
            QTRY_VERIFY_WITH_TIMEOUT(!anomaliaCard->isVisible(), 1000);

            // "Todos" brings every card back (owner 2026-12-09: the box, was "Mostrar todos").
            auto* showAll = findVisualChild(*popupContent, QStringLiteral("advancedCardChoiceAll"));
            QVERIFY(showAll != nullptr && showAll->isEnabled());
            click(*showAll);
            QTRY_VERIFY_WITH_TIMEOUT(viewModel.ui()->advancedFilterHiddenCards().isEmpty(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(anomaliaCard->isVisible(), 1000);
            QVERIFY(anomaliaChoice->property("checked").toBool());
            QTest::keyClick(window, Qt::Key_Escape);
            QTRY_VERIFY_WITH_TIMEOUT(!popup->property("visible").toBool(), 1000);

            // Owner 2026-12-06: the button also stays on the per-column tab (was: advanced only);
            // its list there is checked in column_filter_selector_hides_a_line_and_saves_it.
            QVERIFY(QMetaObject::invokeMethod(popup->parent(), "showColumnFilters"));
            QTRY_VERIFY_WITH_TIMEOUT(button->isVisible() && button->width() > 0, 1000);
        }

        // Owner 2026-12-06: "Campos..." on the per-column tab too, with the same list.
        void column_filter_selector_hides_a_line_and_saves_it() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            ssa::presentation::MainViewModel viewModel(service, commands, preferences);
            const MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            auto* window = harness.show({1180, 760});
            QVERIFY(window != nullptr);
            auto* button =
                window->findChild<QQuickItem*>(QStringLiteral("advancedCardSelectorButton"));
            auto* popup = window->findChild<QObject*>(QStringLiteral("advancedCardSelectorPopup"));
            QVERIFY(button != nullptr && popup != nullptr);
            QVERIFY(QMetaObject::invokeMethod(popup->parent(), "showColumnFilters"));
            QTRY_VERIFY_WITH_TIMEOUT(button->isVisible() && button->width() > 0, 1000);
            const auto click = [window](const QQuickItem& item) {
                QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                                  item.mapToScene(item.boundingRect().center()).toPoint());
            };

            // One check box per column line, all checked; the list stays inside the window.
            click(*button);
            QTRY_VERIFY_WITH_TIMEOUT(popup->property("opened").toBool(), 1000);
            QVERIFY(popup->property("columnFilters").toBool());
            auto* content = popup->property("contentItem").value<QQuickItem*>();
            QVERIFY(content != nullptr);
            for (const auto& key : ssa::domain::ColumnCatalog::orderedFilterColumnKeys()) {
                const auto name =
                    QStringLiteral("columnFilterChoice-") + QString::fromStdString(key);
                auto* choice = findVisualChild(*content, name);
                QVERIFY2(choice != nullptr, qPrintable(name));
                QVERIFY2(choice->property("checked").toBool(), qPrintable(name));
            }
            QVERIFY(findVisualChild(*content, QStringLiteral("advancedCardChoice-anomalia")) ==
                    nullptr);
            const auto margin = 8.0;
            QVERIFY(popup->property("y").toReal() >= margin);
            QVERIFY(popup->property("y").toReal() + popup->property("height").toReal() <=
                    window->height() - margin);

            // Unchecking "Situacao" hides its line at once and saves it; the cards stay.
            auto* situacaoChoice =
                findVisualChild(*content, QStringLiteral("columnFilterChoice-situacao"));
            auto* lines = window->findChild<QObject*>(QStringLiteral("columnFilterLines"));
            QVERIFY(situacaoChoice != nullptr && lines != nullptr);
            QQuickItem* situacaoLine = nullptr;
            QVERIFY(QMetaObject::invokeMethod(
                lines, "itemAt", Q_RETURN_ARG(QQuickItem*, situacaoLine), Q_ARG(int, 0)));
            QVERIFY(situacaoLine != nullptr && situacaoLine->isVisible());
            click(*situacaoChoice);
            const QStringList hidden{QStringLiteral("situacao")};
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.ui()->columnFilterHiddenColumns(), hidden, 1000);
            QTRY_VERIFY_WITH_TIMEOUT(!situacaoLine->isVisible(), 1000);
            QVERIFY(viewModel.ui()->advancedFilterHiddenCards().isEmpty());
            QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().columnFilterHiddenColumns,
                                      std::vector<std::string>{"situacao"}, 2000);

            // "Todos" brings the line back (owner 2026-12-09: the box, was "Mostrar todos").
            auto* showAll = findVisualChild(*content, QStringLiteral("columnFilterChoiceAll"));
            QVERIFY(showAll != nullptr && showAll->isEnabled());
            click(*showAll);
            QTRY_VERIFY_WITH_TIMEOUT(viewModel.ui()->columnFilterHiddenColumns().isEmpty(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(situacaoLine->isVisible(), 1000);
            QTest::keyClick(window, Qt::Key_Escape);
            QTRY_VERIFY_WITH_TIMEOUT(!popup->property("visible").toBool(), 1000);
        }

        // Owner 2026-12-14 (P169, "voltaram os textos curtos ... Sit. Loc. Emis.", "mega distancia
        // entre o texto identificador do campo e o campo"): on the real window the per-column
        // lines show the whole names, each name ends a theme gap before its box, and the two
        // columns of lines stand apart; the tabs of the panel keep the tab height (the "aba
        // gigante" of P169 was measured at that height). Both tabs are saved in p169/ for the eye.
        void filter_tabs_show_whole_names_next_to_their_boxes() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            ssa::presentation::MainViewModel viewModel(service, commands, preferences);
            MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            auto* window = harness.show({1366, 768});
            QVERIFY(window != nullptr);
            const auto* theme =
                harness.engine.singletonInstance<QObject*>("SsaConsultaRapida", "Theme");
            QVERIFY(theme != nullptr);
            const auto nameToBoxGap = theme->property("gap").toReal();
            const auto lineColumnGap = theme->property("listColumnGap").toReal();
            QVERIFY(nameToBoxGap > 0 && lineColumnGap > nameToBoxGap);
            auto* panel = window->findChild<QQuickItem*>(QStringLiteral("mainFilterPanel"));
            auto* lines = window->findChild<QObject*>(QStringLiteral("columnFilterLines"));
            auto* grid = window->findChild<QQuickItem*>(QStringLiteral("columnFilterGrid"));
            auto* cardButton =
                window->findChild<QQuickItem*>(QStringLiteral("advancedCardSelectorButton"));
            QVERIFY(panel != nullptr && lines != nullptr && grid != nullptr &&
                    cardButton != nullptr);
            int tabBars = 0;
            for (const auto* control : cardButton->parentItem()->childItems()) {
                if (control->inherits("QQuickTabBar")) {
                    ++tabBars;
                    QCOMPARE(control->height(), theme->property("tabHeight").toReal());
                }
            }
            QCOMPARE(tabBars, 1); // with none found, the check above checked nothing
            const QDir folder(QCoreApplication::applicationDirPath());
            QVERIFY(folder.mkpath(QStringLiteral("p169")));
            const auto save = [window, &folder](const QString& name) {
                return QQuickTest::qWaitForPolish(window) &&
                       window->grabWindow().save(folder.filePath(QStringLiteral("p169/") + name));
            };
            const auto lineAt = [lines](const int index) {
                QQuickItem* line = nullptr;
                QMetaObject::invokeMethod(lines, "itemAt", Q_RETURN_ARG(QQuickItem*, line),
                                          Q_ARG(int, index));
                return line;
            };
            QVERIFY(save(QStringLiteral("avancados-1366x768.png")));
            QVERIFY(QMetaObject::invokeMethod(panel, "showColumnFilters"));
            for (const QSize size : {QSize{1366, 768}, QSize{1920, 1080}}) {
                window->resize(size);
                QTRY_COMPARE_WITH_TIMEOUT(window->contentItem()->size(), QSizeF{size}, 1000);
                QTRY_VERIFY_WITH_TIMEOUT(lineAt(1) != nullptr && lineAt(1)->isVisible() &&
                                             (lineAt(1)->x() > 0 || lineAt(1)->y() > 0),
                                         2000);
                const auto* label =
                    findVisualChild(*lineAt(0), QStringLiteral("columnFilterLineLabel"));
                const auto* box =
                    findVisualChild(*lineAt(0), QStringLiteral("columnFilterLineBox"));
                QVERIFY(label != nullptr && box != nullptr);
                QCOMPARE(label->property("text").toString(),
                         QString::fromUtf8("Situa\xC3\xA7\xC3\xA3o"));
                qInfo() << "first name width" << label->width() << "text width"
                        << label->property("contentWidth") << "names"
                        << grid->property("labelWidth");
                // The tab was hidden: the names take the widest visible one once it shows.
                QTRY_VERIFY_WITH_TIMEOUT(label->property("contentWidth").toReal() < label->width(),
                                         2000);
                QCOMPARE(label->property("horizontalAlignment").toInt(), int{Qt::AlignRight});
                const auto nameEnd = label->mapToScene(QPointF{label->width(), 0}).x();
                QVERIFY(qAbs(box->mapToScene(QPointF{}).x() - nameEnd - nameToBoxGap) <= 1);
                if (grid->property("columns").toInt() == 2) {
                    QVERIFY(qAbs(lineAt(1)->x() - (lineAt(0)->x() + lineAt(0)->width()) -
                                 lineColumnGap) <= 1);
                }
                qInfo() << "per-column lines" << size << "columns" << grid->property("columns")
                        << "name width" << label->width() << "first text"
                        << label->property("text");
                QVERIFY(save(
                    QStringLiteral("por-coluna-%1x%2.png").arg(size.width()).arg(size.height())));
            }
            QCOMPARE(grid->property("columns").toInt(), 2);

            // Owner 2026-12-14 (answer "A": the giant one was the list of "Campos", one column up
            // to the top of the window; questionnaire answers "3 colunas, metade da janela" and
            // "2 colunas"): three columns for the per-column lines, two for the advanced cards,
            // never taller than half the window.
            auto* popup = window->findChild<QObject*>(QStringLiteral("advancedCardSelectorPopup"));
            QVERIFY(popup != nullptr);
            window->resize(1366, 768);
            QTRY_COMPARE_WITH_TIMEOUT(window->contentItem()->size(), QSizeF(1366, 768), 1000);
            for (const auto& [tab, gridName, columns] :
                 {std::tuple{"showColumnFilters", "columnFilterChoiceGrid", 3},
                  std::tuple{"showAdvancedFilters", "advancedCardChoiceGrid", 2}}) {
                QVERIFY(QMetaObject::invokeMethod(panel, tab));
                QTRY_VERIFY_WITH_TIMEOUT(cardButton->isVisible() && cardButton->width() > 0, 1000);
                QTest::mouseClick(
                    window, Qt::LeftButton, Qt::NoModifier,
                    cardButton->mapToScene(cardButton->boundingRect().center()).toPoint());
                QTRY_VERIFY_WITH_TIMEOUT(popup->property("opened").toBool(), 1000);
                auto* content = popup->property("contentItem").value<QQuickItem*>();
                QVERIFY(content != nullptr);
                const auto* choiceGrid = findVisualChild(*content, QString::fromLatin1(gridName));
                QVERIFY2(choiceGrid != nullptr, gridName);
                QCOMPARE(choiceGrid->property("columns").toInt(), columns);
                // Owner answer 2026-12-14 22h: "3 colunas, metade da janela".
                QVERIFY(popup->property("height").toReal() <= window->height() / 2.0);
                qInfo() << "Campos" << gridName << "popup" << popup->property("width")
                        << popup->property("height") << "content height"
                        << popup->property("implicitHeight");
                QVERIFY(save(QStringLiteral("campos-%1-1366x768.png").arg(columns)));
                QTest::keyClick(window, Qt::Key_Escape);
                QTRY_VERIFY_WITH_TIMEOUT(!popup->property("visible").toBool(), 1000);
            }
        }

        void preferences_tabs_include_the_advanced_filter_cards() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            ssa::presentation::MainViewModel viewModel(service, commands, preferences);
            const MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            const auto& mainWindow = harness.mainWindow;
            auto* window = harness.show({1180, 760});
            QVERIFY(window != nullptr);
            auto* dialog =
                mainWindow->findChild<QQuickWindow*>(QStringLiteral("ssaSmokePreferencesDialog"));
            QVERIFY(dialog != nullptr);
            QVERIFY(QMetaObject::invokeMethod(dialog, "open"));
            QTRY_VERIFY_WITH_TIMEOUT(dialog->isExposed(), ssa::tests::windowExposeWaitMs());

            // Every option sits in one of eight tabs (2026-12-03, owner A33: "Padroes globais"
            // joined the six; owner 2026-12-08, item 17: "Navegador do SAM" is the eighth); the
            // advanced cards have their own. Owner 2026-12-09: six tabs, "SAM" (browser and
            // refresh) and "Outros" (import and global defaults) in place of the last four; seven
            // since noon, with "Analises" (owner item 18).
            auto* tabs = findVisualChild(*dialog->contentItem(), QStringLiteral("preferencesTabs"));
            QVERIFY(tabs != nullptr);
            QCOMPARE(tabs->property("count").toInt(), 7);
            QVERIFY(tabs->setProperty("currentIndex", 3));
            auto* list = findVisualChild(*dialog->contentItem(),
                                         QStringLiteral("preferencesAdvancedCardChoices"));
            QVERIFY(list != nullptr);
            QTRY_VERIFY_WITH_TIMEOUT(list->isVisible() && list->height() > 0, 1000);
            for (const auto key : ssa::domain::ColumnCatalog::advancedFilterCardKeys()) {
                const auto name = QStringLiteral("advancedCardChoice-") +
                                  QString::fromUtf8(key.data(), qsizetype(key.size()));
                auto* choice = findVisualChild(*list, name);
                QVERIFY2(choice != nullptr, qPrintable(name));
                QVERIFY2(choice->property("checked").toBool(), qPrintable(name));
            }
            const auto click = [dialog](const QQuickItem& item) {
                QTest::mouseClick(dialog, Qt::LeftButton, Qt::NoModifier,
                                  item.mapToScene(item.boundingRect().center()).toPoint());
            };

            // Unchecking a card here hides it in the filter panel; Preferencias persists the change
            // only when "Aplicar" is clicked (not while open).
            auto* anomaliaChoice =
                findVisualChild(*list, QStringLiteral("advancedCardChoice-anomalia"));
            auto* anomaliaCard = findVisualChild(*window->contentItem(),
                                                 QStringLiteral("advancedValueSelector_anomalia"));
            QVERIFY(anomaliaChoice != nullptr && anomaliaCard != nullptr);
            QVERIFY(anomaliaCard->isVisible());
            click(*anomaliaChoice);
            const QStringList hidden{QStringLiteral("anomalia")};
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.ui()->advancedFilterHiddenCards(), hidden, 1000);
            QTRY_VERIFY_WITH_TIMEOUT(!anomaliaCard->isVisible(), 1000);
            auto* applyButton =
                findVisualChild(*dialog->contentItem(), QStringLiteral("preferencesApply"));
            QVERIFY(applyButton != nullptr);
            QVERIFY(QMetaObject::invokeMethod(applyButton, "clicked"));
            QTRY_VERIFY_WITH_TIMEOUT(!dialog->isVisible(), 1000);
            QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().advancedFilterHiddenCards,
                                      std::vector<std::string>{"anomalia"}, 2000);

            // 2026-12-03 (owner A29): in Preferences a "Todos" box replaces "Mostrar todos".
            QVERIFY(QMetaObject::invokeMethod(dialog, "open"));
            QTRY_VERIFY_WITH_TIMEOUT(dialog->isExposed(), ssa::tests::windowExposeWaitMs());
            QTRY_VERIFY_WITH_TIMEOUT(list->isVisible() && list->height() > 0, 1000);
            auto* showAll = findVisualChild(*list, QStringLiteral("advancedCardChoiceAll"));
            QVERIFY(showAll != nullptr);
            click(*showAll);
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.ui()->advancedFilterHiddenCards().isEmpty(), true,
                                      1000);
            QTRY_VERIFY_WITH_TIMEOUT(anomaliaCard->isVisible(), 1000);
            QVERIFY(anomaliaChoice->property("checked").toBool());
            QVERIFY(QMetaObject::invokeMethod(applyButton, "clicked"));
            QTRY_VERIFY_WITH_TIMEOUT(!dialog->isVisible(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(preferences->snapshot().advancedFilterHiddenCards.empty(),
                                     2000);
        }

        void preferences_hold_the_rows_per_page_and_the_sam_refresh_options() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            ssa::presentation::MainViewModel viewModel(service, commands, preferences);
            const MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            const auto& mainWindow = harness.mainWindow;
            auto* window = harness.show({1180, 760});
            QVERIFY(window != nullptr);
            auto* dialog =
                mainWindow->findChild<QQuickWindow*>(QStringLiteral("ssaSmokePreferencesDialog"));
            QVERIFY(dialog != nullptr);
            QVERIFY(QMetaObject::invokeMethod(dialog, "open"));
            QTRY_VERIFY_WITH_TIMEOUT(dialog->isExposed(), ssa::tests::windowExposeWaitMs());
            auto* tabs = findVisualChild(*dialog->contentItem(), QStringLiteral("preferencesTabs"));
            QVERIFY(tabs != nullptr);
            const auto clickAt = [dialog](const QQuickItem& item, const QPointF& point) {
                QTest::mouseClick(dialog, Qt::LeftButton, Qt::NoModifier,
                                  item.mapToScene(point).toPoint());
            };

            // Tabela: the rows per page of the search tab on screen, the pager's value.
            QVERIFY(tabs->setProperty("currentIndex", 2));
            auto* pageSize =
                findVisualChild(*dialog->contentItem(), QStringLiteral("preferencesPageSize"));
            QVERIFY(pageSize != nullptr);
            QTRY_VERIFY_WITH_TIMEOUT(pageSize->isVisible() && pageSize->width() > 0, 1000);
            // 0.9.107: the tab sits in a card like the others, so its rows take their places on
            // the next polish; the click below needs the spin box there.
            QVERIFY(QQuickTest::qWaitForPolish(dialog));
            auto* browse = viewModel.browse();
            QCOMPARE(pageSize->property("value").toInt(), browse->pageSize());
            const int before = browse->pageSize();
            // The up arrow sits in the top right corner of the spin box.
            clickAt(*pageSize, QPointF{pageSize->width() - 8, 4});
            QTRY_COMPARE_WITH_TIMEOUT(browse->pageSize(), before + 5, 1000);
            browse->setPageSize(100);
            QTRY_COMPARE_WITH_TIMEOUT(pageSize->property("value").toInt(), 100, 1000);

            // Atualizacao SAM: the same options as the SAM dialog, on the same model. Tab 4, "SAM",
            // since 2026-12-09 (owner: "Navegador do SAM" above it in one tab).
            QVERIFY(tabs->setProperty("currentIndex", 4));
            auto* sam = findVisualChild(*dialog->contentItem(),
                                        QStringLiteral("preferencesSamRefreshSettings"));
            QVERIFY(sam != nullptr);
            QTRY_VERIFY_WITH_TIMEOUT(sam->isVisible() && sam->height() > 0, 1000);
            auto* workflows = viewModel.actions()->workflows();
            auto* interval = findVisualChild(*sam, QStringLiteral("samIntervalSpinBox"));
            QVERIFY(interval != nullptr);
            QCOMPARE(interval->property("value").toInt(),
                     workflows->property("samIntervalMinutes").toInt());
            QVERIFY(workflows->setProperty("samIntervalMinutes", 45));
            QTRY_COMPARE_WITH_TIMEOUT(interval->property("value").toInt(), 45, 1000);
            QVERIFY(QMetaObject::invokeMethod(dialog, "close"));
        }

        void preferences_sam_tab_runs_the_refresh_only_when_enabled() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            ssa::presentation::MainViewModel viewModel(service, commands, preferences);
            const MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            const auto& mainWindow = harness.mainWindow;
            auto* window = harness.show({1180, 760});
            QVERIFY(window != nullptr);
            auto* dialog =
                mainWindow->findChild<QQuickWindow*>(QStringLiteral("ssaSmokePreferencesDialog"));
            QVERIFY(dialog != nullptr);
            QVERIFY(QMetaObject::invokeMethod(dialog, "open"));
            QTRY_VERIFY_WITH_TIMEOUT(dialog->isExposed(), ssa::tests::windowExposeWaitMs());
            auto* tabs = findVisualChild(*dialog->contentItem(), QStringLiteral("preferencesTabs"));
            QVERIFY(tabs != nullptr);
            // Tab 4, "SAM", since 2026-12-09.
            QVERIFY(tabs->setProperty("currentIndex", 4));

            // "Atualizar agora" sits in the tab, as in the SAM dialog, and follows the same switch.
            auto* refreshNow = findVisualChild(*dialog->contentItem(),
                                               QStringLiteral("preferencesSamRefreshNowButton"));
            QVERIFY(refreshNow != nullptr);
            QTRY_VERIFY_WITH_TIMEOUT(refreshNow->isVisible() && refreshNow->width() > 0, 1000);
            auto* sam = findVisualChild(*dialog->contentItem(),
                                        QStringLiteral("preferencesSamRefreshSettings"));
            QVERIFY(sam != nullptr);
            QVERIFY2(refreshNow->mapToScene({0, 0}).y() >= sam->mapToScene({0, sam->height()}).y(),
                     "button overlaps the SAM options");
            auto* workflows = viewModel.actions()->workflows();
            QVERIFY(workflows->setProperty("samRefreshEnabled", false));
            QTRY_VERIFY_WITH_TIMEOUT(!refreshNow->isEnabled(), 1000);
            QVERIFY(workflows->setProperty("samRefreshEnabled", true));
            QTRY_VERIFY_WITH_TIMEOUT(refreshNow->isEnabled(), 1000);
            QVERIFY(QMetaObject::invokeMethod(dialog, "close"));
        }

        // Owner 2026-12-10 (questionnaire P158, e, f, g and h): in Preferencias > Detalhes and >
        // SAM, and in the SAM window, a choice of a few values is a selection box, name left and
        // box right; "Campos" and "Largura dos detalhes" each hold the two options that locked
        // each other; the SAM interval shows its default, 30; no "scrap_report" on screen; the
        // window keeps the width of its tab bar and nothing is cut. The pictures are saved first
        // (p158 next to this test), for the owner's check.
        void preferences_details_and_sam_choices_are_selection_boxes() {
            const auto restoreFont =
                qScopeGuard([font = QGuiApplication::font()] { QGuiApplication::setFont(font); });
            QFont applicationFont;
            applicationFont.setFamilies({QStringLiteral("Segoe UI"), QStringLiteral("DejaVu Sans"),
                                         QStringLiteral("Arial")});
            applicationFont.setPointSize(9);
            QGuiApplication::setFont(applicationFont);
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            ssa::presentation::MainViewModel viewModel(service, commands, preferences);
            const MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            QVERIFY(harness.show({1180, 760}) != nullptr);
            auto* dialog = harness.mainWindow->findChild<QQuickWindow*>(
                QStringLiteral("ssaSmokePreferencesDialog"));
            QVERIFY(dialog != nullptr);
            QVERIFY(QMetaObject::invokeMethod(dialog, "open"));
            QTRY_VERIFY_WITH_TIMEOUT(dialog->isExposed(), ssa::tests::windowExposeWaitMs());
            auto* tabs = findVisualChild(*dialog->contentItem(), QStringLiteral("preferencesTabs"));
            QVERIFY(tabs != nullptr);
            const QDir folder(QCoreApplication::applicationDirPath());
            QVERIFY(folder.mkpath(QStringLiteral("p158")));
            const auto save = [&folder](QQuickWindow& shown, const QString& name) {
                if (!QQuickTest::qWaitForPolish(&shown)) {
                    return false;
                }
                // The arrows of the combo boxes are Canvas items, drawn after the window has shown
                // frames of its own: a window grabbed as it opened showed its boxes without
                // arrows. A window with nothing new to draw shows no frame, so a wait that ends
                // without one is no failure here; the picture is only for the eye.
                QSignalSpy frames(&shown, &QQuickWindow::frameSwapped);
                for (int frame = 0; frame < 3; ++frame) {
                    shown.requestUpdate();
                    static_cast<void>(frames.wait(300));
                }
                const auto image = shown.grabWindow();
                qInfo() << name << "window" << shown.size() << "image" << image.size();
                return !image.isNull() &&
                       image.save(folder.filePath(QStringLiteral("p158/") + name));
            };
            const auto named = [dialog](const char* name) {
                return findVisualChild(*dialog->contentItem(), QString::fromLatin1(name));
            };
            QVERIFY(tabs->setProperty("currentIndex", 1));
            QVERIFY(save(*dialog, QStringLiteral("preferencias-detalhes.png")));
            QVERIFY(tabs->setProperty("currentIndex", 4));
            QVERIFY(save(*dialog, QStringLiteral("preferencias-sam.png")));
            const int dialogWidth = dialog->width();
            QVERIFY(QMetaObject::invokeMethod(dialog, "close"));
            QVERIFY(QMetaObject::invokeMethod(harness.mainWindow.get(), "openSamRefreshDialog"));
            // UTF-8 escapes: MSVC reads the source without /utf-8.
            auto* samWindow = qobject_cast<QQuickWindow*>(
                waitForVisibleWindow(QString::fromUtf8("Atualiza\xC3\xA7\xC3\xA3o SAM")));
            QVERIFY(samWindow != nullptr);
            QVERIFY(save(*samWindow, QStringLiteral("janela-atualizacao-sam.png")));

            // The SAM window: both switches are Nao/Sim boxes of one width.
            auto* windowEnabled = findVisualChild(*samWindow->contentItem(),
                                                  QStringLiteral("samRefreshEnabledCheck"));
            auto* windowAuto =
                findVisualChild(*samWindow->contentItem(), QStringLiteral("samAutoRefreshCombo"));
            QVERIFY(windowEnabled != nullptr && windowAuto != nullptr);
            QCOMPARE(windowEnabled->property("count").toInt(), 2);
            QCOMPARE(windowAuto->width(), windowEnabled->width());
            samWindow->close();

            QVERIFY(QMetaObject::invokeMethod(dialog, "open"));
            QTRY_VERIFY_WITH_TIMEOUT(dialog->isExposed(), ssa::tests::windowExposeWaitMs());
            // The window is as wide as its tab bar, as before the boxes changed.
            QCOMPARE(dialog->width(), dialogWidth);
            QCOMPARE(dialog->width(), dialog->minimumWidth());
            QVERIFY(tabs->setProperty("currentIndex", 1));
            QVERIFY(QQuickTest::qWaitForPolish(dialog));
            auto* ui = viewModel.ui();
            const auto* options = named("detailsOptionsGrid");
            QVERIFY(options != nullptr);
            qInfo() << "Detalhes options" << options->implicitWidth() << "of"
                    << options->parentItem()->width();
            QVERIFY2(options->implicitWidth() <= options->parentItem()->width(),
                     qPrintable(QStringLiteral("top of Detalhes needs %1, has %2")
                                    .arg(options->implicitWidth())
                                    .arg(options->parentItem()->width())));
            // "Campos": the standard fields or the compact ones with their columns, on the keys
            // details_compact_fields and details_compact_columns as before.
            auto* fields = named("detailsFieldsCombo");
            QVERIFY(fields != nullptr);
            QCOMPARE(fields->property("count").toInt(), 4);
            QVERIFY(QMetaObject::invokeMethod(fields, "activated", Q_ARG(int, 3)));
            QVERIFY(ui->detailsCompactFields());
            QCOMPARE(ui->detailsCompactColumns(), 3);
            QCOMPARE(fields->property("currentIndex").toInt(), 3);
            QVERIFY(QMetaObject::invokeMethod(fields, "activated", Q_ARG(int, 0)));
            QVERIFY(!ui->detailsCompactFields());
            QCOMPARE(ui->detailsCompactColumns(), 3);
            QCOMPARE(fields->property("currentIndex").toInt(), 0);
            QVERIFY(QMetaObject::invokeMethod(fields, "activated", Q_ARG(int, 1)));
            QVERIFY(ui->detailsCompactFields());
            QCOMPARE(ui->detailsCompactColumns(), 0);
            // "Largura dos detalhes": fixed in px or a share of the window; both number boxes
            // stay open.
            auto* mode = named("detailsWidthModeCombo");
            auto* pixels = named("detailsWidthInput");
            auto* percent = named("detailsWidthPercentInput");
            QVERIFY(mode != nullptr && pixels != nullptr && percent != nullptr);
            QCOMPARE(mode->property("count").toInt(), 2);
            QVERIFY(QMetaObject::invokeMethod(mode, "activated", Q_ARG(int, 1)));
            QVERIFY(ui->detailsWidthFollowsWindow());
            QCOMPARE(mode->property("currentIndex").toInt(), 1);
            QVERIFY(QMetaObject::invokeMethod(mode, "activated", Q_ARG(int, 0)));
            QVERIFY(!ui->detailsWidthFollowsWindow());
            QCOMPARE(mode->property("currentIndex").toInt(), 0);
            QVERIFY(pixels->isEnabled() && percent->isEnabled());
            // The first three options: Nao/Sim.
            auto* relations = named("detailsRelationsShownCheck");
            QVERIFY(relations != nullptr);
            QCOMPARE(relations->property("count").toInt(), 2);
            QVERIFY(QMetaObject::invokeMethod(relations, "activated", Q_ARG(int, 0)));
            QVERIFY(!ui->detailsRelationsShown());
            QVERIFY(QMetaObject::invokeMethod(relations, "activated", Q_ARG(int, 1)));
            QVERIFY(ui->detailsRelationsShown());

            // SAM: the two switches are Nao/Sim boxes in the grid, as wide as "Pagina" and at the
            // x of the other boxes; "Executar automaticamente" waits for "Sim" in the first.
            QVERIFY(tabs->setProperty("currentIndex", 4));
            QVERIFY(QQuickTest::qWaitForPolish(dialog));
            auto* page = named("preferencesSamPageMode");
            auto* enabled = named("samRefreshEnabledCheck");
            auto* automatic = named("samAutoRefreshCombo");
            auto* interval = named("samIntervalSpinBox");
            auto* intervalDefault = named("samIntervalDefault");
            auto* folderField = named("samCollectorFolderField");
            QVERIFY(page != nullptr && enabled != nullptr && automatic != nullptr &&
                    interval != nullptr && intervalDefault != nullptr && folderField != nullptr);
            QCOMPARE(enabled->width(), page->width());
            QCOMPARE(automatic->width(), page->width());
            QCOMPARE(enabled->mapToScene({}).x(), page->mapToScene({}).x());
            QCOMPARE(automatic->mapToScene({}).x(), page->mapToScene({}).x());
            auto* workflows = viewModel.actions()->workflows();
            QVERIFY(workflows->setProperty("samRefreshEnabled", false));
            QTRY_VERIFY_WITH_TIMEOUT(!automatic->isEnabled(), 1000);
            QCOMPARE(enabled->property("currentIndex").toInt(), 0);
            QVERIFY(QMetaObject::invokeMethod(enabled, "activated", Q_ARG(int, 1)));
            QTRY_VERIFY_WITH_TIMEOUT(workflows->property("samRefreshEnabled").toBool(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(automatic->isEnabled(), 1000);
            // Item f, F2: 30 minutes by default (was 30000), written beside the box.
            QCOMPARE(interval->property("value").toInt(), 30);
            QCOMPARE(intervalDefault->property("text").toString(),
                     QString::fromUtf8("Padr\xC3\xA3o: 30"));
            QVERIFY(intervalDefault->mapToScene({}).x() >
                    interval->mapToScene({interval->width(), 0}).x());
            // Item g, G1: the internal name is off the example and the tip.
            const QQmlProperty tip(enabled, QStringLiteral("ToolTip.text"), qmlContext(enabled));
            QVERIFY(tip.isValid());
            QVERIFY(!tip.read().toString().contains(QStringLiteral("scrap_report")));
            QVERIFY(tip.read().toString().contains(QStringLiteral("senha, token ou segredo")));
            QVERIFY(!folderField->property("placeholderText")
                         .toString()
                         .contains(QStringLiteral("scrap")));
            QVERIFY(QMetaObject::invokeMethod(dialog, "close"));
        }

        void preferences_show_every_title_and_choice_whole() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            ssa::presentation::MainViewModel viewModel(service, commands, preferences);
            const MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            const auto& mainWindow = harness.mainWindow;
            QVERIFY(harness.show({1180, 760}) != nullptr);
            auto* dialog =
                mainWindow->findChild<QQuickWindow*>(QStringLiteral("ssaSmokePreferencesDialog"));
            QVERIFY(dialog != nullptr);
            QVERIFY(QMetaObject::invokeMethod(dialog, "open"));
            QTRY_VERIFY_WITH_TIMEOUT(dialog->isExposed(), ssa::tests::windowExposeWaitMs());
            // The smallest window is the hard case.
            dialog->resize(dialog->minimumSize());
            QTRY_COMPARE_WITH_TIMEOUT(dialog->size(), dialog->minimumSize(), 1000);
            QVERIFY(QQuickTest::qWaitForPolish(dialog));

            // Each title is whole, one after the other, and the last tab ends inside the bar. The
            // equal split of the bar drew the three long titles cropped over each other. The
            // titles are compared, not the tabs: the style overlaps the tab frames by one pixel.
            auto* tabs = findVisualChild(*dialog->contentItem(), QStringLiteral("preferencesTabs"));
            QVERIFY(tabs != nullptr);
            // 2026-12-09: seven tabs since "Analises" came in. When the screen is narrower than
            // the bar of whole titles (the 800 px offscreen screen) the window stops at the
            // screen and a title ends in "...", never over the next one (as tst_PreferencesWindow).
            // Owner 2026-12-10 (P158 i): the window is 800 px (was the bar of whole titles). Audit
            // 2026-12-10 (item 6): where the screen leaves the window its whole width, with the
            // Windows letter (the Linux DejaVu one is wider), every tab holds its whole title;
            // "..." only where the screen caps the window or on other systems.
#ifdef Q_OS_WIN
            const bool whole = dialog->width() >= dialog->property("windowWidth").toInt();
#else
            const bool whole = false;
#endif
            qreal previousRight = 0;
            qreal barEnd = 0;
            for (int index = 0; index < tabs->property("count").toInt(); ++index) {
                QQuickItem* tab = nullptr;
                QVERIFY(QMetaObject::invokeMethod(tabs, "itemAt", Q_RETURN_ARG(QQuickItem*, tab),
                                                  Q_ARG(int, index)));
                QVERIFY(tab != nullptr);
                const auto title = tab->property("text").toString();
                const auto* label = tab->property("contentItem").value<QQuickItem*>();
                QVERIFY2(label != nullptr, qPrintable(title));
                if (whole) {
                    QVERIFY2(tab->implicitWidth() <= tab->width(),
                             qPrintable(QStringLiteral("%1: tab %2, title %3")
                                            .arg(title)
                                            .arg(tab->width())
                                            .arg(tab->implicitWidth())));
                    QTRY_VERIFY2_WITH_TIMEOUT(label->width() >= label->implicitWidth(),
                                              qPrintable(title), 1000);
                } else {
                    QCOMPARE(label->property("elide").toInt(), int{Qt::ElideRight});
                }
                const qreal left = label->mapToItem(tabs, QPointF{}).x();
                QVERIFY2(left >= previousRight, qPrintable(title));
                previousRight = left + label->width();
                barEnd = tab->mapToItem(tabs, QPointF{}).x() + tab->width();
            }
            QVERIFY(barEnd > 0 && barEnd <= tabs->width());

            // Aparencia: each combo shows its longest choice whole.
            for (const auto* name : {"preferencesThemeCombo", "preferencesDensityCombo"}) {
                auto* combo = findVisualChild(*dialog->contentItem(), QString::fromLatin1(name));
                QVERIFY2(combo != nullptr, name);
                const auto* shown = combo->property("contentItem").value<QQuickItem*>();
                QVERIFY2(shown != nullptr, name);
                QTRY_VERIFY2_WITH_TIMEOUT(combo->width() > 0, name, 1000);
                const int count = combo->property("count").toInt();
                QVERIFY2(count > 1, name);
                // One width for the whole list: the box does not follow the choice on show.
                const qreal width = combo->width();
                for (int choice = 0; choice < count; ++choice) {
                    QVERIFY(combo->setProperty("currentIndex", choice));
                    QVERIFY(QQuickTest::qWaitForPolish(dialog));
                    QCOMPARE(combo->width(), width);
                    QVERIFY2(shown->implicitWidth() <= shown->width(),
                             qPrintable(QStringLiteral("%1 needs %2 and has %3")
                                            .arg(combo->property("displayText").toString())
                                            .arg(shown->implicitWidth())
                                            .arg(shown->width())));
                }
            }
            // The list names the densities in Portuguese; the stored values stay as they were.
            auto* density =
                findVisualChild(*dialog->contentItem(), QStringLiteral("preferencesDensityCombo"));
            QVERIFY(density->setProperty("currentIndex", 2));
            // With its accent since 2026-12-09 (owner: accents in every text on screen); UTF-8
            // escapes, MSVC reads the source without /utf-8.
            QCOMPARE(density->property("displayText").toString(),
                     QString::fromUtf8("Confort\xC3\xA1vel"));

            // Tabela: the width box of a column shows the widest width it accepts.
            QVERIFY(tabs->setProperty("currentIndex", 2));
            QQuickItem* widthSpin = nullptr;
            QTRY_VERIFY_WITH_TIMEOUT(
                (widthSpin = findVisualChild(*dialog->contentItem(),
                                             QStringLiteral("columnWidthSpin"))) != nullptr,
                1000);
            QVERIFY(widthSpin->property("to").toInt() >= 1000);
            QVERIFY(widthSpin->setProperty("value", widthSpin->property("to")));
            const auto* digits = widthSpin->property("contentItem").value<QQuickItem*>();
            QVERIFY(digits != nullptr);
            // One pixel of slack for a font whose digits are not all as wide as its 8.
            QTRY_VERIFY_WITH_TIMEOUT(digits->property("contentWidth").toReal() > 0 &&
                                         digits->width() + 1 >=
                                             digits->property("contentWidth").toReal(),
                                     1000);
            QVERIFY(QMetaObject::invokeMethod(dialog, "close"));
        }

        void preferences_window_stays_where_it_was_put_when_resized() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            ssa::presentation::MainViewModel viewModel(service, commands, preferences);
            const MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            const auto& mainWindow = harness.mainWindow;
            QVERIFY(harness.show({1180, 760}) != nullptr);
            auto* dialog =
                mainWindow->findChild<QQuickWindow*>(QStringLiteral("ssaSmokePreferencesDialog"));
            QVERIFY(dialog != nullptr);
            QVERIFY(QMetaObject::invokeMethod(dialog, "open"));
            QTRY_VERIFY_WITH_TIMEOUT(dialog->isExposed(), ssa::tests::windowExposeWaitMs());

            // Moved and then resized: bound to the screen center, the window jumped back to it
            // on every resize.
            const QPoint placed = dialog->position() + QPoint{40, 30};
            dialog->setPosition(placed);
            QTRY_COMPARE_WITH_TIMEOUT(dialog->position(), placed, 1000);
            const QSize grown = dialog->size() + QSize{60, 40};
            dialog->resize(grown);
            QTRY_COMPARE_WITH_TIMEOUT(dialog->size(), grown, 1000);
            QTest::qWait(50);
            QCOMPARE(dialog->position(), placed);

            // A minimized modal window would leave the main window blocked and out of reach.
            QVERIFY(!dialog->flags().testFlag(Qt::WindowMinimizeButtonHint));
            QVERIFY(QMetaObject::invokeMethod(dialog, "close"));
        }

        // 2026-12-03 (owner A21): was column_selector_popup_tracks_trigger_and_clamps_to_overlay.
        void column_selector_opens_as_a_dialog_window_over_the_main_window() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(
                std::make_shared<ssa::tests::presentation_smoke::CapturingImportPort>(), nullptr,
                nullptr,
                std::make_shared<ssa::tests::presentation_smoke::CapturingDerivadasPort>());
            ssa::presentation::MainViewModel viewModel(service, commands, preferences, nullptr,
                                                       workflows);
            const MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            auto* window = harness.show({1180, 760});
            QVERIFY(window != nullptr);
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.browse()->totalRows(), 1, 1000);
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.browse()->visibleColumns().empty(), 1000);

            auto* mainTable = window->findChild<QObject*>(QStringLiteral("mainSsaTable"));
            auto* popup = window->findChild<QObject*>(QStringLiteral("columnSelectorPopup"));
            QVERIFY(mainTable != nullptr);
            QVERIFY(popup != nullptr);
            auto* mainTableItem = qobject_cast<QQuickItem*>(mainTable);
            QVERIFY(mainTableItem != nullptr);
            struct HeaderMenuHandles final {
                QPointer<QQuickItem> cell;
                QPointer<QObject> menu;
            };
            const auto locateHeaderMenu = [&](const QString& columnKey =
                                                  QStringLiteral("numero_ssa")) {
                QVariant headerCellValue;
                HeaderMenuHandles handles;
                if (!QMetaObject::invokeMethod(mainTable, "headerCellForSmoke",
                                               Q_RETURN_ARG(QVariant, headerCellValue),
                                               Q_ARG(QVariant, columnKey))) {
                    return handles;
                }
                handles.cell = qobject_cast<QQuickItem*>(qvariant_cast<QObject*>(headerCellValue));
                if (handles.cell) {
                    handles.menu =
                        qvariant_cast<QObject*>(handles.cell->property("contextMenuForSmoke"));
                }
                return handles;
            };
            const auto openHeaderMenu = [&](const HeaderMenuHandles& handles) {
                const auto center = handles.cell->mapToItem(
                    window->contentItem(),
                    QPointF{handles.cell->width() / 2.0, handles.cell->height() / 2.0});
                QTest::mouseClick(window, Qt::RightButton, Qt::NoModifier, center.toPoint());
            };
            const auto clickMenuAction = [&](QQuickItem* action) {
                const auto center = action->mapToItem(
                    window->contentItem(), QPointF{action->width() / 2.0, action->height() / 2.0});
                QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, center.toPoint());
            };
            // The table lays itself out again a moment after a page arrives (relayoutTimer of
            // SsaTable.qml), and a click on a menu opened in between is lost: with the first page
            // arriving after the window, 8 of 8 runs failed without this wait and 0 of 8 with it
            // (P194, package run of 2026-12-25).
            QVERIFY(mainTable->property("relayoutPendingForSmoke").isValid());
            const auto headerAtRest = [&] {
                return !viewModel.browse()->status()->loading() &&
                       !mainTable->property("relayoutPendingForSmoke").toBool() &&
                       QQuickTest::qWaitForPolish(window);
            };
            constexpr int kHeaderRestBaseMs = 1000;
            const int headerRestWaitMs = ssa::tests::measuredWaitMs(kHeaderRestBaseMs);
            QTRY_VERIFY_WITH_TIMEOUT(headerAtRest(), headerRestWaitMs);
            auto headerHandles = locateHeaderMenu();
            QTRY_VERIFY_WITH_TIMEOUT((!(headerHandles = locateHeaderMenu()).cell.isNull() &&
                                      !headerHandles.menu.isNull()),
                                     1000);
            // The header Row places its cells on the next polish; before that all sit at x=0.
            QVERIFY(QQuickTest::qWaitForPolish(window));
            openHeaderMenu(headerHandles);
            QTRY_VERIFY_WITH_TIMEOUT(headerHandles.menu->property("visible").toBool(), 1000);

            auto* cellMenu = window->findChild<QObject*>(QStringLiteral("cellContextMenu"));
            auto* cellAction =
                window->findChild<QQuickItem*>(QStringLiteral("cellConfigureColumnsAction"));
            auto* copyCellAction = window->findChild<QQuickItem*>(QStringLiteral("copyCellAction"));
            auto* copyRowAction = window->findChild<QQuickItem*>(QStringLiteral("copyRowAction"));
            auto* copySsaAction = window->findChild<QQuickItem*>(QStringLiteral("copySsaAction"));
            auto* copyGraphAction =
                window->findChild<QQuickItem*>(QStringLiteral("copyGraphAction"));
            auto* openSamAction = window->findChild<QQuickItem*>(QStringLiteral("openSamAction"));
            auto* openDetailsAction =
                window->findChild<QQuickItem*>(QStringLiteral("openDetailsAction"));
            QPointer<QQuickItem> filterColumnAction =
                headerHandles.menu->findChild<QQuickItem*>(QStringLiteral("filterColumnAction"));
            QPointer<QQuickItem> hideColumnAction =
                headerHandles.menu->findChild<QQuickItem*>(QStringLiteral("hideColumnAction"));
            QPointer<QQuickItem> resetSortAction =
                headerHandles.menu->findChild<QQuickItem*>(QStringLiteral("resetSortAction"));
            QPointer<QQuickItem> headerConfigureColumnsAction =
                headerHandles.menu->findChild<QQuickItem*>(
                    QStringLiteral("headerConfigureColumnsAction"));
            QVERIFY(!filterColumnAction.isNull());
            QVERIFY(cellMenu != nullptr);
            QVERIFY(cellAction != nullptr);
            QVERIFY(copyCellAction != nullptr);
            QVERIFY(copyRowAction != nullptr);
            QVERIFY(copySsaAction != nullptr);
            QVERIFY(copyGraphAction != nullptr);
            QVERIFY(openSamAction != nullptr);
            QVERIFY(openDetailsAction != nullptr);
            QVERIFY(hideColumnAction != nullptr);
            QVERIFY(resetSortAction != nullptr);
            QVERIFY(headerConfigureColumnsAction != nullptr);

            QCOMPARE(copyCellAction->property("actionId").toString(), QString("copy_cell"));
            QCOMPARE(copyRowAction->property("actionId").toString(), QString("copy_row"));
            QCOMPARE(copySsaAction->property("actionId").toString(), QString("copy_ssa"));
            QCOMPARE(copyGraphAction->property("actionId").toString(), QString("copy_graph_svg"));
            QCOMPARE(openSamAction->property("actionId").toString(), QString("open_sam"));
            QCOMPARE(openDetailsAction->property("actionId").toString(), QString("open_details"));
            QCOMPARE(filterColumnAction->property("actionId").toString(), QString("filter_column"));
            QCOMPARE(hideColumnAction->property("actionId").toString(), QString("hide_column"));
            QCOMPARE(resetSortAction->property("actionId").toString(), QString("reset_sort"));
            QCOMPARE(headerConfigureColumnsAction->property("actionId").toString(),
                     QString("configure_columns_from_header"));

            const auto focusRequest = viewModel.browse()->filters()->focusColumnRequest();
            clickMenuAction(filterColumnAction);
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.browse()->filters()->focusColumnRequest(),
                                      focusRequest + 1, 1000);
            QCOMPARE(viewModel.browse()->filters()->columnKey(), QString("numero_ssa"));
            QTRY_VERIFY_WITH_TIMEOUT(headerHandles.menu.isNull() ||
                                         !headerHandles.menu->property("visible").toBool(),
                                     1000);

            mainTable->setProperty("contextCellText", QString{});
            mainTable->setProperty("contextSsaNumber", QString{});
            QVERIFY(!copyCellAction->isEnabled());
            QVERIFY(!openDetailsAction->isEnabled());

            QSignalSpy copySpy(mainTable, SIGNAL(copyTextRequested(QString)));
            const auto triggerCopyAction = [&](QQuickItem* action, const char* property,
                                               const QString& value) {
                mainTable->setProperty(property, value);
                cellMenu->setProperty("x", 900);
                cellMenu->setProperty("y", 100);
                QVERIFY(QMetaObject::invokeMethod(cellMenu, "popup"));
                QTRY_VERIFY_WITH_TIMEOUT(action->isVisible(), 1000);
                const int expectedCount = copySpy.count() + 1;
                const auto actionCenter = action->mapToItem(
                    window->contentItem(), QPointF{action->width() / 2, action->height() / 2});
                QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, actionCenter.toPoint());
                QTRY_COMPARE_WITH_TIMEOUT(copySpy.count(), expectedCount, 1000);
                QCOMPARE(copySpy.back().at(0).toString(), value);
            };
            triggerCopyAction(copyCellAction, "contextCellText", QStringLiteral("cell value"));
            triggerCopyAction(copyRowAction, "contextRowText", QStringLiteral("row value"));
            triggerCopyAction(copySsaAction, "contextSsaNumber", QStringLiteral("202600001"));

            viewModel.browse()->selectRow(0);
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.browse()->currentRow(), 0, 1000);

            QVariant firstCellCenterValue;
            QVERIFY(QMetaObject::invokeMethod(mainTable, "firstCellCenterForSmoke",
                                              Q_RETURN_ARG(QVariant, firstCellCenterValue)));
            const auto firstCellCenter = firstCellCenterValue.toPointF();
            QVERIFY(firstCellCenter.x() >= 0.0);
            const auto firstCellCenterInWindow =
                mainTableItem->mapToItem(window->contentItem(), firstCellCenter);
            QTest::mouseClick(window, Qt::RightButton, Qt::NoModifier,
                              firstCellCenterInWindow.toPoint());
            QTRY_VERIFY_WITH_TIMEOUT(cellMenu->property("visible").toBool(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(copyGraphAction->isEnabled(), 1000);
            clickMenuAction(copyGraphAction);
            QTRY_COMPARE_WITH_TIMEOUT(QGuiApplication::clipboard()->text(),
                                      viewModel.browse()->details()->graphModel()->svg(), 1000);

            const auto commandCount = commands->commands().size();
            QVERIFY(QMetaObject::invokeMethod(openSamAction, "triggered"));
            QTRY_COMPARE_WITH_TIMEOUT(commands->commands().size(), commandCount + 1, 1000);
            QCOMPARE(commands->commands().back().kind, ssa::ports::ExternalCommandKind::OpenSsa);
            QCOMPARE(
                QString::fromStdString(commands->commands().back().parameters.at("ssa_number")),
                QStringLiteral("202500001"));

            QVERIFY(QMetaObject::invokeMethod(openDetailsAction, "triggered"));
            auto* detailsWindow = waitForVisibleWindow(QStringLiteral("Detalhes da SSA"));
            QVERIFY(detailsWindow != nullptr);
            detailsWindow->close();

            viewModel.browse()->sortByColumn(1);
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.browse()->sortColumnKey().isEmpty(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(headerAtRest(), headerRestWaitMs);
            QTRY_VERIFY_WITH_TIMEOUT((!(headerHandles = locateHeaderMenu()).cell.isNull() &&
                                      !headerHandles.menu.isNull()),
                                     1000);
            resetSortAction =
                headerHandles.menu->findChild<QQuickItem*>(QStringLiteral("resetSortAction"));
            QVERIFY(!resetSortAction.isNull());
            QVERIFY(QMetaObject::invokeMethod(headerHandles.menu, "popup"));
            QTRY_VERIFY_WITH_TIMEOUT(headerHandles.menu->property("visible").toBool(), 1000);
            clickMenuAction(resetSortAction);
            QTRY_VERIFY_WITH_TIMEOUT(viewModel.browse()->sortColumnKey().isEmpty(), 1000);
            auto* preferenceFlow = qobject_cast<ssa::presentation::MainPreferenceFlowCoordinator*>(
                viewModel.preferenceFlow());
            QVERIFY(preferenceFlow != nullptr);
            auto* preferencesCoordinator =
                viewModel.findChild<ssa::presentation::UserPreferencesCoordinator*>();
            QVERIFY(preferencesCoordinator != nullptr);
            preferenceFlow->saveNowOrSchedule();
            QTRY_VERIFY_WITH_TIMEOUT(!preferencesCoordinator->running(), 1000);
            const auto saveCountBeforeHide = preferences->saveCount();

            QTRY_VERIFY_WITH_TIMEOUT(headerAtRest(), headerRestWaitMs);
            QTRY_VERIFY_WITH_TIMEOUT((!(headerHandles = locateHeaderMenu()).cell.isNull() &&
                                      !headerHandles.menu.isNull()),
                                     1000);
            headerConfigureColumnsAction = headerHandles.menu->findChild<QQuickItem*>(
                QStringLiteral("headerConfigureColumnsAction"));
            QVERIFY(!headerConfigureColumnsAction.isNull());
            QVERIFY(QMetaObject::invokeMethod(headerHandles.menu, "popup"));
            QTRY_VERIFY_WITH_TIMEOUT(headerHandles.menu->property("visible").toBool(), 1000);
            clickMenuAction(headerConfigureColumnsAction);
            QTRY_VERIFY_WITH_TIMEOUT(popup->property("visible").toBool(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(headerHandles.menu.isNull() ||
                                         !headerHandles.menu->property("visible").toBool(),
                                     1000);
            QVERIFY(QMetaObject::invokeMethod(popup, "close"));

            const auto visibleColumnsBeforeHide = viewModel.browse()->visibleColumns().size();
            // numero_ssa is the row identity and cannot be hidden; hide another column.
            QTRY_VERIFY_WITH_TIMEOUT(headerAtRest(), headerRestWaitMs);
            QTRY_VERIFY_WITH_TIMEOUT(
                (!(headerHandles = locateHeaderMenu(QStringLiteral("situacao"))).cell.isNull() &&
                 !headerHandles.menu.isNull()),
                1000);
            hideColumnAction =
                headerHandles.menu->findChild<QQuickItem*>(QStringLiteral("hideColumnAction"));
            QVERIFY(!hideColumnAction.isNull());
            QVERIFY(QMetaObject::invokeMethod(headerHandles.menu, "popup"));
            QTRY_VERIFY_WITH_TIMEOUT(headerHandles.menu->property("visible").toBool(), 1000);
            clickMenuAction(hideColumnAction);
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.browse()->visibleColumns().size(),
                                      visibleColumnsBeforeHide - 1, 1000);
            QTRY_COMPARE_WITH_TIMEOUT(preferences->saveCount(), saveCountBeforeHide + 1, 1000);

            cellMenu->setProperty("x", 900);
            cellMenu->setProperty("y", 100);
            QVERIFY(QMetaObject::invokeMethod(cellMenu, "popup"));
            QTRY_VERIFY_WITH_TIMEOUT(cellMenu->property("visible").toBool(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(cellAction->isVisible(), 1000);
            const auto cellActionCenter = cellAction->mapToItem(
                window->contentItem(), QPointF{cellAction->width() / 2, cellAction->height() / 2});
            QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, cellActionCenter.toPoint());
            QTRY_VERIFY_WITH_TIMEOUT(popup->property("visible").toBool(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(!cellMenu->property("visible").toBool(), 1000);
            QVERIFY(QMetaObject::invokeMethod(popup, "close"));
            QTRY_VERIFY_WITH_TIMEOUT(!popup->property("visible").toBool(), 1000);

            QQuickItem trigger(window->contentItem());
            trigger.setX(1040);
            trigger.setY(120);
            trigger.setWidth(100);
            trigger.setHeight(30);
            const QVariant triggerArgument = QVariant::fromValue<QObject*>(&trigger);
            QVERIFY(QMetaObject::invokeMethod(mainTable, "configureColumnsRequested",
                                              Q_ARG(QVariant, triggerArgument)));
            QTRY_VERIFY_WITH_TIMEOUT(popup->property("visible").toBool(), 1000);

            // 2026-12-03 (owner A21): was the popup in the overlay, right-aligned to the trigger
            // and following it on resize. Now a dialog window of its own over the main window,
            // with the native close button; it no longer follows the menu item nor the window size.
            auto* selectorWindow = qobject_cast<QQuickWindow*>(popup);
            QVERIFY(selectorWindow != nullptr);
            QVERIFY(selectorWindow->transientParent() == window);
            QCOMPARE(selectorWindow->title(), QStringLiteral("Alterar colunas vis\u00EDveis"));
            QVERIFY(selectorWindow->flags().testFlag(Qt::Dialog));
            QVERIFY(selectorWindow->flags().testFlag(Qt::WindowCloseButtonHint));
            QCOMPARE(selectorWindow->modality(), Qt::NonModal);
            QVERIFY(window->screen()->availableGeometry().contains(selectorWindow->geometry()));
            const auto openedAt = selectorWindow->geometry();
            window->resize(1500, 900);
            QTRY_COMPARE_WITH_TIMEOUT(window->width(), 1500, 1000);
            QCOMPARE(selectorWindow->geometry(), openedAt);
            QVERIFY(QMetaObject::invokeMethod(popup, "close"));
            QTRY_VERIFY_WITH_TIMEOUT(!popup->property("visible").toBool(), 1000);
            window->hide();
        }

        // The owner asked for table gestures on 2026-12-02 (P145); which click does what is a
        // design choice 2026-12-03, not asked to the owner: in a build with the SAM tabs a click
        // on the SSA number copies it, a double click opens the SSA in a SAM tab, and the browser
        // is a second cell menu item.
        void ssa_number_click_copies_and_double_click_opens_a_sam_tab() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            ssa::presentation::MainViewModel viewModel(service, commands, preferences, nullptr,
                                                       nullptr, nullptr, nullptr, nullptr, nullptr,
                                                       nullptr, nullptr, {}, true, nullptr, nullptr,
                                                       std::make_shared<const EverySsaSamSite>(),
                                                       std::make_shared<DiscardingSamSavedFiles>());
            QVERIFY(viewModel.actions()->samPage()->available());
            MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            auto* window = harness.show({1180, 760});
            QVERIFY(window != nullptr);
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.browse()->totalRows(), 1, 1000);

            QQmlComponent recordingSamArea(&harness.engine);
            recordingSamArea.setData(kRecordingSamAreaQml,
                                     QUrl(QStringLiteral("inmemory:/RecordingSamArea.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(recordingSamArea.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
            QVERIFY2(recordingSamArea.isReady(), qPrintable(recordingSamArea.errorString()));
            auto* samAreaLoader = window->findChild<QObject*>(QStringLiteral("samAreaLoader"));
            QVERIFY(samAreaLoader != nullptr);
            samAreaLoader->setProperty("sourceComponent", QVariant::fromValue(&recordingSamArea));
            QTRY_VERIFY_WITH_TIMEOUT(
                qvariant_cast<QObject*>(window->property("samArea")) != nullptr, 1000);
            QPointer<QObject> samArea = qvariant_cast<QObject*>(window->property("samArea"));

            auto* mainTable = window->findChild<QQuickItem*>(QStringLiteral("mainSsaTable"));
            QVERIFY(mainTable != nullptr);
            QVERIFY(mainTable->property("internalBrowserAvailable").toBool());
            QVERIFY(QQuickTest::qWaitForPolish(window));
            QVariant firstCellCenter;
            QTRY_VERIFY_WITH_TIMEOUT(
                QMetaObject::invokeMethod(mainTable, "firstCellCenterForSmoke",
                                          Q_RETURN_ARG(QVariant, firstCellCenter)) &&
                    firstCellCenter.toPointF().x() >= 0.0,
                1000);
            const auto numberCell =
                mainTable->mapToItem(window->contentItem(), firstCellCenter.toPointF()).toPoint();
            const QString ssaNumber = QStringLiteral("202500001");
            const QString ssaPage =
                QStringLiteral("https://sam.example/SAM_SMA/SSAPublicView.aspx?SerialNumber=") +
                ssaNumber;
            const auto commandCount = commands->commands().size();

            QGuiApplication::clipboard()->clear();
            QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, numberCell);
            QTRY_COMPARE_WITH_TIMEOUT(QGuiApplication::clipboard()->text(), ssaNumber, 1000);
            QCOMPARE(viewModel.browse()->currentRow(), 0);
            QCOMPARE(samArea->property("openCount").toInt(), 0);
            QCOMPARE(commands->commands().size(), commandCount);

            QTest::mouseDClick(window, Qt::LeftButton, Qt::NoModifier, numberCell);
            QTRY_COMPARE_WITH_TIMEOUT(samArea->property("openCount").toInt(), 1, 1000);
            QCOMPARE(samArea->property("lastOpened").toString(), ssaPage);
            QCOMPARE(commands->commands().size(), commandCount);

            auto* openInProgram = window->findChild<QQuickItem*>(QStringLiteral("openSamAction"));
            auto* openInBrowser =
                window->findChild<QQuickItem*>(QStringLiteral("openSamExternalAction"));
            QVERIFY(openInProgram != nullptr);
            QVERIFY(openInBrowser != nullptr);
            // 2026-12-03 (owner A18): the entry is named "Abrir no SAM".
            QCOMPARE(openInProgram->property("text").toString(), QStringLiteral("Abrir no SAM"));

            QVERIFY(QMetaObject::invokeMethod(openInBrowser, "triggered"));
            QTRY_COMPARE_WITH_TIMEOUT(commands->commands().size(), commandCount + 1, 1000);
            QCOMPARE(commands->commands().back().kind, ssa::ports::ExternalCommandKind::OpenSsa);
            QCOMPARE(
                QString::fromStdString(commands->commands().back().parameters.at("ssa_number")),
                ssaNumber);
            QCOMPARE(samArea->property("openCount").toInt(), 1);

            QVERIFY(QMetaObject::invokeMethod(openInProgram, "triggered"));
            QTRY_COMPARE_WITH_TIMEOUT(samArea->property("openCount").toInt(), 2, 1000);
            QCOMPARE(samArea->property("lastOpened").toString(), ssaPage);
            QCOMPARE(commands->commands().size(), commandCount + 1);

            samAreaLoader->setProperty("sourceComponent", QVariant{});
            window->hide();
        }

        // P153: the first SAM menu entry (owner 2026-12-07) opens the SAM home in a tab of the
        // program and does not go to the system browser. Owner 2026-12-08 (item 26): the
        // Ctrl+Shift+S shortcut is gone, and so is its part of this test; the slot keeps its name.
        void sam_menu_first_entry_and_shortcut_open_the_sam_home_in_a_tab() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            ssa::presentation::MainViewModel viewModel(service, commands, preferences, nullptr,
                                                       nullptr, nullptr, nullptr, nullptr, nullptr,
                                                       nullptr, nullptr, {}, true, nullptr, nullptr,
                                                       std::make_shared<const EverySsaSamSite>(),
                                                       std::make_shared<DiscardingSamSavedFiles>());
            QVERIFY(viewModel.actions()->samPage()->available());
            MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            auto* window = harness.show({1180, 760});
            QVERIFY(window != nullptr);

            QQmlComponent recordingSamArea(&harness.engine);
            recordingSamArea.setData(kRecordingSamAreaQml,
                                     QUrl(QStringLiteral("inmemory:/RecordingSamArea.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(recordingSamArea.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
            QVERIFY2(recordingSamArea.isReady(), qPrintable(recordingSamArea.errorString()));
            auto* samAreaLoader = window->findChild<QObject*>(QStringLiteral("samAreaLoader"));
            QVERIFY(samAreaLoader != nullptr);
            samAreaLoader->setProperty("sourceComponent", QVariant::fromValue(&recordingSamArea));
            QTRY_VERIFY_WITH_TIMEOUT(
                qvariant_cast<QObject*>(window->property("samArea")) != nullptr, 1000);
            QPointer<QObject> samArea = qvariant_cast<QObject*>(window->property("samArea"));
            const QString home = viewModel.actions()->samPage()->homeUrl().toString();
            QVERIFY(!home.isEmpty());
            const auto commandCount = commands->commands().size();

            auto* firstEntry =
                window->findChild<QQuickItem*>(QStringLiteral("openSamProgramMenuItem"));
            QVERIFY(firstEntry != nullptr);
            QCOMPARE(firstEntry->property("text").toString(),
                     QStringLiteral("Abrir SAM no programa"));
            QVERIFY(QMetaObject::invokeMethod(firstEntry, "triggered"));
            QTRY_COMPARE_WITH_TIMEOUT(samArea->property("openCount").toInt(), 1, 1000);
            QCOMPARE(samArea->property("lastOpened").toString(), home);
            QCOMPARE(commands->commands().size(), commandCount);

            samAreaLoader->setProperty("sourceComponent", QVariant{});
            window->hide();
        }

        void checkable_menu_entry_lines_up_with_the_entries_around_it() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            ssa::presentation::MainViewModel viewModel(service, commands, preferences);
            const MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            const auto& mainWindow = harness.mainWindow;
            auto* window = harness.show({1180, 760});
            QVERIFY(window != nullptr);
            auto* viewMenu = mainWindow->findChild<QObject*>(QStringLiteral("viewMenu"));
            auto* plain =
                mainWindow->findChild<QQuickItem*>(QStringLiteral("freezeSearchMenuItem"));
            auto* checkable =
                mainWindow->findChild<QQuickItem*>(QStringLiteral("toggleDetailsMenuItem"));
            QVERIFY(viewMenu != nullptr && plain != nullptr && checkable != nullptr);
            QVERIFY(QMetaObject::invokeMethod(viewMenu, "popup"));
            QTRY_VERIFY_WITH_TIMEOUT(checkable->isVisible() && checkable->width() > 0, 1000);

            // The label starts where the label of a plain entry starts: the box of the style
            // pushed only the checkable label to the right.
            const auto* label = checkable->property("contentItem").value<QQuickItem*>();
            const auto* plainLabel = plain->property("contentItem").value<QQuickItem*>();
            QVERIFY(label != nullptr && plainLabel != nullptr);
            const auto textLeft = [](const QQuickItem& text) {
                return text.mapToScene(QPointF{}).x() + text.property("leftPadding").toReal();
            };
            QCOMPARE(textLeft(*label), textLeft(*plainLabel));

            // Owner 2026-12-03 (A06): the details entry has no check box; the box checks moved to
            // check_menu_entry_box_sits_inside_the_row_after_the_text, on the SAM menu.
            const auto* box = findVisualChild(*checkable, QStringLiteral("checkMenuItemBox"));
            QVERIFY(box == nullptr);

            // A click on the entry shows or hides the details, and the text follows.
            const bool shown = viewModel.ui()->detailsVisible();
            const auto detailsText = [](const bool visible) {
                return visible ? QStringLiteral("Ocultar detalhes das SSAs")
                               : QStringLiteral("Exibir detalhes das SSAs");
            };
            QCOMPARE(checkable->property("text").toString(), detailsText(shown));
            QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier,
                              checkable->mapToScene(checkable->boundingRect().center()).toPoint());
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.ui()->detailsVisible(), !shown, 1000);
            QCOMPARE(checkable->property("text").toString(), detailsText(!shown));
        }

        void main_window_menus_dialogs_and_cancel_with_running_work() {
            QGuiApplication::setApplicationVersion(QStringLiteral("9.8.7-test"));
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            auto importPort =
                std::make_shared<ssa::tests::presentation_smoke::CapturingImportPort>();
            auto derivadasPort =
                std::make_shared<ssa::tests::presentation_smoke::CapturingDerivadasPort>();
            derivadasPort->setLegacySpreadsheetConverterAvailable(false);
            auto maintenancePort =
                std::make_shared<ssa::tests::presentation_smoke::CapturingMaintenancePort>();
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(
                importPort, nullptr, maintenancePort, derivadasPort);
            ssa::presentation::MainViewModel viewModel(service, commands, preferences, nullptr,
                                                       workflows);
            // A failed check must not leave the held rescan blocking the teardown.
            struct ReleaseHeldRescans final {
                ssa::tests::presentation_smoke::CapturingImportPort& port;
                ~ReleaseHeldRescans() {
                    port.holdRescans(false);
                }
            } releaseHeldRescans{*importPort};
            const MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            const auto& mainWindow = harness.mainWindow;
            auto* quickWindow = qobject_cast<QQuickWindow*>(mainWindow.get());
            QVERIFY(quickWindow != nullptr);
            const auto expectedTitle = QStringLiteral("Consulta Rapida de SSAs v9.8.7-test - ") +
                                       viewModel.actions()->currentWeek()->value();
            QTRY_COMPARE_WITH_TIMEOUT(quickWindow->title(), expectedTitle, 1000);
            quickWindow->show();
            QTRY_VERIFY_WITH_TIMEOUT(quickWindow->isExposed(), ssa::tests::windowExposeWaitMs());
            const auto menuBarItemFor = [&](const QString& text) {
                for (auto* item : quickWindow->findChildren<QQuickItem*>()) {
                    if (item->isVisible() && item->property("text").toString() == text &&
                        item->y() < quickWindow->height() / 2.0) {
                        return item;
                    }
                }
                return static_cast<QQuickItem*>(nullptr);
            };
            const auto clickItem = [&](QQuickItem& item) {
                const auto center = item.mapToItem(
                    quickWindow->contentItem(), QPointF{item.width() / 2.0, item.height() / 2.0});
                QTest::mouseClick(quickWindow, Qt::LeftButton, Qt::NoModifier, center.toPoint());
            };

            viewModel.logs()->append(
                QStringLiteral("Error"), QStringLiteral("Workflow"),
                QStringLiteral("Falha de importacao"),
                QStringLiteral("invalid integer value for column numero_desvios"));
            auto* maintenanceMenu =
                mainWindow->findChild<QObject*>(QStringLiteral("maintenanceMenu"));
            auto* openLogHistory =
                mainWindow->findChild<QQuickItem*>(QStringLiteral("openLogHistoryMenuItem"));
            QVERIFY(maintenanceMenu != nullptr);
            QVERIFY(openLogHistory != nullptr);
            QVERIFY(QMetaObject::invokeMethod(maintenanceMenu, "popup"));
            QTRY_VERIFY_WITH_TIMEOUT(openLogHistory->isVisible(), 1000);
            const auto logActionCenter = openLogHistory->mapToItem(
                quickWindow->contentItem(),
                QPointF{openLogHistory->width() / 2.0, openLogHistory->height() / 2.0});
            QTest::mouseClick(quickWindow, Qt::LeftButton, Qt::NoModifier,
                              logActionCenter.toPoint());

            auto* logWindow =
                waitForVisibleWindow(QStringLiteral("Hist\u00F3rico de logs e erros"));
            QVERIFY(logWindow != nullptr);
            auto* logDetail = logWindow->findChild<QQuickItem*>(QStringLiteral("logHistoryDetail"));
            auto* copySelected =
                logWindow->findChild<QQuickItem*>(QStringLiteral("copySelectedLogButton"));
            QVERIFY(logDetail != nullptr);
            QVERIFY(copySelected != nullptr);
            QTRY_VERIFY_WITH_TIMEOUT(
                logDetail->property("text").toString().contains(QStringLiteral("numero_desvios")),
                1000);
            const auto copyCenter = copySelected->mapToItem(
                qobject_cast<QQuickWindow*>(logWindow)->contentItem(),
                QPointF{copySelected->width() / 2.0, copySelected->height() / 2.0});
            QTest::mouseClick(logWindow, Qt::LeftButton, Qt::NoModifier, copyCenter.toPoint());
            QTRY_VERIFY_WITH_TIMEOUT(
                QGuiApplication::clipboard()->text().contains(QStringLiteral("numero_desvios")),
                1000);
            const auto logImage = qobject_cast<QQuickWindow*>(logWindow)->grabWindow();
            QVERIFY(!logImage.isNull());
            QVERIFY(logImage.save(QDir(QCoreApplication::applicationDirPath())
                                      .filePath(QStringLiteral("log-history-dialog.png"))));
            logWindow->close();

            auto* statusText =
                mainWindow->findChild<QQuickItem*>(QStringLiteral("statusMessageText"));
            QVERIFY(statusText != nullptr);
            QVERIFY(statusText->property("readOnly").toBool());
            QVERIFY(statusText->property("selectByMouse").toBool());

            QVERIFY(dialogCanOpenCloseAndReopen(*mainWindow, "openHelpDialog",
                                                QStringLiteral("Ajuda")));
            QVERIFY(dialogCanOpenCloseAndReopen(*mainWindow, "openAboutDialog",
                                                QStringLiteral("Sobre")));
            QVERIFY(dialogCanOpenCloseAndReopen(*mainWindow, "openSamRefreshDialog",
                                                QStringLiteral("Atualiza\u00E7\u00E3o SAM")));

            auto* openDatabase =
                mainWindow->findChild<QQuickItem*>(QStringLiteral("openDatabaseMenuItem"));
            QVERIFY(openDatabase != nullptr);
            auto* fileMenuBarItem = menuBarItemFor(QStringLiteral("Arquivo"));
            QVERIFY(fileMenuBarItem != nullptr);
            clickItem(*fileMenuBarItem);
            QTRY_VERIFY_WITH_TIMEOUT(openDatabase->isVisible(), 1000);
            clickItem(*openDatabase);
            auto* databaseDialog =
                mainWindow->findChild<QObject*>(QStringLiteral("databaseFileDialog"));
            QVERIFY(databaseDialog != nullptr);
            QTRY_VERIFY_WITH_TIMEOUT(databaseDialog->property("visible").toBool(), 1000);
            QVERIFY(QMetaObject::invokeMethod(databaseDialog, "close"));
            QTRY_VERIFY_WITH_TIMEOUT(!databaseDialog->property("visible").toBool(), 1000);

            auto* openImportData =
                mainWindow->findChild<QQuickItem*>(QStringLiteral("openImportDataMenuItem"));
            QVERIFY(openImportData != nullptr);
            auto* importMenuBarItem = menuBarItemFor(QStringLiteral("Importa\u00E7\u00E3o"));
            QVERIFY(importMenuBarItem != nullptr);
            clickItem(*importMenuBarItem);
            QTRY_VERIFY_WITH_TIMEOUT(openImportData->isVisible(), 1000);
            clickItem(*openImportData);
            auto* importDataDialog =
                mainWindow->findChild<QObject*>(QStringLiteral("importDataFileDialog"));
            QVERIFY(importDataDialog != nullptr);
            QTRY_VERIFY_WITH_TIMEOUT(importDataDialog->property("visible").toBool(), 1000);
            QCOMPARE(importDataDialog->property("title").toString(),
                     QStringLiteral("Importar XLSX externo"));
            QCOMPARE(importDataDialog->property("nameFilters").toStringList(),
                     QStringList{QStringLiteral("Planilhas XLSX (*.xlsx)")});
            QVERIFY(QMetaObject::invokeMethod(importDataDialog, "close"));
            QTRY_VERIFY_WITH_TIMEOUT(!importDataDialog->property("visible").toBool(), 1000);

            auto* exportResults =
                mainWindow->findChild<QQuickItem*>(QStringLiteral("exportResultsMenuItem"));
            auto* rescanIncremental =
                mainWindow->findChild<QObject*>(QStringLiteral("rescanIncrementalMenuItem"));
            auto* rescanFull =
                mainWindow->findChild<QObject*>(QStringLiteral("rescanFullMenuItem"));
            auto* cleanOrphans =
                mainWindow->findChild<QObject*>(QStringLiteral("cleanOrphanDerivationsMenuItem"));
            auto* applyFilters =
                mainWindow->findChild<QObject*>(QStringLiteral("applyFiltersMenuItem"));
            auto* exportFilters =
                mainWindow->findChild<QObject*>(QStringLiteral("exportFiltersMenuItem"));
            auto* importFilters =
                mainWindow->findChild<QObject*>(QStringLiteral("importFiltersMenuItem"));
            auto* savePreferences =
                mainWindow->findChild<QObject*>(QStringLiteral("savePreferencesMenuItem"));
            auto* toggleDetails =
                mainWindow->findChild<QObject*>(QStringLiteral("toggleDetailsMenuItem"));
            auto* compactDatabase =
                mainWindow->findChild<QQuickItem*>(QStringLiteral("compactDatabaseMenuItem"));
            auto* cancelAll = mainWindow->findChild<QObject*>(QStringLiteral("cancelAllMenuItem"));
            auto* installationGuide =
                mainWindow->findChild<QObject*>(QStringLiteral("installationGuideMenuItem"));
            auto* exportResultsDialog =
                mainWindow->findChild<QObject*>(QStringLiteral("exportResultsFileDialog"));
            auto* exportFiltersDialog =
                mainWindow->findChild<QObject*>(QStringLiteral("exportFiltersFileDialog"));
            auto* importFiltersDialog =
                mainWindow->findChild<QObject*>(QStringLiteral("importFiltersFileDialog"));
            QVERIFY(exportResults != nullptr);
            QVERIFY(rescanIncremental != nullptr);
            QVERIFY(rescanFull != nullptr);
            QVERIFY(cleanOrphans != nullptr);
            QVERIFY(applyFilters != nullptr);
            QVERIFY(exportFilters != nullptr);
            QVERIFY(importFilters != nullptr);
            // Owner 2026-12-17 (P189 i): "Salvar preferencias" left the Filtros menu (the
            // preferences save by themselves); was `savePreferences != nullptr`.
            QVERIFY(savePreferences == nullptr);
            QVERIFY(toggleDetails != nullptr);
            QVERIFY(compactDatabase != nullptr);
            QVERIFY(cancelAll != nullptr);
            QVERIFY(installationGuide != nullptr);
            QVERIFY(exportResultsDialog != nullptr);
            QVERIFY(exportFiltersDialog != nullptr);
            QVERIFY(importFiltersDialog != nullptr);

            fileMenuBarItem = menuBarItemFor(QStringLiteral("Arquivo"));
            QVERIFY(fileMenuBarItem != nullptr);
            clickItem(*fileMenuBarItem);
            QTRY_VERIFY_WITH_TIMEOUT(exportResults->isVisible(), 1000);
            clickItem(*exportResults);
            QTRY_VERIFY_WITH_TIMEOUT(exportResultsDialog->property("visible").toBool(), 1000);
            QCOMPARE(exportResultsDialog->property("title").toString(),
                     QStringLiteral("Exportar CSV"));
            QVERIFY(QMetaObject::invokeMethod(exportResultsDialog, "close"));
            QTRY_VERIFY_WITH_TIMEOUT(!exportResultsDialog->property("visible").toBool(), 1000);

            QVERIFY(QMetaObject::invokeMethod(exportFilters, "triggered"));
            QTRY_VERIFY_WITH_TIMEOUT(exportFiltersDialog->property("visible").toBool(), 1000);
            QVERIFY(QMetaObject::invokeMethod(exportFiltersDialog, "close"));
            QTRY_VERIFY_WITH_TIMEOUT(!exportFiltersDialog->property("visible").toBool(), 1000);

            QVERIFY(QMetaObject::invokeMethod(importFilters, "triggered"));
            QTRY_VERIFY_WITH_TIMEOUT(importFiltersDialog->property("visible").toBool(), 1000);
            QVERIFY(QMetaObject::invokeMethod(importFiltersDialog, "close"));
            QTRY_VERIFY_WITH_TIMEOUT(!importFiltersDialog->property("visible").toBool(), 1000);

            QVERIFY(QMetaObject::invokeMethod(rescanIncremental, "triggered"));
            QTRY_COMPARE_WITH_TIMEOUT(importPort->requests().size(), std::size_t{1}, 1000);
            QCOMPARE(importPort->requests().front().mode, ssa::ports::RescanMode::Incremental);
            QTRY_VERIFY_WITH_TIMEOUT(
                !viewModel.actions()->workflows()->property("running").toBool(), 1000);

            // Owner 2026-12-17 (P189 a): "Reimportar tudo" asks first; the rescan starts on accept.
            QVERIFY(QMetaObject::invokeMethod(rescanFull, "triggered"));
            auto* rescanFullConfirm =
                mainWindow->findChild<QObject*>(QStringLiteral("rescanFullConfirmDialog"));
            QVERIFY(rescanFullConfirm != nullptr);
            QTRY_VERIFY_WITH_TIMEOUT(rescanFullConfirm->property("visible").toBool(), 1000);
            QCOMPARE(importPort->requests().size(), std::size_t{1});
            QVERIFY(QMetaObject::invokeMethod(rescanFullConfirm, "accept"));
            QTRY_COMPARE_WITH_TIMEOUT(importPort->requests().size(), std::size_t{2}, 1000);
            QCOMPARE(importPort->requests().back().mode, ssa::ports::RescanMode::Full);
            QTRY_VERIFY_WITH_TIMEOUT(
                !viewModel.actions()->workflows()->property("running").toBool(), 1000);

            QVERIFY(QMetaObject::invokeMethod(cleanOrphans, "triggered"));
            QTRY_COMPARE_WITH_TIMEOUT(derivadasPort->syncCalls(), std::size_t{1}, 1000);
            QTRY_VERIFY_WITH_TIMEOUT(
                !viewModel.actions()->workflows()->property("running").toBool(), 1000);

            auto* maintenanceMenuBarItem = menuBarItemFor(QStringLiteral("Manuten\u00E7\u00E3o"));
            QVERIFY(maintenanceMenuBarItem != nullptr);
            clickItem(*maintenanceMenuBarItem);
            QTRY_VERIFY_WITH_TIMEOUT(compactDatabase->isVisible(), 1000);
            clickItem(*compactDatabase);
            // Owner 2026-12-17 (P189 e): "Compactar banco" asks first; it runs on accept.
            auto* compactConfirm =
                mainWindow->findChild<QObject*>(QStringLiteral("compactDatabaseConfirmDialog"));
            QVERIFY(compactConfirm != nullptr);
            QTRY_VERIFY_WITH_TIMEOUT(compactConfirm->property("visible").toBool(), 1000);
            QCOMPARE(maintenancePort->vacuumAnalyzeCalls(), std::size_t{0});
            QVERIFY(QMetaObject::invokeMethod(compactConfirm, "accept"));
            QTRY_COMPARE_WITH_TIMEOUT(maintenancePort->vacuumAnalyzeCalls(), std::size_t{1}, 1000);

            const bool initialDetailsVisible = viewModel.ui()->detailsVisible();
            // Owner 2026-12-03 (A06): no check mark; the label says what a click does.
            QCOMPARE(toggleDetails->property("text").toString(),
                     initialDetailsVisible ? QStringLiteral("Ocultar detalhes das SSAs")
                                           : QStringLiteral("Exibir detalhes das SSAs"));
            QVERIFY(!toggleDetails->property("checkable").toBool());
            QVERIFY(QMetaObject::invokeMethod(toggleDetails, "triggered"));
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.ui()->detailsVisible(), !initialDetailsVisible,
                                      1000);

            // Toggling the panel schedules delayed saves (250 ms, then 500 ms); a slow CI
            // runner landed them inside the wait below. Let them settle so the menu action is
            // measured as exactly one more save.
            QTest::qWait(1500);
            // Owner 2026-12-17 (P189 i): no manual "Salvar preferencias" entry any more; the
            // details toggle above saved by itself (was: the menu entry gave one more save).
            QVERIFY(preferences->saveCount() > 0);

            QVERIFY(QMetaObject::invokeMethod(installationGuide, "triggered"));
            QTRY_COMPARE_WITH_TIMEOUT(commands->commands().size(), std::size_t{1}, 1000);
            QCOMPARE(commands->commands().front().kind,
                     ssa::ports::ExternalCommandKind::OpenInstallationGuide);

            const auto requestsBeforeApply = repository->requests().size();
            viewModel.browse()->search()->setText(QStringLiteral("menu filter"));
            QVERIFY(QMetaObject::invokeMethod(applyFilters, "triggered"));
            QTRY_COMPARE_WITH_TIMEOUT(repository->requests().size(), requestsBeforeApply + 1, 1000);
            QCOMPARE(QString::fromStdString(repository->requests().back().searchText),
                     QStringLiteral("menu filter"));

            auto* derivadasDialog =
                mainWindow->findChild<QObject*>(QStringLiteral("derivadasFileDialog"));
            QVERIFY(derivadasDialog != nullptr);
            QCOMPARE(derivadasDialog->property("title").toString(),
                     QStringLiteral("Importar derivadas"));
            QCOMPARE(derivadasDialog->property("nameFilters").toStringList(),
                     QStringList({QStringLiteral("Derivadas (*.csv *.txt *.tsv *.xlsx *.xlsm)"),
                                  QStringLiteral("XLS legado - requer LibreOffice (*.xls)")}));
            auto* fileWorkflowDialogs =
                mainWindow->findChild<QObject*>(QStringLiteral("fileWorkflowDialogs"));
            QVERIFY(fileWorkflowDialogs != nullptr);
            const QVariant files = QVariant::fromValue(QVariantList{QUrl::fromLocalFile(
                QDir::temp().filePath(QStringLiteral("derivadas-legado.xls")))});
            QVERIFY(QMetaObject::invokeMethod(fileWorkflowDialogs, "requestDerivadasImport",
                                              Q_ARG(QVariant, files)));
            auto* legacyPreflight =
                mainWindow->findChild<QObject*>(QStringLiteral("legacyDerivadasPreflightDialog"));
            QVERIFY(legacyPreflight != nullptr);
            QCOMPARE(legacyPreflight->property("title").toString(),
                     QStringLiteral("Importar XLS legado"));
            QVERIFY(legacyPreflight->property("text").toString().contains(
                QStringLiteral("LibreOffice")));
            auto* legacyUnavailable =
                mainWindow->findChild<QObject*>(QStringLiteral("legacyDerivadasUnavailableDialog"));
            QVERIFY(legacyUnavailable != nullptr);
            QCOMPARE(legacyUnavailable->property("title").toString(),
                     QStringLiteral("LibreOffice n\u00E3o encontrado"));
            QVERIFY(legacyUnavailable->property("text").toString().contains(
                QStringLiteral("LibreOffice")));
            QTRY_VERIFY_WITH_TIMEOUT(legacyUnavailable->property("visible").toBool(), 1000);
            QCOMPARE(derivadasPort->importRequests().size(), std::size_t{0});
            QVERIFY(QMetaObject::invokeMethod(legacyUnavailable, "close"));

            viewModel.databaseSwitch()->openDatabase(
                QUrl{QStringLiteral("https://example.invalid/not-local.db")});
            auto* errorDialog =
                mainWindow->findChild<QObject*>(QStringLiteral("databaseErrorDialog"));
            QVERIFY(errorDialog != nullptr);
            QTRY_VERIFY_WITH_TIMEOUT(errorDialog->property("visible").toBool(), 1000);
            QVERIFY(errorDialog->property("text").toString().contains(
                QStringLiteral("arquivo de banco local")));
            QVERIFY(QMetaObject::invokeMethod(errorDialog, "close"));

            auto* cancelButton =
                mainWindow->findChild<QObject*>(QStringLiteral("statusCancelButton"));
            auto* forceShutdownDialog =
                mainWindow->findChild<QObject*>(QStringLiteral("forceShutdownDialog"));
            QVERIFY(cancelButton != nullptr);
            QVERIFY(forceShutdownDialog != nullptr);

            // Real work in progress: requestCancelAll reports "Cancelando..." only while an
            // operation runs (the status loading flag alone is presentation state), so a
            // rescan is held until the end of the test.
            importPort->holdRescans(true);
            QVERIFY(QMetaObject::invokeMethod(rescanIncremental, "triggered"));
            QTRY_VERIFY_WITH_TIMEOUT(viewModel.actions()->workflows()->running(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(cancelButton->property("visible").toBool(), 1000);
            QCOMPARE(cancelButton->property("text").toString(), QStringLiteral("Cancelar"));
            const auto statusCancelScreenshotError =
                captureDialogScreenshot(*mainWindow, QStringLiteral("status-cancel.png"));
            QVERIFY2(statusCancelScreenshotError.isEmpty(),
                     qPrintable(statusCancelScreenshotError));

            QTRY_VERIFY_WITH_TIMEOUT(cancelAll->property("enabled").toBool(), 1000);
            QVERIFY(QMetaObject::invokeMethod(cancelAll, "triggered"));
            QTRY_COMPARE_WITH_TIMEOUT(cancelButton->property("text").toString(),
                                      QStringLiteral("Cancelando..."), 1000);
            const auto statusCancelingScreenshotError =
                captureDialogScreenshot(*mainWindow, QStringLiteral("status-canceling.png"));
            QVERIFY2(statusCancelingScreenshotError.isEmpty(),
                     qPrintable(statusCancelingScreenshotError));

            QVERIFY(QMetaObject::invokeMethod(forceShutdownDialog, "open"));
            QTRY_VERIFY_WITH_TIMEOUT(forceShutdownDialog->property("visible").toBool(), 1000);
            const auto forceShutdownScreenshotError =
                captureDialogScreenshot(*mainWindow, QStringLiteral("force-shutdown.png"));
            QVERIFY2(forceShutdownScreenshotError.isEmpty(),
                     qPrintable(forceShutdownScreenshotError));
            // Owner rule 3 (2026-12-01): the footer buttons keep Theme.spacingLg from the right
            // and bottom edges of the dialog; before 2026-12-15 they touched them.
            const auto* footerRow = forceShutdownDialog->findChild<QQuickItem*>(
                QStringLiteral("forceShutdownFooterRow"));
            const auto* dialogFrame =
                forceShutdownDialog->property("background").value<QQuickItem*>();
            QVERIFY(footerRow != nullptr && dialogFrame != nullptr);
            const qreal room = qmlEngine(footerRow)
                                   ->singletonInstance<QObject*>("SsaConsultaRapida", "Theme")
                                   ->property("spacingLg")
                                   .toReal();
            QCOMPARE(footerRow->childItems().size(), 2);
            for (const auto* button : footerRow->childItems()) {
                const auto box = button->mapRectToItem(
                    dialogFrame, QRectF{0, 0, button->width(), button->height()});
                QVERIFY2(box.right() <= dialogFrame->width() - room + 0.5 &&
                             box.bottom() <= dialogFrame->height() - room + 0.5,
                         qPrintable(QStringLiteral("button %1,%2 %3x%4 in %5x%6")
                                        .arg(box.x())
                                        .arg(box.y())
                                        .arg(box.width())
                                        .arg(box.height())
                                        .arg(dialogFrame->width())
                                        .arg(dialogFrame->height())));
            }
            QVERIFY(QMetaObject::invokeMethod(forceShutdownDialog, "close"));
            importPort->holdRescans(false);
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.actions()->workflows()->running(), 2000);
        }

        void
        sam_column_hides_empty_bottom_pane_keeps_dragged_width_and_advanced_menu_returns_to_consulta() {
            // Audit 2026-12-02 (A1): hiding details while SAM is open must collapse mainBottomPane,
            // dragging the SAM divider must survive window resizes (clamped on shrink and restored
            // on widen), and "Abrir filtros avancados" must work both before and while SAM is open.
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            ssa::presentation::MainViewModel viewModel(service, commands, preferences);
            MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            auto* window = harness.show();
            QVERIFY(window != nullptr);

            QObject* openAdvancedMenu = nullptr;
            QObject* filterPanel = nullptr;
            for (auto* child : window->findChildren<QObject*>()) {
                if (openAdvancedMenu == nullptr &&
                    child->property("text").toString() ==
                        QStringLiteral("Abrir filtros avan\u00E7ados")) {
                    openAdvancedMenu = child;
                }
                if (filterPanel == nullptr &&
                    child->metaObject()->indexOfMethod("showColumnFilters()") >= 0) {
                    filterPanel = child;
                }
            }
            QVERIFY(openAdvancedMenu != nullptr && filterPanel != nullptr);

            // Guard check when samArea is still null: switches from tab 0 to tab 1 with zero
            // warnings.
            QSignalSpy qmlWarnings(&harness.engine, &QQmlEngine::warnings);
            QVERIFY(QMetaObject::invokeMethod(filterPanel, "showColumnFilters"));
            QCOMPARE(filterPanel->property("selectedTabIndex").toInt(), 0);
            QVERIFY(QMetaObject::invokeMethod(openAdvancedMenu, "triggered"));
            QTRY_COMPARE_WITH_TIMEOUT(filterPanel->property("selectedTabIndex").toInt(), 1, 1000);
            QCOMPARE(qmlWarnings.count(), 0);

            auto* samAreaLoader = window->findChild<QObject*>(QStringLiteral("samAreaLoader"));
            auto* bottomPane = window->findChild<QQuickItem*>(QStringLiteral("mainBottomPane"));
            auto* samColumn = window->findChild<QQuickItem*>(QStringLiteral("samColumn"));
            auto* workSplit = window->findChild<QQuickItem*>(QStringLiteral("mainWorkSplitView"));
            QVERIFY(samAreaLoader != nullptr && bottomPane != nullptr && samColumn != nullptr &&
                    workSplit != nullptr);

            QQmlComponent fakeSamComponent(&harness.engine);
            fakeSamComponent.setData(R"QML(
                import QtQuick
                import QtQml.Models
                Item {
                    property int count: 1
                    property int currentIndex: 0
                    property var tabModel: ListModel { ListElement { title: "SAM teste" } }
                    function closeTab(index) { count = 0; currentIndex = -1; }
                }
            )QML",
                                     QUrl(QStringLiteral("inmemory:/FakeSamArea.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(fakeSamComponent.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
            QVERIFY2(fakeSamComponent.isReady(), qPrintable(fakeSamComponent.errorString()));
            samAreaLoader->setProperty("sourceComponent", QVariant::fromValue(&fakeSamComponent));
            QTRY_VERIFY_WITH_TIMEOUT(window->property("samShown").toBool(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(samColumn->isVisible(), 1000);
            QVERIFY(bottomPane->isVisible());

            // 3a: hiding details while SAM is active hides mainBottomPane (no empty 200-280 px
            // gap).
            viewModel.ui()->setDetailsVisible(false);
            QTRY_VERIFY_WITH_TIMEOUT(!bottomPane->isVisible(), 1000);

            // 3c: dragging the SAM handle preserves width across resize (clamped on shrink). Owner
            // 2026-12-10: the drag saves a share of the split, kept across resizes (was a width).
            const auto resizeTo = [window](const QSize size) {
                window->resize(size);
                return QTest::qWaitFor(
                    [&] { return window->contentItem()->size() == QSizeF{size}; }, 1000);
            };
            QVERIFY(resizeTo(QSize{1580, 940}));
            QTRY_VERIFY_WITH_TIMEOUT(samColumn->width() > 600, 1000);
            const qreal initialSamWidth = samColumn->width();
            constexpr int dragLeft = 100;
            constexpr qreal handleWidth = 7;
            const auto handleCenter =
                samColumn->mapToScene(QPointF{-handleWidth / 2, samColumn->height() / 2}).toPoint();
            const auto dropPoint = handleCenter - QPoint{dragLeft, 0};
            QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, handleCenter);
            QTest::mouseMove(window, handleCenter - QPoint{dragLeft / 2, 0});
            QTest::mouseMove(window, dropPoint);
            QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, dropPoint);
            const qreal expectedDragged = initialSamWidth + dragLeft;
            QTRY_VERIFY_WITH_TIMEOUT(std::abs(samColumn->width() - expectedDragged) <= 2.0, 1000);
            const int savedShare = window->property("samColumnPercent").toInt();
            const int expectedShare =
                qRound(100.0 * expectedDragged / (workSplit->width() - handleWidth));
            QVERIFY2(
                std::abs(savedShare - expectedShare) <= 1,
                qPrintable(
                    QStringLiteral("saved=%1 expected=%2").arg(savedShare).arg(expectedShare)));
            // The column keeps the exact share it was dragged to; the preference holds it rounded.
            const qreal draggedShare = samColumn->width() / (workSplit->width() - handleWidth);
            const auto shareWidth = [&] {
                return (workSplit->width() - handleWidth) * draggedShare;
            };

            QVERIFY(resizeTo(QSize{1180, 760}));
            const qreal maxAt1180 = workSplit->width() - 420.0 - handleWidth;
            QTRY_VERIFY_WITH_TIMEOUT(
                std::abs(samColumn->width() - std::min(shareWidth(), maxAt1180)) <= 2.0, 1000);

            QVERIFY(resizeTo(QSize{1580, 940}));
            QTRY_VERIFY_WITH_TIMEOUT(std::abs(samColumn->width() - shareWidth()) <= 2.0, 1000);

            // 3b: triggering "Abrir filtros avancados" while SAM is open switches back to Consulta.
            QVERIFY(QMetaObject::invokeMethod(openAdvancedMenu, "triggered"));
            QTRY_VERIFY_WITH_TIMEOUT(!window->property("samShown").toBool(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(bottomPane->isVisible(), 1000);
            samAreaLoader->setProperty("sourceComponent", QVariant{});
        }

        // Owner 2026-12-10 ("0,50 corresponde a metade ... deixar faixa entre 30% e 70%"): the SAM
        // column takes its share of the split, half by default, from 30% to 70%; a drag of its
        // handle saves the share and the column keeps it when the window changes size. Pictures
        // at 50%, 30% and 70% are saved first (p158 next to this test), for the owner's check.
        void sam_column_takes_its_share_of_the_window() {
            const auto restoreFont =
                qScopeGuard([font = QGuiApplication::font()] { QGuiApplication::setFont(font); });
            QFont applicationFont;
            applicationFont.setFamilies({QStringLiteral("Segoe UI"), QStringLiteral("DejaVu Sans"),
                                         QStringLiteral("Arial")});
            applicationFont.setPointSize(9);
            QGuiApplication::setFont(applicationFont);
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            ssa::presentation::MainViewModel viewModel(service, commands, preferences);
            MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            auto* window = harness.show({1580, 940});
            QVERIFY(window != nullptr);
            auto* samAreaLoader = window->findChild<QObject*>(QStringLiteral("samAreaLoader"));
            auto* samColumn = window->findChild<QQuickItem*>(QStringLiteral("samColumn"));
            auto* workSplit = window->findChild<QQuickItem*>(QStringLiteral("mainWorkSplitView"));
            QVERIFY(samAreaLoader != nullptr && samColumn != nullptr && workSplit != nullptr);
            QQmlComponent fakeSamComponent(&harness.engine);
            fakeSamComponent.setData(R"QML(
                import QtQuick
                import QtQml.Models
                Item {
                    property int count: 1
                    property int currentIndex: 0
                    property var tabModel: ListModel { ListElement { title: "SAM teste" } }
                    function closeTab(index) { count = 0; currentIndex = -1; }
                }
            )QML",
                                     QUrl(QStringLiteral("inmemory:/FakeSamColumnArea.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(fakeSamComponent.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
            QVERIFY2(fakeSamComponent.isReady(), qPrintable(fakeSamComponent.errorString()));
            samAreaLoader->setProperty("sourceComponent", QVariant::fromValue(&fakeSamComponent));
            QTRY_VERIFY_WITH_TIMEOUT(samColumn->isVisible() && samColumn->width() > 0, 1000);

            static constexpr qreal handleWidth = 7;
            const auto room = [workSplit] { return workSplit->width() - handleWidth; };
            const auto hasShare = [&](const int share) {
                return std::abs(samColumn->width() - room() * share / 100.0) <= 2.0;
            };
            const QDir folder(QCoreApplication::applicationDirPath());
            QVERIFY(folder.mkpath(QStringLiteral("p158")));
            const auto save = [window, &folder, &samColumn, &room](const int share) {
                if (!QQuickTest::qWaitForPolish(window)) {
                    return false;
                }
                const auto image = window->grabWindow();
                qInfo() << "SAM column" << share << "%:" << samColumn->width() << "of" << room();
                return !image.isNull() &&
                       image.save(folder.filePath(
                           QStringLiteral("p158/janela-principal-sam-%1.png").arg(share)));
            };
            auto* ui = viewModel.ui();
            QVERIFY(save(50));
            for (const int share : {30, 70}) {
                QVERIFY(ui->setProperty("samColumnPercent", share));
                QTRY_VERIFY2_WITH_TIMEOUT(hasShare(share), qPrintable(QString::number(share)),
                                          1000);
                QVERIFY(save(share));
            }

            // Half by default; a share outside 30 to 70 stays at the nearest end.
            QCOMPARE(ui->property("samColumnPercent").toInt(), 70);
            QVERIFY(ui->setProperty("samColumnPercent", 10));
            QCOMPARE(ui->property("samColumnPercent").toInt(), 30);
            QVERIFY(ui->setProperty("samColumnPercent", 90));
            QCOMPARE(ui->property("samColumnPercent").toInt(), 70);
            QVERIFY(ui->setProperty("samColumnPercent", 50));
            QTRY_VERIFY_WITH_TIMEOUT(hasShare(50), 1000);

            // A drag saves the share it leaves, and the column keeps that share at another size.
            // The handle where the last layout put it, the pointer over it before the press.
            const auto drag = [window, samColumn](const int left) {
                QVERIFY(QQuickTest::qWaitForPolish(window));
                const auto handle =
                    samColumn->mapToScene(QPointF{-handleWidth / 2, samColumn->height() / 2})
                        .toPoint();
                QTest::mouseMove(window, handle);
                QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, handle);
                QTest::mouseMove(window, handle - QPoint{left / 2, 0});
                QTest::mouseMove(window, handle - QPoint{left, 0});
                QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier,
                                    handle - QPoint{left, 0});
            };
            const qreal before = samColumn->width();
            drag(100);
            QTRY_VERIFY_WITH_TIMEOUT(std::abs(samColumn->width() - (before + 100)) <= 2.0, 1000);
            // No jump to the whole percent once the layout runs again.
            QVERIFY(QQuickTest::qWaitForPolish(window));
            QVERIFY2(std::abs(samColumn->width() - (before + 100)) <= 2.0,
                     qPrintable(QString::number(samColumn->width())));
            const qreal dragged = samColumn->width() / room();
            const int saved = ui->property("samColumnPercent").toInt();
            QCOMPARE(saved, qRound(100.0 * dragged));
            QVERIFY(saved > 50 && saved < 70);
            const auto keepsDragged = [&] {
                return std::abs(samColumn->width() - room() * dragged) <= 2.0;
            };
            const auto resizeTo = [window](const QSize size) {
                window->resize(size);
                return QTest::qWaitFor(
                    [&] { return window->contentItem()->size() == QSizeF{size}; }, 1000);
            };
            QVERIFY(resizeTo(QSize{1180, 760}));
            QTRY_VERIFY2_WITH_TIMEOUT(keepsDragged(), qPrintable(QString::number(dragged)), 1000);
            QVERIFY(resizeTo(QSize{1580, 940}));
            QTRY_VERIFY2_WITH_TIMEOUT(keepsDragged(), qPrintable(QString::number(dragged)), 1000);

            // A drag stops at 70% of the split.
            drag(800);
            QTRY_COMPARE_WITH_TIMEOUT(ui->property("samColumnPercent").toInt(), 70, 1000);
            QTRY_VERIFY_WITH_TIMEOUT(hasShare(70), 1000);
            samAreaLoader->setProperty("sourceComponent", QVariant{});
        }

        // Owner 2026-12-03: the height the user drags the bottom pane to came back to the share
        // of the window at the next opening.
        void bottom_pane_keeps_the_height_of_a_drag_and_opens_with_the_saved_one() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            constexpr qreal handleHeight = 9;
            constexpr qreal tableMinimumHeight = 280;
            constexpr qreal tableMinimumHeightSmallWindow = 200;
            constexpr int dragDistance = 30;
            const auto resizeTo = [](QQuickWindow* window, const QSize size) {
                window->resize(size);
                return QTest::qWaitFor(
                    [&] { return window->contentItem()->size() == QSizeF{size}; }, 1000);
            };

            {
                auto preferences =
                    std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
                ssa::presentation::MainViewModel viewModel(service, commands, preferences);
                // 2026-12-03 (owner): the split "a" is the default now; these heights are those
                // of the band of before, kept as the split "today".
                viewModel.ui()->setMainLayout(QStringLiteral("today"));
                const MainWindowHarness harness(viewModel);
                QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
                auto* window = harness.show();
                QVERIFY(window != nullptr);
                auto* bottomPane = window->findChild<QQuickItem*>(QStringLiteral("mainBottomPane"));
                auto* contentSplit =
                    window->findChild<QQuickItem*>(QStringLiteral("mainContentSplitView"));
                QVERIFY(bottomPane != nullptr && contentSplit != nullptr);

                // With nothing saved the pane follows the window, as before: 34% of its height,
                // between 280 and 380.
                for (const auto& [size, expectedHeight] :
                     {std::pair{QSize{1580, 940}, 320.0}, std::pair{QSize{1180, 760}, 280.0},
                      std::pair{QSize{1580, 940}, 320.0}}) {
                    QVERIFY(resizeTo(window, size));
                    QTRY_COMPARE_WITH_TIMEOUT(bottomPane->height(), expectedHeight, 1000);
                }
                QCOMPARE(viewModel.ui()->bottomPaneHeight(), 0);

                // A click on the handle that moves nothing saves nothing.
                const auto handleCenter =
                    bottomPane->mapToScene(QPointF{bottomPane->width() / 2, -handleHeight / 2})
                        .toPoint();
                QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, handleCenter);
                QTest::qWait(50);
                QCOMPARE(viewModel.ui()->bottomPaneHeight(), 0);

                // Dragging the handle between the table and the pane saves the new height. The
                // drag goes down: a shorter pane fits whatever the height of the rest of the
                // window.
                const qreal draggedHeight = 320.0 - dragDistance;
                const auto dropPoint = handleCenter + QPoint{0, dragDistance};
                QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, handleCenter);
                QTest::mouseMove(window, handleCenter + QPoint{0, dragDistance / 2});
                QTest::mouseMove(window, dropPoint);
                QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, dropPoint);
                QTRY_COMPARE_WITH_TIMEOUT(bottomPane->height(), draggedHeight, 1000);
                QTRY_COMPARE_WITH_TIMEOUT(viewModel.ui()->bottomPaneHeight(),
                                          static_cast<int>(draggedHeight), 1000);
                QTRY_COMPARE_WITH_TIMEOUT(preferences->snapshot().bottomPaneHeight,
                                          static_cast<int>(draggedHeight), 1000);

                // The dragged height does not go back to the share of the window on a resize.
                QVERIFY(resizeTo(window, QSize{1180, 760}));
                QVERIFY(resizeTo(window, QSize{1580, 940}));
                QTRY_COMPARE_WITH_TIMEOUT(bottomPane->height(), draggedHeight, 1000);
                QCOMPARE(viewModel.ui()->bottomPaneHeight(), static_cast<int>(draggedHeight));

                // The tallest pane the large window takes does not fit the small one: there it
                // is bounded so the table keeps its minimum, and it comes back with the room.
                const int tallest =
                    static_cast<int>(contentSplit->height() - tableMinimumHeight - handleHeight);
                viewModel.ui()->setBottomPaneHeight(tallest);
                QTRY_COMPARE_WITH_TIMEOUT(bottomPane->height(), qreal{1} * tallest, 1000);
                QVERIFY(resizeTo(window, QSize{1180, 760}));
                const qreal roomAtSmallWindow =
                    contentSplit->height() - tableMinimumHeightSmallWindow - handleHeight;
                QVERIFY2(
                    roomAtSmallWindow < tallest,
                    qPrintable(
                        QStringLiteral("room=%1 tallest=%2").arg(roomAtSmallWindow).arg(tallest)));
                QTRY_VERIFY_WITH_TIMEOUT(qAbs(bottomPane->height() - roomAtSmallWindow) <= 1, 1000);
                QCOMPARE(viewModel.ui()->bottomPaneHeight(), tallest);
                QVERIFY(resizeTo(window, QSize{1580, 940}));
                QTRY_COMPARE_WITH_TIMEOUT(bottomPane->height(), qreal{1} * tallest, 1000);
                qInfo() << "bottom pane after drag" << draggedHeight << "tallest" << tallest
                        << "room at 1180x760" << roomAtSmallWindow << "saved"
                        << preferences->snapshot().bottomPaneHeight;
            }

            // The next opening starts with the saved height; one taller than the window allows
            // is shown bounded and stays saved as it was. 300 fits because 320 did above.
            struct SavedHeightCase {
                int savedHeight;
                bool fits;
            };
            for (const auto& saved : {SavedHeightCase{300, true}, SavedHeightCase{900, false}}) {
                ssa::ports::UserPreferencesSnapshot snapshot;
                snapshot.bottomPaneHeight = saved.savedHeight;
                auto preferences =
                    std::make_shared<ssa::tests::presentation_smoke::FakePreferences>(snapshot);
                ssa::presentation::MainViewModel viewModel(service, commands, preferences);
                const MainWindowHarness harness(viewModel);
                QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
                auto* window = harness.show();
                QVERIFY(window != nullptr);
                auto* bottomPane = window->findChild<QQuickItem*>(QStringLiteral("mainBottomPane"));
                auto* contentSplit =
                    window->findChild<QQuickItem*>(QStringLiteral("mainContentSplitView"));
                auto* table = window->findChild<QQuickItem*>(QStringLiteral("mainSsaTable"));
                QVERIFY(bottomPane != nullptr && contentSplit != nullptr && table != nullptr);
                QVERIFY(resizeTo(window, QSize{1580, 940}));
                const qreal room = contentSplit->height() - tableMinimumHeight - handleHeight;
                QCOMPARE(saved.savedHeight <= room, saved.fits);
                const qreal shownHeight = std::min<qreal>(saved.savedHeight, room);
                QTRY_VERIFY_WITH_TIMEOUT(qAbs(bottomPane->height() - shownHeight) <= 1, 1000);
                QVERIFY(table->height() >= tableMinimumHeight);
                QCOMPARE(viewModel.ui()->bottomPaneHeight(), saved.savedHeight);
                qInfo() << "bottom pane saved" << saved.savedHeight << "shown"
                        << bottomPane->height() << "table" << table->height();
            }
        }

        // Owner 2026-12-03: "Exibir" hid the details but never the filters.
        void view_menu_hides_the_filters_and_a_filter_request_shows_them_again() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            ssa::presentation::MainViewModel viewModel(service, commands, preferences);
            const MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            auto* window = harness.show();
            QVERIFY(window != nullptr);
            auto* bottomPane = window->findChild<QQuickItem*>(QStringLiteral("mainBottomPane"));
            auto* detailsPane = window->findChild<QQuickItem*>(QStringLiteral("mainDetailsPane"));
            auto* filterPanel = window->findChild<QQuickItem*>(QStringLiteral("mainFilterPanel"));
            auto* table = window->findChild<QQuickItem*>(QStringLiteral("mainSsaTable"));
            auto* contentSplit =
                window->findChild<QQuickItem*>(QStringLiteral("mainContentSplitView"));
            auto* toggleFilters =
                harness.mainWindow->findChild<QObject*>(QStringLiteral("toggleFiltersMenuItem"));
            QObject* openAdvancedMenu = nullptr;
            for (auto* child : window->findChildren<QObject*>()) {
                if (child->property("text").toString() ==
                    QStringLiteral("Abrir filtros avan\u00E7ados")) {
                    openAdvancedMenu = child;
                    break;
                }
            }
            QVERIFY(bottomPane != nullptr && detailsPane != nullptr && filterPanel != nullptr &&
                    table != nullptr && contentSplit != nullptr && toggleFilters != nullptr &&
                    openAdvancedMenu != nullptr);

            // The label says what a click does (owner 2026-12-03, A06); the filters start shown.
            QCOMPARE(toggleFilters->property("text").toString(), QStringLiteral("Ocultar filtros"));
            QVERIFY(!toggleFilters->property("checkable").toBool());
            QTRY_VERIFY_WITH_TIMEOUT(filterPanel->isVisible() && filterPanel->width() > 0, 1000);
            const qreal detailsWidthBesideFilters = detailsPane->width();
            QVERIFY(detailsWidthBesideFilters < bottomPane->width());

            // A click hides the filters, saves the choice and gives the row to the details.
            QSignalSpy qmlWarnings(&harness.engine, &QQmlEngine::warnings);
            QVERIFY(QMetaObject::invokeMethod(toggleFilters, "triggered"));
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.ui()->filtersVisible(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(!filterPanel->isVisible(), 1000);
            QTRY_COMPARE_WITH_TIMEOUT(detailsPane->width(), bottomPane->width(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(!preferences->snapshot().filtersVisible, 1000);
            QVERIFY(bottomPane->isVisible());

            // With the details hidden too nothing is left below: the table takes the height.
            viewModel.ui()->setDetailsVisible(false);
            QTRY_VERIFY_WITH_TIMEOUT(!bottomPane->isVisible(), 1000);
            QTRY_COMPARE_WITH_TIMEOUT(table->height(), contentSplit->height(), 1000);

            // "Abrir filtros avancados" shows the filters again, on the advanced tab, and the
            // menu entry follows.
            QVERIFY(QMetaObject::invokeMethod(filterPanel, "showColumnFilters"));
            QVERIFY(QMetaObject::invokeMethod(openAdvancedMenu, "triggered"));
            QTRY_VERIFY_WITH_TIMEOUT(viewModel.ui()->filtersVisible(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(filterPanel->isVisible() && bottomPane->isVisible(), 1000);
            QCOMPARE(filterPanel->property("selectedTabIndex").toInt(), 1);
            QTRY_COMPARE_WITH_TIMEOUT(toggleFilters->property("text").toString(),
                                      QStringLiteral("Ocultar filtros"), 1000);
            QTRY_COMPARE_WITH_TIMEOUT(filterPanel->width(), bottomPane->width(), 1000);

            // "Filtrar coluna" of a table header shows them too, on the column tab.
            viewModel.ui()->setFiltersVisible(false);
            QTRY_VERIFY_WITH_TIMEOUT(!bottomPane->isVisible(), 1000);
            viewModel.browse()->setFilterPanelFocusColumn(QStringLiteral("situacao"));
            QTRY_VERIFY_WITH_TIMEOUT(viewModel.ui()->filtersVisible(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(filterPanel->isVisible(), 1000);
            QTRY_COMPARE_WITH_TIMEOUT(filterPanel->property("selectedTabIndex").toInt(), 0, 1000);

            // With both shown again the details return to the width they had.
            viewModel.ui()->setDetailsVisible(true);
            QTRY_COMPARE_WITH_TIMEOUT(detailsPane->width(), detailsWidthBesideFilters, 1000);
            QCOMPARE(qmlWarnings.count(), 0);
        }

        // The check entries left after A06 start their label where a plain entry starts and draw
        // their box inside the row, after the text. Since the SAM menu lost "Atualizacao
        // automatica" (owner 2026-12-17, P189 h) they are the "Divisao da tela" choices, a
        // submenu with no plain entry: the label offset inside the row is compared with the plain
        // details entry of Exibir.
        void check_menu_entry_box_sits_inside_the_row_after_the_text() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            ssa::presentation::MainViewModel viewModel(service, commands, preferences);
            const MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            QVERIFY(harness.show({1180, 760}) != nullptr);
            auto* checkable =
                harness.mainWindow->findChild<QQuickItem*>(QStringLiteral("mainLayoutTodayItem"));
            auto* plain =
                harness.mainWindow->findChild<QQuickItem*>(QStringLiteral("toggleDetailsMenuItem"));
            QVERIFY(checkable != nullptr && plain != nullptr);
            QCOMPARE(checkable->property("text").toString(),
                     QStringLiteral("Detalhes e filtros embaixo"));
            auto* layoutMenu = qvariant_cast<QObject*>(checkable->property("menu"));
            auto* viewMenu = qvariant_cast<QObject*>(plain->property("menu"));
            QVERIFY(layoutMenu != nullptr && viewMenu != nullptr);
            // Where the text starts, from the left edge of its own row.
            const auto textOffset = [](const QQuickItem& entry) {
                const auto* text = entry.property("contentItem").value<QQuickItem*>();
                return text == nullptr ? -1.0
                                       : text->mapToScene(QPointF{}).x() +
                                             text->property("leftPadding").toReal() -
                                             entry.mapToScene(QPointF{}).x();
            };
            QVERIFY(QMetaObject::invokeMethod(viewMenu, "popup"));
            QTRY_VERIFY_WITH_TIMEOUT(plain->isVisible() && plain->width() > 0, 1000);
            const auto plainOffset = textOffset(*plain);
            QVERIFY(plainOffset >= 0);
            // A submenu opens from its entry in the open parent menu (popup() on the submenu
            // alone leaves it closed).
            QQuickItem* layoutEntry = nullptr;
            for (int index = 0; index < viewMenu->property("count").toInt(); ++index) {
                QQuickItem* item = nullptr;
                QMetaObject::invokeMethod(viewMenu, "itemAt", Q_RETURN_ARG(QQuickItem*, item),
                                          Q_ARG(int, index));
                if (item != nullptr && item->property("subMenu").value<QObject*>() == layoutMenu) {
                    layoutEntry = item;
                }
            }
            QVERIFY(layoutEntry != nullptr);
            QVERIFY(QMetaObject::invokeMethod(layoutEntry, "triggered"));
            QTRY_VERIFY_WITH_TIMEOUT(checkable->isVisible() && checkable->width() > 0, 1000);

            const auto* label = checkable->property("contentItem").value<QQuickItem*>();
            QVERIFY(label != nullptr);
            QCOMPARE(textOffset(*checkable), plainOffset);

            const auto* box = findVisualChild(*checkable, QStringLiteral("checkMenuItemBox"));
            QVERIFY(box != nullptr);
            QVERIFY(box->x() >= label->x() + label->property("contentWidth").toReal());
            QVERIFY(box->x() + box->width() <= checkable->width());
            QVERIFY(box->y() >= 0 && box->y() + box->height() <= checkable->height());
            QVERIFY(QMetaObject::invokeMethod(layoutMenu, "close"));
            QVERIFY(QMetaObject::invokeMethod(viewMenu, "close"));
        }

        // Owner 2026-12-03 (A05, A07): Exibir holds the details, the filters, the split of the
        // work area ("Divisao da tela", added later the same day), the details window,
        // the SAM page of the program and the new search tab, in this order, and no longer
        // Preferencias. Without the SAM tabs the SAM page entry leaves Exibir, as it left the
        // SAM menu before; the SAM menu keeps its opening and refresh entries.
        void view_menu_holds_its_entries_in_order_and_the_sam_menu_keeps_the_rest() {
            const auto menuItems = [](QObject& menu) {
                std::vector<QQuickItem*> items;
                for (int index = 0; index < menu.property("count").toInt(); ++index) {
                    QQuickItem* item = nullptr;
                    QMetaObject::invokeMethod(&menu, "itemAt", Q_RETURN_ARG(QQuickItem*, item),
                                              Q_ARG(int, index));
                    items.push_back(item);
                }
                return items;
            };
            const auto texts = [&](QObject& menu) {
                QStringList result;
                for (const auto* item : menuItems(menu)) {
                    result.append(item != nullptr ? item->property("text").toString() : QString());
                }
                return result;
            };

            for (const bool samTabs : {true, false}) {
                auto repository =
                    std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
                auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
                auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
                auto preferences =
                    std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
                std::shared_ptr<const ssa::ports::ISamSitePort> samSite;
                std::shared_ptr<ssa::ports::ISamSavedFilesPort> samSavedFiles;
                if (samTabs) {
                    samSite = std::make_shared<const EverySsaSamSite>();
                    samSavedFiles = std::make_shared<DiscardingSamSavedFiles>();
                }
                ssa::presentation::MainViewModel viewModel(
                    service, commands, preferences, nullptr, nullptr, nullptr, nullptr, nullptr,
                    nullptr, nullptr, nullptr, {}, true, nullptr, nullptr, samSite, samSavedFiles);
                QCOMPARE(viewModel.actions()->samPage()->available(), samTabs);
                const MainWindowHarness harness(viewModel);
                QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
                const auto& mainWindow = harness.mainWindow;
                auto* viewMenu = mainWindow->findChild<QObject*>(QStringLiteral("viewMenu"));
                // The SAM menu is found by its name since its auto-refresh entry left (owner
                // 2026-12-17, P189 h).
                auto* samMenu = mainWindow->findChild<QObject*>(QStringLiteral("samMenu"));
                auto* fileEntry =
                    mainWindow->findChild<QObject*>(QStringLiteral("exportResultsMenuItem"));
                QVERIFY(viewMenu != nullptr && samMenu != nullptr && fileEntry != nullptr);
                auto* fileMenu = qvariant_cast<QObject*>(fileEntry->property("menu"));
                QVERIFY(samMenu != nullptr && fileMenu != nullptr);

                QStringList viewNames;
                for (const auto* item : menuItems(*viewMenu)) {
                    QVERIFY(item != nullptr);
                    viewNames.append(item->objectName());
                }
                // 2026-12-03 (owner, split of the work area): the "Divisao da tela" submenu comes
                // right after the filters; its menu item has no objectName.
                QStringList expectedNames{QStringLiteral("toggleDetailsMenuItem"),
                                          QStringLiteral("toggleFiltersMenuItem"), QString(),
                                          QString(), QStringLiteral("freezeSearchMenuItem")};
                if (samTabs) {
                    expectedNames.insert(4, QStringLiteral("openSamPageMenuItem"));
                }
                QCOMPARE(viewNames, expectedNames);
                QCOMPARE(texts(*viewMenu).at(2), QStringLiteral("Divis\u00E3o da tela"));
                QCOMPARE(texts(*viewMenu).at(3), QStringLiteral("Janela de detalhes (grafo)"));
                QVERIFY(!texts(*viewMenu).contains(QStringLiteral("Prefer\u00EAncias")));
                if (samTabs) {
                    QCOMPARE(texts(*viewMenu).at(4), QStringLiteral("Abrir SAM no programa"));
                }
                QCOMPARE(texts(*viewMenu).last(), QStringLiteral("Abrir pesquisa em nova aba"));

                // Owner 2026-12-17 (P189 f, h): no auto-refresh entry (Preferencias > SAM and the
                // refresh dialog keep the switch); "Atualizar agora" says where refresh is turned
                // on while it is off.
                auto* workflows = viewModel.actions()->workflows();
                const auto refreshNowText = [&] {
                    return workflows->samRefreshEnabled()
                               ? QStringLiteral("Atualizar agora")
                               : QStringLiteral(
                                     "Atualizar agora (desligado em Prefer\u00EAncias > SAM)");
                };
                const auto expectedSamTexts = [&] {
                    QStringList expected{QStringLiteral("Abrir SAM"),
                                         QStringLiteral("Abrir SSA selecionada"), QString(),
                                         refreshNowText(),
                                         QStringLiteral("Configurar atualiza\u00E7\u00E3o")};
                    if (samTabs) {
                        // Owner 2026-12-07 (P153): the program first, the system browser named.
                        expected = {QStringLiteral("Abrir SAM no programa"),
                                    QStringLiteral("Abrir SAM no navegador externo"),
                                    QStringLiteral("Abrir SSA selecionada no programa"),
                                    QStringLiteral("Abrir SSA selecionada no navegador externo"),
                                    QString(),
                                    refreshNowText(),
                                    QStringLiteral("Configurar atualiza\u00E7\u00E3o")};
                    }
                    return expected;
                };
                QCOMPARE(texts(*samMenu), expectedSamTexts());
                QVERIFY(!texts(*samMenu).contains(
                    QStringLiteral("Atualiza\u00E7\u00E3o autom\u00E1tica")));
                // The entry text follows the switch both ways.
                workflows->setSamRefreshEnabled(!workflows->samRefreshEnabled());
                QTRY_COMPARE_WITH_TIMEOUT(texts(*samMenu), expectedSamTexts(), 1000);
                QVERIFY(!texts(*fileMenu).contains(QStringLiteral("Abrir pesquisa em nova aba")));
            }
        }

        // Owner 2026-12-03 (A06): the details and the filters entries have no check mark; each
        // says what a click does, and a click does it.
        void view_menu_details_and_filters_entries_say_what_a_click_does() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            ssa::presentation::MainViewModel viewModel(service, commands, preferences);
            const MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            auto* details =
                harness.mainWindow->findChild<QQuickItem*>(QStringLiteral("toggleDetailsMenuItem"));
            auto* filters =
                harness.mainWindow->findChild<QQuickItem*>(QStringLiteral("toggleFiltersMenuItem"));
            QVERIFY(details != nullptr && filters != nullptr);
            for (const auto* entry : {details, filters}) {
                QVERIFY(!entry->property("checkable").toBool());
                QVERIFY(findVisualChild(*entry, QStringLiteral("checkMenuItemBox")) == nullptr);
            }

            viewModel.ui()->setDetailsVisible(true);
            QTRY_COMPARE_WITH_TIMEOUT(details->property("text").toString(),
                                      QStringLiteral("Ocultar detalhes das SSAs"), 1000);
            QVERIFY(QMetaObject::invokeMethod(details, "triggered"));
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.ui()->detailsVisible(), 1000);
            QCOMPARE(details->property("text").toString(),
                     QStringLiteral("Exibir detalhes das SSAs"));
            QVERIFY(QMetaObject::invokeMethod(details, "triggered"));
            QTRY_VERIFY_WITH_TIMEOUT(viewModel.ui()->detailsVisible(), 1000);
            QCOMPARE(details->property("text").toString(),
                     QStringLiteral("Ocultar detalhes das SSAs"));

            viewModel.ui()->setFiltersVisible(true);
            QTRY_COMPARE_WITH_TIMEOUT(filters->property("text").toString(),
                                      QStringLiteral("Ocultar filtros"), 1000);
            QVERIFY(QMetaObject::invokeMethod(filters, "triggered"));
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.ui()->filtersVisible(), 1000);
            QCOMPARE(filters->property("text").toString(), QStringLiteral("Exibir filtros"));
            QVERIFY(QMetaObject::invokeMethod(filters, "triggered"));
            QTRY_VERIFY_WITH_TIMEOUT(viewModel.ui()->filtersVisible(), 1000);
            QCOMPARE(filters->property("text").toString(), QStringLiteral("Ocultar filtros"));
        }

        // A SAM tab in front takes the place of the filters: the filters entry waits, and a
        // request to filter a column closes the SAM column and shows the filters, as "Abrir
        // filtros avancados" does.
        void filters_entry_waits_for_the_sam_tab_and_a_filter_request_closes_the_sam_column() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            ssa::presentation::MainViewModel viewModel(service, commands, preferences);
            MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            auto* window = harness.show();
            QVERIFY(window != nullptr);
            auto* samAreaLoader = window->findChild<QObject*>(QStringLiteral("samAreaLoader"));
            auto* filterPanel = window->findChild<QQuickItem*>(QStringLiteral("mainFilterPanel"));
            auto* toggleFilters =
                harness.mainWindow->findChild<QObject*>(QStringLiteral("toggleFiltersMenuItem"));
            QVERIFY(samAreaLoader != nullptr && filterPanel != nullptr && toggleFilters != nullptr);
            QVERIFY(toggleFilters->property("enabled").toBool());

            QQmlComponent fakeSamComponent(&harness.engine);
            fakeSamComponent.setData(R"QML(
                import QtQuick
                import QtQml.Models
                Item {
                    property int count: 1
                    property int currentIndex: 0
                    property var tabModel: ListModel { ListElement { title: "SAM teste" } }
                    function closeTab(index) { count = 0; currentIndex = -1; }
                }
            )QML",
                                     QUrl(QStringLiteral("inmemory:/FakeSamArea.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(fakeSamComponent.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
            QVERIFY2(fakeSamComponent.isReady(), qPrintable(fakeSamComponent.errorString()));
            samAreaLoader->setProperty("sourceComponent", QVariant::fromValue(&fakeSamComponent));
            QTRY_VERIFY_WITH_TIMEOUT(window->property("samShown").toBool(), 1000);
            auto* samArea = qvariant_cast<QObject*>(window->property("samArea"));
            QVERIFY(samArea != nullptr);
            QTRY_VERIFY_WITH_TIMEOUT(!toggleFilters->property("enabled").toBool(), 1000);
            QVERIFY(!filterPanel->isVisible());

            viewModel.ui()->setFiltersVisible(false);
            viewModel.browse()->setFilterPanelFocusColumn(QStringLiteral("situacao"));
            QTRY_COMPARE_WITH_TIMEOUT(samArea->property("currentIndex").toInt(), -1, 1000);
            QTRY_VERIFY_WITH_TIMEOUT(!window->property("samShown").toBool(), 1000);
            QVERIFY(viewModel.ui()->filtersVisible());
            QTRY_VERIFY_WITH_TIMEOUT(filterPanel->isVisible(), 1000);
            QVERIFY(toggleFilters->property("enabled").toBool());
            samAreaLoader->setProperty("sourceComponent", QVariant{});
        }

        // Owner 2026-12-03 (tests/smoke/LayoutLab.qml): the split of the work area is a choice
        // among three. "a", the same panes in a lower band, is the default; "today" keeps the
        // band of before.
        void main_split_a_is_the_default_lower_band_and_today_keeps_the_band_of_before() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            ssa::presentation::MainViewModel viewModel(service, commands, preferences);
            const MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            auto* window = harness.show({1580, 940});
            QVERIFY(window != nullptr);
            QTRY_COMPARE_WITH_TIMEOUT(window->contentItem()->size(), QSizeF(1580, 940), 1000);
            auto* bottomPane = window->findChild<QQuickItem*>(QStringLiteral("mainBottomPane"));
            auto* detailsPane = window->findChild<QQuickItem*>(QStringLiteral("mainDetailsPane"));
            auto* filterPanel = window->findChild<QQuickItem*>(QStringLiteral("mainFilterPanel"));
            QVERIFY(bottomPane != nullptr && detailsPane != nullptr && filterPanel != nullptr);
            QCOMPARE(viewModel.ui()->mainLayout(), QStringLiteral("a"));
            QCOMPARE(viewModel.ui()->bottomPaneHeight(), 0);

            // Theme.bottomPaneCompactHeight(940): 27.5% of the window height, 259 px.
            constexpr qreal compactHeight = 259;
            QTRY_VERIFY_WITH_TIMEOUT(qAbs(bottomPane->height() - compactHeight) <= 1, 1000);
            QTRY_VERIFY_WITH_TIMEOUT(detailsPane->isVisible() && filterPanel->isVisible(), 1000);
            const auto band = bottomPane->mapRectToScene(bottomPane->boundingRect());
            const auto details = detailsPane->mapRectToScene(detailsPane->boundingRect());
            const auto filters = filterPanel->mapRectToScene(filterPanel->boundingRect());
            QCOMPARE(details.top(), filters.top());
            QVERIFY(details.right() <= filters.left());
            QVERIFY(band.contains(details) && band.contains(filters));
            qInfo() << "split a band" << bottomPane->height() << "details" << details << "filters"
                    << filters;

            // "today": Theme.bottomPaneHeight(940), 34% of the window height, 320 px.
            constexpr qreal todayHeight = 320;
            viewModel.ui()->setMainLayout(QStringLiteral("today"));
            QTRY_VERIFY_WITH_TIMEOUT(qAbs(bottomPane->height() - todayHeight) <= 1, 1000);
            QVERIFY(detailsPane->isVisible() && filterPanel->isVisible());
            viewModel.ui()->setMainLayout(QStringLiteral("a"));
            QTRY_VERIFY_WITH_TIMEOUT(qAbs(bottomPane->height() - compactHeight) <= 1, 1000);
        }

        // Split "b": the details at the right in the whole height of the work area, the filters
        // alone in a band under the table. The SAM column takes the right side while it is
        // shown, and "a" brings the details back to the band.
        void main_split_b_puts_the_details_at_the_right_in_the_whole_height() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            ssa::presentation::MainViewModel viewModel(service, commands, preferences);
            MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            auto* window = harness.show({1580, 940});
            QVERIFY(window != nullptr);
            QTRY_COMPARE_WITH_TIMEOUT(window->contentItem()->size(), QSizeF(1580, 940), 1000);
            auto* workSplit = window->findChild<QQuickItem*>(QStringLiteral("mainWorkSplitView"));
            auto* table = window->findChild<QQuickItem*>(QStringLiteral("mainSsaTable"));
            auto* bottomPane = window->findChild<QQuickItem*>(QStringLiteral("mainBottomPane"));
            auto* detailsPane = window->findChild<QQuickItem*>(QStringLiteral("mainDetailsPane"));
            auto* sidePane = window->findChild<QQuickItem*>(QStringLiteral("mainDetailsSidePane"));
            auto* filterPanel = window->findChild<QQuickItem*>(QStringLiteral("mainFilterPanel"));
            auto* samColumn = window->findChild<QQuickItem*>(QStringLiteral("samColumn"));
            auto* samAreaLoader = window->findChild<QObject*>(QStringLiteral("samAreaLoader"));
            QVERIFY(workSplit != nullptr && table != nullptr && bottomPane != nullptr &&
                    detailsPane != nullptr && sidePane != nullptr && filterPanel != nullptr &&
                    samColumn != nullptr && samAreaLoader != nullptr);
            QTRY_VERIFY_WITH_TIMEOUT(detailsPane->isVisible(), 1000);
            QVERIFY(!sidePane->isVisible());

            // Theme.filterBandHeight(940): 20% of the window height, 188 px. Owner 2026-12-04:
            // plus one row of the table (25 px at the compact density, the default), 213 px.
            constexpr qreal filterBandHeight = 188 + 25;
            constexpr qreal handleWidth = 7;
            viewModel.ui()->setMainLayout(QStringLiteral("b"));
            QTRY_VERIFY_WITH_TIMEOUT(sidePane->isVisible() && sidePane->width() > 0, 1000);
            QTRY_VERIFY_WITH_TIMEOUT(qAbs(bottomPane->height() - filterBandHeight) <= 1, 1000);
            QVERIFY(!detailsPane->isVisible());
            QVERIFY(filterPanel->isVisible());
            const auto tableRect = table->mapRectToScene(table->boundingRect());
            const auto sideRect = sidePane->mapRectToScene(sidePane->boundingRect());
            const auto filtersRect = filterPanel->mapRectToScene(filterPanel->boundingRect());
            QVERIFY(sideRect.left() >= tableRect.right());
            QVERIFY(filtersRect.top() >= tableRect.bottom());
            QVERIFY(filtersRect.right() <= sideRect.left());
            // Owner 2026-12-04: the column of the details takes the whole height, the details
            // on top and the indicators under them, a gap away from the handle. Without a
            // database their message stands in for the cards.
            auto* sideColumn = window->findChild<QQuickItem*>(QStringLiteral("mainSideColumn"));
            auto* indicatorsError =
                window->findChild<QQuickItem*>(QStringLiteral("mainStageIndicatorsError"));
            QVERIFY(sideColumn != nullptr && indicatorsError != nullptr);
            QVERIFY(qAbs(sideColumn->height() - workSplit->height()) <= handleWidth);
            const auto columnRect = sideColumn->mapRectToScene(sideColumn->boundingRect());
            QCOMPARE(sideRect.top(), columnRect.top());
            QTRY_VERIFY_WITH_TIMEOUT(indicatorsError->isVisible(), 1000);
            const auto errorRect = indicatorsError->mapRectToScene(indicatorsError->boundingRect());
            QVERIFY(errorRect.top() >= sideRect.bottom());
            QVERIFY(errorRect.left() >= columnRect.left() + 8);
            QVERIFY(qAbs(errorRect.bottom() - columnRect.bottom()) <= 1);
            qInfo() << "split b table" << tableRect << "details" << sideRect << "filters"
                    << filtersRect;

            // A drag of the handle of the details column saves "Largura detalhes", as the
            // handle in the band does.
            constexpr int dragDistance = 100;
            const qreal sideWidth = sidePane->width();
            const auto sideHandle =
                sidePane->mapToScene(QPointF{-handleWidth / 2, sidePane->height() / 2}).toPoint();
            const auto sideDrop = sideHandle - QPoint{dragDistance, 0};
            QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, sideHandle);
            QTest::mouseMove(window, sideHandle - QPoint{dragDistance / 2, 0});
            QTest::mouseMove(window, sideDrop);
            QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, sideDrop);
            QTRY_COMPARE_WITH_TIMEOUT(sidePane->width(), sideWidth + dragDistance, 1000);
            QTRY_COMPARE_WITH_TIMEOUT(viewModel.ui()->detailsPanelWidth(),
                                      static_cast<int>(sideWidth) + dragDistance, 1000);

            // The filters band follows the window: a drag of it is not saved.
            constexpr qreal handleHeight = 9;
            constexpr int bandDrag = 30;
            const auto bandHandle =
                bottomPane->mapToScene(QPointF{bottomPane->width() / 2, -handleHeight / 2})
                    .toPoint();
            const auto bandDrop = bandHandle - QPoint{0, bandDrag};
            QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, bandHandle);
            QTest::mouseMove(window, bandHandle - QPoint{0, bandDrag / 2});
            QTest::mouseMove(window, bandDrop);
            QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, bandDrop);
            QTRY_VERIFY_WITH_TIMEOUT(
                qAbs(bottomPane->height() - (filterBandHeight + bandDrag)) <= 1, 1000);
            QTest::qWait(50);
            QCOMPARE(viewModel.ui()->bottomPaneHeight(), 0);

            // A SAM page in front takes the right side; the details column comes back after it.
            QQmlComponent fakeSamComponent(&harness.engine);
            fakeSamComponent.setData(R"QML(
                import QtQuick
                import QtQml.Models
                Item {
                    property int count: 1
                    property int currentIndex: 0
                    property var tabModel: ListModel { ListElement { title: "SAM teste" } }
                    function closeTab(index) { count = 0; currentIndex = -1; }
                }
            )QML",
                                     QUrl(QStringLiteral("inmemory:/FakeSamArea.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(fakeSamComponent.status() != QQmlComponent::Loading,
                                     ssa::tests::qmlLoadWaitMs());
            QVERIFY2(fakeSamComponent.isReady(), qPrintable(fakeSamComponent.errorString()));
            samAreaLoader->setProperty("sourceComponent", QVariant::fromValue(&fakeSamComponent));
            QTRY_VERIFY_WITH_TIMEOUT(window->property("samShown").toBool(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(samColumn->isVisible() && !sidePane->isVisible(), 1000);
            samAreaLoader->setProperty("sourceComponent", QVariant{});
            QTRY_VERIFY_WITH_TIMEOUT(!samColumn->isVisible() && sidePane->isVisible(), 1000);

            // Back to "a": the details in the band again, with the width saved in "b". The band
            // is Theme.bottomPaneCompactHeight(940) again: the drag in "b" left nothing.
            constexpr qreal compactHeight = 259;
            viewModel.ui()->setMainLayout(QStringLiteral("a"));
            QTRY_VERIFY_WITH_TIMEOUT(detailsPane->isVisible() && !sidePane->isVisible(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(qAbs(bottomPane->height() - compactHeight) <= 1, 1000);
            QTRY_COMPARE_WITH_TIMEOUT(detailsPane->width(), sideWidth + dragDistance, 1000);
        }

        // Split "b2" (owner 2026-12-04): the filters under the details in the column at the
        // right, the indicators alone in a band under the table as tall as they are. Without the
        // details the filters go back under the table, with the indicators under them.
        void main_split_b2_puts_the_filters_under_the_details_and_the_indicators_under_the_table() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            ssa::presentation::MainViewModel viewModel(service, commands, preferences);
            MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            auto* window = harness.show({1580, 940});
            QVERIFY(window != nullptr);
            QTRY_COMPARE_WITH_TIMEOUT(window->contentItem()->size(), QSizeF(1580, 940), 1000);
            auto* workSplit = window->findChild<QQuickItem*>(QStringLiteral("mainWorkSplitView"));
            auto* table = window->findChild<QQuickItem*>(QStringLiteral("mainSsaTable"));
            auto* bottomPane = window->findChild<QQuickItem*>(QStringLiteral("mainBottomPane"));
            auto* sideColumn = window->findChild<QQuickItem*>(QStringLiteral("mainSideColumn"));
            auto* sidePane = window->findChild<QQuickItem*>(QStringLiteral("mainDetailsSidePane"));
            auto* filterPanel = window->findChild<QQuickItem*>(QStringLiteral("mainFilterPanel"));
            auto* indicatorsError =
                window->findChild<QQuickItem*>(QStringLiteral("mainStageIndicatorsError"));
            QVERIFY(workSplit != nullptr && table != nullptr && bottomPane != nullptr &&
                    sideColumn != nullptr && sidePane != nullptr && filterPanel != nullptr &&
                    indicatorsError != nullptr);
            const auto rectOf = [](const QQuickItem* item) {
                return item->mapRectToScene(item->boundingRect());
            };

            viewModel.ui()->setMainLayout(QStringLiteral("b2"));
            QTRY_VERIFY_WITH_TIMEOUT(sidePane->isVisible() && sidePane->width() > 0, 1000);
            QTRY_VERIFY_WITH_TIMEOUT(indicatorsError->isVisible(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(rectOf(filterPanel).top() >= rectOf(sidePane).bottom(), 1000);
            const auto columnRect = rectOf(sideColumn);
            const auto filtersRect = rectOf(filterPanel);
            QVERIFY(qAbs(sideColumn->height() - workSplit->height()) <= 7);
            QCOMPARE(rectOf(sidePane).top(), columnRect.top());
            QVERIFY(filtersRect.left() >= columnRect.left() + 8);
            QVERIFY(qAbs(filtersRect.bottom() - columnRect.bottom()) <= 1);
            // Theme.bottomPaneCompactHeight(940): 27.5% of the window height, 259 px.
            QVERIFY(qAbs(filterPanel->height() - 259) <= 1);
            // The band holds the indicators only (here their message) and is as tall as they are.
            const auto errorRect = rectOf(indicatorsError);
            QVERIFY(errorRect.top() >= rectOf(table).bottom());
            QVERIFY(errorRect.right() <= columnRect.left());
            QTRY_VERIFY_WITH_TIMEOUT(qAbs(bottomPane->height() - indicatorsError->height()) <= 1,
                                     1000);
            qInfo() << "split b2 table" << rectOf(table) << "details" << rectOf(sidePane)
                    << "filters" << filtersRect << "band" << rectOf(bottomPane);

            // Without the details the column goes away and the filters come back under the
            // table, with the indicators under them, in the band of split "a".
            constexpr qreal compactHeight = 259;
            viewModel.ui()->setDetailsVisible(false);
            QTRY_VERIFY_WITH_TIMEOUT(!sideColumn->isVisible(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(qAbs(bottomPane->height() - compactHeight) <= 1, 1000);
            QVERIFY(rectOf(filterPanel).top() >= rectOf(table).bottom());
            QVERIFY(rectOf(indicatorsError).top() >= rectOf(filterPanel).bottom());
        }

        // Review of f3bbe5c (2026-12-04): in split "b2" hiding the filters in the Exibir menu
        // hides the filters of the right column too, and a click on the handle of the column
        // (no drag) saves no width, also while the filters hold the column wider than the saved
        // width (P148 (o3)). Owner 2026-12-04: beside the column the table
        // keeps a theme gap from the handle, so its border shows.
        void main_split_b2_hides_its_side_filters_and_a_click_saves_no_width() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            ssa::presentation::MainViewModel viewModel(service, commands, preferences);
            MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            auto* window = harness.show({1580, 940});
            QVERIFY(window != nullptr);
            QTRY_COMPARE_WITH_TIMEOUT(window->contentItem()->size(), QSizeF(1580, 940), 1000);
            auto* table = window->findChild<QQuickItem*>(QStringLiteral("mainSsaTable"));
            auto* sideColumn = window->findChild<QQuickItem*>(QStringLiteral("mainSideColumn"));
            auto* sidePane = window->findChild<QQuickItem*>(QStringLiteral("mainDetailsSidePane"));
            auto* filterPanel = window->findChild<QQuickItem*>(QStringLiteral("mainFilterPanel"));
            QVERIFY(table != nullptr && sideColumn != nullptr && sidePane != nullptr &&
                    filterPanel != nullptr);
            const auto rectOf = [](const QQuickItem* item) {
                return item->mapRectToScene(item->boundingRect());
            };

            // A saved width under the 528 px the filters need in the column.
            constexpr int savedWidth = 420;
            viewModel.ui()->setDetailsPanelWidth(savedWidth);
            QCOMPARE(viewModel.ui()->detailsPreferredWidth(), savedWidth);
            viewModel.ui()->setMainLayout(QStringLiteral("b2"));
            QTRY_VERIFY_WITH_TIMEOUT(sidePane->isVisible() && filterPanel->isVisible(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(sideColumn->width() >= 528, 1000);

            // The table border: the gap (8) and the handle (7) before the column.
            QTRY_COMPARE_WITH_TIMEOUT(qRound(rectOf(sideColumn).left() - rectOf(table).right()),
                                      8 + 7, 1000);

            // A click on the handle, with no drag, keeps the saved width.
            constexpr qreal handleWidth = 7;
            const auto handle =
                sideColumn->mapToScene(QPointF{-handleWidth / 2, sideColumn->height() / 2})
                    .toPoint();
            QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, handle);
            QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, handle);
            QTest::qWait(50);
            QCOMPARE(viewModel.ui()->detailsPanelWidth(), savedWidth);

            // The filters entry of the Exibir menu hides them in the column too; the column stays
            // with the details.
            viewModel.ui()->setFiltersVisible(false);
            QTRY_VERIFY_WITH_TIMEOUT(!filterPanel->isVisible(), 1000);
            QVERIFY(sideColumn->isVisible() && sidePane->isVisible());
            QTRY_COMPARE_WITH_TIMEOUT(sidePane->height(), sideColumn->height(), 1000);
            viewModel.ui()->setFiltersVisible(true);
            QTRY_VERIFY_WITH_TIMEOUT(filterPanel->isVisible(), 1000);
            // The column lays the details and the filters out again in a later polish.
            QTRY_VERIFY_WITH_TIMEOUT(rectOf(filterPanel).top() >= rectOf(sidePane).bottom(), 1000);
        }

        // "Divisao da tela" in Exibir, right after the filters entry, holds the four splits in
        // order; one is always the chosen one, also after a click on the chosen one.
        void view_menu_split_entries_keep_exactly_one_chosen() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            ssa::presentation::MainViewModel viewModel(service, commands, preferences);
            const MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            QVERIFY(harness.show({1180, 760}) != nullptr);
            auto* viewMenu = harness.mainWindow->findChild<QObject*>(QStringLiteral("viewMenu"));
            auto* splitMenu =
                harness.mainWindow->findChild<QObject*>(QStringLiteral("mainLayoutMenu"));
            QVERIFY(viewMenu != nullptr && splitMenu != nullptr);
            QCOMPARE(splitMenu->property("title").toString(),
                     QStringLiteral("Divis\u00E3o da tela"));
            const auto itemAt = [](QObject& menu, const int index) {
                QQuickItem* item = nullptr;
                QMetaObject::invokeMethod(&menu, "itemAt", Q_RETURN_ARG(QQuickItem*, item),
                                          Q_ARG(int, index));
                return item;
            };
            const auto* filtersEntry = itemAt(*viewMenu, 1);
            auto* splitEntry = itemAt(*viewMenu, 2);
            QVERIFY(filtersEntry != nullptr && splitEntry != nullptr);
            QCOMPARE(filtersEntry->objectName(), QStringLiteral("toggleFiltersMenuItem"));
            QCOMPARE(qvariant_cast<QObject*>(splitEntry->property("subMenu")), splitMenu);

            const QStringList names{
                QStringLiteral("mainLayoutTodayItem"), QStringLiteral("mainLayoutAItem"),
                QStringLiteral("mainLayoutBItem"), QStringLiteral("mainLayoutB2Item")};
            const QStringList texts{QStringLiteral("Detalhes e filtros embaixo"),
                                    QStringLiteral("Faixa de baixo menor (padr\u00E3o)"),
                                    QStringLiteral("Detalhes na lateral direita"),
                                    QStringLiteral("Detalhes e filtros na lateral direita")};
            const QStringList values{QStringLiteral("today"), QStringLiteral("a"),
                                     QStringLiteral("b"), QStringLiteral("b2")};
            QCOMPARE(splitMenu->property("count").toInt(), 4);
            QList<QQuickItem*> entries;
            for (int index = 0; index < 4; ++index) {
                auto* entry = itemAt(*splitMenu, index);
                QVERIFY(entry != nullptr);
                QCOMPARE(entry->objectName(), names.at(index));
                QCOMPARE(entry->property("text").toString(), texts.at(index));
                QVERIFY(entry->property("checkable").toBool());
                entries.push_back(entry);
            }
            const auto checkedCount = [&entries] {
                return static_cast<int>(std::ranges::count_if(entries, [](const QQuickItem* entry) {
                    return entry->property("checked").toBool();
                }));
            };
            QCOMPARE(checkedCount(), 1);
            QVERIFY(entries.at(1)->property("checked").toBool());

            // A real click (press and release) goes through the check state of the entry, as the
            // mouse does: the chosen "a" first, then "b" twice, "b2", "today" and "a".
            // A sub-menu opens from its entry in the open parent menu; popup() on it alone left
            // it closed (2026-12-04 run).
            QVERIFY(QMetaObject::invokeMethod(viewMenu, "popup"));
            QTRY_VERIFY_WITH_TIMEOUT(splitEntry->isVisible() && splitEntry->width() > 0, 1000);
            QVERIFY(QMetaObject::invokeMethod(splitEntry, "click"));
            QTRY_VERIFY_WITH_TIMEOUT(entries.front()->isVisible() && entries.front()->width() > 0,
                                     1000);
            for (const int index : {1, 2, 2, 3, 0, 1}) {
                QVERIFY(QMetaObject::invokeMethod(entries.at(index), "click"));
                QTRY_COMPARE_WITH_TIMEOUT(viewModel.ui()->mainLayout(), values.at(index), 1000);
                QCOMPARE(checkedCount(), 1);
                QVERIFY2(entries.at(index)->property("checked").toBool(),
                         qPrintable(names.at(index)));
            }
            QVERIFY(QMetaObject::invokeMethod(splitMenu, "close"));
        }

        // Owner 2026-12-16 (P177 (3) and (4)): "Compactar banco" in Manutencao and sentence case
        // in Exibir ("Ocultar/Exibir detalhes das SSAs" and "Ocultar/Exibir filtros").
        void maintenance_menu_uses_compactar_banco_and_view_menu_uses_sentence_case() {
            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            ssa::presentation::MainViewModel viewModel(service, commands, preferences);
            const MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            auto* compact = harness.mainWindow->findChild<QQuickItem*>(
                QStringLiteral("compactDatabaseMenuItem"));
            auto* details =
                harness.mainWindow->findChild<QQuickItem*>(QStringLiteral("toggleDetailsMenuItem"));
            auto* filters =
                harness.mainWindow->findChild<QQuickItem*>(QStringLiteral("toggleFiltersMenuItem"));
            QVERIFY(compact != nullptr && details != nullptr && filters != nullptr);
            QCOMPARE(compact->property("text").toString(), QStringLiteral("Compactar banco"));
            viewModel.ui()->setDetailsVisible(true);
            QTRY_COMPARE_WITH_TIMEOUT(details->property("text").toString(),
                                      QStringLiteral("Ocultar detalhes das SSAs"), 1000);
            viewModel.ui()->setDetailsVisible(false);
            QTRY_COMPARE_WITH_TIMEOUT(details->property("text").toString(),
                                      QStringLiteral("Exibir detalhes das SSAs"), 1000);
            viewModel.ui()->setFiltersVisible(true);
            QTRY_COMPARE_WITH_TIMEOUT(filters->property("text").toString(),
                                      QStringLiteral("Ocultar filtros"), 1000);
            viewModel.ui()->setFiltersVisible(false);
            QTRY_COMPARE_WITH_TIMEOUT(filters->property("text").toString(),
                                      QStringLiteral("Exibir filtros"), 1000);
        }

        // Owner 2026-12-17 (item g): every menu of the main menu bar and every submenu widens to
        // fit its items without truncating any item's contentItem at the 1180x760 window.
        void menu_bar_menus_and_submenus_show_every_item_without_truncation() {
            constexpr QSize kWindowSize{1180, 760};
            constexpr int kWaitTimeoutMs = 1000;
            constexpr int kMinimumMenuCount = 8;
            constexpr int kMinimumSubmenuCount = 2;

            auto repository = std::make_shared<ssa::tests::presentation_smoke::FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<ssa::tests::presentation_smoke::FakeCommands>();
            auto preferences = std::make_shared<ssa::tests::presentation_smoke::FakePreferences>();
            auto samSite = std::make_shared<const EverySsaSamSite>();
            auto samSavedFiles = std::make_shared<DiscardingSamSavedFiles>();
            ssa::presentation::MainViewModel viewModel(
                service, commands, preferences, nullptr, nullptr, nullptr, nullptr, nullptr,
                nullptr, nullptr, nullptr, {}, true, nullptr, nullptr, samSite, samSavedFiles);
            const MainWindowHarness harness(viewModel);
            QVERIFY2(harness.mainWindow != nullptr, qPrintable(harness.error));
            auto* window = harness.show(kWindowSize);
            QVERIFY(window != nullptr);

            // Populate filter undo history so "Voltar filtros" has items to inspect too.
            QTRY_VERIFY_WITH_TIMEOUT(!viewModel.browse()->status()->loading(), kWaitTimeoutMs);
            viewModel.browse()->search()->setText(QStringLiteral("filtro 1"));
            viewModel.browse()->search()->apply();
            QTRY_VERIFY_WITH_TIMEOUT(viewModel.browse()->canUndoFilters() &&
                                         viewModel.browse()->filterUndoDepth() >= 1,
                                     kWaitTimeoutMs);

            const auto findTextItem = [](QQuickItem& rootItem) -> QQuickItem* {
                QList<QQuickItem*> pending{&rootItem};
                while (!pending.isEmpty()) {
                    auto* current = pending.takeFirst();
                    if (current->metaObject()->indexOfProperty("truncated") >= 0) {
                        return current;
                    }
                    pending.append(current->childItems());
                }
                return nullptr;
            };

            std::vector<QQuickItem*> barItems;
            for (auto* item : window->findChildren<QQuickItem*>()) {
                if (item->isVisible() && item->inherits("QQuickMenuBarItem") &&
                    item->property("menu").value<QObject*>() != nullptr) {
                    barItems.push_back(item);
                }
            }
            std::ranges::sort(barItems, {}, [window](const QQuickItem* item) {
                return item->mapToItem(window->contentItem(), QPointF{}).x();
            });
            QVERIFY2(barItems.size() >= static_cast<std::size_t>(kMinimumMenuCount),
                     qPrintable(QString::number(barItems.size())));

            int checkedMenus = 0;
            int checkedSubmenus = 0;
            int checkedItems = 0;
            const qreal maxAllowedWidth = kWindowSize.width() / 2;

            // A submenu opens from its entry in the open parent menu (popup() on the submenu
            // alone leaves it closed): parentMenu and entry are null for a menu of the bar.
            const auto verifyMenu = [&](auto& self, QObject& menu, const QString& label,
                                        QObject* parentMenu, QQuickItem* entry) -> void {
                if (parentMenu != nullptr && entry != nullptr) {
                    QVERIFY2(QMetaObject::invokeMethod(parentMenu, "popup"), qPrintable(label));
                    QTRY_VERIFY2_WITH_TIMEOUT(parentMenu->property("opened").toBool(),
                                              qPrintable(label), kWaitTimeoutMs);
                    QVERIFY2(QMetaObject::invokeMethod(entry, "triggered"), qPrintable(label));
                } else {
                    QVERIFY2(QMetaObject::invokeMethod(&menu, "popup"), qPrintable(label));
                }
                QTRY_VERIFY2_WITH_TIMEOUT(menu.property("opened").toBool(), qPrintable(label),
                                          kWaitTimeoutMs);
                QVERIFY(QQuickTest::qWaitForPolish(window));

                const qreal menuWidth = menu.property("width").toReal();
                const qreal padding =
                    menu.property("leftPadding").toReal() + menu.property("rightPadding").toReal();
                QVERIFY2(menuWidth > 0.0 && menuWidth <= maxAllowedWidth,
                         qPrintable(QStringLiteral("%1 width=%2 max=%3")
                                        .arg(label)
                                        .arg(menuWidth)
                                        .arg(maxAllowedWidth)));

                std::vector<std::tuple<QObject*, QQuickItem*, QString>> submenus;
                const int count = menu.property("count").toInt();
                QVERIFY2(count > 0, qPrintable(label));
                for (int index = 0; index < count; ++index) {
                    QQuickItem* item = nullptr;
                    QVERIFY(QMetaObject::invokeMethod(
                        &menu, "itemAt", Q_RETURN_ARG(QQuickItem*, item), Q_ARG(int, index)));
                    QVERIFY(item != nullptr);
                    if (!item->inherits("QQuickMenuItem")) {
                        continue;
                    }
                    const QString itemText = item->property("text").toString();
                    const QString itemPath = label + QStringLiteral(" > ") + itemText;
                    QTRY_VERIFY2_WITH_TIMEOUT(item->isVisible() && item->width() > 0.0,
                                              qPrintable(itemPath), kWaitTimeoutMs);
                    QVERIFY2(menuWidth >= item->implicitWidth() + padding,
                             qPrintable(QStringLiteral("%1 implicit=%2 padding=%3 menu=%4")
                                            .arg(itemPath)
                                            .arg(item->implicitWidth())
                                            .arg(padding)
                                            .arg(menuWidth)));
                    auto* contentItem = item->property("contentItem").value<QQuickItem*>();
                    QVERIFY2(contentItem != nullptr, qPrintable(itemPath));
                    auto* textItem = findTextItem(*contentItem);
                    QVERIFY2(textItem != nullptr, qPrintable(itemPath));
                    QVERIFY2(!textItem->property("truncated").toBool(),
                             qPrintable(QStringLiteral("%1 truncated (menu=%2 implicit=%3)")
                                            .arg(itemPath)
                                            .arg(menuWidth)
                                            .arg(item->implicitWidth())));
                    ++checkedItems;
                    if (auto* subMenu = item->property("subMenu").value<QObject*>()) {
                        submenus.emplace_back(subMenu, item, itemPath);
                    }
                }
                ++checkedMenus;

                QVERIFY(QMetaObject::invokeMethod(&menu, "close"));
                QTRY_VERIFY_WITH_TIMEOUT(!menu.property("visible").toBool(), kWaitTimeoutMs);
                if (parentMenu != nullptr) {
                    QVERIFY(QMetaObject::invokeMethod(parentMenu, "close"));
                    QTRY_VERIFY_WITH_TIMEOUT(!parentMenu->property("visible").toBool(),
                                             kWaitTimeoutMs);
                }

                for (const auto& [subMenu, subEntry, subLabel] : submenus) {
                    ++checkedSubmenus;
                    self(self, *subMenu, subLabel, &menu, subEntry);
                    if (QTest::currentTestFailed()) {
                        return;
                    }
                }
            };

            for (auto* barItem : barItems) {
                auto* menu = barItem->property("menu").value<QObject*>();
                QVERIFY(menu != nullptr);
                verifyMenu(verifyMenu, *menu, barItem->property("text").toString(), nullptr,
                           nullptr);
                if (QTest::currentTestFailed()) {
                    return;
                }
            }
            QVERIFY(checkedMenus >= kMinimumMenuCount + kMinimumSubmenuCount);
            QVERIFY(checkedSubmenus >= kMinimumSubmenuCount);
            QVERIFY(checkedItems > 0);
        }
    };

} // namespace

QTEST_MAIN(HelpAboutQmlTest)

#include "HelpAboutQmlTest.moc"
