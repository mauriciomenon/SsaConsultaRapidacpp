// QtTest smoke tests of the workflow progress dialog QML: progress, cancel, placement, report.
#include "MeasuredWait.h"
#include "application/SsaWorkflowService.h"
#include "infra/export/AtomicTextFileWriter.h"
#include "ports/IWorkflowPorts.h"
#include "presentation/WorkflowCommandViewModel.h"

#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QJSValue>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QtQml/qqml.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <memory>
#include <string>
#include <vector>

namespace {

    constexpr auto kWorkflowProgressHarness = R"QML(
import QtQuick
import QtQuick.Controls
import SsaConsultaRapida
ApplicationWindow {
    id: mainWindow
    width: testWindowWidth
    height: testWindowHeight
    visible: true
    WorkflowProgressDialog {
        objectName: "workflowProgressDialog"
        centerWindow: mainWindow
        workflowViewModel: fakeWorkflow
    }
}
)QML";

    QDir repositoryRoot() {
        QDir root = QFileInfo(QString::fromUtf8(__FILE__)).dir();
        if (!root.cdUp() || !root.cdUp()) {
            qFatal("test repository root could not be resolved");
        }
        return root;
    }

    class FakeWorkflowViewModel final : public QObject {
        Q_OBJECT
        Q_PROPERTY(bool canCancel READ canCancel NOTIFY stateChanged)
        Q_PROPERTY(QVariantList fileReportRows MEMBER fileReportRows NOTIFY reportChanged)
        Q_PROPERTY(QVariantList importSummaryRows MEMBER importSummaryRows NOTIFY reportChanged)
        Q_PROPERTY(QStringList reportIssues MEMBER reportIssues NOTIFY reportChanged)
        Q_PROPERTY(QUrl suggestedReportUrl MEMBER suggestedReportUrl NOTIFY reportChanged)
        Q_PROPERTY(QString fileReportText MEMBER fileReportText NOTIFY reportChanged)

      public:
        QRect screenGeometry{0, 0, 1920, 1080};
        QVariantList fileReportRows;
        QVariantList importSummaryRows;
        QStringList reportIssues;
        QUrl suggestedReportUrl = QUrl::fromLocalFile(
            QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation))
                .filePath(QStringLiteral("relatorio-importacao-2026-11-02_14-41-33.txt")));
        QString fileReportText;
        int cancelCount = 0;

        Q_INVOKABLE QRect availableWindowGeometry(QWindow* window) const {
            const auto margins = window->frameMargins();
            return screenGeometry.adjusted(margins.left(), margins.top(), -margins.right(),
                                           -margins.bottom());
        }
        bool canCancel() const {
            return canCancel_;
        }
        Q_INVOKABLE void cancel() {
            ++cancelCount;
            canCancel_ = false;
            emit stateChanged();
        }
        // Owner 2026-12-04: the real one writes on a worker and answers by reportSaved.
        Q_INVOKABLE void saveReport(const QUrl&, const QString&) {
            emit reportSaved(true);
        }
        void start(const QString& label = QStringLiteral("Importacao em andamento")) {
            canCancel_ = true;
            fileReportRows.clear();
            importSummaryRows.clear();
            reportIssues.clear();
            fileReportText.clear();
            emit reportChanged();
            emit stateChanged();
            emit progressSessionStarted(label);
        }
        void progress(int percentage, const QString& status, int currentFile, int totalFiles,
                      const QString& fileName) {
            emit progressChanged(percentage, status, currentFile, totalFiles, fileName);
        }
        void output(const QString& line) {
            emit progressOutputLine(line);
        }
        void error(const QString& line) {
            emit progressErrorLine(line);
        }
        void finish(bool succeeded = true, bool canceled = false,
                    const QString& title = QStringLiteral("Importacao concluida"),
                    const QString& message = QStringLiteral("Importacao concluida")) {
            canCancel_ = false;
            emit stateChanged();
            emit reportChanged();
            emit progressSessionFinished(succeeded, canceled, title, message);
        }
        void populateReport(int count) {
            for (int index = 0; index < count; ++index) {
                const bool derivadas = index == 1;
                const bool failed = index == std::min(2, count - 1);
                const auto name =
                    derivadas ? QStringLiteral("SSAs Derivadas e Relacionadas_02-11-2026.xlsx")
                    : failed  ? QStringLiteral("Planilha incompleta_02-11-2026.xlsx")
                              : QStringLiteral("SSAs com Desvio na Programacao_02-11-2026_%1.xlsx")
                                    .arg(index + 1, 2, 10, QLatin1Char('0'));
                fileReportRows.push_back(QVariantMap{
                    {QStringLiteral("status"),
                     failed ? QStringLiteral("Erro") : QStringLiteral("OK")},
                    {QStringLiteral("fileName"), name},
                    {QStringLiteral("inserted"),
                     derivadas ? QStringLiteral("-") : QString::number(index % 4)},
                    {QStringLiteral("updated"),
                     derivadas ? QStringLiteral("-") : QString::number(index * 3)},
                    {QStringLiteral("verified"),
                     derivadas ? QStringLiteral("-") : QString::number(index * 2)},
                    {QStringLiteral("unchanged"),
                     derivadas ? QStringLiteral("-") : QStringLiteral("1.519")},
                    {QStringLiteral("elapsed"), QStringLiteral("1,0 s")},
                    {QStringLiteral("detail"),
                     derivadas ? QStringLiteral("123 ligacoes aceitas; 2 ligacoes descartadas")
                     : failed  ? QStringLiteral("colunas obrigatorias ausentes")
                               : QString{}},
                });
            }
            const QList<QPair<QString, QString>> facts{
                {QStringLiteral("Arquivos examinados"), QString::number(count)},
                {QStringLiteral("Aplicados"), QString::number(count - 1)},
                {QStringLiteral("Ignorados"), QStringLiteral("0")},
                {QStringLiteral("Rejeitados"), QStringLiteral("1")},
                {QStringLiteral("Falharam"), QStringLiteral("0")},
                {QStringLiteral("SSAs verificadas"), QStringLiteral("2.346")},
                {QStringLiteral("SSAs sem alteracao"), QStringLiteral("9.454")},
                {QStringLiteral("Linhas lidas"), QStringLiteral("30.160")},
                {QStringLiteral("Total de SSAs"), QStringLiteral("15.901")},
                {QStringLiteral("SSAs atualizadas"), QStringLiteral("3.979")},
                {QStringLiteral("SSAs novas"), QStringLiteral("122")},
                {QStringLiteral("SSAs no banco antes"), QStringLiteral("101.317")},
                {QStringLiteral("SSAs no banco depois"), QStringLiteral("101.439")},
                {QStringLiteral("Tempo total"), QStringLiteral("18,4 s")},
            };
            constexpr qsizetype kFirstKeyFact = 8;
            for (qsizetype index = 0; index < facts.size(); ++index) {
                importSummaryRows.push_back(
                    QVariantMap{{QStringLiteral("label"), facts[index].first},
                                {QStringLiteral("value"), facts[index].second},
                                {QStringLiteral("key"), index >= kFirstKeyFact}});
            }
            reportIssues = {QStringLiteral(
                "Planilha incompleta_02-11-2026.xlsx: colunas obrigatorias ausentes")};
            fileReportText =
                QStringLiteral("Status\tArquivo\tNovas\tAtualizadas\tVerificadas\tSem "
                               "alteracao\tTempo\tTamanho\tModificado\nOK\tconsulta.xlsx\t122\t3."
                               "979\t2.346\t9.454\t1,0 s\t660 KB\t2026-11-02 14:41:33");
            emit reportChanged();
        }

      signals:
        void stateChanged();
        void reportChanged();
        void reportSaved(bool succeeded);
        void progressSessionStarted(const QString& operationLabel);
        void progressChanged(int percentage, const QString& status, int currentFile, int totalFiles,
                             const QString& fileName);
        void progressOutputLine(const QString& line);
        void progressErrorLine(const QString& line);
        void progressSessionFinished(bool succeeded, bool canceled, const QString& title,
                                     const QString& message);

      private:
        bool canCancel_ = false;
    };

    struct DialogHarness {
        QQmlEngine engine;
        QQmlComponent component{&engine};
        std::unique_ptr<QObject> root;
        QQuickWindow* window = nullptr;

        explicit DialogHarness(QObject* workflow, int width = 1280, int height = 650) {
            engine.rootContext()->setContextProperty(QStringLiteral("fakeWorkflow"), workflow);
            engine.rootContext()->setContextProperty(QStringLiteral("testWindowWidth"), width);
            engine.rootContext()->setContextProperty(QStringLiteral("testWindowHeight"), height);
            component.setData(kWorkflowProgressHarness,
                              QUrl(QStringLiteral("inmemory:/Progress.qml")));
            if (!QTest::qWaitFor([this] { return component.status() != QQmlComponent::Loading; },
                                 ssa::tests::qmlLoadWaitMs())) {
                qWarning() << "progress harness QML load timed out" << component.url();
                return;
            }
            if (component.isReady()) {
                root.reset(component.create());
                if (root) {
                    window =
                        root->findChild<QQuickWindow*>(QStringLiteral("workflowProgressDialog"));
                }
            }
            if (!window) {
                qWarning() << "progress harness failed" << component.status()
                           << component.errorString() << "root" << root.get();
            }
        }
        QObject* find(const char* name) const {
            return root ? root->findChild<QObject*>(QString::fromLatin1(name)) : nullptr;
        }
        void settle() const {
            window->contentItem()->polish();
            window->requestUpdate();
            QCoreApplication::processEvents();
        }
        QString report() const {
            QVariant value;
            if (!QMetaObject::invokeMethod(window, "reportText", Q_RETURN_ARG(QVariant, value))) {
                qFatal("reportText is not invokable");
            }
            return value.toString();
        }
    };

    QList<QQuickItem*> visibleItems(QQuickItem* root) {
        QList<QQuickItem*> items;
        if (root->isVisible()) {
            items.push_back(root);
            for (auto* child : root->childItems()) {
                items.append(visibleItems(child));
            }
        }
        return items;
    }

    QStringList visibleTexts(QQuickWindow* window) {
        QStringList texts;
        for (auto* item : visibleItems(window->contentItem())) {
            if (item->metaObject()->indexOfProperty("text") >= 0) {
                texts.push_back(item->property("text").toString());
            }
        }
        return texts;
    }

    class ScriptedImportWorkflowPort final : public ssa::ports::IImportWorkflowPort {
      public:
        bool failWithoutSummary = false;
        // Every optional counter non-zero, so the summary shows every label it can.
        bool everyCounter = false;
        // P204: one open row newer than a terminal one, with the SSA and the files.
        bool openAfterTerminal = false;

        ssa::ports::WorkflowResult
        importExternalFiles(const ssa::ports::ImportExternalFilesRequest& request,
                            std::stop_token = {}) override {
            if (failWithoutSummary) {
                return {ssa::ports::WorkflowStatus::Failed, "Falha ao abrir banco", false,
                        "consulta.xlsx: banco bloqueado"};
            }
            using ssa::ports::ImportFileStatus;
            ssa::ports::ImportSummary summary;
            summary.discovered = 8;
            summary.accepted = 4;
            summary.rejected = 1;
            summary.ignored = 1;
            summary.failed = 1;
            summary.inserts = 1234;
            summary.updates = 23;
            summary.verified = 5;
            summary.unchangedRows = 35;
            summary.validRows = 5678;
            constexpr std::array statuses{
                ImportFileStatus::Applied,     ImportFileStatus::NoChanges,
                ImportFileStatus::Applied,     ImportFileStatus::Rejected,
                ImportFileStatus::Ignored,     ImportFileStatus::Failed,
                ImportFileStatus::NoValidRows, ImportFileStatus::Canceled};
            constexpr std::array<std::uintmax_t, 8> sizes{676168, 1237319, 1572864, 2147483648,
                                                          0,      0,       0,       0};
            for (std::size_t index = 0; index < statuses.size(); ++index) {
                ssa::ports::ImportFileResult file;
                file.source = "planilha_" + std::to_string(index) + ".xlsx";
                file.status = statuses[index];
                file.sourceModified = "2026-11-02 14:41:33";
                file.sizeBytes = sizes[index];
                file.duration = std::chrono::milliseconds{1000};
                if (index == 0) {
                    file.inserts = 1234;
                    file.updates = 23;
                    file.verified = 5;
                } else if (index == 1) {
                    file.unchangedRows = 35;
                } else if (index == 2) {
                    file.derivadas = ssa::ports::ImportDerivadasResult{123, 2};
                } else if (index == 3) {
                    file.reason = "required_columns_missing";
                } else if (index == 4) {
                    file.reason = "header_not_recognized";
                } else if (index == 5) {
                    file.reason = "operation_failed";
                }
                summary.files.push_back(std::move(file));
            }
            request.progress({ssa::ports::WorkflowProgressStage::ProcessingFile,
                              ssa::ports::WorkflowProgressLevel::Information,
                              8,
                              8,
                              99,
                              "planilha_7.xlsx",
                              "Atualizando indicadores",
                              {}});
            if (everyCounter) {
                for (auto* counter :
                     {&summary.pending, &summary.preserved, &summary.invalidRows,
                      &summary.invalidDescriptionRows, &summary.invalidDateRows,
                      &summary.skippedRows, &summary.duplicateRows, &summary.conflicts,
                      &summary.openAfterTerminalRows, &summary.consolidated}) {
                    *counter = 1;
                }
                summary.databaseSsasBefore = 100;
                summary.databaseSsasAfter = 101;
            }
            if (openAfterTerminal) {
                summary.openAfterTerminalRows = 1;
                summary.openAfterTerminalExamples.push_back({"202600951", "ADM",
                                                             "SSA_10-07-2026.xlsx", "STE",
                                                             "SSA_05-07-2026.xlsx", "STE"});
            }
            return {ssa::ports::WorkflowStatus::Succeeded,
                    "importacao parcial",
                    true,
                    {},
                    std::move(summary)};
        }
        ssa::ports::WorkflowResult rescan(const ssa::ports::RescanRequest&,
                                          std::stop_token = {}) override {
            return {ssa::ports::WorkflowStatus::Succeeded, "Reescaneamento concluido"};
        }
    };

    class WorkflowProgressDialogQmlTest final : public QObject {
        Q_OBJECT

      private slots:
        void initTestCase() {
            const auto fontDirectory = qEnvironmentVariable("SSA_TEST_FONT_DIR");
            if (!fontDirectory.isEmpty()) {
                QVERIFY(QFontDatabase::addApplicationFont(
                            QDir(fontDirectory).filePath(QStringLiteral("segoeui.ttf"))) >= 0);
                QVERIFY(QFontDatabase::addApplicationFont(
                            QDir(fontDirectory).filePath(QStringLiteral("consola.ttf"))) >= 0);
            }
            const auto qml = QDir(repositoryRoot().filePath(QStringLiteral("app/desktop/qml")));
            const auto components = QDir(qml.filePath(QStringLiteral("components")));
            QVERIFY(qmlRegisterSingletonType(
                        QUrl::fromLocalFile(qml.filePath(QStringLiteral("Theme.qml"))),
                        "SsaConsultaRapida", 1, 0, "Theme") >= 0);
            QVERIFY(qmlRegisterType(QUrl::fromLocalFile(
                                        components.filePath(QStringLiteral("ActionButton.qml"))),
                                    "SsaConsultaRapida", 1, 0, "ActionButton") >= 0);
            // 2026-11-25: the dialog's bar moved to its own file (qmllint 6.12, no visual change).
            QVERIFY(qmlRegisterType(QUrl::fromLocalFile(components.filePath(
                                        QStringLiteral("WorkflowProgressBar.qml"))),
                                    "SsaConsultaRapida", 1, 0, "WorkflowProgressBar") >= 0);
            const auto baseline = qEnvironmentVariable("SSA_PROGRESS_BASELINE_QML");
            QVERIFY(qmlRegisterType(QUrl::fromLocalFile(baseline.isEmpty()
                                                            ? components.filePath(QStringLiteral(
                                                                  "WorkflowProgressDialog.qml"))
                                                            : baseline),
                                    "SsaConsultaRapida", 1, 0, "WorkflowProgressDialog") >= 0);
        }

        void dialog_tracks_progress_cancel_and_terminal_close() {
            FakeWorkflowViewModel workflow;
            DialogHarness harness(&workflow);
            QVERIFY2(harness.window, qPrintable(harness.component.errorString()));
            workflow.start();
            QTRY_VERIFY_WITH_TIMEOUT(harness.window->isVisible(), 1000);
            QCOMPARE(harness.window->modality(), Qt::NonModal);
            QVERIFY(harness.window->flags().testFlag(Qt::WindowCloseButtonHint));
            workflow.progress(40, QStringLiteral("Arquivo 3/10"), 3, 10,
                              QStringLiteral("lote_03.xlsx"));
            QCOMPARE(harness.window->title(), QStringLiteral("Importacao em andamento - 3/10"));
            QCOMPARE(harness.find("workflowProgressStatus")->property("text").toString(),
                     QStringLiteral("Arquivo 3/10"));
            QCOMPARE(harness.find("workflowProgressBar")->property("value").toInt(), 40);
            QVERIFY(!harness.window->close());
            QVERIFY(!harness.window->isVisible());
            QCOMPARE(workflow.cancelCount, 0);
            workflow.output(QStringLiteral("Atualizando indicadores"));
            QVERIFY(QMetaObject::invokeMethod(harness.window, "open"));
            QVERIFY(harness.window->isVisible());
            QVERIFY(harness.report().contains(QStringLiteral("Atualizando indicadores")));
            auto* cancel = harness.find("workflowProgressCancelButton");
            QVERIFY(cancel);
            QVERIFY(QMetaObject::invokeMethod(cancel, "clicked"));
            QCOMPARE(workflow.cancelCount, 1);
            QVERIFY(!cancel->property("enabled").toBool());
            QVERIFY(QMetaObject::invokeMethod(cancel, "clicked"));
            QCOMPARE(workflow.cancelCount, 1);
            workflow.progress(50, QStringLiteral("Nao substituir cancelamento"), 4, 10,
                              QStringLiteral("lote_04.xlsx"));
            QCOMPARE(harness.find("workflowProgressStatus")->property("text").toString(),
                     QStringLiteral("Cancelamento solicitado"));
            workflow.finish(false, true, QStringLiteral("Importacao cancelada"),
                            QStringLiteral("Importacao cancelada"));
            QVERIFY(harness.window->property("terminal").toBool());
            QCOMPARE(harness.window->title(), QStringLiteral("Importacao cancelada - 4/10"));
            auto* close = harness.find("workflowProgressCloseButton");
            QVERIFY(close);
            QVERIFY(close->property("enabled").toBool());
            QVERIFY(!cancel->property("visible").toBool());
            QVERIFY(QMetaObject::invokeMethod(cancel, "clicked"));
            QCOMPARE(workflow.cancelCount, 1);
            QVERIFY(QMetaObject::invokeMethod(close, "clicked"));
            QVERIFY(!harness.window->isVisible());
            workflow.start(QStringLiteral("Reescaneamento em andamento"));
            QCOMPARE(harness.find("workflowProgressOutput")->property("count").toInt(), 0);
            workflow.finish();
            QCOMPARE(harness.find("workflowProgressBar")->property("value").toInt(), 100);
        }

        // Review 2026-12-28: a run that ended with nothing to report had the buttons of the log
        // and of the help, and none of them showed anything.
        void log_and_help_show_after_a_run_with_nothing_to_report() {
            FakeWorkflowViewModel workflow;
            DialogHarness harness(&workflow);
            QVERIFY2(harness.window, qPrintable(harness.component.errorString()));
            workflow.start();
            workflow.output(QStringLiteral("Atualizando indicadores"));
            workflow.finish();
            auto* output = qobject_cast<QQuickItem*>(harness.find("workflowProgressOutput"));
            auto* help = qobject_cast<QQuickItem*>(harness.find("workflowProgressHelp"));
            QVERIFY(output != nullptr);
            QVERIFY(help != nullptr);
            QVERIFY(!output->isVisible());
            QVERIFY(
                QMetaObject::invokeMethod(harness.find("workflowProgressLogToggle"), "clicked"));
            QVERIFY(output->isVisible());
            QVERIFY(
                QMetaObject::invokeMethod(harness.find("workflowProgressHelpButton"), "clicked"));
            QVERIFY(help->isVisible());
            QVERIFY(!output->isVisible());
        }

        // Owner rule 38 (text is never cut): at the largest font size the cancel button shows
        // "Cancelamento solicitado" whole (measured 2026-12-18: 169 px of text in 160), and its
        // width does not jump when its text changes.
        void cancel_button_shows_its_longest_text_whole_at_the_largest_font() {
            FakeWorkflowViewModel workflow;
            DialogHarness harness(&workflow);
            QVERIFY2(harness.window, qPrintable(harness.component.errorString()));
            auto* theme = harness.engine.singletonInstance<QObject*>("SsaConsultaRapida", "Theme");
            QVERIFY(theme);
            QVERIFY(theme->setProperty("fontSize", QStringLiteral("larger")));
            workflow.start();
            QTRY_VERIFY_WITH_TIMEOUT(harness.window->isVisible(), ssa::tests::windowExposeWaitMs());
            auto* cancel = qobject_cast<QQuickItem*>(harness.find("workflowProgressCancelButton"));
            QVERIFY(cancel);
            const auto widthBefore = cancel->width();
            QVERIFY(QMetaObject::invokeMethod(cancel, "clicked"));
            QCOMPARE(cancel->property("text").toString(),
                     QStringLiteral("Cancelamento solicitado"));
            const auto* label = cancel->property("contentItem").value<QQuickItem*>();
            QVERIFY(label);
            QVERIFY2(!label->property("truncated").toBool(),
                     qPrintable(QStringLiteral("text %1 px in a button of %2 px")
                                    .arg(label->implicitWidth())
                                    .arg(cancel->width())));
            QCOMPARE(cancel->width(), widthBefore);
        }

        void window_opens_centered_on_its_owner() {
            FakeWorkflowViewModel workflow;
            DialogHarness harness(&workflow, 1300, 800);
            QVERIFY2(harness.window, qPrintable(harness.component.errorString()));
            auto* owner = qobject_cast<QQuickWindow*>(harness.root.get());
            QVERIFY(owner);
            owner->setPosition(80, 100);
            workflow.start();
            QTRY_VERIFY_WITH_TIMEOUT(harness.window->isExposed(), ssa::tests::windowExposeWaitMs());
            // Owner 2026-12-16: no transient parent, so the main window can come in front during
            // an import; it still opens centered on it. Until then this line pinned
            // transientParent() == owner.
            QCOMPARE(harness.window->transientParent(), nullptr);
            const auto expected = owner->geometry().center();
            QTRY_VERIFY(qAbs(harness.window->geometry().center().x() - expected.x()) <= 1);
            QTRY_VERIFY(qAbs(harness.window->geometry().center().y() - expected.y()) <= 1);
        }

        void window_respects_reserved_screen_origin_and_keeps_user_geometry() {
            FakeWorkflowViewModel workflow;
            workflow.screenGeometry = QRect{48, 48, 1132, 712};
            DialogHarness harness(&workflow);
            QVERIFY2(harness.window, qPrintable(harness.component.errorString()));
            workflow.start();
            QTRY_VERIFY_WITH_TIMEOUT(harness.window->isExposed(), ssa::tests::windowExposeWaitMs());
            QTRY_VERIFY_WITH_TIMEOUT(
                workflow.screenGeometry.contains(harness.window->frameGeometry()), 1000);
            const auto available = workflow.availableWindowGeometry(harness.window);
            harness.window->resize(800, 560);
            harness.window->setPosition(available.x() + 16, available.y() + 16);
            const auto saved = harness.window->geometry();
            QVERIFY(!harness.window->close());
            QVERIFY(QMetaObject::invokeMethod(harness.window, "open"));
            QTRY_COMPARE_WITH_TIMEOUT(harness.window->geometry(), saved, 1000);
            workflow.screenGeometry = QRect{96, 80, 900, 600};
            QVERIFY(QMetaObject::invokeMethod(harness.window, "resolveWindowGeometry"));
            QVERIFY(workflow.screenGeometry.contains(harness.window->frameGeometry()));
            qInfo() << "workflow report geometry" << harness.window->geometry() << "available"
                    << workflow.screenGeometry;
        }

        void dialog_keeps_at_most_the_newest_progress_lines() {
            FakeWorkflowViewModel workflow;
            DialogHarness harness(&workflow);
            QVERIFY2(harness.window, qPrintable(harness.component.errorString()));
            auto* output = harness.find("workflowProgressOutput");
            QVERIFY(output);
            QCOMPARE(harness.window->property("maxLogLines").toInt(), 4000);
            QCOMPARE(harness.window->property("logTrimBatch").toInt(), 500);
            harness.window->setProperty("maxLogLines", 40);
            harness.window->setProperty("logTrimBatch", 5);
            workflow.start();
            for (int index = 1; index <= 49; ++index) {
                workflow.output(QStringLiteral("linha %1").arg(index));
            }
            QCOMPARE(output->property("count").toInt(), 43);
            QVERIFY(harness.report().contains(QStringLiteral("linha 1\nlinha 2\n")));
            QVERIFY(harness.report().contains(QStringLiteral("linha 49")));
            workflow.error(QStringLiteral("planilha.xlsx: aviso <b>literal</b>"));
            workflow.populateReport(2);
            workflow.reportIssues = {QStringLiteral("planilha.xlsx: aviso <b>literal</b>")};
            workflow.finish();
            harness.settle();
            QVERIFY(visibleTexts(harness.window)
                        .contains(QStringLiteral("planilha.xlsx: aviso <b>literal</b>")));
            for (auto* item : visibleItems(harness.window->contentItem())) {
                if (item->property("text").toString() ==
                    QStringLiteral("planilha.xlsx: aviso <b>literal</b>")) {
                    QCOMPARE(item->property("textFormat").toInt(), static_cast<int>(Qt::PlainText));
                }
            }
            workflow.start();
            workflow.output(QStringLiteral("a\rb\u2028c\u2029d"));
            QCOMPARE(output->property("count").toInt(), 4);
        }

        // P206: a bar that is not needed is out of sight at once; the fade of the Fusion style kept
        // it over the numbers of the last column for 0.65 s.
        void report_lists_that_fit_show_no_scroll_bar() {
            constexpr QSize kWindowSize{1280, 650};
            constexpr int kLinesBelowTheFold = 100;
            constexpr int kLinesThatFit = 2;
            constexpr int kLayoutBaseMs = 1000;
            const int layoutWaitMs = ssa::tests::measuredWaitMs(kLayoutBaseMs);
            FakeWorkflowViewModel workflow;
            DialogHarness harness(&workflow);
            QVERIFY2(harness.window, qPrintable(harness.component.errorString()));
            harness.window->resize(kWindowSize);
            const auto item = [&](const char* name) {
                return qobject_cast<QQuickItem*>(harness.find(name));
            };
            const auto* table = item("workflowProgressTable");
            const auto* tableBar = item("workflowProgressTableScrollBar");
            const auto* issues = item("workflowProgressErrors");
            const auto* issuesBar = item("workflowProgressIssuesScrollBar");
            const auto* log = item("workflowProgressOutput");
            const auto* logBar = item("workflowProgressOutputScrollBar");
            QVERIFY(table && tableBar && issues && issuesBar && log && logBar);
            for (const bool needed : {true, false}) {
                const int lines = needed ? kLinesBelowTheFold : kLinesThatFit;
                const int policy = needed ? Qt::ScrollBarAlwaysOn : Qt::ScrollBarAsNeeded;
                workflow.start();
                for (int line = 0; line < lines; ++line) {
                    workflow.output(QStringLiteral("log line %1").arg(line));
                }
                workflow.populateReport(lines);
                workflow.reportIssues = QStringList(lines, QStringLiteral("planilha.xlsx: aviso"));
                workflow.finish();
                harness.settle();
                QTRY_VERIFY_WITH_TIMEOUT(table->isVisible() && issues->isVisible(), layoutWaitMs);
                // Only the layout is waited for: a bar shows or leaves in the same step as its
                // policy, so a bar that fades out fails here.
                QTRY_COMPARE_WITH_TIMEOUT(tableBar->property("policy").toInt(), policy,
                                          layoutWaitMs);
                QCOMPARE(tableBar->isVisible(), needed);
                QTRY_COMPARE_WITH_TIMEOUT(issuesBar->property("policy").toInt(), policy,
                                          layoutWaitMs);
                QCOMPARE(issuesBar->isVisible(), needed);
                // The expanded log takes the place of the two lists.
                QVERIFY(harness.window->setProperty("logExpanded", true));
                QTRY_VERIFY_WITH_TIMEOUT(log->isVisible(), layoutWaitMs);
                QTRY_COMPARE_WITH_TIMEOUT(logBar->property("policy").toInt(), policy, layoutWaitMs);
                QCOMPARE(logBar->isVisible(), needed);
            }
        }

        void report_table_fits_and_uses_real_cells() {
            constexpr int reportRowCount = 500;
            FakeWorkflowViewModel workflow;
            DialogHarness harness(&workflow);
            QVERIFY2(harness.window, qPrintable(harness.component.errorString()));
            workflow.start();
            workflow.populateReport(reportRowCount);
            auto literalRow = workflow.fileReportRows.front().toMap();
            literalRow[QStringLiteral("fileName")] =
                QStringLiteral("SSAs | Teste <b>literal</b>.xlsx");
            workflow.fileReportRows.front() = literalRow;
            workflow.output(QStringLiteral("Atualizando | indicadores"));
            workflow.progress(100, QStringLiteral("Importacao parcial concluida"), reportRowCount,
                              reportRowCount, {});
            workflow.finish(true, false, QStringLiteral("Importacao parcial concluida"),
                            QStringLiteral("%1 arquivos examinados").arg(reportRowCount));
            harness.window->resize(1280, 650);
            auto* table = qobject_cast<QQuickItem*>(harness.find("workflowProgressTable"));
            auto* header = qobject_cast<QQuickItem*>(harness.find("workflowProgressTableHeader"));
            QVERIFY(table);
            QVERIFY(header);
            QTRY_VERIFY_WITH_TIMEOUT(table->width() > 0, 1000);
            harness.settle();
            QCOMPARE(table->property("count").toInt(), reportRowCount);
            QVERIFY(table->implicitWidth() <= table->width() + 0.5);
            QVERIFY(table->property("contentWidth").toReal() <= table->width() + 0.5);
            QCOMPARE(header->width(), table->width());
            // With more rows than fit, the always-on scrollbar must not cover the last column.
            QTRY_VERIFY_WITH_TIMEOUT(table->property("rowWidth").toReal() < table->width() - 1,
                                     1000);
            const QStringList columnNames{
                QStringLiteral("Status"),      QStringLiteral("Arquivo"),
                QStringLiteral("Novas"),       QStringLiteral("Atualizadas"),
                QStringLiteral("Verificadas"), QString::fromUtf8("Sem altera\xC3\xA7\xC3\xA3o")};
            const auto texts = visibleTexts(harness.window);
            for (const auto& name : columnNames) {
                QVERIFY2(texts.contains(name), qPrintable(texts.join(QLatin1Char('\n'))));
            }
            // Tempo, size and modification time belong to the export only.
            QVERIFY2(!texts.contains(QStringLiteral("Tempo")),
                     qPrintable(texts.join(QLatin1Char('\n'))));
            for (const auto& text : texts) {
                QVERIFY2(!text.contains(QLatin1Char('|')), qPrintable(text));
                QVERIFY2(!text.contains(QStringLiteral("[OK]")), qPrintable(text));
            }
            int createdRows = 0;
            int fileNames = 0;
            for (auto* item : visibleItems(harness.window->contentItem())) {
                if (item->objectName() == QStringLiteral("workflowReportRow")) {
                    ++createdRows;
                } else if (item->objectName() == QStringLiteral("workflowReportFileName")) {
                    ++fileNames;
                    QCOMPARE(item->property("elide").toInt(), static_cast<int>(Qt::ElideMiddle));
                    QCOMPARE(item->property("textFormat").toInt(), static_cast<int>(Qt::PlainText));
                    QVERIFY(item->width() > 100);
                } else if (item->objectName() == QStringLiteral("workflowReportCounter")) {
                    QCOMPARE(item->property("horizontalAlignment").toInt(),
                             static_cast<int>(Qt::AlignRight));
                    QCOMPARE(item->property("verticalAlignment").toInt(),
                             static_cast<int>(Qt::AlignVCenter));
                    QVERIFY(!item->property("text").toString().contains(QStringLiteral("SSA")));
                }
            }
            QVERIFY(fileNames > 0);
            QVERIFY(createdRows > 0 && createdRows < reportRowCount);
            const auto instantiatedRow = [&harness](int index) {
                for (auto* item : visibleItems(harness.window->contentItem())) {
                    if (item->objectName() == QStringLiteral("workflowReportRow") &&
                        item->property("index").toInt() == index) {
                        return true;
                    }
                }
                return false;
            };
            QVERIFY(!instantiatedRow(reportRowCount - 1));
            QVERIFY(QMetaObject::invokeMethod(table, "positionViewAtIndex",
                                              Q_ARG(int, reportRowCount - 1), Q_ARG(int, 0)));
            QTRY_VERIFY_WITH_TIMEOUT(instantiatedRow(reportRowCount - 1), 1000);
            auto* exportButton = harness.find("workflowProgressExportButton");
            QVERIFY(exportButton);
            QCOMPARE(exportButton->property("text").toString(), QStringLiteral("Exportar"));
            QVERIFY(exportButton->property("visible").toBool());
            auto* closeButton = harness.find("workflowProgressCloseButton");
            QVERIFY(closeButton);
            QCOMPARE(exportButton->property("effectiveBackground"),
                     closeButton->property("effectiveBackground"));
            QCOMPARE(exportButton->property("effectiveForeground"),
                     closeButton->property("effectiveForeground"));
            QVERIFY2(exportButton->property("implicitWidth").toReal() <
                         closeButton->property("implicitWidth").toReal(),
                     qPrintable(QStringLiteral("Exportar %1 px, Fechar %2 px")
                                    .arg(exportButton->property("implicitWidth").toReal())
                                    .arg(closeButton->property("implicitWidth").toReal())));
            QVERIFY(exportButton->property("width").toReal() <
                    closeButton->property("width").toReal());
            QVERIFY(exportButton->property("height").toReal() <
                    closeButton->property("height").toReal());
            // Help sits right of Exportar with its look; it swaps the report for the glossary.
            auto* helpButton =
                qobject_cast<QQuickItem*>(harness.find("workflowProgressHelpButton"));
            QVERIFY(helpButton);
            QCOMPARE(helpButton->property("text").toString(), QStringLiteral("Ajuda"));
            QCOMPARE(helpButton->property("effectiveBackground"),
                     exportButton->property("effectiveBackground"));
            QCOMPARE(helpButton->property("width"), exportButton->property("width"));
            QVERIFY(helpButton->mapToScene({0, 0}).x() >
                    qobject_cast<QQuickItem*>(exportButton)->mapToScene({0, 0}).x());
            auto* help = qobject_cast<QQuickItem*>(harness.find("workflowProgressHelp"));
            QVERIFY(help && !help->isVisible());
            QVERIFY(QMetaObject::invokeMethod(helpButton, "clicked"));
            QTRY_VERIFY_WITH_TIMEOUT(help->isVisible() && !table->isVisible(), 1000);
            QCOMPARE(helpButton->property("text").toString(), QStringLiteral("Voltar"));
            QVERIFY(help->property("count").toInt() >= 20);
            QVERIFY(QMetaObject::invokeMethod(helpButton, "clicked"));
            QTRY_VERIFY_WITH_TIMEOUT(!help->isVisible() && table->isVisible(), 1000);

            // Key facts close the summary panel, below a separator and the detail list.
            auto* detailList = qobject_cast<QQuickItem*>(harness.find("workflowProgressSummary"));
            auto* separator =
                qobject_cast<QQuickItem*>(harness.find("workflowProgressKeySeparator"));
            QVERIFY(detailList && separator && separator->isVisible());
            const auto separatorY = separator->mapToScene({0, 0}).y();
            QVERIFY(separatorY >= detailList->mapToScene({0, detailList->height()}).y());
            QStringList keyLabels;
            for (auto* item : visibleItems(harness.window->contentItem())) {
                if (item->objectName() == QStringLiteral("workflowProgressKeyRow")) {
                    QVERIFY(item->mapToScene({0, 0}).y() > separatorY);
                    keyLabels.push_back(
                        item->childItems().constFirst()->property("text").toString());
                }
            }
            QCOMPARE(keyLabels,
                     (QStringList{
                         QStringLiteral("Total de SSAs"), QStringLiteral("SSAs atualizadas"),
                         QStringLiteral("SSAs novas"), QStringLiteral("SSAs no banco antes"),
                         QStringLiteral("SSAs no banco depois"), QStringLiteral("Tempo total")}));
            auto* copyButton = harness.find("workflowProgressCopyButton");
            QVERIFY(copyButton);
            QCOMPARE(copyButton->property("text").toString(), QStringLiteral("Copiar"));
            QSignalSpy copied(harness.window, SIGNAL(copyTextRequested(QString)));
            QVERIFY(QMetaObject::invokeMethod(copyButton, "clicked"));
            QCOMPARE(copied.count(), 1);
            QCOMPARE(copied.at(0).at(0).toString(), harness.report());
            bool sawIssueLine = false;
            for (auto* item : visibleItems(harness.window->contentItem())) {
                if (item->objectName() == QStringLiteral("workflowProgressIssueLine")) {
                    sawIssueLine = true;
                    QVERIFY(item->property("readOnly").toBool());
                    QVERIFY(item->property("selectByMouse").toBool());
                }
            }
            QVERIFY(sawIssueLine);
            auto* saveDialog = harness.find("workflowProgressSaveDialog");
            QVERIFY(saveDialog);
            QCOMPARE(saveDialog->property("selectedFile").toUrl(), workflow.suggestedReportUrl);
            QVERIFY(QMetaObject::invokeMethod(table, "positionViewAtIndex", Q_ARG(int, 2),
                                              Q_ARG(int, 0)));
            harness.settle();
            bool sawError = false;
            for (auto* item : visibleItems(harness.window->contentItem())) {
                if (item->objectName() == QStringLiteral("workflowReportStatus") &&
                    item->property("text").toString() == QStringLiteral("Erro")) {
                    sawError = true;
                    // Theme text color (readable in every theme), bold to stand out.
                    QCOMPARE(item->property("color"),
                             harness.find("workflowProgressErrorLabel")->property("color"));
                    QVERIFY(item->property("font").value<QFont>().bold());
                }
            }
            QVERIFY(sawError);
            QVERIFY(harness.report().contains(QStringLiteral("Modificado")));
            QVERIFY(harness.report().contains(QStringLiteral(
                "Planilha incompleta_02-11-2026.xlsx: colunas obrigatorias ausentes")));

            // The expanded log replaces the table in the report area, next to the summary.
            for (int line = 0; line < 200; ++line) {
                workflow.output(QStringLiteral("log line %1").arg(line));
            }
            QVERIFY(harness.window->setProperty("logExpanded", true));
            harness.settle();
            auto* output = qobject_cast<QQuickItem*>(harness.find("workflowProgressOutput"));
            QVERIFY(output);
            QTRY_VERIFY_WITH_TIMEOUT(output->isVisible() && !table->isVisible(), 1000);
            // The layout settles on the next polish; a Release build gets here before it.
            QTRY_VERIFY2_WITH_TIMEOUT(output->height() > harness.window->height() * 0.5,
                                      qPrintable(QString::number(output->height())), 2000);
            auto* summary = qobject_cast<QQuickItem*>(harness.find("workflowProgressSummary"));
            QVERIFY(summary && summary->isVisible());
            QVERIFY(output->mapToScene({0, 0}).x() > summary->mapToScene({0, 0}).x());
            auto* scrollBar = harness.find("workflowProgressOutputScrollBar");
            QVERIFY(scrollBar);
            QCOMPARE(scrollBar->property("policy").toInt(),
                     static_cast<int>(Qt::ScrollBarAlwaysOn));
            QVERIFY(scrollBar->property("visible").toBool());
            bool sawLogLine = false;
            for (auto* item : visibleItems(harness.window->contentItem())) {
                if (item->objectName() == QStringLiteral("workflowProgressLogLine")) {
                    sawLogLine = true;
                    QVERIFY(item->property("readOnly").toBool());
                    QVERIFY(item->property("selectByMouse").toBool());
                }
            }
            QVERIFY(sawLogLine);
        }

        // Every label the summary or the table can show has an entry in the help.
        void help_explains_every_summary_label_and_table_column() {
            auto importPort = std::make_shared<ScriptedImportWorkflowPort>();
            importPort->everyCounter = true;
            auto service = std::make_shared<ssa::application::SsaWorkflowService>(importPort);
            ssa::presentation::WorkflowCommandViewModel workflow(service);
            DialogHarness harness(&workflow);
            QVERIFY2(harness.window, qPrintable(harness.component.errorString()));
            workflow.importExternalFiles(
                {QUrl::fromLocalFile(QDir::temp().filePath(QStringLiteral("test.xlsx")))});
            QTRY_VERIFY_WITH_TIMEOUT(harness.window->property("terminal").toBool(), 3000);
            const auto jsList = [](const QVariant& value) {
                return value.userType() == qMetaTypeId<QJSValue>()
                           ? value.value<QJSValue>().toVariant().toList()
                           : value.toList();
            };
            QStringList explained;
            for (const auto& entry : jsList(harness.window->property("helpRows"))) {
                const auto help = entry.toMap();
                QVERIFY2(!help.value(QStringLiteral("text")).toString().isEmpty(),
                         qPrintable(help.value(QStringLiteral("term")).toString()));
                explained.append(
                    help.value(QStringLiteral("term")).toString().split(QStringLiteral(" / ")));
            }
            QStringList labels;
            for (const auto& row : workflow.property("importSummaryRows").toList()) {
                labels.push_back(row.toMap().value(QStringLiteral("label")).toString());
            }
            // 9 counters always shown, 9 detail counters (all non-zero here), 6 key facts.
            QCOMPARE(labels.size(), 24);
            for (const auto& column : jsList(harness.window->property("columnTitles"))) {
                if (column.toString() != QStringLiteral("Arquivo")) {
                    labels.push_back(column.toString());
                }
            }
            for (const auto& label : labels) {
                QVERIFY2(explained.contains(label), qPrintable(label));
            }
        }

        // Owner 2026-12-24 (P204): a sheet that is not of SSA shows "Ignorado", not bold and never
        // cut (owner rule 38, largest font), and is no line of "Erros e avisos".
        void report_shows_ignorado_whole_and_names_the_open_ssa_newer_than_a_terminal_one() {
            // The size the window opens with on a screen with room (resolveWindowGeometry). A
            // narrower one scales the fixed columns down, their titles included (columnWidth).
            constexpr QSize kOpeningSize{1120, 700};
            // The waits of this slot follow the measured speed (MeasuredWait.h); these are their
            // bases. The fade base is above the 650 ms a Fusion scroll bar takes to leave.
            constexpr int kTerminalBaseMs = 3000;
            constexpr int kLayoutBaseMs = 2000;
            constexpr int kFadeBaseMs = 2000;
            auto importPort = std::make_shared<ScriptedImportWorkflowPort>();
            importPort->openAfterTerminal = true;
            auto service = std::make_shared<ssa::application::SsaWorkflowService>(importPort);
            ssa::presentation::WorkflowCommandViewModel workflow(service);
            DialogHarness harness(&workflow);
            QVERIFY2(harness.window, qPrintable(harness.component.errorString()));
            auto* theme = harness.engine.singletonInstance<QObject*>("SsaConsultaRapida", "Theme");
            QVERIFY(theme);
            // Set with the window alive: the column follows a font size option changed later.
            QVERIFY(theme->setProperty("fontSize", QStringLiteral("larger")));
            workflow.importExternalFiles(
                {QUrl::fromLocalFile(QDir::temp().filePath(QStringLiteral("test.xlsx")))});
            QTRY_VERIFY_WITH_TIMEOUT(harness.window->property("terminal").toBool(),
                                     ssa::tests::measuredWaitMs(kTerminalBaseMs));
            QTRY_VERIFY_WITH_TIMEOUT(harness.window->isExposed(), ssa::tests::windowExposeWaitMs());
            harness.window->resize(kOpeningSize);
            QCOMPARE(harness.window->size(), kOpeningSize);
            const auto ignoredCell = [&]() -> QQuickItem* {
                harness.settle();
                for (auto* item : visibleItems(harness.window->contentItem())) {
                    if (item->objectName() == QStringLiteral("workflowReportStatus") &&
                        item->property("text").toString() == QStringLiteral("Ignorado")) {
                        return item;
                    }
                }
                return nullptr;
            };
            QTRY_VERIFY_WITH_TIMEOUT(ignoredCell() != nullptr,
                                     ssa::tests::measuredWaitMs(kLayoutBaseMs));
            const auto* cell = ignoredCell();
            QVERIFY2(!cell->property("truncated").toBool(),
                     qPrintable(QStringLiteral("text %1 px in a cell of %2 px")
                                    .arg(cell->implicitWidth())
                                    .arg(cell->width())));
            QVERIFY(!cell->property("font").value<QFont>().bold());
            const auto issues = workflow.reportIssues();
            const auto issueText = issues.join(QLatin1Char('\n'));
            QVERIFY2(!issueText.contains(QStringLiteral("planilha_4.xlsx")), qPrintable(issueText));
            QVERIFY2(issueText.contains(QStringLiteral("planilha_5.xlsx: falha operacional")),
                     qPrintable(issueText));
            // The list of the window holds every line, and the report it copies names the SSA.
            auto* errors = harness.find("workflowProgressErrors");
            QVERIFY(errors);
            QCOMPARE(errors->property("count").toInt(), static_cast<int>(issues.size()));
            // The line of the SSA is the last one: with lines below the fold the bar is in sight.
            QVERIFY(errors->property("contentHeight").toReal() >
                    errors->property("height").toReal());
            const auto* issuesBar = harness.find("workflowProgressIssuesScrollBar");
            QVERIFY(issuesBar);
            QCOMPARE(issuesBar->property("policy").toInt(),
                     static_cast<int>(Qt::ScrollBarAlwaysOn));
            QVERIFY(issuesBar->property("visible").toBool());
            QVERIFY2(
                harness.report().contains(QStringLiteral(
                    "SSA 202600951: SSA_10-07-2026.xlsx traz a situa\u00E7\u00E3o ADM, com data "
                    "posterior \u00E0 de SSA_05-07-2026.xlsx, que trouxe STE; vale STE")),
                qPrintable(issueText));

            // A screen change is looked at before it is delivered
            // (the screen rules, section 3). With
            // SSA_PROGRESS_SCREENSHOT_DIR set, this report is saved at the normal font size, in
            // the theme of SSA_PROGRESS_SCREENSHOT_THEME when it is given: as it opens, and with
            // "Erros e avisos" rolled to its last line.
            const auto directory = qEnvironmentVariable("SSA_PROGRESS_SCREENSHOT_DIR");
            if (directory.isEmpty()) {
                return;
            }
            QVERIFY(theme->setProperty("fontSize", QStringLiteral("normal")));
            const auto themeName = qEnvironmentVariable("SSA_PROGRESS_SCREENSHOT_THEME",
                                                        theme->property("themeName").toString());
            QVERIFY(theme->setProperty("themeName", themeName));
            // The buttons fade to the colors of the new theme (ActionButton): the picture waits.
            const int fadeWaitMs = ssa::tests::measuredWaitMs(kFadeBaseMs);
            const auto* closeButton = harness.find("workflowProgressCloseButton");
            QVERIFY(closeButton);
            const auto* closeBackground = closeButton->property("background").value<QQuickItem*>();
            QVERIFY(closeBackground);
            QTRY_VERIFY_WITH_TIMEOUT(closeBackground->property("color") ==
                                         closeButton->property("effectiveBackground"),
                                     fadeWaitMs);
            // A scroll bar that is no longer needed stays in sight while it fades out (Fusion
            // ScrollBar.qml: 450 ms, then 200 ms), over the numbers of the table: it waits too.
            const auto barsAtRest = [&] {
                return std::ranges::all_of(
                    visibleItems(harness.window->contentItem()), [](const QQuickItem* item) {
                        if (!item->inherits("QQuickScrollBar")) {
                            return true;
                        }
                        const auto* thumb = item->property("contentItem").value<QQuickItem*>();
                        return item->property("policy").toInt() ==
                                   static_cast<int>(Qt::ScrollBarAlwaysOn) ||
                               (thumb != nullptr && thumb->opacity() == 0.0);
                    });
            };
            QTRY_VERIFY_WITH_TIMEOUT(barsAtRest(), fadeWaitMs);
            harness.settle();
            QVERIFY(QDir{}.mkpath(directory));
            const auto save = [&](const QString& suffix) {
                const auto path = QDir(directory).filePath(
                    QStringLiteral("ignored-sheet-%1%2.png").arg(themeName, suffix));
                QVERIFY2(harness.window->grabWindow().save(path), qPrintable(path));
            };
            save({});
            QVERIFY(QMetaObject::invokeMethod(errors, "positionViewAtEnd"));
            harness.settle();
            save(QStringLiteral("-issues-end"));
        }

        void failure_without_summary_keeps_reason_visible_and_exportable() {
            auto importPort = std::make_shared<ScriptedImportWorkflowPort>();
            importPort->failWithoutSummary = true;
            auto service = std::make_shared<ssa::application::SsaWorkflowService>(importPort);
            // Review 2026-12-13: the report is written by the infra writer the app passes in.
            ssa::presentation::WorkflowCommandViewModel workflow(
                service, nullptr,
                std::make_shared<const ssa::infra::exporting::AtomicTextFileWriter>());
            DialogHarness harness(&workflow);
            QVERIFY2(harness.window, qPrintable(harness.component.errorString()));
            workflow.importExternalFiles(
                {QUrl::fromLocalFile(QDir::temp().filePath(QStringLiteral("consulta.xlsx")))});
            QTRY_VERIFY_WITH_TIMEOUT(harness.window->property("terminal").toBool(), 3000);
            QVERIFY(!workflow.lastSucceeded());
            QCOMPARE(workflow.property("fileReportRows").toList().size(), 0);
            QCOMPARE(workflow.property("importSummaryRows").toList().size(), 0);
            auto* errors = harness.find("workflowProgressErrors");
            QVERIFY(errors);
            harness.settle();
            QVERIFY(errors->property("visible").toBool());
            QCOMPARE(errors->property("count").toInt(), 1);
            QVERIFY(visibleTexts(harness.window)
                        .contains(QStringLiteral("consulta.xlsx: banco bloqueado")));
            const auto report = harness.report();
            QVERIFY(report.contains(QStringLiteral("consulta.xlsx: banco bloqueado")));
            QVERIFY(harness.find("workflowProgressExportButton")->property("enabled").toBool());
            QTemporaryDir directory;
            QVERIFY(directory.isValid());
            const auto path = directory.filePath(QStringLiteral("relatorio.txt"));
            // Owner 2026-12-04: written on a worker; the answer comes by reportSaved.
            QSignalSpy savedSpy(&workflow,
                                &ssa::presentation::WorkflowCommandViewModel::reportSaved);
            workflow.saveReport(QUrl::fromLocalFile(path), report);
            QTRY_COMPARE_WITH_TIMEOUT(savedSpy.count(), 1, 5000);
            QVERIFY(savedSpy.front().at(0).toBool());
            QFile saved(path);
            QVERIFY(saved.open(QIODevice::ReadOnly));
            QCOMPARE(QString::fromUtf8(saved.readAll()), report);
        }

        void progress_screenshots_data() {
            QTest::addColumn<int>("windowWidth");
            QTest::addColumn<int>("windowHeight");
            QTest::newRow("1280x650") << 1280 << 650;
            QTest::newRow("1580x940") << 1580 << 940;
        }

        void progress_screenshots() {
            const auto directory = qEnvironmentVariable("SSA_PROGRESS_SCREENSHOT_DIR");
            if (directory.isEmpty()) {
                QSKIP("Set SSA_PROGRESS_SCREENSHOT_DIR to capture finished reports");
            }
            QFETCH(int, windowWidth);
            QFETCH(int, windowHeight);
            FakeWorkflowViewModel workflow;
            DialogHarness harness(&workflow, windowWidth, windowHeight);
            QVERIFY2(harness.window, qPrintable(harness.component.errorString()));
            workflow.start();
            workflow.output(QStringLiteral("Atualizando indicadores\nTransacao "
                                           "confirmada\nConsolidando arquivos processados"));
            workflow.populateReport(22);
            workflow.progress(100, QStringLiteral("Importacao parcial concluida"), 22, 22, {});
            workflow.finish(true, false, QStringLiteral("Importacao parcial concluida"),
                            QStringLiteral("22 arquivos examinados; 1 rejeitado"));
            harness.window->resize(windowWidth, windowHeight);
            QTRY_VERIFY_WITH_TIMEOUT(harness.window->isExposed(), ssa::tests::windowExposeWaitMs());
            QCOMPARE(harness.window->size(), QSize(windowWidth, windowHeight));
            harness.settle();
            QVERIFY(QDir{}.mkpath(directory));
            const auto path = QDir(directory).filePath(
                QStringLiteral("report-%1x%2.png").arg(windowWidth).arg(windowHeight));
            const auto screenshot = harness.window->grabWindow();
            QVERIFY(!screenshot.isNull());
            QVERIFY2(screenshot.save(path), qPrintable(path));
            qInfo() << "finished report screenshot" << path;
        }

        void report_relayout_with_65_files_and_4000_log_lines() {
            FakeWorkflowViewModel workflow;
            DialogHarness harness(&workflow);
            QVERIFY2(harness.window, qPrintable(harness.component.errorString()));
            workflow.start();
            workflow.populateReport(65);
            QStringList lines;
            lines.reserve(4065);
            for (int index = 0; index < 4000; ++index) {
                lines.push_back(
                    QStringLiteral("Arquivo %1/65: SSAs com Desvio na Programacao_02-11-2026.xlsx "
                                   "- Atualizando indicadores e consolidando arquivos processados")
                        .arg(index % 65 + 1));
            }
            const bool baseline = !qEnvironmentVariable("SSA_PROGRESS_BASELINE_QML").isEmpty();
            if (baseline) {
                for (const auto& row : workflow.fileReportRows) {
                    const auto data = row.toMap();
                    lines.push_back(
                        QStringLiteral(
                            "%1 | %2 | 573 SSAs atualizadas; 20 SSAs verificadas; 1519 SSAs sem "
                            "alteracao | 660,32 KiB | 1,0 s | 2026-11-02 14:41:33")
                            .arg(data.value(QStringLiteral("status")).toString(),
                                 data.value(QStringLiteral("fileName")).toString()));
                }
            }
            workflow.output(lines.join(QLatin1Char('\n')));
            workflow.progress(100, QStringLiteral("Importacao concluida"), 65, 65, {});
            workflow.finish();
            if (!baseline) {
                QVERIFY(harness.window->setProperty("logExpanded", true));
            }
            harness.window->resize(1280, 650);
            QTRY_VERIFY_WITH_TIMEOUT(harness.window->isExposed(), ssa::tests::windowExposeWaitMs());
            harness.settle();
            QVERIFY(!harness.window->grabWindow().isNull());
            std::array<double, 5> samples{};
            // Time to the next presented frame; grabWindow() adds a GPU readback that is not
            // user-visible.
            QSignalSpy swapped(harness.window, &QQuickWindow::frameSwapped);
            for (auto& sample : samples) {
                QElapsedTimer timer;
                timer.start();
                for (const int width : {1580, 1280}) {
                    swapped.clear();
                    harness.window->resize(width, 650);
                    QVERIFY(swapped.wait(2000));
                }
                sample = static_cast<double>(timer.nsecsElapsed()) / 1000000.0 / 2.0;
            }
            std::ranges::sort(samples);
            qInfo().nospace() << "REPORT_RELAYOUT mode=" << (baseline ? "before" : "after")
                              << " files=65 logLines=4000 samples=5 median_ms=" << samples[2]
                              << " min_ms=" << samples.front() << " max_ms=" << samples.back();
            if (!baseline) {
                QVERIFY2(samples[2] < 250, "A width relayout must not stall the GUI for seconds");
                auto* output = harness.find("workflowProgressOutput");
                QVERIFY(output);
                QCOMPARE(output->property("count").toInt(), 4000);
                QVERIFY(output->property("contentItem").value<QQuickItem*>()->childItems().size() <
                        200);
                QVERIFY(harness.window->setProperty("logExpanded", false));
                harness.settle();
                auto* table = harness.find("workflowProgressTable");
                QVERIFY(table);
                QCOMPARE(table->property("count").toInt(), 65);
                // Delegates are created on the next frame after the table becomes visible.
                const auto createdRows = [&harness] {
                    int rows = 0;
                    for (auto* item : visibleItems(harness.window->contentItem())) {
                        rows += item->objectName() == QStringLiteral("workflowReportRow") ? 1 : 0;
                    }
                    return rows;
                };
                QTRY_VERIFY_WITH_TIMEOUT(createdRows() > 0, 2000);
                QVERIFY(createdRows() < 65);
            }
        }
    };

} // namespace

QTEST_MAIN(WorkflowProgressDialogQmlTest)
#include "WorkflowProgressDialogQmlTest.moc"
