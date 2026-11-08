#include "presentation/WorkflowCommandRunner.h"
#include "application/SsaWorkflowService.h"
#include "presentation/WorkflowCommandViewModel.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTest>
#include <QThread>
#include <QTimer>

#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <stop_token>

namespace {

    class BlockingImportPort final : public ssa::ports::IImportWorkflowPort {
      public:
        ssa::ports::WorkflowResult
        importExternalFiles(const ssa::ports::ImportExternalFilesRequest& request,
                            const std::stop_token stopToken) override {
            return waitForCancellation(stopToken, request.progress);
        }

        ssa::ports::WorkflowResult rescan(const ssa::ports::RescanRequest& request,
                                          const std::stop_token stopToken) override {
            return waitForCancellation(stopToken, request.progress);
        }

        [[nodiscard]] bool waitUntilStarted(const std::chrono::milliseconds timeout) {
            std::unique_lock lock(mutex_);
            return changed_.wait_for(lock, timeout, [this] { return started_; });
        }

        [[nodiscard]] bool canceled() const {
            const std::scoped_lock lock(mutex_);
            return canceled_;
        }

        [[nodiscard]] bool finished() const {
            const std::scoped_lock lock(mutex_);
            return finished_;
        }

        [[nodiscard]] bool stopObserved() const {
            const std::scoped_lock lock(mutex_);
            return stopObserved_;
        }

        [[nodiscard]] bool stopWaitTimedOut() const {
            const std::scoped_lock lock(mutex_);
            return stopWaitTimedOut_;
        }

        [[nodiscard]] bool terminalTimedOut() const {
            const std::scoped_lock lock(mutex_);
            return terminalTimedOut_;
        }

        void releaseTerminal() {
            {
                const std::scoped_lock lock(mutex_);
                releaseTerminal_ = true;
            }
            changed_.notify_all();
        }

        [[nodiscard]] int calls() const {
            const std::scoped_lock lock(mutex_);
            return calls_;
        }

      private:
        ssa::ports::WorkflowResult
        waitForCancellation(const std::stop_token stopToken,
                            const ssa::ports::WorkflowProgressCallback& progress) {
            std::unique_lock lock(mutex_);
            ++calls_;
            started_ = true;
            changed_.notify_all();
            changed_.wait_for(lock, stopToken, std::chrono::seconds{2}, [] { return false; });
            stopObserved_ = stopToken.stop_requested();
            stopWaitTimedOut_ = !stopObserved_;
            canceled_ = stopObserved_;
            if (progress) {
                progress({ssa::ports::WorkflowProgressStage::ProcessingFile,
                          ssa::ports::WorkflowProgressLevel::Information,
                          1,
                          1,
                          50,
                          "shutdown.xlsx",
                          "late progress",
                          {}});
            }
            changed_.notify_all();
            const bool released = changed_.wait_for(lock, std::chrono::seconds{2},
                                                    [this] { return releaseTerminal_; });
            terminalTimedOut_ = !released;
            finished_ = true;
            lock.unlock();
            return {ssa::ports::WorkflowStatus::Canceled, "workflow canceled"};
        }

        mutable std::mutex mutex_;
        std::condition_variable_any changed_;
        bool started_ = false;
        bool canceled_ = false;
        bool finished_ = false;
        bool stopObserved_ = false;
        bool stopWaitTimedOut_ = false;
        bool terminalTimedOut_ = false;
        bool releaseTerminal_ = false;
        int calls_ = 0;
    };

    class BlockingSamPort final : public ssa::ports::ISamRefreshPort {
      public:
        ssa::ports::SamFetchResult fetch(const ssa::ports::SamRefreshRequest& request,
                                         const std::stop_token stopToken) override {
            std::unique_lock lock(mutex_);
            request_ = request;
            ++calls_;
            started_ = true;
            changed_.notify_all();
            changed_.wait(lock, stopToken, [] { return false; });
            canceled_ = true;
            return {ssa::ports::WorkflowStatus::Canceled, "SAM refresh canceled", {}};
        }

        bool discardArtifacts() override {
            return true;
        }

        [[nodiscard]] bool waitUntilStarted(const std::chrono::milliseconds timeout) {
            std::unique_lock lock(mutex_);
            return changed_.wait_for(lock, timeout, [this] { return started_; });
        }

        [[nodiscard]] bool canceled() const {
            const std::scoped_lock lock(mutex_);
            return canceled_;
        }

        [[nodiscard]] int calls() const {
            const std::scoped_lock lock(mutex_);
            return calls_;
        }

        [[nodiscard]] std::optional<ssa::ports::SamRefreshRequest> request() const {
            const std::scoped_lock lock(mutex_);
            return request_;
        }

      private:
        mutable std::mutex mutex_;
        std::condition_variable_any changed_;
        bool started_ = false;
        bool canceled_ = false;
        int calls_ = 0;
        std::optional<ssa::ports::SamRefreshRequest> request_;
    };

    class ImmediateImportPort final : public ssa::ports::IImportWorkflowPort {
      public:
        ssa::ports::WorkflowResult
        importExternalFiles(const ssa::ports::ImportExternalFilesRequest& request,
                            const std::stop_token stopToken) override {
            {
                const std::scoped_lock lock(mutex_);
                lastImportRequest_ = request;
                lastImportRequest_->progress = {};
                importProgressAttached_ = static_cast<bool>(request.progress);
            }
            reportProgress(request.progress, "import.xlsx");
            return finish(stopToken);
        }

        ssa::ports::WorkflowResult rescan(const ssa::ports::RescanRequest& request,
                                          const std::stop_token stopToken) override {
            {
                const std::scoped_lock lock(mutex_);
                lastRescanRequest_ = request;
                lastRescanRequest_->progress = {};
                rescanProgressAttached_ = static_cast<bool>(request.progress);
            }
            reportProgress(request.progress, "rescan.xlsx");
            return finish(stopToken);
        }

        [[nodiscard]] int calls() const {
            return calls_.load(std::memory_order_acquire);
        }

