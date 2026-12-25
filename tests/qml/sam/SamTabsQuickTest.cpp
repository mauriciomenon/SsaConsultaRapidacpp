// Qt Quick Test runner for the SAM tabs (P126), offscreen: Qt WebEngine is started before the
// application object, then Theme and the SAM components are registered from the app sources. The
// pages the tests save to the temp folder are removed at the end. "realSamPage" is the real view
// model over the real SamSite, so the "Abrir" rule the tests see is the program's own;
// "realUiSettings" is the real options model, so the zoom range is the program's own too.
#include "platform/SamSite.h"
#include "presentation/SamPageViewModel.h"
#include "presentation/UiSettingsViewModel.h"

#include <QByteArray>
#include <QByteArrayView>
#include <QDebug>
#include <QDir>
#include <QFile>
#include <QHostAddress>
#include <QList>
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

    // The local server of the tests. P132 (c): its password address answers HTTP 401 (Basic), so
    // a test sees what a SAM password request does in a tab. P140 (c): any other address answers
    // a page titled with the method and body of the request, so a test sees whether a form's
    // POST data reached the new tab.
    constexpr QByteArrayView kPasswordPath{"/protected"};
    constexpr QByteArrayView kPasswordHead{
        "HTTP/1.1 401 Unauthorized\r\nWWW-Authenticate: Basic realm=\"SAM test\"\r\n"};
    constexpr QByteArrayView kPageHead{"HTTP/1.1 200 OK\r\n"};
    constexpr QByteArrayView kHeadersEnd{"\r\n\r\n"};
    constexpr QByteArrayView kContentLength{"content-length:"};

    // Answers once the whole request is in: the headers and a POST body may come in more than
    // one packet, so the request stays in the socket until then.
    void answer(QTcpSocket* socket) {
        const QByteArray request = socket->peek(socket->bytesAvailable());
        const qsizetype headersEnd = request.indexOf(kHeadersEnd);
        if (headersEnd < 0) {
            return;
        }
        qlonglong bodyLength = 0;
        for (const QByteArray& line : request.first(headersEnd).split('\n')) {
            const QByteArray lowered = line.toLower();
            if (lowered.startsWith(kContentLength)) {
                bodyLength = lowered.sliced(kContentLength.size()).trimmed().toLongLong();
            }
        }
        const QByteArray body = request.sliced(headersEnd + kHeadersEnd.size());
        if (body.size() < bodyLength) {
            return;
        }
        socket->readAll();
        const QList<QByteArray> requestLine = request.first(request.indexOf("\r\n")).split(' ');
        const bool passwordPage = requestLine.value(1) == kPasswordPath;
        const QByteArray title =
            passwordPage ? QByteArray("Senha pedida") : requestLine.value(0) + ' ' + body;
        const QByteArray page = "<html><head><title>" + title + "</title></head></html>";
        socket->write(QByteArray(passwordPage ? kPasswordHead : kPageHead) +
                      "Content-Type: text/html\r\nContent-Length: " +
                      QByteArray::number(page.size()) + "\r\nConnection: close\r\n\r\n" + page);
        socket->disconnectFromHost();
    }

    class Setup final : public QObject {
        Q_OBJECT

      public slots:
        void applicationAvailable() {
            if (!server_.listen(QHostAddress::LocalHost)) {
                qWarning() << "SAM tabs test: no local server for the password and POST tests";
                return;
            }
            connect(&server_, &QTcpServer::newConnection, this, [this] {
                QTcpSocket* socket = server_.nextPendingConnection();
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
                connect(socket, &QTcpSocket::readyRead, socket, [socket] { answer(socket); });
            });
        }

        void qmlEngineAvailable(QQmlEngine* engine) {
            engine->rootContext()->setContextProperty(QStringLiteral("realSamPage"), &realSamPage_);
            engine->rootContext()->setContextProperty(QStringLiteral("realUiSettings"),
                                                      &realUiSettings_);
            // Both addresses are empty when the server did not start; their tests check that.
            const QString origin = QStringLiteral("http://127.0.0.1:%1").arg(server_.serverPort());
            engine->rootContext()->setContextProperty(
                QStringLiteral("authPageUrl"),
                server_.isListening() ? origin + QString::fromLatin1(kPasswordPath) : QString{});
            engine->rootContext()->setContextProperty(
                QStringLiteral("postPageUrl"),
                server_.isListening() ? origin + QStringLiteral("/posted") : QString{});
            const QDir components{QStringLiteral(SSA_QML_COMPONENTS_DIR)};
            const QUrl theme =
                QUrl::fromLocalFile(QDir{QStringLiteral(SSA_QML_DIR)}.filePath("Theme.qml"));
            qmlRegisterSingletonType(theme, "SsaConsultaRapida", 1, 0, "Theme");
            for (const char* name : {"SamArea", "SamPage", "SamTabBar", "TabFace", "IconButton",
                                     "ActionButton", "SamReportsPanel"}) {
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
        QTcpServer server_;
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
