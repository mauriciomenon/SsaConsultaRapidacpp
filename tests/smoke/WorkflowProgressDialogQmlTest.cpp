#include "application/SsaWorkflowService.h"
#include "ports/IWorkflowPorts.h"
#include "presentation/WorkflowCommandViewModel.h"

#include <QDebug>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QObject>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QRectF>
#include <QScreen>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QUrl>
#include <QtQml/qqml.h>

#include <algorithm>
#include <array>
#include <memory>
#include <mutex>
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

    [[nodiscard]] QDir repositoryRoot() {
        QDir root = QFileInfo(QString::fromUtf8(__FILE__)).dir();
        if (!root.cdUp() || !root.cdUp()) {
            qFatal("test repository root could not be resolved");
        }
        return root;
    }

    class FakeWorkflowViewModel final : public QObject {
        Q_OBJECT
        Q_PROPERTY(bool canCancel READ canCancel NOTIFY stateChanged)

      public:
        QRect screenGeometry;

        Q_INVOKABLE QRect availableWindowGeometry(QWindow* window) const {
            const auto margins = window->frameMargins();
            const auto available =
                screenGeometry.isValid() ? screenGeometry : window->screen()->availableGeometry();
            return available.adjusted(margins.left(), margins.top(), -margins.right(),
                                      -margins.bottom());
        }

        [[nodiscard]] bool canCancel() const noexcept {
            return canCancel_;
        }

        [[nodiscard]] int cancelCount() const noexcept {
            return cancelCount_;
        }

        Q_INVOKABLE void cancel() {
            ++cancelCount_;
            canCancel_ = false;
            emit stateChanged();
        }

        void start(const QString& operationLabel) {
            canCancel_ = true;
            emit stateChanged();
            emit progressSessionStarted(operationLabel);
        }

        void progress(const int percentage, const QString& status, const int currentFile,
                      const int totalFiles, const QString& fileName) {
            emit progressChanged(percentage, status, currentFile, totalFiles, fileName);
        }

        void output(const QString& line) {
            emit progressOutputLine(line);
        }

        void error(const QString& line) {
            emit progressErrorLine(line);
        }

        void finish(const bool succeeded, const bool canceled, const QString& title,
                    const QString& message) {
            canCancel_ = false;
            emit stateChanged();
            emit progressSessionFinished(succeeded, canceled, title, message);
        }

      signals:
        void stateChanged();
        void progressSessionStarted(const QString& operationLabel);
        void progressChanged(int percentage, const QString& status, int currentFile, int totalFiles,
                             const QString& fileName);
        void progressOutputLine(const QString& line);
        void progressErrorLine(const QString& line);
        void progressSessionFinished(bool succeeded, bool canceled, const QString& title,
                                     const QString& message);

      private:
        bool canCancel_ = false;
        int cancelCount_ = 0;
    };

    class ScriptedImportWorkflowPort final : public ssa::ports::IImportWorkflowPort {
      public:
        [[nodiscard]] ssa::ports::WorkflowResult
        importExternalFiles(const ssa::ports::ImportExternalFilesRequest& request,
                            std::stop_token stopToken = {}) override {
            (void)stopToken;
            {
                const std::scoped_lock lock(mutex_);
                externalFileCount_ = request.files.size();
            }
            if (request.files.size() == 66) {
                ssa::ports::ImportSummary summary;
                summary.discovered = 66;
                summary.accepted = 2;
                summary.rejected = 10;
                summary.updates = 573;
                summary.verified = 20;
                summary.unchangedRows = 573;
                for (int file = 1; file <= 10; ++file) {
                    ssa::ports::ImportFileResult rejected;
                    rejected.source = "rejeitado_" + std::to_string(file) + ".xlsx";
                    rejected.status = ssa::ports::ImportFileStatus::Rejected;
                    rejected.reason = "duplicate_conflict";
                    summary.files.push_back(std::move(rejected));
                }
                request.progress({ssa::ports::WorkflowProgressStage::Completed,
                                  ssa::ports::WorkflowProgressLevel::Warning,
                                  66,
                                  66,
                                  100,
                                  {},
                                  "Importacao parcial concluida",
                                  {}});
                return {ssa::ports::WorkflowStatus::Succeeded,
                        "importacao parcial",
                        true,
                        {},
                        std::move(summary)};
            }
            if (request.files.size() != 65) {
                ssa::ports::ImportSummary summary;
                summary.discovered = 1;
                summary.ignored = 1;
                summary.preserved = 1;
                ssa::ports::ImportFileResult file;
                file.source = "ignorado.xlsx";
                file.status = ssa::ports::ImportFileStatus::Ignored;
                file.reason = "header_not_recognized";
                summary.files.push_back(std::move(file));
                request.progress({ssa::ports::WorkflowProgressStage::Completed,
                                  ssa::ports::WorkflowProgressLevel::Warning, 1, 1, 100,
                                  "ignorado.xlsx", "Importacao concluida com avisos",
                                  "workbook ignorado"});
                return {ssa::ports::WorkflowStatus::Succeeded, "importacao com avisos", true,
                        "workbook ignorado", std::move(summary)};
            }
            request.progress({ssa::ports::WorkflowProgressStage::ProcessingFile,
                              ssa::ports::WorkflowProgressLevel::Information,
                              64,
                              65,
                              98,
                              "arquivo_64.xlsx",
                              "Arquivo 64/65",
                              {}});
            request.progress({ssa::ports::WorkflowProgressStage::ProcessingFile,
                              ssa::ports::WorkflowProgressLevel::Information,
                              65,
                              65,
                              99,
                              "arquivo_65.xlsx",
                              "Arquivo 65/65",
                              {}});
            request.progress({ssa::ports::WorkflowProgressStage::Completed,
                              ssa::ports::WorkflowProgressLevel::Warning,
                              65,
                              65,
                              100,
                              {},
                              "Falha parcial",
                              "arquivo 65 rejeitado"});
            ssa::ports::ImportSummary summary;
            summary.discovered = 65;
            summary.accepted = 2;
            summary.rejected = 1;
            summary.failed = 1;
            summary.inserts = 3;
            summary.updates = 2;
            ssa::ports::ImportFileResult inserted;
            inserted.source = "novo.xlsx";
            inserted.status = ssa::ports::ImportFileStatus::Applied;
            inserted.inserts = 3;
            summary.files.push_back(std::move(inserted));
            ssa::ports::ImportFileResult updated;
            updated.source = "atualizado.xlsx";
            updated.status = ssa::ports::ImportFileStatus::Applied;
            updated.updates = 2;
            updated.verified = 1;
            summary.files.push_back(std::move(updated));
            ssa::ports::ImportFileResult derivadas;
            derivadas.source = "derivadas.xlsx";
            derivadas.status = ssa::ports::ImportFileStatus::Applied;
            derivadas.derivadas = ssa::ports::ImportDerivadasResult{2, 1};
            summary.files.push_back(derivadas);
            derivadas.source = "derivadas_iguais.xlsx";
            derivadas.status = ssa::ports::ImportFileStatus::NoChanges;
            summary.files.push_back(std::move(derivadas));
            ssa::ports::ImportFileResult rejected;
            rejected.source = "rejeitado.xlsx";
            rejected.status = ssa::ports::ImportFileStatus::Rejected;
            rejected.reason = "required_columns_missing";
            summary.files.push_back(std::move(rejected));
            ssa::ports::ImportFileResult failed;
            failed.source = "falhou.xlsx";
            failed.status = ssa::ports::ImportFileStatus::Failed;
            failed.reason = "operation_failed";
            summary.files.push_back(std::move(failed));
            return {ssa::ports::WorkflowStatus::Failed, "importacao parcial", true,
                    "arquivo 65 rejeitado", std::move(summary)};
        }

        [[nodiscard]] ssa::ports::WorkflowResult rescan(const ssa::ports::RescanRequest& request,
                                                        std::stop_token stopToken = {}) override {
            (void)stopToken;
            {
                const std::scoped_lock lock(mutex_);
                rescanModes_.push_back(request.mode);
            }
            request.progress({ssa::ports::WorkflowProgressStage::Preparing,
                              ssa::ports::WorkflowProgressLevel::Information,
                              0,
                              0,
                              0,
                              {},
                              "Preparando reescaneamento",
                              {}});
            request.progress({ssa::ports::WorkflowProgressStage::Completed,
                              ssa::ports::WorkflowProgressLevel::Information,
                              0,
                              0,
                              100,
                              {},
                              "Reescaneamento concluido",
                              {}});
            return {ssa::ports::WorkflowStatus::Succeeded, "Reescaneamento concluido"};
        }

        [[nodiscard]] std::size_t externalFileCount() const {
            const std::scoped_lock lock(mutex_);
            return externalFileCount_;
        }

        [[nodiscard]] std::vector<ssa::ports::RescanMode> rescanModes() const {
            const std::scoped_lock lock(mutex_);
            return rescanModes_;
        }

      private:
        mutable std::mutex mutex_;
        std::size_t externalFileCount_ = 0;
        std::vector<ssa::ports::RescanMode> rescanModes_;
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
            const auto root = repositoryRoot();
            const auto qmlRoot = QDir(root.filePath(QStringLiteral("app/desktop/qml")));
            const auto components = QDir(qmlRoot.filePath(QStringLiteral("components")));
            QVERIFY(qmlRegisterSingletonType(
                        QUrl::fromLocalFile(qmlRoot.filePath(QStringLiteral("Theme.qml"))),
                        "SsaConsultaRapida", 1, 0, "Theme") >= 0);
            QVERIFY(qmlRegisterType(QUrl::fromLocalFile(
                                        components.filePath(QStringLiteral("ActionButton.qml"))),
                                    "SsaConsultaRapida", 1, 0, "ActionButton") >= 0);
            const auto progressComponent = qEnvironmentVariable("SSA_PROGRESS_BASELINE_QML");
            QVERIFY(qmlRegisterType(QUrl::fromLocalFile(progressComponent.isEmpty()
                                                            ? components.filePath(QStringLiteral(
                                                                  "WorkflowProgressDialog.qml"))
                                                            : progressComponent),
                                    "SsaConsultaRapida", 1, 0, "WorkflowProgressDialog") >= 0);
        }

        void progress_screenshots_data() {
            dialog_tracks_progress_cancel_and_terminal_close_data();
        }

        void progress_screenshots() {
            const auto directory = qEnvironmentVariable("SSA_PROGRESS_SCREENSHOT_DIR");
            if (directory.isEmpty()) {
                QSKIP("Set SSA_PROGRESS_SCREENSHOT_DIR to capture progress windows");
            }
            QFETCH(int, windowWidth);
            QFETCH(int, windowHeight);
            FakeWorkflowViewModel workflow;
            QQmlEngine engine;
            engine.rootContext()->setContextProperty(QStringLiteral("fakeWorkflow"), &workflow);
            engine.rootContext()->setContextProperty(QStringLiteral("testWindowWidth"),
                                                     windowWidth);
            engine.rootContext()->setContextProperty(QStringLiteral("testWindowHeight"),
                                                     windowHeight);
            QQmlComponent component(&engine);
            component.setData(kWorkflowProgressHarness,
                              QUrl(QStringLiteral("inmemory:/ProgressCapture.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading, 1000);
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));
            std::unique_ptr<QObject> object(component.create());
            QVERIFY2(object != nullptr, qPrintable(component.errorString()));
            auto* mainWindow = qobject_cast<QQuickWindow*>(object.get());
            QVERIFY(mainWindow != nullptr);
            workflow.start(QStringLiteral("Importacao em andamento"));
            workflow.progress(40, QStringLiteral("Arquivo 3/10"), 3, 10,
                              QStringLiteral("lote_03.xlsx"));
            if (!qEnvironmentVariable("SSA_PROGRESS_BASELINE_QML").isEmpty()) {
                workflow.output(QStringLiteral("[OK] Consulta_SSA_2026-11-02_0800.xlsx: 573 SSAs "
                                               "atualizadas | 2,4 MiB | 1,5 s"));
                workflow.output(
                    QStringLiteral("[SEM ALTERACAO] SSAs_Derivadas_Relacionadas_2026-11-02.xlsx: "
                                   "20 ligacoes | 120 KiB | 0,4 s"));
                workflow.error(QStringLiteral(
                    "[REJEITADO] arquivo_incompleto.xlsx - colunas ausentes | 12 KiB | 0,1 s"));
            } else {
                QList<QStringList> rows{
                    {QStringLiteral("Status"), QStringLiteral("Arquivo"),
                     QStringLiteral("Resultado"), QStringLiteral("Tamanho"),
                     QStringLiteral("Tempo")},
                    {QStringLiteral("[OK]"), QStringLiteral("Consulta_SSA_2026-11-02_0800.xlsx"),
                     QStringLiteral("573 SSAs atualizadas"), QStringLiteral("2,4 MiB"),
                     QStringLiteral("1,5 s")},
                    {QStringLiteral("[SEM ALTERACAO]"),
                     QStringLiteral("SSAs_Derivadas_Relacionadas_2026-11-02.xlsx"),
                     QStringLiteral("20 ligacoes"), QStringLiteral("120 KiB"),
                     QStringLiteral("0,4 s")},
                    {QStringLiteral("[REJEITADO]"), QStringLiteral("arquivo_incompleto.xlsx"),
                     QStringLiteral("colunas ausentes"), QStringLiteral("12 KiB"),
                     QStringLiteral("0,1 s")}};
                std::array<qsizetype, 5> widths{};
                for (const auto& row : rows) {
                    for (qsizetype column = 0; column < row.size(); ++column) {
                        widths[static_cast<std::size_t>(column)] =
                            std::max(widths[static_cast<std::size_t>(column)], row[column].size());
                    }
                }
                for (auto& row : rows) {
                    for (qsizetype column = 0; column < row.size(); ++column) {
                        row[column] =
                            row[column].leftJustified(widths[static_cast<std::size_t>(column)]);
                    }
                }
                for (qsizetype row = 0; row < rows.size() - 1; ++row) {
                    workflow.output(rows[row].join(QStringLiteral(" | ")));
                }
                workflow.error(rows.back().join(QStringLiteral(" | ")));
            }
            auto* dialog =
                mainWindow->findChild<QObject*>(QStringLiteral("workflowProgressDialog"));
            QVERIFY(dialog != nullptr);
            auto* window = qobject_cast<QQuickWindow*>(dialog);
            if (window == nullptr) {
                window = mainWindow;
            }
            QTRY_VERIFY_WITH_TIMEOUT(window->isExposed(), 1000);
            QVERIFY(QDir{}.mkpath(directory));
            const auto path = QDir(directory).filePath(
                QStringLiteral("progress-%1-%2x%3.png")
                    .arg(qEnvironmentVariable("SSA_PROGRESS_SCREENSHOT_LABEL", "after"))
                    .arg(windowWidth)
                    .arg(windowHeight));
            window->contentItem()->polish();
            window->requestUpdate();
            QCoreApplication::processEvents();
            QVERIFY(window->grabWindow().save(path + QStringLiteral(".default.png")));
            if (window != mainWindow) {
                window->resize(windowWidth, windowHeight);
            }
            QTRY_COMPARE_WITH_TIMEOUT(window->width(), windowWidth, 1000);
            QTRY_COMPARE_WITH_TIMEOUT(window->height(), windowHeight, 1000);
            window->contentItem()->polish();
            window->requestUpdate();
            QCoreApplication::processEvents();
            QVERIFY2(window->grabWindow().save(path), qPrintable(path));
        }

        void dialog_tracks_progress_cancel_and_terminal_close_data() {
            QTest::addColumn<int>("windowWidth");
            QTest::addColumn<int>("windowHeight");
            QTest::newRow("1580x940") << 1580 << 940;
            QTest::newRow("1180x760") << 1180 << 760;
        }

        void window_respects_reserved_screen_origin_and_keeps_user_geometry() {
            FakeWorkflowViewModel workflow;
            workflow.screenGeometry = QRect{48, 48, 1132, 712};
            QQmlEngine engine;
            engine.rootContext()->setContextProperty(QStringLiteral("fakeWorkflow"), &workflow);
            engine.rootContext()->setContextProperty(QStringLiteral("testWindowWidth"), 1180);
            engine.rootContext()->setContextProperty(QStringLiteral("testWindowHeight"), 760);
            QQmlComponent component(&engine);
            component.setData(kWorkflowProgressHarness,
                              QUrl(QStringLiteral("inmemory:/ReservedScreen.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading, 1000);
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));
            std::unique_ptr<QObject> object(component.create());
            QVERIFY2(object != nullptr, qPrintable(component.errorString()));
            auto* window =
                object->findChild<QQuickWindow*>(QStringLiteral("workflowProgressDialog"));
            QVERIFY(window != nullptr);
            workflow.start(QStringLiteral("Importacao em andamento"));
            QTRY_VERIFY_WITH_TIMEOUT(window->isExposed(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(workflow.screenGeometry.contains(window->frameGeometry()),
                                     1000);
            const auto available = workflow.availableWindowGeometry(window);
            QCOMPARE(window->maximumWidth(), available.width());
            QCOMPARE(window->maximumHeight(), available.height());
            window->resize(800, 560);
            window->setPosition(available.x() + 16, available.y() + 16);
            const auto userGeometry = window->geometry();
            QVERIFY(!window->close());
            QVERIFY(QMetaObject::invokeMethod(window, "open"));
            QTRY_COMPARE_WITH_TIMEOUT(window->geometry(), userGeometry, 1000);
            workflow.screenGeometry = QRect{96, 80, 900, 600};
            QVERIFY(QMetaObject::invokeMethod(window, "resolveWindowGeometry"));
            QVERIFY(workflow.screenGeometry.contains(window->frameGeometry()));
            window->resize(window->maximumWidth(), window->maximumHeight());
            QVERIFY(QMetaObject::invokeMethod(window, "resolveWindowGeometry"));
            QVERIFY(workflow.screenGeometry.contains(window->frameGeometry()));
        }

        void dialog_tracks_progress_cancel_and_terminal_close() {
            QFETCH(int, windowWidth);
            QFETCH(int, windowHeight);
            FakeWorkflowViewModel workflow;
            QQmlEngine engine;
            engine.rootContext()->setContextProperty(QStringLiteral("fakeWorkflow"), &workflow);
            engine.rootContext()->setContextProperty(QStringLiteral("testWindowWidth"),
                                                     windowWidth);
            engine.rootContext()->setContextProperty(QStringLiteral("testWindowHeight"),
                                                     windowHeight);
            QQmlComponent component(&engine);
            component.setData(kWorkflowProgressHarness,
                              QUrl(QStringLiteral("inmemory:/WorkflowProgressHarness.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading, 1000);
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));

            std::unique_ptr<QObject> object(component.create());
            QVERIFY2(object != nullptr, qPrintable(component.errorString()));
            auto* window = qobject_cast<QQuickWindow*>(object.get());
            QVERIFY(window != nullptr);
            window->show();
            QTRY_VERIFY_WITH_TIMEOUT(window->width() > 0 && window->height() > 0, 1000);
            QTRY_VERIFY_WITH_TIMEOUT(window->isExposed(), 1000);
            const auto platformName = QGuiApplication::platformName();
            if (platformName != QStringLiteral("offscreen") &&
                platformName != QStringLiteral("minimal")) {
                window->requestActivate();
                QTRY_VERIFY_WITH_TIMEOUT(window->isActive(), 1000);
            }
            window->contentItem()->polish();
            window->requestUpdate();
            QCoreApplication::processEvents();

            auto* dialog = window->findChild<QObject*>(QStringLiteral("workflowProgressDialog"));
            auto* title = window->findChild<QObject*>(QStringLiteral("workflowProgressTitle"));
            auto* status = window->findChild<QQuickItem*>(QStringLiteral("workflowProgressStatus"));
            auto* file = window->findChild<QQuickItem*>(QStringLiteral("workflowProgressFile"));
            auto* progressBar =
                window->findChild<QQuickItem*>(QStringLiteral("workflowProgressBar"));
            auto* output = window->findChild<QQuickItem*>(QStringLiteral("workflowProgressOutput"));
            auto* errors = window->findChild<QObject*>(QStringLiteral("workflowProgressErrors"));
            auto* errorLabel =
                window->findChild<QQuickItem*>(QStringLiteral("workflowProgressErrorLabel"));
            auto* outputLabel =
                window->findChild<QQuickItem*>(QStringLiteral("workflowProgressOutputLabel"));
            auto* outputScroll =
                window->findChild<QQuickItem*>(QStringLiteral("workflowProgressOutputScroll"));
            auto* outputScrollBar =
                window->findChild<QObject*>(QStringLiteral("workflowProgressOutputScrollBar"));
            auto* errorScroll =
                window->findChild<QQuickItem*>(QStringLiteral("workflowProgressErrorScroll"));
            auto* cancelButton =
                window->findChild<QObject*>(QStringLiteral("workflowProgressCancelButton"));
            auto* closeButton =
                window->findChild<QObject*>(QStringLiteral("workflowProgressCloseButton"));
            QVERIFY(dialog != nullptr);
            QVERIFY(title != nullptr);
            QVERIFY(status != nullptr);
            QVERIFY(file != nullptr);
            QVERIFY(progressBar != nullptr);
            QVERIFY(output != nullptr);
            QVERIFY(errors != nullptr);
            QVERIFY(errorLabel != nullptr);
            QVERIFY(outputLabel != nullptr);
            QVERIFY(outputScroll != nullptr);
            QVERIFY(outputScrollBar != nullptr);
            QVERIFY(errorLabel != nullptr);
            QVERIFY(errorScroll != nullptr);
            QVERIFY(cancelButton != nullptr);
            QVERIFY(closeButton != nullptr);
            auto* progressWindow = qobject_cast<QQuickWindow*>(dialog);
            QVERIFY(progressWindow != nullptr);
            QVERIFY(progressWindow != window);
            QCOMPARE(progressWindow->modality(), Qt::NonModal);
            QVERIFY(progressWindow->flags().testFlag(Qt::WindowTitleHint));
            QVERIFY(progressWindow->flags().testFlag(Qt::WindowCloseButtonHint));

            workflow.start(QStringLiteral("Importacao em andamento"));
            QTRY_VERIFY_WITH_TIMEOUT(dialog->property("visible").toBool(), 1000);
            QCOMPARE(dialog->property("title").toString(),
                     QStringLiteral("Importacao em andamento"));
            QVERIFY(closeButton->property("enabled").toBool());
            QVERIFY(cancelButton->property("enabled").toBool());
            QVERIFY(!progressWindow->close());
            QTRY_VERIFY_WITH_TIMEOUT(!progressWindow->isVisible(), 1000);
            QCOMPARE(workflow.cancelCount(), 0);
            workflow.output(QStringLiteral("background progress"));
            QVERIFY(QMetaObject::invokeMethod(dialog, "open"));
            QTRY_VERIFY_WITH_TIMEOUT(progressWindow->isVisible(), 1000);
            QCOMPARE(output->property("text").toString(), QStringLiteral("background progress"));
            workflow.start(QStringLiteral("Importacao em andamento"));

            workflow.progress(40, QStringLiteral("Arquivo 3/10"), 3, 10,
                              QStringLiteral("lote_03.xlsx"));
            QCOMPARE(dialog->property("title").toString(),
                     QStringLiteral("Importacao em andamento - 3/10"));
            QCOMPARE(status->property("text").toString(), QStringLiteral("Arquivo 3/10"));
            QCOMPARE(progressBar->property("value").toInt(), 40);
            QCOMPARE(output->property("text").toString(), QString{});
            QCOMPARE(errors->property("text").toString(), QString{});

            const auto sceneRect = [](QQuickItem* item) {
                const auto topLeft = item->mapToScene(QPointF{0.0, 0.0});
                const auto bottomRight = item->mapToScene(QPointF{item->width(), item->height()});
                return QRectF{topLeft, bottomRight}.normalized();
            };
            const auto nearlyEqual = [](const qreal actual, const qreal expected) {
                return qAbs(actual - expected) <= 0.5;
            };
            const auto rectNearlyEqual = [&](const QRectF& actual, const QRectF& expected) {
                return nearlyEqual(actual.x(), expected.x()) &&
                       nearlyEqual(actual.y(), expected.y()) &&
                       nearlyEqual(actual.width(), expected.width()) &&
                       nearlyEqual(actual.height(), expected.height());
            };
            const auto layoutIsSettled = [&] {
                progressWindow->contentItem()->polish();
                progressWindow->requestUpdate();
                window->contentItem()->polish();
                window->requestUpdate();
                QCoreApplication::processEvents();
                const auto statusRect = sceneRect(status);
                const auto fileRect = sceneRect(file);
                const auto progressRect = sceneRect(progressBar);
                const auto outputLabelRect = sceneRect(outputLabel);
                const auto outputScrollRect = sceneRect(outputScroll);
                return file->isVisible() && statusRect.bottom() <= fileRect.top() + 0.5 &&
                       fileRect.bottom() <= progressRect.top() + 0.5 &&
                       progressRect.bottom() <= outputLabelRect.top() + 0.5 &&
                       outputLabelRect.bottom() <= outputScrollRect.top() + 0.5;
            };

            QTRY_VERIFY_WITH_TIMEOUT(layoutIsSettled(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(outputScroll->height() > 0.0, 1000);
            const auto baselineDialogWidth = dialog->property("width").toReal();
            const auto baselineDialogHeight = dialog->property("height").toReal();
            const auto baselineOutputLabel = sceneRect(outputLabel);
            const auto baselineOutputScroll = sceneRect(outputScroll);
            const auto baselineErrorLabel = sceneRect(errorLabel);
            const auto baselineErrorScroll = sceneRect(errorScroll);
            qInfo() << "workflow progress geometry baseline dialog" << baselineDialogWidth
                    << baselineDialogHeight << baselineOutputLabel << baselineOutputScroll
                    << baselineErrorLabel << baselineErrorScroll;
            QVERIFY(baselineDialogWidth > 0.0);
            QVERIFY(baselineDialogWidth <= 1120.5);
            QVERIFY(baselineDialogWidth <= progressWindow->screen()->availableGeometry().width());
            QVERIFY(baselineDialogHeight > 0.0);
            QVERIFY(baselineDialogHeight <= 700.5);
            QVERIFY(baselineDialogHeight <= progressWindow->screen()->availableGeometry().height());
            QVERIFY(baselineOutputLabel.bottom() <= baselineOutputScroll.top() + 0.5);
            QVERIFY(baselineOutputScroll.bottom() <= baselineErrorLabel.top() + 0.5);
            QVERIFY(baselineErrorLabel.bottom() <= baselineErrorScroll.top() + 0.5);

            qreal previousContentHeight = output->property("contentHeight").toReal();
            qreal maxErrorGeometryDelta = 0.0;
            QString expectedOutput;
            for (int line = 1; line <= 100; ++line) {
                const auto outputLine = line == 1 ? QStringLiteral("arquivo validado")
                                                  : QStringLiteral("linha de saida %1").arg(line);
                expectedOutput +=
                    expectedOutput.isEmpty() ? outputLine : QStringLiteral("\n") + outputLine;
                workflow.output(outputLine);
                QTRY_COMPARE_WITH_TIMEOUT(output->property("text").toString(), expectedOutput,
                                          1000);
                window->contentItem()->polish();
                window->requestUpdate();
                QCoreApplication::processEvents();
                const auto contentHeight = output->property("contentHeight").toReal();
                QVERIFY(contentHeight + 0.5 >= previousContentHeight);
                previousContentHeight = contentHeight;
                const auto currentErrorLabel = sceneRect(errorLabel);
                const auto currentErrorScroll = sceneRect(errorScroll);
                const auto delta =
                    std::max({qAbs(currentErrorLabel.y() - baselineErrorLabel.y()),
                              qAbs(currentErrorLabel.height() - baselineErrorLabel.height()),
                              qAbs(currentErrorScroll.y() - baselineErrorScroll.y()),
                              qAbs(currentErrorScroll.height() - baselineErrorScroll.height())});
                maxErrorGeometryDelta = (std::max)(maxErrorGeometryDelta, delta);
                QVERIFY2(delta <= 0.5,
                         qPrintable(QStringLiteral("error geometry moved at output line %1 by %2")
                                        .arg(line)
                                        .arg(delta)));
            }
            QTRY_VERIFY_WITH_TIMEOUT(
                output->property("contentHeight").toReal() > outputScroll->height() + 0.5, 1000);
            const auto hundredLineOutputLabel = sceneRect(outputLabel);
            const auto hundredLineOutputScroll = sceneRect(outputScroll);
            const auto hundredLineErrorLabel = sceneRect(errorLabel);
            const auto hundredLineErrorScroll = sceneRect(errorScroll);
            const auto hundredLineDialogWidth = dialog->property("width").toReal();
            const auto hundredLineDialogHeight = dialog->property("height").toReal();
            qInfo() << "workflow progress geometry one hundred lines dialog"
                    << hundredLineDialogWidth << hundredLineDialogHeight << hundredLineOutputLabel
                    << hundredLineOutputScroll << hundredLineErrorLabel << hundredLineErrorScroll;
            QVERIFY(nearlyEqual(hundredLineDialogWidth, baselineDialogWidth));
            QVERIFY(nearlyEqual(hundredLineDialogHeight, baselineDialogHeight));
            QVERIFY(rectNearlyEqual(hundredLineOutputLabel, baselineOutputLabel));
            QVERIFY(rectNearlyEqual(hundredLineOutputScroll, baselineOutputScroll));
            QVERIFY(rectNearlyEqual(hundredLineErrorLabel, baselineErrorLabel));
            QVERIFY(rectNearlyEqual(hundredLineErrorScroll, baselineErrorScroll));

            qreal previousErrorContentHeight = errors->property("contentHeight").toReal();
            QString expectedErrors;
            for (int warning = 1; warning <= 100; ++warning) {
                const auto warningLine =
                    warning == 1 ? QStringLiteral("aviso terminal")
                                 : QStringLiteral("aviso de importacao %1").arg(warning);
                expectedErrors +=
                    expectedErrors.isEmpty() ? warningLine : QStringLiteral("\n") + warningLine;
                workflow.error(warningLine);
                QTRY_COMPARE_WITH_TIMEOUT(errors->property("text").toString(), expectedErrors,
                                          1000);
                window->contentItem()->polish();
                window->requestUpdate();
                QCoreApplication::processEvents();
                const auto errorContentHeight = errors->property("contentHeight").toReal();
                QVERIFY(errorContentHeight + 0.5 >= previousErrorContentHeight);
                previousErrorContentHeight = errorContentHeight;
                const auto currentOutputLabel = sceneRect(outputLabel);
                const auto currentOutputScroll = sceneRect(outputScroll);
                const auto currentErrorLabel = sceneRect(errorLabel);
                const auto currentErrorScroll = sceneRect(errorScroll);
                QVERIFY2(
                    rectNearlyEqual(currentOutputLabel, baselineOutputLabel),
                    qPrintable(QStringLiteral("output label moved at warning %1").arg(warning)));
                QVERIFY2(
                    rectNearlyEqual(currentOutputScroll, baselineOutputScroll),
                    qPrintable(QStringLiteral("output scroll moved at warning %1").arg(warning)));
                QVERIFY2(
                    rectNearlyEqual(currentErrorLabel, baselineErrorLabel),
                    qPrintable(QStringLiteral("error label moved at warning %1").arg(warning)));
                QVERIFY2(
                    rectNearlyEqual(currentErrorScroll, baselineErrorScroll),
                    qPrintable(QStringLiteral("error scroll moved at warning %1").arg(warning)));
            }
            QTRY_VERIFY_WITH_TIMEOUT(
                errors->property("contentHeight").toReal() > errorScroll->height() + 0.5, 1000);
            QTRY_VERIFY_WITH_TIMEOUT(outputScrollBar->property("position").toReal() +
                                             outputScrollBar->property("size").toReal() >=
                                         0.99,
                                     1000);
            qInfo() << "workflow progress maximum error geometry delta" << maxErrorGeometryDelta;

            QTest::keyClick(window, Qt::Key_Escape);
            QVERIFY(dialog->property("visible").toBool());
            QVERIFY(QMetaObject::invokeMethod(cancelButton, "clicked"));
            QCOMPARE(workflow.cancelCount(), 1);
            QCOMPARE(status->property("text").toString(),
                     QStringLiteral("Cancelamento solicitado"));
            QVERIFY(!cancelButton->property("enabled").toBool());
            QVERIFY(dialog->property("visible").toBool());
            QVERIFY(QMetaObject::invokeMethod(cancelButton, "clicked"));
            QCOMPARE(workflow.cancelCount(), 1);

            workflow.progress(50, QStringLiteral("Nao substituir cancelamento"), 4, 10,
                              QStringLiteral("lote_04.xlsx"));
            QCOMPARE(status->property("text").toString(),
                     QStringLiteral("Cancelamento solicitado"));
            workflow.finish(false, true, QStringLiteral("Importacao cancelada"),
                            QStringLiteral("Importacao cancelada"));
            QCOMPARE(status->property("text").toString(), QStringLiteral("Importacao cancelada"));
            QCOMPARE(dialog->property("title").toString(),
                     QStringLiteral("Importacao cancelada - 4/10"));
            QVERIFY(dialog->property("visible").toBool());
            QVERIFY(closeButton->property("enabled").toBool());
            QVERIFY(QMetaObject::invokeMethod(closeButton, "clicked"));
            QTRY_VERIFY_WITH_TIMEOUT(!dialog->property("visible").toBool(), 1000);

            workflow.start(QStringLiteral("Reescaneamento em andamento"));
            QTRY_VERIFY_WITH_TIMEOUT(dialog->property("visible").toBool(), 1000);
            QCOMPARE(output->property("text").toString(), QString{});
            QCOMPARE(errors->property("text").toString(), QString{});
            workflow.progress(90, QStringLiteral("Publicando banco validado"), 65, 65,
                              QStringLiteral("corpus.xlsx"));
            QCOMPARE(dialog->property("title").toString(),
                     QStringLiteral("Reescaneamento em andamento - 65/65"));
            workflow.finish(true, false, QStringLiteral("Reescaneamento concluido"),
                            QStringLiteral("Reescaneamento concluido"));
            QCOMPARE(progressBar->property("value").toInt(), 100);
            QCOMPARE(dialog->property("title").toString(),
                     QStringLiteral("Reescaneamento concluido - 65/65"));
            QVERIFY(dialog->property("visible").toBool());
            QVERIFY(closeButton->property("enabled").toBool());

            const auto cancelRect = sceneRect(qobject_cast<QQuickItem*>(cancelButton));
            const auto closeRect = sceneRect(qobject_cast<QQuickItem*>(closeButton));
            const QRectF dialogRect{0, 0, dialog->property("width").toReal(),
                                    dialog->property("height").toReal()};
            QVERIFY(cancelRect.left() >= dialogRect.left() + 15.5);
            QVERIFY(closeRect.right() <= dialogRect.right() - 15.5);
            QVERIFY(closeRect.left() - cancelRect.right() >= 100.0);
            progressWindow->resize(progressWindow->width() - 64, progressWindow->height() - 32);
            const auto resized = progressWindow->size();
            QVERIFY(QMetaObject::invokeMethod(closeButton, "clicked"));
            QVERIFY(QMetaObject::invokeMethod(dialog, "open"));
            QCOMPARE(progressWindow->size(), resized);
        }

        void dialog_keeps_at_most_the_newest_progress_lines() {
            FakeWorkflowViewModel workflow;
            QQmlEngine engine;
            engine.rootContext()->setContextProperty(QStringLiteral("fakeWorkflow"), &workflow);
            engine.rootContext()->setContextProperty(QStringLiteral("testWindowWidth"), 1180);
            engine.rootContext()->setContextProperty(QStringLiteral("testWindowHeight"), 760);
            QQmlComponent component(&engine);
            component.setData(kWorkflowProgressHarness,
                              QUrl(QStringLiteral("inmemory:/WorkflowProgressLimitHarness.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading, 1000);
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));
            std::unique_ptr<QObject> object(component.create());
            QVERIFY2(object != nullptr, qPrintable(component.errorString()));
            auto* window = qobject_cast<QQuickWindow*>(object.get());
            QVERIFY(window != nullptr);
            auto* output = window->findChild<QObject*>(QStringLiteral("workflowProgressOutput"));
            auto* errors = window->findChild<QObject*>(QStringLiteral("workflowProgressErrors"));
            QVERIFY(output != nullptr);
            QVERIFY(errors != nullptr);
            const auto lines = [](const QObject* area) {
                return area->property("text").toString().split(QLatin1Char('\n'));
            };

            // Python parity: at most 4000 lines, trimmed in batches of 500 past 4500. The
            // trimming runs below with 40/5 (same rule, 100 times fewer lines): appending 4600
            // lines to a TextArea took 11-43 s and broke the 30 s test budget.
            auto* dialog = window->findChild<QObject*>(QStringLiteral("workflowProgressDialog"));
            QVERIFY(dialog != nullptr);
            QCOMPARE(dialog->property("maxLogLines").toInt(), 4000);
            QCOMPARE(dialog->property("logTrimBatch").toInt(), 500);
            QVERIFY(dialog->setProperty("maxLogLines", 40));
            QVERIFY(dialog->setProperty("logTrimBatch", 5));

            workflow.start(QStringLiteral("Reescaneamento em andamento"));
            for (int index = 1; index <= 49; ++index) {
                workflow.output(QStringLiteral("linha %1").arg(index));
            }
            workflow.error(QStringLiteral("aviso <b>literal</b>"));

            // The report keeps every line, even those trimmed from the view.
            QVariant report;
            QVERIFY(
                QMetaObject::invokeMethod(dialog, "reportText", Q_RETURN_ARG(QVariant, report)));
            QVERIFY(report.toString().contains(QStringLiteral("linha 1\nlinha 2\n")));
            QVERIFY(report.toString().contains(QStringLiteral("linha 49\n")));

            // Trimmed once at line 46 (past 40 + 5) to the newest 40, then 3 more lines.
            const auto outputLines = lines(output);
            QCOMPARE(outputLines.size(), 43);
            QCOMPARE(outputLines.first(), QStringLiteral("linha 7"));
            QCOMPARE(outputLines.last(), QStringLiteral("linha 49"));
            // Log lines are plain text: markup in a file name is shown, not rendered.
            QCOMPARE(lines(errors), QStringList{QStringLiteral("aviso <b>literal</b>")});

            workflow.finish(true, false, QStringLiteral("Concluido"), QStringLiteral("ok"));
            workflow.start(QStringLiteral("Importacao em andamento"));
            for (int index = 1; index <= 46; ++index) {
                workflow.output(QStringLiteral("nova %1").arg(index));
            }
            // A new session starts counting from zero.
            QCOMPARE(lines(output).size(), 40);
            QCOMPARE(lines(output).first(), QStringLiteral("nova 7"));

            // Qt also breaks lines on CR and U+2028; they must count as lines too.
            workflow.finish(true, false, QStringLiteral("Concluido"), QStringLiteral("ok"));
            workflow.start(QStringLiteral("Importacao em andamento"));
            for (int index = 1; index <= 23; ++index) {
                workflow.output(QStringLiteral("a %1\rb %1\u2028c %1").arg(index));
            }
            QVERIFY(lines(output).size() <= 45);
            QCOMPARE(lines(output).last(), QStringLiteral("c 23"));
        }

        void real_view_model_routes_import_and_rescan_progress() {
            auto importPort = std::make_shared<ScriptedImportWorkflowPort>();
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(importPort);
            ssa::presentation::WorkflowCommandViewModel workflowModel(workflows);

            QQmlEngine engine;
            engine.rootContext()->setContextProperty(QStringLiteral("fakeWorkflow"),
                                                     &workflowModel);
            engine.rootContext()->setContextProperty(QStringLiteral("testWindowWidth"), 1180);
            engine.rootContext()->setContextProperty(QStringLiteral("testWindowHeight"), 760);
            QQmlComponent component(&engine);
            component.setData(kWorkflowProgressHarness,
                              QUrl(QStringLiteral("inmemory:/RealWorkflowProgressHarness.qml")));
            QTRY_VERIFY_WITH_TIMEOUT(component.status() != QQmlComponent::Loading, 1000);
            QVERIFY2(component.isReady(), qPrintable(component.errorString()));

            std::unique_ptr<QObject> object(component.create());
            QVERIFY2(object != nullptr, qPrintable(component.errorString()));
            auto* window = qobject_cast<QQuickWindow*>(object.get());
            QVERIFY(window != nullptr);
            window->show();
            QTRY_VERIFY_WITH_TIMEOUT(window->isExposed(), 1000);

            auto* dialog = window->findChild<QObject*>(QStringLiteral("workflowProgressDialog"));
            auto* output = window->findChild<QObject*>(QStringLiteral("workflowProgressOutput"));
            auto* errors = window->findChild<QObject*>(QStringLiteral("workflowProgressErrors"));
            auto* errorLabel =
                window->findChild<QQuickItem*>(QStringLiteral("workflowProgressErrorLabel"));
            auto* closeButton =
                window->findChild<QObject*>(QStringLiteral("workflowProgressCloseButton"));
            QVERIFY(dialog != nullptr);
            QVERIFY(output != nullptr);
            QVERIFY(errors != nullptr);
            QVERIFY(errorLabel != nullptr);
            QVERIFY(closeButton != nullptr);

            QVariantList selectedFiles;
            selectedFiles.reserve(65);
            for (int file = 1; file <= 65; ++file) {
                selectedFiles.push_back(
                    QUrl::fromLocalFile(QStringLiteral("/tmp/ssa_progress_%1.xlsx").arg(file)));
            }
            workflowModel.importExternalFiles(selectedFiles);
            QTRY_VERIFY_WITH_TIMEOUT(dialog->property("visible").toBool(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(closeButton->property("enabled").toBool(), 2000);
            QTRY_VERIFY_WITH_TIMEOUT(!workflowModel.running(), 2000);
            QCOMPARE(importPort->externalFileCount(), std::size_t{65});
            QCOMPARE(dialog->property("title").toString(),
                     QStringLiteral("Falha ao importar arquivos - 65/65"));
            QVERIFY(output->property("text").toString().simplified().contains(
                QStringLiteral("Arquivo 64/65")));
            QVERIFY(output->property("text").toString().simplified().contains(
                QStringLiteral("Arquivo 65/65")));
            QVERIFY(output->property("text").toString().simplified().contains(
                QStringLiteral("[OK] | novo.xlsx | 3 SSAs novas")));
            QVERIFY(output->property("text").toString().simplified().contains(
                QStringLiteral("[OK] | atualizado.xlsx | 2 SSAs atualizadas; 1 SSA verificada")));
            QVERIFY(output->property("text").toString().simplified().contains(
                QStringLiteral("[OK] | derivadas.xlsx | derivadas sincronizadas; 2 ligacoes "
                               "aceitas; 1 descartada")));
            QVERIFY(output->property("text").toString().simplified().contains(QStringLiteral(
                "[SEM ALTERACAO] | derivadas_iguais.xlsx | derivadas sem alteracao; 2 "
                "ligacoes; 1 descartada")));
            QVERIFY(output->property("text").toString().simplified().contains(
                QStringLiteral("Resumo: ")));
            QVERIFY(errors->property("text").toString().simplified().contains(
                QStringLiteral("[REJEITADO] | rejeitado.xlsx | colunas obrigatorias ausentes")));
            QVERIFY(errors->property("text").toString().simplified().contains(
                QStringLiteral("[FALHOU] | falhou.xlsx | falha operacional")));
            QVERIFY(errors->property("text").toString().simplified().contains(
                QStringLiteral("arquivo 65 rejeitado")));
            QVERIFY(errors->property("text").toString().simplified().contains(
                QStringLiteral("rejeitado.xlsx | colunas obrigatorias ausentes")));
            QVERIFY(!workflowModel.lastSucceeded());
            QVERIFY(dialog->property("terminal").toBool());
            auto* copyReport =
                window->findChild<QObject*>(QStringLiteral("workflowProgressCopyReport"));
            QVERIFY(copyReport != nullptr);
            QSignalSpy copied(dialog, SIGNAL(copyTextRequested(QString)));
            QVERIFY(QMetaObject::invokeMethod(copyReport, "triggered"));
            QCOMPARE(copied.count(), 1);
            const auto report = copied.at(0).at(0).toString();
            QVERIFY2(
                report.simplified().contains(QStringLiteral("[OK] | novo.xlsx | 3 SSAs novas")) &&
                    report.simplified().contains(
                        QStringLiteral("[FALHOU] | falhou.xlsx | falha operacional")),
                qPrintable(report));
            QTemporaryDir reportDir;
            QVERIFY(reportDir.isValid());
            const auto reportPath = reportDir.filePath(QStringLiteral("relatorio.txt"));
            QVERIFY(workflowModel.saveReport(QUrl::fromLocalFile(reportPath), report));
            QFile saved(reportPath);
            QVERIFY(saved.open(QIODevice::ReadOnly));
            QCOMPARE(QString::fromUtf8(saved.readAll()), report);
            QVERIFY(QMetaObject::invokeMethod(closeButton, "clicked"));
            QTRY_VERIFY_WITH_TIMEOUT(!dialog->property("visible").toBool(), 1000);

            QVariantList partialFiles;
            partialFiles.reserve(66);
            for (int file = 1; file <= 66; ++file) {
                partialFiles.push_back(
                    QUrl::fromLocalFile(QStringLiteral("/tmp/ssa_partial_%1.xlsx").arg(file)));
            }
            workflowModel.importExternalFiles(partialFiles);
            QTRY_VERIFY_WITH_TIMEOUT(dialog->property("visible").toBool(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(closeButton->property("enabled").toBool(), 2000);
            QTRY_VERIFY_WITH_TIMEOUT(!workflowModel.running(), 2000);
            QCOMPARE(dialog->property("title").toString(),
                     QStringLiteral("Importacao parcial concluida - 66/66"));
            QCOMPARE(errorLabel->property("text").toString(), QStringLiteral("Avisos"));
            QVERIFY(errors->property("text").toString().simplified().contains(
                QStringLiteral("rejeitado_10.xlsx | conflito entre linhas duplicadas")));
            QCOMPARE(workflowModel.lastMessage(),
                     QStringLiteral("Importacao parcial concluida: 66 arquivos examinados; "
                                    "2 aplicados; 10 rejeitados; 573 SSAs atualizadas; "
                                    "20 SSAs verificadas; 573 SSAs sem alteracao"));
            QVERIFY(workflowModel.lastSucceeded());
            QVERIFY(workflowModel.lastWarning());
            QVERIFY(QMetaObject::invokeMethod(closeButton, "clicked"));
            QTRY_VERIFY_WITH_TIMEOUT(!dialog->property("visible").toBool(), 1000);

            workflowModel.importExternalFiles(
                {QUrl::fromLocalFile(QStringLiteral("/tmp/ignorado.xlsx"))});
            QTRY_VERIFY_WITH_TIMEOUT(dialog->property("visible").toBool(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(closeButton->property("enabled").toBool(), 2000);
            QTRY_VERIFY_WITH_TIMEOUT(!workflowModel.running(), 2000);
            QCOMPARE(importPort->externalFileCount(), std::size_t{1});
            QCOMPARE(dialog->property("title").toString(),
                     QStringLiteral("Importacao concluida com avisos - 1/1"));
            QCOMPARE(errorLabel->property("text").toString(), QStringLiteral("Avisos"));
            QVERIFY(errors->property("text").toString().simplified().contains(QStringLiteral(
                "ignorado.xlsx | cabecalho SSA nao reconhecido; planilha ignorada")));
            QVERIFY(!errors->property("text").toString().simplified().contains(
                QStringLiteral("importacao com avisos")));
            QCOMPARE(workflowModel.lastMessage(),
                     QStringLiteral("Importacao concluida com avisos: 1 arquivo examinado; "
                                    "0 aplicados; 1 ignorado; nenhuma falha"));
            QVERIFY(workflowModel.lastSucceeded());
            QVERIFY(workflowModel.lastWarning());
            QVERIFY(dialog->property("terminal").toBool());
            QVERIFY(closeButton->property("enabled").toBool());
            QVERIFY(QMetaObject::invokeMethod(closeButton, "clicked"));
            QTRY_VERIFY_WITH_TIMEOUT(!dialog->property("visible").toBool(), 1000);

            workflowModel.rescanIncremental();
            QTRY_VERIFY_WITH_TIMEOUT(dialog->property("visible").toBool(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(closeButton->property("enabled").toBool(), 2000);
            QTRY_VERIFY_WITH_TIMEOUT(!workflowModel.running(), 2000);
            QCOMPARE(importPort->rescanModes().size(), std::size_t{1});
            QCOMPARE(importPort->rescanModes().front(), ssa::ports::RescanMode::Incremental);
            QVERIFY(workflowModel.lastSucceeded());
            QVERIFY(QMetaObject::invokeMethod(closeButton, "clicked"));
            QTRY_VERIFY_WITH_TIMEOUT(!dialog->property("visible").toBool(), 1000);

            workflowModel.rescanFull();
            QTRY_VERIFY_WITH_TIMEOUT(dialog->property("visible").toBool(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(closeButton->property("enabled").toBool(), 2000);
            QTRY_VERIFY_WITH_TIMEOUT(!workflowModel.running(), 2000);
            const auto modes = importPort->rescanModes();
            QCOMPARE(modes.size(), std::size_t{2});
            QCOMPARE(modes[0], ssa::ports::RescanMode::Incremental);
            QCOMPARE(modes[1], ssa::ports::RescanMode::Full);
            QVERIFY(workflowModel.lastSucceeded());
            QVERIFY(dialog->property("terminal").toBool());
        }
    };

} // namespace

QTEST_MAIN(WorkflowProgressDialogQmlTest)

#include "WorkflowProgressDialogQmlTest.moc"
