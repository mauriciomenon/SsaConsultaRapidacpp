// Qt Quick Test runner for the analytics tst_*.qml files: registers Theme and the module types.
#include <QByteArray>
#include <QDir>
#include <QFileInfo>
#include <QList>
#include <QQmlEngine>
#include <QtEnvironmentVariables>
#include <QtQml/qqml.h>
#include <QtQuickTest/quicktest.h>

namespace {

    // The files under test take the module's types by name (a card uses IconButton, a panel its
    // rows), so every analytics and component file is a type of the module here, as in the app.
    void registerModuleTypes(const QDir& folder) {
        // The Qt docs do not say whether the name is copied, so it lives as long as the runner.
        static QList<QByteArray> typeNames;
        for (const QFileInfo& file : folder.entryInfoList({QStringLiteral("*.qml")}, QDir::Files)) {
            if (!file.baseName().startsWith(QStringLiteral("tst_"))) {
                typeNames.append(file.baseName().toUtf8());
                qmlRegisterType(QUrl::fromLocalFile(file.filePath()), "SsaConsultaRapida", 1, 0,
                                typeNames.constLast().constData());
            }
        }
    }

    [[nodiscard]] QDir repositoryRoot() {
        QDir root = QFileInfo(QString::fromUtf8(__FILE__)).dir();
        if (!root.cdUp() || !root.cdUp()) {
            qFatal("test repository root could not be resolved");
        }
        return root;
    }

    class Setup final : public QObject {
        Q_OBJECT

      public:
        // Built before the application: a run outside ctest (one file with -input) measures text
        // with the same fonts as ctest; the offscreen platform finds no font on Windows by itself
        // (owner 2026-12-07: a fallback font made the Preferences tab titles 1284 px for 684).
        Setup() {
#ifdef Q_OS_WIN
            if (qEnvironmentVariableIsEmpty("QT_QPA_FONTDIR")) {
                qputenv("QT_QPA_FONTDIR", qgetenv("WINDIR") + "/Fonts");
            }
#endif
        }

      public slots:
        void qmlEngineAvailable(QQmlEngine* engine) {
            const QDir root = repositoryRoot();
            const QUrl themeUrl =
                QUrl::fromLocalFile(root.filePath(QStringLiteral("app/desktop/qml/Theme.qml")));
            qmlRegisterSingletonType(themeUrl, "SsaConsultaRapida", 1, 0, "Theme");

            const QDir analytics(root.filePath(QStringLiteral("app/desktop/qml/analytics")));
            registerModuleTypes(analytics);
            registerModuleTypes(QDir{root.filePath(QStringLiteral("app/desktop/qml/components"))});

            engine->addImportPath(root.filePath(QStringLiteral("app/desktop/qml")));
            engine->addImportPath(analytics.path());
        }
    };

} // namespace

QUICK_TEST_MAIN_WITH_SETUP(AnalyticsCharts, Setup)

#include "AnalyticsChartsQmlQuickTest.moc"