        [[nodiscard]] bool stopObserved() const {
            return stopObserved_.load(std::memory_order_acquire);
        }

        [[nodiscard]] std::optional<ssa::ports::ImportExternalFilesRequest>
        lastImportRequest() const {
            const std::scoped_lock lock(mutex_);
            return lastImportRequest_;
        }

        [[nodiscard]] std::optional<ssa::ports::RescanRequest> lastRescanRequest() const {
            const std::scoped_lock lock(mutex_);
            return lastRescanRequest_;
        }

        [[nodiscard]] bool importProgressAttached() const {
            const std::scoped_lock lock(mutex_);
            return importProgressAttached_;
        }

        [[nodiscard]] bool rescanProgressAttached() const {
            const std::scoped_lock lock(mutex_);
            return rescanProgressAttached_;
        }

      private:
        static void reportProgress(const ssa::ports::WorkflowProgressCallback& progress,
                                   const std::string& fileName) {
            if (!progress) {
                return;
            }
            progress({ssa::ports::WorkflowProgressStage::ProcessingFile,
                      ssa::ports::WorkflowProgressLevel::Information, 1, 1, 50, fileName,
                      "processing", "information detail"});
            progress({ssa::ports::WorkflowProgressStage::Consolidating,
                      ssa::ports::WorkflowProgressLevel::Warning, 1, 1, 90, fileName,
                      "Setor novo fora do cadastro SAM: IEE5"});
            progress({ssa::ports::WorkflowProgressStage::Completed,
                      ssa::ports::WorkflowProgressLevel::Warning, 1, 1, 100, fileName, "succeeded",
                      "terminal diagnostic"});
        }

        ssa::ports::WorkflowResult finish(const std::stop_token stopToken) {
            calls_.fetch_add(1, std::memory_order_acq_rel);
            stopObserved_.store(stopToken.stop_requested(), std::memory_order_release);
            return {stopToken.stop_requested() ? ssa::ports::WorkflowStatus::Canceled
                                               : ssa::ports::WorkflowStatus::Succeeded,
                    stopToken.stop_requested() ? "canceled" : "succeeded",
                    !stopToken.stop_requested(),
                    stopToken.stop_requested() ? std::string{} : "terminal diagnostic"};
        }

        std::atomic_int calls_{0};
        std::atomic_bool stopObserved_{false};
        mutable std::mutex mutex_;
        std::optional<ssa::ports::ImportExternalFilesRequest> lastImportRequest_;
        std::optional<ssa::ports::RescanRequest> lastRescanRequest_;
        bool importProgressAttached_ = false;
        bool rescanProgressAttached_ = false;
    };

    class ProgressDerivadasPort final : public ssa::ports::IDerivadasPort {
      public:
        [[nodiscard]] bool legacySpreadsheetConverterAvailable() const override {
            return true;
        }

        ssa::ports::WorkflowResult
        importDerivations(const ssa::ports::ImportDerivationsRequest& request,
                          std::stop_token = {}) override {
            progressAttached_ = static_cast<bool>(request.progress);
            if (request.progress) {
                request.progress({ssa::ports::WorkflowProgressStage::ProcessingFile,
                                  ssa::ports::WorkflowProgressLevel::Information, 1, 1, 50,
                                  "derivadas.xlsx", "Processando derivadas",
                                  "1 relacao identificada"});
            }
            return {ssa::ports::WorkflowStatus::Succeeded, "derivadas import completed"};
        }

        ssa::ports::WorkflowResult cleanOrphanDerivations(std::stop_token = {}) override {
            return {ssa::ports::WorkflowStatus::Succeeded, "orphan cleanup completed"};
        }

        [[nodiscard]] bool progressAttached() const noexcept {
            return progressAttached_;
        }

      private:
        bool progressAttached_ = false;
    };

    class SummaryImportPort final : public ssa::ports::IImportWorkflowPort {
      public:
        ssa::ports::WorkflowResult
        importExternalFiles(const ssa::ports::ImportExternalFilesRequest& request,
                            std::stop_token = {}) override {
            ssa::ports::ImportSummary summary;
            summary.discovered = request.files.size();
            summary.accepted = request.files.size();
            summary.inserts = 3;
            for (const auto& file : request.files) {
                ssa::ports::ImportFileResult applied;
                applied.source = file.filename().string();
                applied.status = ssa::ports::ImportFileStatus::Applied;
                applied.inserts = 3;
                applied.sourceModified = "2026-08-06 09:06:12";
                applied.sizeBytes = 2048;
                applied.duration = std::chrono::milliseconds{1500};
                summary.files.push_back(std::move(applied));
            }
            return {ssa::ports::WorkflowStatus::Succeeded,
                    "regular import completed",
                    false,
                    {},
                    std::move(summary)};
        }

        ssa::ports::WorkflowResult rescan(const ssa::ports::RescanRequest&,
                                          std::stop_token = {}) override {
            return {ssa::ports::WorkflowStatus::Succeeded, "rescan completed"};
        }
    };

    class ReportImportPort final : public ssa::ports::IImportWorkflowPort {
      public:
        ssa::ports::ImportSummary summary;

        ssa::ports::WorkflowResult
        importExternalFiles(const ssa::ports::ImportExternalFilesRequest& request,
                            std::stop_token = {}) override {
            request.progress({ssa::ports::WorkflowProgressStage::ProcessingFile,
                              ssa::ports::WorkflowProgressLevel::Warning, 1, 8, 10, "sheet_2.xlsx",
                              "Planilha ignorada", "cabecalho desconhecido"});
            return {
                ssa::ports::WorkflowStatus::Succeeded, "import completed", true,
                "file=sheet_4.xlsx rejected=operation_failed detail=cannot read xlsx zip package",
                summary};
        }

        ssa::ports::WorkflowResult rescan(const ssa::ports::RescanRequest&,
                                          std::stop_token = {}) override {
            return {ssa::ports::WorkflowStatus::Succeeded, "rescan completed"};
        }
    };

