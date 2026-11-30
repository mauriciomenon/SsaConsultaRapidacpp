// Qt Quick Test runner for the SAM tabs (P126), offscreen: Qt WebEngine is started before the
// application object, then Theme and the SAM components are registered from the app sources.
#include <QDir>
#include <QQmlEngine>
#include <QUrl>
#include <QtQml/qqml.h>
#include <QtQuickTest/quicktest.h>
#include <QtWebEngineQuick/qtwebenginequickglobal.h>

namespace {

    class Setup final : public QObject {
        Q_OBJECT

      public slots:
        void qmlEngineAvailable(QQmlEngine* engine) {
            Q_UNUSED(engine);
            const QDir components{QStringLiteral(SSA_QML_COMPONENTS_DIR)};
            const QUrl theme =
                QUrl::fromLocalFile(QDir{QStringLiteral(SSA_QML_DIR)}.filePath("Theme.qml"));
            qmlRegisterSingletonType(theme, "SsaConsultaRapida", 1, 0, "Theme");
            for (const char* name : {"SamArea", "SamPage", "SamTabBar"}) {
                qmlRegisterType(QUrl::fromLocalFile(components.filePath(QString::fromLatin1(name) +
                                                                        QStringLiteral(".qml"))),
                                "SsaConsultaRapida", 1, 0, name);
            }
        }
    };

} // namespace

int main(int argc, char** argv) {
    QtWebEngineQuick::initialize();
    Setup setup;
    return quick_test_main_with_setup(argc, argv, "sam_tabs", QUICK_TEST_SOURCE_DIR, &setup);
}

#include "SamTabsQuickTest.moc"
