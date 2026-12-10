// Qt Quick Test runner for the SAM tabs (P126), offscreen: Qt WebEngine is started before the
// application object, then Theme and the SAM components are registered from the app sources. The
// pages the tests save to the temp folder are removed at the end. "realSamPage" is the real view
// model over the real SamSite, so the "Abrir" rule the tests see is the program's own;
// "realUiSettings" is the real options model, so the zoom range is the program's own too.
#include "platform/SamSite.h"
#include "presentation/SamPageViewModel.h"
#include "presentation/UiSettingsViewModel.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QHostAddress>
#include <QQmlContext>
#include <QQmlEngine>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrl>
#include <QtQml/qqml.h>
#include <QtQuickTest/quicktest.h>
#include <QtWebEngineQuick/qtwebenginequickglobal.h>

#include <memory>

namespace {

    class Setup final : public QObject {
        Q_OBJECT

      public slots:
        // P132 (c): a local server that answers every request with HTTP 401 (Basic), so a test
        // sees what a SAM password request does in a tab.
        void applicationAvailable() {
            if (!authServer_.listen(QHostAddress::LocalHost)) {
                qWarning() << "SAM tabs test: no local server for the password test";
                return;
            }
            connect(&authServer_, &QTcpServer::newConnection, this, [this] {
                QTcpSocket* socket = authServer_.nextPendingConnection();
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
                // shortcut: answers on the first packet; a local GET fits in one.
                connect(socket, &QTcpSocket::readyRead, socket, [socket] {
                    socket->readAll();
                    const QByteArray body =
                        "<html><head><title>Senha pedida</title></head><body>401</body></html>";
                    socket->write("HTTP/1.1 401 Unauthorized\r\n"
                                  "WWW-Authenticate: Basic realm=\"SAM test\"\r\n"
                                  "Content-Type: text/html\r\nContent-Length: " +
                                  QByteArray::number(body.size()) +
                                  "\r\nConnection: close\r\n\r\n" + body);
                    socket->disconnectFromHost();
                });
            });
        }

        void qmlEngineAvailable(QQmlEngine* engine) {
            engine->rootContext()->setContextProperty(QStringLiteral("realSamPage"), &realSamPage_);
            engine->rootContext()->setContextProperty(QStringLiteral("realUiSettings"),
                                                      &realUiSettings_);
            engine->rootContext()->setContextProperty(
                QStringLiteral("authPageUrl"),
                authServer_.isListening()
                    ? QStringLiteral("http://127.0.0.1:%1/protected").arg(authServer_.serverPort())
                    : QString{});
            const QDir components{QStringLiteral(SSA_QML_COMPONENTS_DIR)};
            const QUrl theme =
                QUrl::fromLocalFile(QDir{QStringLiteral(SSA_QML_DIR)}.filePath("Theme.qml"));
            qmlRegisterSingletonType(theme, "SsaConsultaRapida", 1, 0, "Theme");
            for (const char* name :
                 {"SamArea", "SamPage", "SamTabBar", "TabFace", "IconButton", "SamReportsPanel"}) {
                qmlRegisterType(QUrl::fromLocalFile(components.filePath(QString::fromLatin1(name) +
                                                                        QStringLiteral(".qml"))),
                                "SsaConsultaRapida", 1, 0, name);
            }
        }

        // The tests save their pages as sam_quick_test*.mhtml in the temp folder, one as
        // sam_quick_test*.exe, a name "Abrir" refuses, and print sam_quick_test.pdf there.
        void cleanupTestCase() {
            const QDir temp = QDir::temp();
            for (const QString& name : temp.entryList({QStringLiteral("sam_quick_test*.mhtml"),
                                                       QStringLiteral("sam_quick_test*.exe"),
                                                       QStringLiteral("sam_quick_test*.pdf")},
                                                      QDir::Files)) {
                if (!QFile::remove(temp.filePath(name))) {
                    qWarning() << "SAM tabs test: saved page not removed:" << temp.filePath(name);
                }
            }
        }

      private:
        QTcpServer authServer_;
        ssa::presentation::SamPageViewModel realSamPage_{
            std::make_shared<const ssa::platform::SamSite>(
                QUrl{QStringLiteral("https://sam.example/SAM_SMA/")}),
            nullptr};
        // The page mode and the zoom SamArea reads and writes; no preference file behind it.
        ssa::presentation::UiSettingsViewModel realUiSettings_;
    };

} // namespace

int main(int argc, char** argv) {
    QtWebEngineQuick::initialize();
    Setup setup;
    return quick_test_main_with_setup(argc, argv, "sam_tabs", QUICK_TEST_SOURCE_DIR, &setup);
}

#include "SamTabsQuickTest.moc"