    class FailingDerivadasPort final : public ssa::ports::IDerivadasPort {
      public:
        [[nodiscard]] bool legacySpreadsheetConverterAvailable() const override {
            return false;
        }

        ssa::ports::WorkflowResult importDerivations(const ssa::ports::ImportDerivationsRequest&,
                                                     std::stop_token = {}) override {
            return {ssa::ports::WorkflowStatus::Failed, "derivadas import failed", false,
                    "sqlite step failed: disk I/O error"};
        }

        ssa::ports::WorkflowResult cleanOrphanDerivations(std::stop_token = {}) override {
            return {ssa::ports::WorkflowStatus::Succeeded, "orphan cleanup completed"};
        }
    };

    class ThrowingConverterPort final : public ssa::ports::IDerivadasPort {
      public:
        bool legacySpreadsheetConverterAvailable() const override {
            throw std::runtime_error("converter probe failed");
        }
        ssa::ports::WorkflowResult importDerivations(const ssa::ports::ImportDerivationsRequest&,
                                                     std::stop_token = {}) override {
            return {ssa::ports::WorkflowStatus::Succeeded, "ok"};
        }
        ssa::ports::WorkflowResult cleanOrphanDerivations(std::stop_token = {}) override {
            return {ssa::ports::WorkflowStatus::Succeeded, "ok"};
        }
    };

    class ThrowOnceImportPort final : public ssa::ports::IImportWorkflowPort {
      public:
        ssa::ports::WorkflowResult
        importExternalFiles(const ssa::ports::ImportExternalFilesRequest&,
                            std::stop_token = {}) override {
            throw 7;
        }
        ssa::ports::WorkflowResult rescan(const ssa::ports::RescanRequest&,
                                          std::stop_token = {}) override {
            return {ssa::ports::WorkflowStatus::Succeeded, "retry completed"};
        }
    };

    class WorkflowCommandRunnerTest final : public QObject {
        Q_OBJECT

