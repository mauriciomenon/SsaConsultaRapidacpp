#include "application/SsaWorkflowService.h"
#include "ports/IWorkflowPorts.h"
#include "presentation/WorkflowCommandViewModel.h"

#include <QDateTime>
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
#include <QRegularExpression>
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
    width: testWindowWidth
    height: testWindowHeight
    visible: true
    WorkflowProgressDialog {
        objectName: "workflowProgressDialog"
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
        Q_INVOKABLE bool saveReport(const QUrl&, const QString&) const {
            return true;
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
                                 3000)) {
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
        std::vector<ssa::ports::RescanMode> rescanModes;
        bool failWithoutSummary = false;
        // Every optional counter non-zero, so the summary shows every label it can.
        bool everyCounter = false;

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
            return {ssa::ports::WorkflowStatus::Succeeded,
                    "importacao parcial",
                    true,
                    {},
                    std::move(summary)};
        }
        ssa::ports::WorkflowResult rescan(const ssa::ports::RescanRequest& request,
                                          std::stop_token = {}) override {
            rescanModes.push_back(request.mode);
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
            QVERIFY(QMetaObject::invokeMethod(close, "clicked"));
            QVERIFY(!harness.window->isVisible());
            workflow.start(QStringLiteral("Reescaneamento em andamento"));
            QCOMPARE(harness.find("workflowProgressOutput")->property("count").toInt(), 0);
            workflow.finish();
            QCOMPARE(harness.find("workflowProgressBar")->property("value").toInt(), 100);
        }

        void report_reuses_one_window_and_hides_cancel_after_each_terminal_state() {
            FakeWorkflowViewModel workflow;
            DialogHarness harness(&workflow);
            QVERIFY2(harness.window, qPrintable(harness.component.errorString()));
            auto* const report = harness.window;
            auto* const cancel = harness.find("workflowProgressCancelButton");
            QVERIFY(cancel);
            for (int session = 0; session < 3; ++session) {
                workflow.start();
                QTRY_VERIFY(report->isVisible());
                QVERIFY(cancel->property("enabled").toBool());
                QVERIFY(cancel->property("visible").toBool());
                QCOMPARE(harness.find("workflowProgressOutput")->property("count").toInt(), 0);
                workflow.output(QStringLiteral("session %1").arg(session));
                workflow.finish(session == 0, session == 1);
                QVERIFY(!cancel->property("enabled").toBool());
                QVERIFY(!cancel->property("visible").toBool());
                QVERIFY(harness.find("workflowProgressCloseButton")->property("enabled").toBool());
                QVERIFY(harness.find("workflowProgressExportButton")->property("enabled").toBool());
                QVERIFY(QMetaObject::invokeMethod(cancel, "clicked"));
                QCOMPARE(workflow.cancelCount, 0);
                const auto windows = QGuiApplication::allWindows();
                QCOMPARE(std::count_if(windows.begin(), windows.end(),
                                       [](QWindow* window) {
                                           return window->objectName() ==
                                                  QStringLiteral("workflowProgressDialog");
                                       }),
                         1);
                QCOMPARE(harness.window, report);
                if (session == 1) {
                    QVERIFY(!report->close());
                }
            }
        }

        void window_opens_centered_on_its_owner() {
            FakeWorkflowViewModel workflow;
            DialogHarness harness(&workflow, 1300, 800);
            QVERIFY2(harness.window, qPrintable(harness.component.errorString()));
            auto* owner = qobject_cast<QQuickWindow*>(harness.root.get());
            QVERIFY(owner);
            owner->setPosition(80, 100);
            workflow.start();
            QTRY_VERIFY(harness.window->isExposed());
            QCOMPARE(harness.window->transientParent(), owner);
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
            QTRY_VERIFY_WITH_TIMEOUT(harness.window->isExposed(), 1000);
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

        void derivadas_details_span_the_four_counter_columns() {
            FakeWorkflowViewModel workflow;
            DialogHarness harness(&workflow);
            QVERIFY2(harness.window, qPrintable(harness.component.errorString()));
            workflow.start();
            workflow.populateReport(2);
            workflow.finish();
            harness.settle();

            for (const int width : {1280, 640}) {
                harness.window->resize(width, 650);
                harness.settle();
                QQuickItem* detail = nullptr;
                qreal counterWidth = 0;
                int counters = 0;
                for (auto* item : visibleItems(harness.window->contentItem())) {
                    if (item->objectName() == QStringLiteral("workflowReportDerivadasDetail")) {
                        detail = item;
                    } else if (item->objectName() == QStringLiteral("workflowReportCounter")) {
                        counterWidth += item->width();
                        ++counters;
                    }
                }
                QVERIFY(detail);
                QCOMPARE(detail->property("text").toString(),
                         QStringLiteral("123 ligacoes aceitas; 2 ligacoes descartadas"));
                QCOMPARE(detail->property("textFormat").toInt(), static_cast<int>(Qt::PlainText));
                QCOMPARE(counters, 4);
                QVERIFY(qAbs(detail->width() - counterWidth) < 0.5);
                QVERIFY(detail->height() >= detail->implicitHeight());
                QVERIFY(!detail->property("truncated").toBool());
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
                QStringLiteral("Verificadas"), QStringLiteral("Sem alteracao")};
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
            QVERIFY(exportButton->property("implicitWidth").toReal() <
                    closeButton->property("implicitWidth").toReal());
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

        void real_view_model_maps_status_counters_errors_and_export() {
            auto importPort = std::make_shared<ScriptedImportWorkflowPort>();
            auto service = std::make_shared<ssa::application::SsaWorkflowService>(importPort);
            ssa::presentation::WorkflowCommandViewModel workflow(service);
            DialogHarness harness(&workflow);
            QVERIFY2(harness.window, qPrintable(harness.component.errorString()));
            const auto started = QDateTime::currentDateTime();
            workflow.importExternalFiles(
                {QUrl::fromLocalFile(QDir::temp().filePath(QStringLiteral("test.xlsx")))});
            QTRY_VERIFY_WITH_TIMEOUT(harness.window->property("terminal").toBool(), 3000);
            const auto rows = workflow.property("fileReportRows").toList();
            QCOMPARE(rows.size(), 8);
            QCOMPARE(rows[0].toMap().value(QStringLiteral("status")).toString(),
                     QStringLiteral("OK"));
            QCOMPARE(rows[0].toMap().value(QStringLiteral("inserted")).toString(),
                     QStringLiteral("1.234"));
            QCOMPARE(rows[0].toMap().value(QStringLiteral("updated")).toString(),
                     QStringLiteral("23"));
            QCOMPARE(rows[0].toMap().value(QStringLiteral("verified")).toString(),
                     QStringLiteral("5"));
            QCOMPARE(rows[0].toMap().value(QStringLiteral("unchanged")).toString(),
                     QStringLiteral("0"));
            const auto unchanged = rows[1].toMap();
            QCOMPARE(unchanged.value(QStringLiteral("status")).toString(), QStringLiteral("OK"));
            for (const auto* key : {"inserted", "updated", "verified", "unchanged"}) {
                QCOMPARE(unchanged.value(QString::fromLatin1(key)).toString(),
                         QString::fromLatin1(key) == QStringLiteral("unchanged")
                             ? QStringLiteral("35")
                             : QStringLiteral("0"));
                QCOMPARE(rows[2].toMap().value(QString::fromLatin1(key)).toString(),
                         QStringLiteral("-"));
            }
            QVERIFY(rows[2]
                        .toMap()
                        .value(QStringLiteral("detail"))
                        .toString()
                        .contains(QStringLiteral("123 ligacoes aceitas")));
            QVERIFY(rows[2]
                        .toMap()
                        .value(QStringLiteral("detail"))
                        .toString()
                        .contains(QStringLiteral("2 ligacoes descartadas")));
            for (qsizetype index = 3; index < rows.size(); ++index) {
                QCOMPARE(rows[index].toMap().value(QStringLiteral("status")).toString(),
                         QStringLiteral("Erro"));
            }
            const auto issues =
                workflow.property("reportIssues").toStringList().join(QLatin1Char('\n'));
            QVERIFY2(issues.contains(QStringLiteral("planilha_3.xlsx")) &&
                         issues.contains(QStringLiteral("colunas obrigatorias ausentes")),
                     qPrintable(issues));
            QVERIFY(issues.contains(QStringLiteral("planilha_4.xlsx")));
            QVERIFY(issues.contains(QStringLiteral("planilha_5.xlsx")));
            QVERIFY(issues.contains(QStringLiteral("planilha_6.xlsx")));
            harness.settle();
            for (const auto& text : visibleTexts(harness.window)) {
                QVERIFY2(!text.contains(QLatin1Char('|')), qPrintable(text));
            }
            const auto target = workflow.property("suggestedReportUrl").toUrl();
            QVERIFY(target.isLocalFile());
            QCOMPARE(QFileInfo(target.toLocalFile()).absolutePath(),
                     QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation))
                         .absolutePath());
            const auto filename = QFileInfo(target.toLocalFile()).fileName();
            QVERIFY(
                QRegularExpression(
                    QStringLiteral(
                        "^relatorio-importacao-\\d{4}-\\d{2}-\\d{2}_\\d{2}-\\d{2}-\\d{2}\\.txt$"))
                    .match(filename)
                    .hasMatch());
            const auto runTime =
                QDateTime::fromString(filename.mid(21, 19), QStringLiteral("yyyy-MM-dd_HH-mm-ss"));
            QVERIFY2(runTime.isValid(), qPrintable(filename));
            QVERIFY(qAbs(runTime.secsTo(started)) <= 1);
            const auto report = harness.report();
            for (const auto& expected :
                 {QStringLiteral("Resumo"), QStringLiteral("Modificado"), QStringLiteral("660 KB"),
                  QStringLiteral("1 MB"), QStringLiteral("2 MB"), QStringLiteral("2 GB"),
                  QStringLiteral("2026-11-02 14:41:33"), QStringLiteral("Atualizando indicadores"),
                  QStringLiteral("123 ligacoes aceitas"), QStringLiteral("planilha_3.xlsx")}) {
                QVERIFY2(report.contains(expected), qPrintable(report));
            }
            QVERIFY(!report.contains(QStringLiteral("KiB")));
            QVERIFY(!report.contains(QStringLiteral("MiB")));
            QTemporaryDir directory;
            QVERIFY(directory.isValid());
            const auto path = directory.filePath(filename);
            QVERIFY(workflow.saveReport(QUrl::fromLocalFile(path), report));
            QFile saved(path);
            QVERIFY(saved.open(QIODevice::ReadOnly));
            QCOMPARE(QString::fromUtf8(saved.readAll()), report);
            QVERIFY(QMetaObject::invokeMethod(harness.window, "close"));
            workflow.rescanIncremental();
            QTRY_VERIFY_WITH_TIMEOUT(!workflow.running(), 3000);
            QCOMPARE(importPort->rescanModes, std::vector{ssa::ports::RescanMode::Incremental});
            workflow.rescanFull();
            QTRY_VERIFY_WITH_TIMEOUT(!workflow.running(), 3000);
            QCOMPARE(importPort->rescanModes, (std::vector{ssa::ports::RescanMode::Incremental,
                                                           ssa::ports::RescanMode::Full}));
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

        void failure_without_summary_keeps_reason_visible_and_exportable() {
            auto importPort = std::make_shared<ScriptedImportWorkflowPort>();
            importPort->failWithoutSummary = true;
            auto service = std::make_shared<ssa::application::SsaWorkflowService>(importPort);
            ssa::presentation::WorkflowCommandViewModel workflow(service);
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
            QVERIFY(harness.report().contains(QStringLiteral("consulta.xlsx: banco bloqueado")));
            QVERIFY(harness.find("workflowProgressExportButton")->property("enabled").toBool());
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
            QTRY_VERIFY_WITH_TIMEOUT(harness.window->isExposed(), 1000);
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
            QTRY_VERIFY_WITH_TIMEOUT(harness.window->isExposed(), 1000);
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
