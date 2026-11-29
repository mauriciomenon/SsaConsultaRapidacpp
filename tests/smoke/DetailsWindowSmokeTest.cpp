// QtTest smoke test: the desktop app opens the details window on a database with legacy columns.
#include "domain/ColumnCatalog.h"

#include <QDir>
#include <QFile>
#include <QImage>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

#include <memory>
#include <sqlite3.h>
#include <string>

namespace {

    class DetailsWindowSmokeTest final : public QObject {
        Q_OBJECT

      private slots:
        void legacyFieldsDoNotTerminateDesktop() {
            // Keep fixtures inside the build tree, including in restricted Windows runners.
            QTemporaryDir temporaryDirectory(QDir::currentPath() + "/details-smoke-XXXXXX");
            QVERIFY(temporaryDirectory.isValid());
            const auto databasePath = temporaryDirectory.filePath("ssas.db");
            sqlite3* rawDatabase = nullptr;
            const int opened = sqlite3_open(databasePath.toUtf8().constData(), &rawDatabase);
            std::unique_ptr<sqlite3, decltype(&sqlite3_close)> database(rawDatabase, sqlite3_close);
            QCOMPARE(opened, SQLITE_OK);
            std::string sql = "CREATE TABLE ssa_table(id INTEGER PRIMARY KEY";
            for (const auto& column : ssa::domain::ColumnCatalog::all()) {
                if (column.key != "id") {
                    sql += ",\"" + column.key + "\" TEXT";
                }
            }
            sql += R"SQL(,valores_originais TEXT,unknown_legacy_column TEXT);
                INSERT INTO ssa_table(numero_ssa,situacao,descricao_ssa,setor_executor,
                                      valores_originais,unknown_legacy_column)
                VALUES('202600001','APV','Smoke de detalhes','IEE3',
                       '{"data_cadastro":"02/01/2026 10:00:00"}','legacy value');)SQL";
            const int created =
                sqlite3_exec(database.get(), sql.c_str(), nullptr, nullptr, nullptr);
            QVERIFY2(created == SQLITE_OK, sqlite3_errmsg(database.get()));
            database.reset();

            const auto screenshotPath = QDir::current().filePath("details-legacy.png");
            QVERIFY(!QFile::exists(screenshotPath) || QFile::remove(screenshotPath));
            QProcess desktop;
            auto environment = QProcessEnvironment::systemEnvironment();
            environment.insert("QT_QPA_PLATFORM", "offscreen");
            environment.insert("QT_QUICK_BACKEND", "software");
            desktop.setProcessEnvironment(environment);
            desktop.setProcessChannelMode(QProcess::MergedChannels);
            desktop.start(QString::fromUtf8(SSA_DESKTOP_EXECUTABLE),
                          {"--project-root", temporaryDirectory.path(), "--db", databasePath,
                           "--config-dir", temporaryDirectory.filePath("config"),
                           "--open-details-window", "--screenshot", screenshotPath});
            QVERIFY2(desktop.waitForStarted(5000), qPrintable(desktop.errorString()));
            if (!desktop.waitForFinished(40000)) {
                desktop.kill();
                desktop.waitForFinished();
                QFAIL(qPrintable(QString::fromUtf8(desktop.readAll())));
            }
            QFile log(temporaryDirectory.filePath("config/logs/ssa.log"));
            QByteArray messages;
            if (log.exists()) {
                QVERIFY(log.open(QIODevice::ReadOnly));
                messages = log.readAll();
            }
            const auto output = desktop.readAll() + messages;
            QVERIFY2(desktop.exitStatus() == QProcess::NormalExit, output.constData());
            QVERIFY2(desktop.exitCode() == 0, output.constData());
            const QImage screenshot(screenshotPath);
            QVERIFY2(!screenshot.isNull(), output.constData());
            QVERIFY(screenshot.width() > 100);
            QVERIFY(screenshot.height() > 100);
            QVERIFY2(!messages.contains("no display label"), messages.constData());
        }
    };

} // namespace

QTEST_GUILESS_MAIN(DetailsWindowSmokeTest)

#include "DetailsWindowSmokeTest.moc"