      private slots:
        void unknown_worker_exception_is_visible_and_workflow_can_retry() {
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(
                std::make_shared<ThrowOnceImportPort>());
            ssa::presentation::WorkflowCommandViewModel model(workflows);
            QSignalSpy finished(
                &model, &ssa::presentation::WorkflowCommandViewModel::progressSessionFinished);
            QSignalSpy errors(&model,
                              &ssa::presentation::WorkflowCommandViewModel::progressErrorLine);
            QTest::ignoreMessage(QtWarningMsg, "Workflow failed: unknown exception");
            model.importExternalFiles({QUrl::fromLocalFile("/tmp/import.xlsx")});
            QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 1000);
            QTRY_VERIFY_WITH_TIMEOUT(!model.running(), 1000);
            QVERIFY(!model.lastSucceeded());
            QVERIFY(!model.lastMessage().isEmpty());
            QCOMPARE(errors.count(), 1);
            model.rescanIncremental();
            QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 2, 1000);
            QTRY_VERIFY_WITH_TIMEOUT(!model.running(), 1000);
            QVERIFY(model.lastSucceeded());
        }

        void converter_probe_exception_is_visible_and_model_survives() {
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(
                nullptr, nullptr, nullptr, std::make_shared<ThrowingConverterPort>());
            ssa::presentation::WorkflowCommandViewModel model(workflows);
            QSignalSpy changed(&model,
                               &ssa::presentation::WorkflowCommandViewModel::lastResultChanged);
            QTest::ignoreMessage(QtWarningMsg,
                                 "WorkflowCommandViewModel::legacyDerivadasConverterAvailable: "
                                 "converter probe failed");
            QVERIFY(!model.legacyDerivadasConverterAvailable());
            QCOMPARE(changed.count(), 1);
            QVERIFY(!model.lastSucceeded());
            QVERIFY(model.lastMessage().contains(QStringLiteral("converter probe failed")));
            model.setImportRowsPerChunk(321);
            QCOMPARE(model.importRowsPerChunk(), 321);
        }

        void file_report_model_keeps_counters_separate_from_export_metadata() {
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(
                std::make_shared<SummaryImportPort>());
            ssa::presentation::WorkflowCommandViewModel model(workflows);
            QSignalSpy output(&model,
                              &ssa::presentation::WorkflowCommandViewModel::progressOutputLine);
            QSignalSpy finished(
                &model, &ssa::presentation::WorkflowCommandViewModel::progressSessionFinished);
            model.importExternalFiles({QUrl::fromLocalFile("/tmp/short.xlsx"),
                                       QUrl::fromLocalFile("/tmp/much_longer_file_name.xlsx")});
            const auto suggested = model.suggestedReportUrl();
            QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 1000);
            QCOMPARE(output.count(), 0);
            QCOMPARE(model.fileReportRows().size(), 2);
            const auto row = model.fileReportRows().front().toMap();
            QCOMPARE(row.value("status").toString(), QStringLiteral("OK"));
            QCOMPARE(row.value("fileName").toString(), QStringLiteral("short.xlsx"));
            QCOMPARE(row.value("inserted").toString(), QStringLiteral("3"));
            QCOMPARE(row.value("updated").toString(), QStringLiteral("0"));
            QCOMPARE(row.value("verified").toString(), QStringLiteral("0"));
            QCOMPARE(row.value("unchanged").toString(), QStringLiteral("0"));
            QCOMPARE(row.value("elapsed").toString(), QStringLiteral("1,5 s"));
            const auto report = model.fileReportText();
            QVERIFY(report.contains(QStringLiteral("Tamanho\tModificado")));
            QVERIFY(report.contains(QStringLiteral("2 KB\t2026-08-06 09:06:12")));
            QVERIFY(!report.contains(QLatin1Char('|')));
            QVERIFY(model.reportIssues().empty());
            QCOMPARE(model.suggestedReportUrl(), suggested);
            QVERIFY(QRegularExpression(QStringLiteral("^relatorio-importacao-[0-9]{4}-[0-9]{2}-[0-"
                                                      "9]{2}_[0-9]{2}-[0-9]{2}-[0-9]{2}\\.txt$"))
                        .match(QFileInfo(suggested.toLocalFile()).fileName())
                        .hasMatch());
            QCOMPARE(QFileInfo(suggested.toLocalFile()).absolutePath(),
                     QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));
            QVERIFY(!model.running());
        }
        void report_status_counters_derivadas_errors_and_half_up_size_rounding() {
            auto importPort = std::make_shared<ReportImportPort>();
            const std::array statuses{
                ssa::ports::ImportFileStatus::Applied, ssa::ports::ImportFileStatus::NoChanges,
                ssa::ports::ImportFileStatus::Ignored, ssa::ports::ImportFileStatus::Rejected,
                ssa::ports::ImportFileStatus::Failed,  ssa::ports::ImportFileStatus::NoValidRows,
                ssa::ports::ImportFileStatus::Canceled};
            for (std::size_t index = 0; index < statuses.size(); ++index) {
                ssa::ports::ImportFileResult file;
                file.source = "sheet_" + std::to_string(index) + ".xlsx";
                file.status = statuses[index];
                file.inserts = 1000;
                file.updates = 2000;
                file.verified = 3000;
                file.unchangedRows = 4000;
                file.sizeBytes = index == 0   ? 676168
                                 : index == 1 ? 1237319
                                 : index == 2 ? 1572864
                                              : 1610612736;
                file.sourceModified = "2026-11-02 14:00:00";
                if (index == 2) {
                    file.reason = "header_not_recognized";
                } else if (index == 3) {
                    file.reason = "required_columns_missing";
                } else if (index == 4) {
                    file.reason = "operation_failed";
                    file.detail = "cannot read xlsx zip package";
                }
                importPort->summary.files.push_back(std::move(file));
            }
            ssa::ports::ImportFileResult derivadas;
            derivadas.source = "derivadas.xlsx";
            derivadas.status = ssa::ports::ImportFileStatus::Applied;
            derivadas.derivadas = ssa::ports::ImportDerivadasResult{123, 2};
            importPort->summary.files.push_back(derivadas);
            importPort->summary.discovered = 8;
            importPort->summary.inserts = 1000;
            importPort->summary.validRows = 10;
            importPort->summary.invalidRows = 2;
            importPort->summary.skippedRows = 3;
            importPort->summary.databaseSsasBefore = 101283;
            importPort->summary.databaseSsasAfter = 101439;
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(importPort);
            ssa::presentation::WorkflowCommandViewModel model(workflows);
            QSignalSpy finished(
                &model, &ssa::presentation::WorkflowCommandViewModel::progressSessionFinished);
            model.importExternalFiles({QUrl::fromLocalFile("/tmp/import.xlsx")});
            QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 1000);
            const auto rows = model.fileReportRows();
            QCOMPARE(rows.size(), 8);
            for (qsizetype index = 0; index < 7; ++index) {
                const auto row = rows[index].toMap();
                QCOMPARE(row.value("status").toString(),
                         index < 2 ? QStringLiteral("OK") : QStringLiteral("Erro"));
                QCOMPARE(row.value("inserted").toString(), QStringLiteral("1.000"));
                QCOMPARE(row.value("updated").toString(), QStringLiteral("2.000"));
                QCOMPARE(row.value("verified").toString(), QStringLiteral("3.000"));
                QCOMPARE(row.value("unchanged").toString(), QStringLiteral("4.000"));
            }
            const auto row = rows.back().toMap();
            QCOMPARE(row.value("status").toString(), QStringLiteral("OK"));
            for (const auto* key : {"inserted", "updated", "verified", "unchanged"}) {
                QCOMPARE(row.value(QLatin1String(key)).toString(), QStringLiteral("-"));
            }
            QVERIFY(row.value("detail").toString().contains(
                QStringLiteral("123 ligacoes aceitas; 2 ligacoes descartadas")));
            const auto issues = model.reportIssues().join(QLatin1Char('\n'));
            QCOMPARE(model.reportIssues().size(), 6);
            QVERIFY(issues.contains(QStringLiteral("sheet_2.xlsx: cabecalho SSA nao reconhecido")));
            QVERIFY(issues.contains(QStringLiteral("sheet_3.xlsx: colunas obrigatorias ausentes")));
            QVERIFY(issues.contains(QStringLiteral("sheet_5.xlsx: nenhuma linha valida")));
            // The cause sits on the failed file's line; the raw diagnostic stays out of the screen.
            QVERIFY2(issues.contains(QStringLiteral(
                         "sheet_4.xlsx: falha operacional: cannot read xlsx zip package")),
                     qPrintable(issues));
            QVERIFY2(!issues.contains(QStringLiteral("file=")), qPrintable(issues));
            const auto report = model.fileReportText();
            for (const auto* size : {"660 KB", "1 MB", "2 MB", "2 GB"}) {
                QVERIFY2(report.contains(QLatin1String(size)), size);
            }
            QVERIFY(!report.contains(QStringLiteral("KiB")));
            QVERIFY(!report.contains(QStringLiteral("MiB")));
            QVERIFY(report.contains(QStringLiteral("2026-11-02 14:00:00")));
            QVERIFY(
                report.contains(QStringLiteral("123 ligacoes aceitas; 2 ligacoes descartadas")));
            const auto summaryRows = model.importSummaryRows();
            const auto readRows =
                std::find_if(summaryRows.cbegin(), summaryRows.cend(), [](const QVariant& item) {
                    return item.toMap().value("label").toString() == QStringLiteral("Linhas lidas");
                });
            QVERIFY(readRows != summaryRows.cend());
            QCOMPARE(readRows->toMap().value("value").toString(), QStringLiteral("15"));
            // Core counters always show, zero included; detail counters only when non-zero.
            QCOMPARE(summaryRows.at(4).toMap().value("label").toString(),
                     QStringLiteral("Falharam"));
            QCOMPARE(summaryRows.at(4).toMap().value("value").toString(), QStringLiteral("0"));
            // Key facts close the list, in the order the owner asked for; details come first.
            const QStringList keyLabels{
                QStringLiteral("Total de SSAs"),        QStringLiteral("SSAs atualizadas"),
                QStringLiteral("SSAs novas"),           QStringLiteral("SSAs no banco antes"),
                QStringLiteral("SSAs no banco depois"), QStringLiteral("Tempo total")};
            const QStringList keyValues{QStringLiteral("10"), QStringLiteral("0"),
                                        QStringLiteral("1.000"), QStringLiteral("101.283"),
                                        QStringLiteral("101.439")};
            const auto firstKey = summaryRows.size() - keyLabels.size();
            for (qsizetype index = 0; index < summaryRows.size(); ++index) {
                const auto summaryRow = summaryRows.at(index).toMap();
                QCOMPARE(summaryRow.value("key").toBool(), index >= firstKey);
                if (index >= firstKey) {
                    QCOMPARE(summaryRow.value("label").toString(), keyLabels.at(index - firstKey));
                    if (index - firstKey < keyValues.size()) {
                        QCOMPARE(summaryRow.value("value").toString(),
                                 keyValues.at(index - firstKey));
                    }
                } else if (index >= 9) {
                    QVERIFY2(summaryRow.value("value").toString() != QStringLiteral("0"),
                             qPrintable(summaryRow.value("label").toString()));
                }
            }
        }

        // A database count the port could not read leaves no row, never a made-up number.
        void view_model_omits_database_counts_it_does_not_have() {
            auto importPort = std::make_shared<ReportImportPort>();
            importPort->summary.discovered = 1;
            importPort->summary.databaseSsasAfter = 7;
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(importPort);
            ssa::presentation::WorkflowCommandViewModel model(workflows);
            QSignalSpy finished(
                &model, &ssa::presentation::WorkflowCommandViewModel::progressSessionFinished);
            model.importExternalFiles({QUrl::fromLocalFile("/tmp/import.xlsx")});
            QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 1000);
            QStringList labels;
            for (const auto& row : model.importSummaryRows()) {
                labels.push_back(row.toMap().value("label").toString());
            }
            QVERIFY(!labels.contains(QStringLiteral("SSAs no banco antes")));
            QCOMPARE(labels.mid(labels.size() - 2),
                     (QStringList{QStringLiteral("SSAs no banco depois"),
                                  QStringLiteral("Tempo total")}));
        }

        void view_model_sends_mixed_import_to_one_regular_round() {
            // The derivadas sheets of a mixed selection are synced by the regular round, as the
            // Python import; the derivadas port (failing here) is never called.
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(
                std::make_shared<SummaryImportPort>(), nullptr, nullptr,
                std::make_shared<FailingDerivadasPort>());
            ssa::presentation::WorkflowCommandViewModel model(workflows);
            QSignalSpy finished(
                &model, &ssa::presentation::WorkflowCommandViewModel::progressSessionFinished);
            QSignalSpy errors(&model,
                              &ssa::presentation::WorkflowCommandViewModel::progressErrorLine);

            model.importExternalFiles(
                {QUrl::fromLocalFile("/tmp/Consulta SSA - 24-07-2026_0829AM.xlsx"),
                 QUrl::fromLocalFile("/tmp/SSAs Derivadas e Relacionadas_24-07-2026_0829AM.xlsx")});
            QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 1000);
            QTRY_VERIFY_WITH_TIMEOUT(!model.running(), 1000);

            QVERIFY(model.lastSucceeded());
            QVERIFY2(!model.lastWarning(), qPrintable(model.lastMessage()));
            QCOMPARE(errors.count(), 0);
        }

        void destructor_requests_stop_without_callback() {
            auto importPort = std::make_shared<BlockingImportPort>();
            const auto releaseTerminal = qScopeGuard([&] { importPort->releaseTerminal(); });
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(importPort);
            int callbacks = 0;
            int progressCallbacks = 0;
            QElapsedTimer destructionTimer;

            {
                ssa::presentation::WorkflowCommandRunner runner(workflows);
                connect(&runner, &ssa::presentation::WorkflowCommandRunner::finished, this,
                        [&callbacks] { ++callbacks; });
                connect(&runner, &ssa::presentation::WorkflowCommandRunner::progressReported, this,
                        [&progressCallbacks] { ++progressCallbacks; });
                runner.rescan(ssa::ports::RescanMode::Incremental);
                QVERIFY(importPort->waitUntilStarted(std::chrono::seconds{1}));
                destructionTimer.start();
            }

            QVERIFY(destructionTimer.elapsed() < 50);
            QTRY_VERIFY_WITH_TIMEOUT(importPort->stopObserved(), 1000);
            QVERIFY(importPort->canceled());
            QVERIFY(!importPort->finished());
            importPort->releaseTerminal();
            QTRY_VERIFY_WITH_TIMEOUT(importPort->finished(), 1000);
            QVERIFY(!importPort->stopWaitTimedOut());
            QVERIFY(!importPort->terminalTimedOut());
            QCoreApplication::processEvents();
            QCOMPARE(callbacks, 0);
            QCOMPARE(progressCallbacks, 0);
        }

        void shutdown_rejects_new_work() {
            auto importPort = std::make_shared<BlockingImportPort>();
            const auto releaseTerminal = qScopeGuard([&] { importPort->releaseTerminal(); });
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(importPort);
            ssa::presentation::WorkflowCommandRunner runner(workflows);
            int progressCount = 0;
            connect(&runner, &ssa::presentation::WorkflowCommandRunner::progressReported, this,
                    [&progressCount] { ++progressCount; });

            runner.rescan(ssa::ports::RescanMode::Incremental);
            QVERIFY(importPort->waitUntilStarted(std::chrono::seconds{1}));
            runner.shutdown();
            runner.rescan(ssa::ports::RescanMode::Incremental);

            QCOMPARE(importPort->calls(), 1);
            QCOMPARE(runner.state(), ssa::presentation::WorkflowCommandRunner::State::Canceling);
            QVERIFY(runner.running());
            QTRY_VERIFY_WITH_TIMEOUT(importPort->stopObserved(), 1000);
            QVERIFY(importPort->canceled());
            QCoreApplication::processEvents();
            QCOMPARE(progressCount, 0);
            QVERIFY(!importPort->finished());
            importPort->releaseTerminal();
            QTRY_VERIFY_WITH_TIMEOUT(importPort->finished(), 1000);
            QVERIFY(!importPort->stopWaitTimedOut());
            QVERIFY(!importPort->terminalTimedOut());
            QTRY_VERIFY_WITH_TIMEOUT(!runner.running(), 1000);
            QCOMPARE(progressCount, 0);
        }

        void progress_is_main_thread_only_and_other_operations_remain_terminal() {
            auto importPort = std::make_shared<ImmediateImportPort>();
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(importPort);
            ssa::presentation::WorkflowCommandRunner runner(workflows);
            int progressCount = 0;
            int finishedCount = 0;
            QThread* progressThread = nullptr;
            bool allProgressOnRunnerThread = true;
            std::vector<ssa::ports::WorkflowStatus> statuses;
            std::vector<ssa::ports::WorkflowProgressStage> progressStages;
            std::vector<QString> eventLog;
            const std::vector expectedStages{ssa::ports::WorkflowProgressStage::ProcessingFile,
                                             ssa::ports::WorkflowProgressStage::Consolidating,
                                             ssa::ports::WorkflowProgressStage::Completed};
            const std::vector expectedEvents{QStringLiteral("progress"), QStringLiteral("progress"),
                                             QStringLiteral("progress"),
                                             QStringLiteral("finished")};
            connect(&runner, &ssa::presentation::WorkflowCommandRunner::progressReported, this,
                    [&](const ssa::ports::WorkflowProgress& progress) {
                        ++progressCount;
                        progressThread = QThread::currentThread();
                        allProgressOnRunnerThread =
                            allProgressOnRunnerThread && progressThread == runner.thread();
                        progressStages.push_back(progress.stage);
                        eventLog.push_back(QStringLiteral("progress"));
                    });
            connect(&runner, &ssa::presentation::WorkflowCommandRunner::finished, this,
                    [&](const ssa::ports::WorkflowResult& result) {
                        ++finishedCount;
                        statuses.push_back(result.status);
                        eventLog.push_back(QStringLiteral("finished"));
                    });

            runner.importExternalFiles({QStringLiteral("/tmp/import.xlsx")});
            QTRY_COMPARE_WITH_TIMEOUT(finishedCount, 1, 1000);
            QCOMPARE(progressCount, 3);
            QVERIFY(importPort->importProgressAttached());
            QCOMPARE(progressThread, runner.thread());
            QVERIFY(allProgressOnRunnerThread);
            QCOMPARE(progressStages, expectedStages);
            QCOMPARE(eventLog, expectedEvents);

            progressStages.clear();
            eventLog.clear();
            runner.rescan(ssa::ports::RescanMode::Incremental);
            QTRY_COMPARE_WITH_TIMEOUT(finishedCount, 2, 1000);
            QCOMPARE(progressCount, 6);
            QVERIFY(importPort->rescanProgressAttached());
            QCOMPARE(progressStages, expectedStages);
            QCOMPARE(eventLog, expectedEvents);

            runner.importDerivations({QStringLiteral("/tmp/derivadas.xlsx")});
            QTRY_COMPARE_WITH_TIMEOUT(finishedCount, 3, 1000);
            runner.refreshSam({});
            QTRY_COMPARE_WITH_TIMEOUT(finishedCount, 4, 1000);
            runner.cleanOrphanDerivations();
            QTRY_COMPARE_WITH_TIMEOUT(finishedCount, 5, 1000);
            runner.compactDatabase();
            QTRY_COMPARE_WITH_TIMEOUT(finishedCount, 6, 1000);

            QCOMPARE(progressCount, 6);
            QCOMPARE(statuses[0], ssa::ports::WorkflowStatus::Succeeded);
            QCOMPARE(statuses[1], ssa::ports::WorkflowStatus::Succeeded);
            for (std::size_t index = 2; index < statuses.size(); ++index) {
                QCOMPARE(statuses[index], ssa::ports::WorkflowStatus::NotImplemented);
            }
        }

        void derivadas_import_forwards_progress_to_the_main_thread() {
            auto derivadasPort = std::make_shared<ProgressDerivadasPort>();
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(
                nullptr, nullptr, nullptr, derivadasPort);
            ssa::presentation::WorkflowCommandRunner runner(workflows);
            int progressCount = 0;
            QThread* progressThread = nullptr;
            connect(&runner, &ssa::presentation::WorkflowCommandRunner::progressReported, this,
                    [&](const ssa::ports::WorkflowProgress&) {
                        ++progressCount;
                        progressThread = QThread::currentThread();
                    });

            runner.importDerivations({QStringLiteral("/tmp/derivadas.xlsx")});

            QTRY_COMPARE_WITH_TIMEOUT(progressCount, 1, 1000);
            QVERIFY(derivadasPort->progressAttached());
            QCOMPARE(progressThread, runner.thread());
        }

        void view_model_publishes_one_progress_terminal_for_import_and_rescan() {
            auto importPort = std::make_shared<ImmediateImportPort>();
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(importPort);
            ssa::presentation::WorkflowCommandViewModel model(workflows);
            QSignalSpy started(
                &model, &ssa::presentation::WorkflowCommandViewModel::progressSessionStarted);
            QSignalSpy finished(
                &model, &ssa::presentation::WorkflowCommandViewModel::progressSessionFinished);
            QSignalSpy changed(&model,
                               &ssa::presentation::WorkflowCommandViewModel::progressChanged);
            QSignalSpy output(&model,
                              &ssa::presentation::WorkflowCommandViewModel::progressOutputLine);
            QSignalSpy errors(&model,
                              &ssa::presentation::WorkflowCommandViewModel::progressErrorLine);

            model.importExternalFiles({QUrl::fromLocalFile("/tmp/import.xlsx")});
            QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 1000);
            QCOMPARE(started.count(), 1);
            QCOMPARE(changed.count(), 3);
            QCOMPARE(output.count(), 1);
            QCOMPARE(errors.count(), 2);
            QCOMPARE(model.reportIssues().front(),
                     QStringLiteral("import.xlsx: Setor novo fora do cadastro SAM: IEE5"));
            QCOMPARE(finished.at(0).at(0).toBool(), true);
            QCOMPARE(finished.at(0).at(1).toBool(), false);
            QTRY_VERIFY_WITH_TIMEOUT(!model.running(), 1000);

            model.rescanFull();
            QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 2, 1000);
            QCOMPARE(started.count(), 2);
            QCOMPARE(changed.count(), 6);
            QCOMPARE(output.count(), 2);
            QCOMPARE(errors.count(), 4);
            QCOMPARE(finished.at(1).at(0).toBool(), true);
            QCOMPARE(finished.at(1).at(1).toBool(), false);
            QTRY_VERIFY_WITH_TIMEOUT(!model.running(), 1000);
        }

        void view_model_uses_one_fallback_terminal_for_config_failure() {
            ssa::presentation::WorkflowCommandViewModel model(nullptr);
            QSignalSpy started(
                &model, &ssa::presentation::WorkflowCommandViewModel::progressSessionStarted);
            QSignalSpy finished(
                &model, &ssa::presentation::WorkflowCommandViewModel::progressSessionFinished);
            QSignalSpy changed(&model,
                               &ssa::presentation::WorkflowCommandViewModel::progressChanged);
            QSignalSpy errors(&model,
                              &ssa::presentation::WorkflowCommandViewModel::progressErrorLine);

            model.importExternalFiles({QUrl::fromLocalFile("/tmp/import.xlsx")});

            QCOMPARE(started.count(), 1);
            QCOMPARE(changed.count(), 1);
            QCOMPARE(errors.count(), 1);
            QCOMPARE(finished.count(), 1);
            QCOMPARE(finished.at(0).at(0).toBool(), false);
            QCOMPARE(finished.at(0).at(1).toBool(), false);
        }

        void view_model_publishes_one_canceled_terminal() {
            auto importPort = std::make_shared<BlockingImportPort>();
            const auto releaseTerminal = qScopeGuard([&] { importPort->releaseTerminal(); });
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(importPort);
            ssa::presentation::WorkflowCommandViewModel model(workflows);
            QSignalSpy finished(
                &model, &ssa::presentation::WorkflowCommandViewModel::progressSessionFinished);
            QSignalSpy output(&model,
                              &ssa::presentation::WorkflowCommandViewModel::progressOutputLine);
            QSignalSpy errors(&model,
                              &ssa::presentation::WorkflowCommandViewModel::progressErrorLine);

            model.rescanIncremental();
            QVERIFY(importPort->waitUntilStarted(std::chrono::seconds{1}));
            model.cancel();
            QTRY_VERIFY_WITH_TIMEOUT(importPort->stopObserved(), 1000);
            importPort->releaseTerminal();
            QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 1000);

            QCOMPARE(output.count(), 1);
            QCOMPARE(errors.count(), 1);
            QCOMPARE(finished.at(0).at(0).toBool(), false);
            QCOMPARE(finished.at(0).at(1).toBool(), true);
        }

        void sam_refresh_is_single_flight_and_canceled_on_shutdown() {
            auto samPort = std::make_shared<BlockingSamPort>();
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(
                nullptr, nullptr, nullptr, nullptr, samPort);
            ssa::presentation::WorkflowCommandRunner runner(workflows);
            ssa::ports::SamRefreshRequest request;
            request.enabled = true;

            runner.refreshSam(request);
            QVERIFY(samPort->waitUntilStarted(std::chrono::seconds{1}));
            runner.refreshSam(request);
            runner.shutdown();

            QCOMPARE(samPort->calls(), 1);
            QTRY_VERIFY_WITH_TIMEOUT(samPort->canceled(), 1000);
            QTRY_VERIFY_WITH_TIMEOUT(!runner.running(), 1000);
        }

        void cancel_is_non_blocking_terminal_and_single_flight() {
            auto importPort = std::make_shared<BlockingImportPort>();
            const auto releaseTerminal = qScopeGuard([&] { importPort->releaseTerminal(); });
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(importPort);
            ssa::presentation::WorkflowCommandRunner runner(workflows);
            int finishedCount = 0;
            ssa::ports::WorkflowResult terminalResult;
            connect(&runner, &ssa::presentation::WorkflowCommandRunner::finished, this,
                    [&](const ssa::ports::WorkflowResult& result) {
                        ++finishedCount;
                        terminalResult = result;
                    });

            runner.rescan(ssa::ports::RescanMode::Incremental);
            QVERIFY(importPort->waitUntilStarted(std::chrono::seconds{1}));

            QElapsedTimer elapsed;
            elapsed.start();
            runner.cancel();

            QVERIFY(elapsed.elapsed() < 50);
            QCOMPARE(runner.state(), ssa::presentation::WorkflowCommandRunner::State::Canceling);
            QVERIFY(runner.running());
            QVERIFY(runner.canceling());
            QVERIFY(!runner.canCancel());
            QCOMPARE(finishedCount, 0);

            runner.cancel();
            runner.rescan(ssa::ports::RescanMode::Incremental);
            QCOMPARE(importPort->calls(), 1);
            QCOMPARE(finishedCount, 0);

            QTRY_VERIFY_WITH_TIMEOUT(importPort->stopObserved(), 1000);
            QVERIFY(importPort->canceled());
            QVERIFY(!importPort->finished());
            importPort->releaseTerminal();
            QTRY_VERIFY_WITH_TIMEOUT(importPort->finished(), 1000);
            QVERIFY(!importPort->stopWaitTimedOut());
            QVERIFY(!importPort->terminalTimedOut());
            QTRY_COMPARE_WITH_TIMEOUT(finishedCount, 1, 1000);
            QCOMPARE(terminalResult.status, ssa::ports::WorkflowStatus::Canceled);
            QCOMPARE(runner.state(), ssa::presentation::WorkflowCommandRunner::State::Idle);
            QVERIFY(!runner.running());
            QVERIFY(!runner.canceling());
            QVERIFY(!runner.canCancel());
        }

        void direct_running_slot_cancels_the_new_operation() {
            auto importPort = std::make_shared<ImmediateImportPort>();
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(importPort);
            ssa::presentation::WorkflowCommandRunner runner(workflows);
            ssa::ports::WorkflowResult terminalResult;
            int finishedCount = 0;
            connect(&runner, &ssa::presentation::WorkflowCommandRunner::stateChanged, this,
                    [&](const ssa::presentation::WorkflowCommandRunner::State state) {
                        if (state == ssa::presentation::WorkflowCommandRunner::State::Running) {
                            runner.cancel();
                        }
                    });
            connect(&runner, &ssa::presentation::WorkflowCommandRunner::finished, this,
                    [&](const ssa::ports::WorkflowResult& result) {
                        terminalResult = result;
                        ++finishedCount;
                    });

            runner.rescan(ssa::ports::RescanMode::Incremental);

            QTRY_COMPARE_WITH_TIMEOUT(finishedCount, 1, 1000);
            QVERIFY(importPort->stopObserved());
            QCOMPARE(terminalResult.status, ssa::ports::WorkflowStatus::Canceled);
        }

        void terminal_slot_cannot_start_reentrant_workflow() {
            auto importPort = std::make_shared<ImmediateImportPort>();
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(importPort);
            ssa::presentation::WorkflowCommandRunner runner(workflows);
            int finishedCount = 0;
            connect(&runner, &ssa::presentation::WorkflowCommandRunner::finished, this,
                    [&](const ssa::ports::WorkflowResult&) {
                        ++finishedCount;
                        if (finishedCount == 1) {
                            runner.rescan(ssa::ports::RescanMode::Incremental);
                        }
                    });

            runner.rescan(ssa::ports::RescanMode::Incremental);

            QTRY_COMPARE_WITH_TIMEOUT(finishedCount, 1, 1000);
            QTRY_COMPARE_WITH_TIMEOUT(runner.state(),
                                      ssa::presentation::WorkflowCommandRunner::State::Idle, 1000);
            QCOMPARE(importPort->calls(), 1);
            QCOMPARE(runner.state(), ssa::presentation::WorkflowCommandRunner::State::Idle);
        }

        void sam_timer_does_not_fire_on_startup_and_skips_while_busy() {
            auto samPort = std::make_shared<BlockingSamPort>();
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(
                nullptr, nullptr, nullptr, nullptr, samPort);
            ssa::presentation::WorkflowCommandViewModel model(workflows);
            ssa::ports::UserPreferencesSnapshot preferences;
            preferences.samRefresh.enabled = true;
            preferences.samRefresh.autoRefreshEnabled = true;
            preferences.samRefresh.intervalMinutes = 1;
            preferences.samRefresh.scrapReportRoot = "/tmp/scrap_report";
            preferences.samRefresh.caFile = "/tmp/ca.pem";
            preferences.samRefresh.baseUrl = "https://apps.example.test/SAM/rest";
            preferences.samRefresh.executorSectors = "IEE3,MEL4";
            preferences.importExecution.rowsPerChunk = 321;
            preferences.importExecution.sqliteBusyWaitMs = 125;

            model.applyPreferences(preferences);

            QCOMPARE(samPort->calls(), 0);
            const auto timers = model.findChildren<QTimer*>();
            QCOMPARE(timers.size(), 1);
            QVERIFY(timers.front()->isActive());
            QCOMPARE(timers.front()->interval(), 60'000);

            QVERIFY(QMetaObject::invokeMethod(timers.front(), "timeout", Qt::DirectConnection));
            QVERIFY(samPort->waitUntilStarted(std::chrono::seconds{1}));
            QCOMPARE(samPort->request()->rowsPerChunk, std::size_t{321});
            QCOMPARE(samPort->request()->sqliteBusyWait, std::chrono::milliseconds{125});
            QVERIFY(QMetaObject::invokeMethod(timers.front(), "timeout", Qt::DirectConnection));
            QCOMPARE(samPort->calls(), 1);

            ssa::ports::UserPreferencesSnapshot written;
            model.writePreferences(written);
            QCOMPARE(written.samRefresh, preferences.samRefresh);
        }

        void import_execution_preferences_reach_import_and_rescan_requests() {
            auto importPort = std::make_shared<ImmediateImportPort>();
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(importPort);
            ssa::presentation::WorkflowCommandViewModel model(workflows);
            ssa::ports::UserPreferencesSnapshot preferences;
            preferences.importExecution.rowsPerChunk = 321;
            preferences.importExecution.sqliteBusyWaitMs = 125;
            model.applyPreferences(preferences);

            model.importExternalFiles({QUrl::fromLocalFile("/tmp/selected.xlsx")});
            QTRY_COMPARE_WITH_TIMEOUT(importPort->calls(), 1, 1000);
            const auto importRequest = importPort->lastImportRequest();
            QVERIFY(importRequest.has_value());
            QCOMPARE(importRequest->execution.rowsPerChunk, std::size_t{321});
            QCOMPARE(importRequest->execution.sqliteBusyWait, std::chrono::milliseconds{125});
            QTRY_VERIFY_WITH_TIMEOUT(!model.running(), 1000);

            model.rescanIncremental();
            QTRY_COMPARE_WITH_TIMEOUT(importPort->calls(), 2, 1000);
            const auto rescanRequest = importPort->lastRescanRequest();
            QVERIFY(rescanRequest.has_value());
            QCOMPARE(rescanRequest->execution.rowsPerChunk, std::size_t{321});
            QCOMPARE(rescanRequest->execution.sqliteBusyWait, std::chrono::milliseconds{125});
        }
    };

} // namespace

QTEST_GUILESS_MAIN(WorkflowCommandRunnerTest)

#include "WorkflowCommandRunnerTest.moc"
