// QtTest smoke tests of the workflow command runner and view model: terminals, cancel, SAM timer.
#include "presentation/WorkflowCommandRunner.h"
#include "MeasuredWait.h"
#include "application/SsaWorkflowService.h"
#include "ports/ISamActionLog.h"
#include "ports/WorkflowCodes.h"
#include "presentation/WorkflowCommandViewModel.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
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
#include <string>
#include <string_view>
#include <utility>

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

    class HeldSamPort final : public ssa::ports::ISamRefreshPort {
      public:
        ssa::ports::SamFetchResult fetch(const ssa::ports::SamRefreshRequest&,
                                         std::stop_token) override {
            return {ssa::ports::WorkflowStatus::Rejected, message, {}};
        }

        bool discardArtifacts() override {
            return true;
        }

        std::string message;
    };

    class ImmediateImportPort final : public ssa::ports::IImportWorkflowPort {
      public:
        ssa::ports::WorkflowResult
        importExternalFiles(const ssa::ports::ImportExternalFilesRequest& request,
                            const std::stop_token stopToken) override {
            {
                const std::scoped_lock lock(mutex_);
                importProgressAttached_ = static_cast<bool>(request.progress);
            }
            reportProgress(request.progress, "import.xlsx");
            return finish(stopToken);
        }

        ssa::ports::WorkflowResult rescan(const ssa::ports::RescanRequest& request,
                                          const std::stop_token stopToken) override {
            {
                const std::scoped_lock lock(mutex_);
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
        bool importProgressAttached_ = false;
        bool rescanProgressAttached_ = false;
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
        ssa::ports::WorkflowStatus status = ssa::ports::WorkflowStatus::Succeeded;

        ssa::ports::WorkflowResult
        importExternalFiles(const ssa::ports::ImportExternalFilesRequest& request,
                            std::stop_token = {}) override {
            request.progress({ssa::ports::WorkflowProgressStage::ProcessingFile,
                              ssa::ports::WorkflowProgressLevel::Warning, 1, 8, 10, "sheet_2.xlsx",
                              "Planilha ignorada", "cabecalho desconhecido"});
            return {
                status, "import completed", true,
                "file=sheet_4.xlsx rejected=operation_failed detail=cannot read xlsx zip package",
                summary};
        }

        ssa::ports::WorkflowResult rescan(const ssa::ports::RescanRequest&,
                                          std::stop_token = {}) override {
            return {ssa::ports::WorkflowStatus::Succeeded, "rescan completed"};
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

    // The results SpreadsheetImportWorkflowPort gives when its locks are in use.
    class LockedImportPort final : public ssa::ports::IImportWorkflowPort {
      public:
        ssa::ports::WorkflowResult
        importExternalFiles(const ssa::ports::ImportExternalFilesRequest&,
                            std::stop_token = {}) override {
            ssa::ports::ImportSummary summary;
            summary.discovered = 1;
            summary.failed = 1;
            summary.files.push_back(
                {.source = "import.xlsx", .status = ssa::ports::ImportFileStatus::Failed});
            return {
                ssa::ports::WorkflowStatus::Failed,
                "import_already_running ignored=0 rejected=0 failed_files=1", false,
                "QLockFile is held by another process (held by ssa_consulta_rapida, process 42)",
                summary};
        }
        ssa::ports::WorkflowResult rescan(const ssa::ports::RescanRequest&,
                                          std::stop_token = {}) override {
            return {ssa::ports::WorkflowStatus::Failed,
                    "database_write_lock_failed ignored=0 rejected=0 failed_files=0", false,
                    "sqlite database write lock is held by another process"};
        }
    };

    // Locks in use with the holder named: another process on the import, this program on the
    // rescan (owner 2026-12-17, P185).
    class HolderLockedImportPort final : public ssa::ports::IImportWorkflowPort {
      public:
        ssa::ports::WorkflowResult
        importExternalFiles(const ssa::ports::ImportExternalFilesRequest&,
                            std::stop_token = {}) override {
            return {ssa::ports::WorkflowStatus::Failed,
                    "import_already_running holder_pid=4242 ignored=0 rejected=0 failed_files=1",
                    false, "QLockFile is held by another process"};
        }
        ssa::ports::WorkflowResult rescan(const ssa::ports::RescanRequest&,
                                          std::stop_token = {}) override {
            return {ssa::ports::WorkflowStatus::Failed,
                    "database_write_lock_failed holder_pid=" +
                        std::to_string(QCoreApplication::applicationPid()) +
                        " ignored=0 rejected=0 failed_files=0",
                    false, "sqlite database write lock is held by another process"};
        }
    };

    // An orphan check with 3 orphan references (owner 2026-12-17, P189 c).
    class CountingDerivadasPort final : public ssa::ports::IDerivadasPort {
      public:
        [[nodiscard]] bool legacySpreadsheetConverterAvailable() const override {
            return false;
        }
        ssa::ports::WorkflowResult importDerivations(const ssa::ports::ImportDerivationsRequest&,
                                                     std::stop_token = {}) override {
            return {ssa::ports::WorkflowStatus::NoChanges, "unused"};
        }
        ssa::ports::WorkflowResult cleanOrphanDerivations(std::stop_token = {}) override {
            ssa::ports::WorkflowResult result{ssa::ports::WorkflowStatus::NoChanges,
                                              "orphan derivation check completed"};
            result.orphanReferences = 3;
            return result;
        }
    };

    // Owner 2026-12-17 (P191): records the mode of each derivadas request; the preview says 25
    // relations would leave, 7 stay and 2 are new.
    class ReplacingDerivadasPort final : public ssa::ports::IDerivadasPort {
      public:
        static constexpr int kRemoved = 25;
        std::vector<ssa::ports::DerivationsSheetMode> modes;

        [[nodiscard]] bool legacySpreadsheetConverterAvailable() const override {
            return false;
        }
        ssa::ports::WorkflowResult
        importDerivations(const ssa::ports::ImportDerivationsRequest& request,
                          std::stop_token = {}) override {
            modes.push_back(request.mode);
            if (request.mode != ssa::ports::DerivationsSheetMode::PreviewReplace) {
                return {ssa::ports::WorkflowStatus::Succeeded, "derivadas import completed"};
            }
            ssa::ports::WorkflowResult result{ssa::ports::WorkflowStatus::NoChanges,
                                              "derivadas replacement preview"};
            ssa::ports::WorkflowResult::DerivationsReplacement preview;
            preview.kept = 7;
            preview.added = 2;
            preview.reportsRetired = 3;
            preview.removedByType = {{"Complementa a", 4}, {"Derivada da", 20}, {"", 1}};
            for (int index = 0; index < kRemoved; ++index) {
                preview.removed.emplace_back(std::to_string(202600100 + index),
                                             std::to_string(202600200 + index));
            }
            result.derivationsReplacement = std::move(preview);
            return result;
        }
        ssa::ports::WorkflowResult cleanOrphanDerivations(std::stop_token = {}) override {
            return {ssa::ports::WorkflowStatus::NoChanges, "unused"};
        }
    };

    // A compaction from 3 MB to 1.5 MB (owner 2026-12-17, P189 e); the write lock check answers
    // lockCheck.
    class SizingMaintenancePort final : public ssa::ports::IDatabaseMaintenancePort {
      public:
        ssa::ports::WorkflowResult lockCheck{ssa::ports::WorkflowStatus::NoChanges,
                                             "database write lock free"};

        ssa::ports::WorkflowResult checkWriteLock(std::stop_token = {}) override {
            return lockCheck;
        }
        ssa::ports::WorkflowResult resetDatabase(std::stop_token = {}) override {
            return {ssa::ports::WorkflowStatus::NoChanges, "unused"};
        }
        ssa::ports::WorkflowResult resetDatabaseKeepingHistory(std::stop_token = {}) override {
            return {ssa::ports::WorkflowStatus::NoChanges, "unused"};
        }
        ssa::ports::WorkflowResult cleanData(std::stop_token = {}) override {
            return {ssa::ports::WorkflowStatus::NoChanges, "unused"};
        }
        ssa::ports::WorkflowResult vacuumAnalyze(std::stop_token = {}) override {
            constexpr std::uintmax_t kMegabyte = 1024U * 1024U;
            ssa::ports::WorkflowResult result{ssa::ports::WorkflowStatus::Succeeded,
                                              "vacuum/analyze completed"};
            result.compaction =
                ssa::ports::WorkflowResult::CompactionBytes{3 * kMegabyte, 3 * kMegabyte / 2};
            return result;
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
        // Owner 2026-12-17 (P184): undated SSAs in SCC, ASE or ADI stay in the summary count and
        // leave the file detail and "Erros e avisos"; the other undated ones still warn.
        void undated_ssas_in_scc_ase_adi_are_counted_but_no_warning() {
            auto importPort = std::make_shared<ReportImportPort>();
            ssa::ports::ImportFileResult pending;
            pending.source = "pendentes.xlsx";
            pending.status = ssa::ports::ImportFileStatus::Applied;
            pending.invalidDateRows = 41;
            pending.expectedNoDateRows = 41;
            ssa::ports::ImportFileResult query;
            query.source = "consulta.xlsx";
            query.status = ssa::ports::ImportFileStatus::Applied;
            query.invalidDateRows = 10;
            query.expectedNoDateRows = 6;
            importPort->summary.files = {pending, query};
            importPort->summary.invalidDateRows = 51;
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(importPort);
            ssa::presentation::WorkflowCommandViewModel model(workflows);
            QSignalSpy finished(
                &model, &ssa::presentation::WorkflowCommandViewModel::progressSessionFinished);
            model.importExternalFiles({QUrl::fromLocalFile("/tmp/import.xlsx")});
            QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 1000);

            const auto rows = model.fileReportRows();
            QCOMPARE(rows.size(), 2);
            QCOMPARE(rows[0].toMap().value("detail").toString(), QString());
            QCOMPARE(rows[1].toMap().value("detail").toString(),
                     QStringLiteral("4 SSAs sem data de cadastro"));
            // The port also sends a warning of another sheet; only these two files matter here.
            const auto issues = model.reportIssues().join(QLatin1Char('\n'));
            QVERIFY2(issues.contains(QStringLiteral("consulta.xlsx: 4 SSAs sem data de cadastro")),
                     qPrintable(issues));
            QVERIFY2(!issues.contains(QStringLiteral("pendentes.xlsx")), qPrintable(issues));
            const auto summaryRows = model.importSummaryRows();
            const auto undated =
                std::find_if(summaryRows.cbegin(), summaryRows.cend(), [](const QVariant& item) {
                    return item.toMap().value("label").toString() ==
                           QStringLiteral("SSAs sem data de cadastro");
                });
            QVERIFY(undated != summaryRows.cend());
            QCOMPARE(undated->toMap().value("value").toString(), QStringLiteral("51"));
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
                // Owner 2026-12-24 (P204): the sheet that is not of SSA (index 2) is no error.
                QCOMPARE(row.value("status").toString(), index < 2    ? QStringLiteral("OK")
                                                         : index == 2 ? QStringLiteral("Ignorado")
                                                                      : QStringLiteral("Erro"));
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
            QVERIFY(row.value("detail").toString().contains(QStringLiteral(
                "123 liga\u00E7\u00F5es aceitas; 2 liga\u00E7\u00F5es descartadas")));
            const auto issues = model.reportIssues().join(QLatin1Char('\n'));
            QCOMPARE(model.reportIssues().size(), 6);
            QVERIFY(issues.contains(
                QStringLiteral("sheet_2.xlsx: cabe\u00E7alho SSA n\u00E3o reconhecido")));
            QVERIFY(issues.contains(
                QStringLiteral("sheet_3.xlsx: colunas obrigat\u00F3rias ausentes")));
            QVERIFY(issues.contains(QStringLiteral("sheet_5.xlsx: nenhuma linha v\u00E1lida")));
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
            QVERIFY(report.contains(QStringLiteral(
                "123 liga\u00E7\u00F5es aceitas; 2 liga\u00E7\u00F5es descartadas")));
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
            // Key facts close the list, in an order said to be the owner's (no written owner
            // source, audit G1/G2 2026-12-08); details come first.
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

        // Owner 2026-12-24 (P204): a sheet that is not of SSA is "Ignorado" in the table and no
        // line of "Erros e avisos"; the damaged workbook a rescan sets aside stays an error.
        void a_sheet_that_is_not_of_ssa_is_ignored_and_no_issue() {
            auto importPort = std::make_shared<ReportImportPort>();
            for (const auto* reason : {"header_not_recognized", "damaged_workbook"}) {
                ssa::ports::ImportFileResult file;
                file.source = std::string{reason} + ".xlsx";
                file.status = ssa::ports::ImportFileStatus::Ignored;
                file.reason = reason;
                importPort->summary.files.push_back(std::move(file));
            }
            ssa::presentation::WorkflowCommandViewModel model(
                std::make_shared<ssa::application::SsaWorkflowService>(importPort));
            QSignalSpy finished(
                &model, &ssa::presentation::WorkflowCommandViewModel::progressSessionFinished);

            model.importExternalFiles({QUrl::fromLocalFile("/tmp/import.xlsx")});
            QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 1000);

            const auto rows = model.fileReportRows();
            QCOMPARE(rows.size(), 2);
            QCOMPARE(rows[0].toMap().value("status").toString(), QStringLiteral("Ignorado"));
            QVERIFY(rows[0].toMap().value("detail").toString().startsWith(
                QStringLiteral("cabe\u00E7alho SSA n\u00E3o reconhecido")));
            QCOMPARE(rows[1].toMap().value("status").toString(), QStringLiteral("Erro"));
            const auto issues = model.reportIssues().join(QLatin1Char('\n'));
            QVERIFY2(!issues.contains(QStringLiteral("header_not_recognized.xlsx")),
                     qPrintable(issues));
            QVERIFY2(issues.contains(QStringLiteral("damaged_workbook.xlsx: planilha danificada")),
                     qPrintable(issues));
        }

        // Owner 2026-12-24 (P204): files applied and files failed is a partial import, at 100%;
        // "Falha" is left for a run that applied nothing.
        void an_import_that_applied_files_and_failed_on_others_is_partial_not_a_failure() {
            auto importPort = std::make_shared<ReportImportPort>();
            importPort->status = ssa::ports::WorkflowStatus::Failed;
            importPort->summary.discovered = 2;
            importPort->summary.accepted = 1;
            importPort->summary.failed = 1;
            importPort->summary.inserts = 3;
            importPort->summary.files.push_back(
                {.source = "ok.xlsx", .status = ssa::ports::ImportFileStatus::Applied});
            importPort->summary.files.push_back({.source = "bad.xlsx",
                                                 .status = ssa::ports::ImportFileStatus::Failed,
                                                 .reason = "operation_failed"});
            ssa::presentation::WorkflowCommandViewModel model(
                std::make_shared<ssa::application::SsaWorkflowService>(importPort));
            QSignalSpy finished(
                &model, &ssa::presentation::WorkflowCommandViewModel::progressSessionFinished);
            QSignalSpy log(&model, &ssa::presentation::WorkflowCommandViewModel::logEntryRequested);

            model.importExternalFiles({QUrl::fromLocalFile("/tmp/import.xlsx")});
            QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 1000);
            QTRY_VERIFY_WITH_TIMEOUT(!model.running(), 1000);

            QCOMPARE(finished.at(0).at(0).toBool(), true);
            QCOMPARE(finished.at(0).at(2).toString(),
                     QStringLiteral("Importa\u00E7\u00E3o parcial conclu\u00EDda"));
            QVERIFY(model.lastSucceeded());
            QVERIFY(model.lastWarning());
            QVERIFY2(model.lastMessage().startsWith(
                         QStringLiteral("Importa\u00E7\u00E3o parcial conclu\u00EDda: 2 arquivos "
                                        "examinados; 1 aplicado; 1 falhou")),
                     qPrintable(model.lastMessage()));
            QVERIFY(model.reportIssues().contains(QStringLiteral("bad.xlsx: falha operacional")));
            QCOMPARE(log.at(0).at(0).toString(), QStringLiteral("Error"));

            // A run that applied nothing: the applied file and its inserts leave the summary too
            // (review of pull request 25).
            importPort->summary.accepted = 0;
            importPort->summary.discovered = 1;
            importPort->summary.inserts = 0;
            importPort->summary.files.erase(importPort->summary.files.begin());
            model.importExternalFiles({QUrl::fromLocalFile("/tmp/import.xlsx")});
            QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 2, 1000);
            QTRY_VERIFY_WITH_TIMEOUT(!model.running(), 1000);

            QCOMPARE(finished.at(1).at(0).toBool(), false);
            QCOMPARE(finished.at(1).at(2).toString(), QStringLiteral("Falha ao importar arquivos"));
            QVERIFY(!model.lastSucceeded());
        }

        // Owner 2026-12-24 (P204): the warning named neither the SSA nor the file.
        void an_open_ssa_newer_than_a_terminal_one_names_the_ssa_and_the_files() {
            auto importPort = std::make_shared<ReportImportPort>();
            importPort->summary.openAfterTerminalRows = 4;
            importPort->summary.openAfterTerminalExamples.push_back({.ssa = "202600951",
                                                                     .openSituation = "ADM",
                                                                     .openFile = "novo.xlsx",
                                                                     .terminalSituation = "STE",
                                                                     .terminalFile = "antigo.xlsx",
                                                                     .finalSituation = "STE"});
            // Every situation but STE and SCA counts as open, an empty one too.
            importPort->summary.openAfterTerminalExamples.push_back({.ssa = "202600952",
                                                                     .openSituation = "",
                                                                     .openFile = "novo.xlsx",
                                                                     .terminalSituation = "SCA",
                                                                     .terminalFile = "",
                                                                     .finalSituation = "SCA"});
            ssa::presentation::WorkflowCommandViewModel model(
                std::make_shared<ssa::application::SsaWorkflowService>(importPort));
            QSignalSpy finished(
                &model, &ssa::presentation::WorkflowCommandViewModel::progressSessionFinished);

            model.importExternalFiles({QUrl::fromLocalFile("/tmp/import.xlsx")});
            QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 1000);

            const auto issues = model.reportIssues();
            QVERIFY2(issues.contains(QStringLiteral(
                         "SSA 202600951: novo.xlsx traz a situa\u00E7\u00E3o ADM, com data "
                         "posterior \u00E0 de antigo.xlsx, que trouxe STE; vale STE")),
                     qPrintable(issues.join(QLatin1Char('\n'))));
            QVERIFY2(issues.contains(QStringLiteral(
                         "SSA 202600952: novo.xlsx traz a situa\u00E7\u00E3o vazia, com data "
                         "posterior \u00E0 de arquivo sem nome, que trouxe SCA; vale SCA")),
                     qPrintable(issues.join(QLatin1Char('\n'))));
            QVERIFY2(issues.contains(
                         QStringLiteral("e mais 2 SSAs abertas mais novas que STE/SCA (no log)")),
                     qPrintable(issues.join(QLatin1Char('\n'))));
        }

        void the_line_of_an_open_ssa_ends_with_the_situation_the_ssa_is_left_with_data() {
            QTest::addColumn<QString>("finalSituation");
            QTest::addColumn<QString>("lineEnd");
            // A newer terminal row decided another situation than the one of the row named.
            QTest::newRow("decided by a newer terminal row") << "SCA" << "; vale SCA";
            // Second review of P204: a situation the import could not read when the run ended
            // is left out of the line, never shown as the one of an earlier batch.
            QTest::newRow("not read when the run ended") << "" << "";
        }

        // Review 2026-12-24 of P204: the line said the SSA stayed in the situation of the
        // terminal row it names; a newer terminal row may have decided another one.
        void the_line_of_an_open_ssa_ends_with_the_situation_the_ssa_is_left_with() {
            QFETCH(const QString, finalSituation);
            QFETCH(const QString, lineEnd);
            // The wait of this slot follows the measured speed (MeasuredWait.h); the base is
            // the fixed wait of the older slots of this file.
            constexpr int kFinishBaseMs = 1000;
            auto importPort = std::make_shared<ReportImportPort>();
            importPort->summary.openAfterTerminalRows = 1;
            importPort->summary.openAfterTerminalExamples.push_back(
                {.ssa = "202600953",
                 .openSituation = "ADM",
                 .openFile = "novo.xlsx",
                 .terminalSituation = "STE",
                 .terminalFile = "antigo.xlsx",
                 .finalSituation = finalSituation.toStdString()});
            ssa::presentation::WorkflowCommandViewModel model(
                std::make_shared<ssa::application::SsaWorkflowService>(importPort));
            QSignalSpy finished(
                &model, &ssa::presentation::WorkflowCommandViewModel::progressSessionFinished);

            model.importExternalFiles({QUrl::fromLocalFile("/tmp/import.xlsx")});
            QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1,
                                      ssa::tests::measuredWaitMs(kFinishBaseMs));

            const auto issues = model.reportIssues();
            QVERIFY2(
                issues.contains(
                    QStringLiteral("SSA 202600953: novo.xlsx traz a situa\u00E7\u00E3o ADM, com "
                                   "data posterior \u00E0 de antigo.xlsx, que trouxe STE") +
                    lineEnd),
                qPrintable(issues.join(QLatin1Char('\n'))));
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

        // Review 2026-12-13: without the writer of the app the report save says it failed and
        // writes nothing; the view model never writes the file itself.
        void report_save_without_writer_fails_and_writes_nothing() {
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(
                std::make_shared<ReportImportPort>());
            ssa::presentation::WorkflowCommandViewModel model(workflows);
            QTemporaryDir directory;
            QVERIFY(directory.isValid());
            const auto path = directory.filePath(QStringLiteral("relatorio.txt"));
            QSignalSpy saved(&model, &ssa::presentation::WorkflowCommandViewModel::reportSaved);
            model.saveReport(QUrl::fromLocalFile(path), QStringLiteral("relatorio"));
            QCOMPARE(saved.count(), 1);
            QCOMPARE(saved.front().at(0).toBool(), false);
            QVERIFY(!QFileInfo::exists(path));
        }

        // 2026-11-16: an import of derivadas sheets only shows the active derivations, last before
        // the total time, and its sheet row; before, the window was empty.
        void view_model_shows_active_derivations_of_a_derivadas_import() {
            auto importPort = std::make_shared<ReportImportPort>();
            importPort->summary.discovered = 1;
            importPort->summary.accepted = 1;
            importPort->summary.activeDerivations = 21719;
            ssa::ports::ImportFileResult sheet;
            sheet.source = "SSAs Derivadas e Relacionadas.xlsx";
            sheet.status = ssa::ports::ImportFileStatus::Applied;
            sheet.derivadas = ssa::ports::ImportDerivadasResult{333, 0};
            importPort->summary.files.push_back(sheet);
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(importPort);
            ssa::presentation::WorkflowCommandViewModel model(workflows);
            QSignalSpy finished(
                &model, &ssa::presentation::WorkflowCommandViewModel::progressSessionFinished);
            model.importExternalFiles({QUrl::fromLocalFile("/tmp/import.xlsx")});
            QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 1000);
            const auto rows = model.importSummaryRows();
            QVERIFY(rows.size() >= 2);
            const auto derivations = rows.at(rows.size() - 2).toMap();
            QCOMPARE(derivations.value("label").toString(),
                     QStringLiteral("Deriva\u00E7\u00F5es ativas"));
            QCOMPARE(derivations.value("value").toString(), QStringLiteral("21.719"));
            QVERIFY(derivations.value("key").toBool());
            QCOMPARE(rows.back().toMap().value("label").toString(), QStringLiteral("Tempo total"));
            QCOMPARE(model.fileReportRows().size(), 1);
            QVERIFY(model.fileReportRows().front().toMap().value("detail").toString().contains(
                QStringLiteral("333 liga\u00E7\u00F5es aceitas")));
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

        // Lock review 2026-12-17 (P1-3): a lock in use tells the user what to do, first in the
        // list; the technical diagnostic stays in the log (import) or after it (rescan).
        void view_model_tells_what_to_do_when_the_import_locks_are_in_use() {
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(
                std::make_shared<LockedImportPort>());
            ssa::presentation::WorkflowCommandViewModel model(workflows);
            QSignalSpy finished(
                &model, &ssa::presentation::WorkflowCommandViewModel::progressSessionFinished);

            model.importExternalFiles({QUrl::fromLocalFile("/tmp/import.xlsx")});
            QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 1000);
            QCOMPARE(
                model.reportIssues().front(),
                QStringLiteral("Outra importa\u00E7\u00E3o ou reescaneamento j\u00E1 est\u00E1 "
                               "em andamento. Espere terminar e tente de novo."));
            QCOMPARE(finished.at(0).at(0).toBool(), false);
            QTRY_VERIFY_WITH_TIMEOUT(!model.running(), 1000);

            model.rescanFull();
            QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 2, 1000);
            QCOMPARE(model.reportIssues().front(),
                     QStringLiteral("O banco est\u00E1 em uso por outra grava\u00E7\u00E3o (este "
                                    "programa ou outra c\u00F3pia aberta). Espere terminar e tente "
                                    "de novo."));
            QVERIFY(model.reportIssues().contains(
                QStringLiteral("sqlite database write lock is held by another process")));
            QTRY_VERIFY_WITH_TIMEOUT(!model.running(), 1000);
        }

        // Owner 2026-12-17 (P189 c, e): the status bar says how many orphan references there are
        // and how big the database files were before and after the compaction.
        void view_model_success_text_tells_the_orphan_count_and_the_compaction_sizes() {
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(
                nullptr, nullptr, std::make_shared<SizingMaintenancePort>(),
                std::make_shared<CountingDerivadasPort>());
            ssa::presentation::WorkflowCommandViewModel model(workflows);
            QSignalSpy results(&model,
                               &ssa::presentation::WorkflowCommandViewModel::lastResultChanged);

            model.cleanOrphanDerivations();
            QTRY_COMPARE_WITH_TIMEOUT(results.count(), 1, 1000);
            QCOMPARE(model.successMessage(),
                     QStringLiteral("Contagem conclu\u00EDda: 3 refer\u00EAncias \u00F3rf\u00E3s"));
            QTRY_VERIFY_WITH_TIMEOUT(!model.running(), 1000);

            model.compactDatabase();
            QTRY_COMPARE_WITH_TIMEOUT(results.count(), 2, 1000);
            QCOMPARE(model.successMessage(),
                     QStringLiteral("Banco compactado: 3,0 MB para 1,5 MB"));
            QTRY_VERIFY_WITH_TIMEOUT(!model.running(), 1000);
        }

        // Owner 2026-12-17: the write lock check says the database is free, or what to do and
        // who holds it - never the technical code.
        void view_model_write_lock_check_says_free_or_who_holds_the_database() {
            auto port = std::make_shared<SizingMaintenancePort>();
            auto workflows =
                std::make_shared<ssa::application::SsaWorkflowService>(nullptr, nullptr, port);
            ssa::presentation::WorkflowCommandViewModel model(workflows);
            QSignalSpy results(&model,
                               &ssa::presentation::WorkflowCommandViewModel::lastResultChanged);
            const auto check = [&](const int expectedResults) {
                model.checkWriteLock();
                QTRY_COMPARE_WITH_TIMEOUT(results.count(), expectedResults, 1000);
                QTRY_VERIFY_WITH_TIMEOUT(!model.running(), 1000);
            };

            check(1);
            QVERIFY(model.lastSucceeded());
            QCOMPARE(model.successMessage(),
                     QStringLiteral("Banco livre: nenhuma grava\u00E7\u00E3o em andamento"));

            port->lockCheck = {ssa::ports::WorkflowStatus::Failed,
                               "database_write_lock_failed holder_pid=4242"};
            check(2);
            QVERIFY(!model.lastSucceeded());
            QCOMPARE(model.failureMessage(), QStringLiteral("Banco em uso"));
            QVERIFY(model.lastMessage().startsWith(
                QStringLiteral("O banco est\u00E1 em uso por outra grava\u00E7\u00E3o")));
            QVERIFY(model.lastMessage().contains(QStringLiteral("processo 4242")));

            port->lockCheck = {ssa::ports::WorkflowStatus::Failed, "database_sqlite_busy"};
            check(3);
            QCOMPARE(model.lastMessage(),
                     QStringLiteral("O banco est\u00E1 em uso: outro programa grava nele agora "
                                    "(a vers\u00E3o em Python ou um editor de SQLite). Feche-o e "
                                    "tente de novo."));

            port->lockCheck = {ssa::ports::WorkflowStatus::Failed,
                               ssa::ports::lock_failure::kDatabaseLockUnavailable};
            check(4);
            QCOMPARE(model.lastMessage(),
                     QStringLiteral("N\u00E3o foi poss\u00EDvel criar a trava do banco "
                                    "(permiss\u00E3o ou disco); veja o log."));
        }

        // Owner 2026-12-17 (P191): "Substituir relacoes" first shows the counts and the first
        // relations that would leave, with no progress window (it only reads); the replacement
        // then asks the port to replace, in a progress window.
        void view_model_previews_the_relation_report_replacement_before_replacing() {
            constexpr int kNamedRemoved = 20;
            auto port = std::make_shared<ReplacingDerivadasPort>();
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(
                nullptr, nullptr, nullptr, port);
            ssa::presentation::WorkflowCommandViewModel model(workflows);
            QSignalSpy previewed(
                &model,
                &ssa::presentation::WorkflowCommandViewModel::derivationsReplacementPreviewed);
            QSignalSpy sessions(
                &model, &ssa::presentation::WorkflowCommandViewModel::progressSessionStarted);
            const QVariantList files{QUrl::fromLocalFile(QStringLiteral("/tmp/relacoes.xlsx"))};

            model.previewReplaceDerivations(files);
            QTRY_COMPARE_WITH_TIMEOUT(previewed.count(), 1, 1000);
            const auto arguments = previewed.takeFirst();
            QCOMPARE(arguments.at(0).toInt(), 7);
            QCOMPARE(arguments.at(1).toInt(), 2);
            QCOMPARE(arguments.at(2).toInt(), ReplacingDerivadasPort::kRemoved);
            const auto sample = arguments.at(3).toList();
            QCOMPARE(sample.size(), kNamedRemoved);
            QCOMPARE(sample.front().toMap().value(QStringLiteral("parent")).toString(),
                     QStringLiteral("202600100"));
            QCOMPARE(sample.front().toMap().value(QStringLiteral("child")).toString(),
                     QStringLiteral("202600200"));
            QCOMPARE(arguments.at(4).toInt(), 3);
            // Split by relation type, most first; an edge without type shows as "Sem tipo".
            const auto byType = arguments.at(5).toList();
            QCOMPARE(byType.size(), 3);
            const QStringList expectedTypes{QStringLiteral("Derivada da"),
                                            QStringLiteral("Complementa a"),
                                            QStringLiteral("Sem tipo")};
            const QList<int> expectedCounts{20, 4, 1};
            for (qsizetype index = 0; index < byType.size(); ++index) {
                const auto entry = byType.at(index).toMap();
                QCOMPARE(entry.value(QStringLiteral("type")).toString(), expectedTypes.at(index));
                QCOMPARE(entry.value(QStringLiteral("count")).toInt(), expectedCounts.at(index));
            }
            QCOMPARE(sessions.count(), 0);
            QTRY_VERIFY_WITH_TIMEOUT(!model.running(), 1000);

            model.replaceDerivations(files);
            QTRY_COMPARE_WITH_TIMEOUT(sessions.count(), 1, 1000);
            QTRY_VERIFY_WITH_TIMEOUT(!model.running(), 1000);
            QCOMPARE(previewed.count(), 0);
            QVERIFY(port->modes == (std::vector{ssa::ports::DerivationsSheetMode::PreviewReplace,
                                                ssa::ports::DerivationsSheetMode::Replace}));
        }

        // Owner 2026-12-17 (P185): the text names the process to close, and
        // never sends the user to close this program itself.
        void view_model_names_the_process_that_holds_a_lock() {
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(
                std::make_shared<HolderLockedImportPort>());
            ssa::presentation::WorkflowCommandViewModel model(workflows);
            QSignalSpy finished(
                &model, &ssa::presentation::WorkflowCommandViewModel::progressSessionFinished);

            model.importExternalFiles({QUrl::fromLocalFile("/tmp/import.xlsx")});
            QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 1000);
            QCOMPARE(
                model.reportIssues().front(),
                QStringLiteral("Outra importa\u00E7\u00E3o ou reescaneamento j\u00E1 est\u00E1 "
                               "em andamento. Espere terminar e tente de novo. Quem segura a "
                               "trava \u00E9 o processo 4242; se ele n\u00E3o responder, "
                               "feche-o no Gerenciador de Tarefas."));
            QTRY_VERIFY_WITH_TIMEOUT(!model.running(), 1000);

            model.rescanFull();
            QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 2, 1000);
            const auto own = model.reportIssues().front();
            QVERIFY2(own.endsWith(QStringLiteral(" Quem segura a trava \u00E9 este programa "
                                                 "(outra tarefa dele).")),
                     qPrintable(own));
            QVERIFY(!own.contains(QStringLiteral("Gerenciador de Tarefas")));
            QTRY_VERIFY_WITH_TIMEOUT(!model.running(), 1000);
        }

        // Review 2026-12-24: the process number leaves src/infra and reaches the screen through the
        // same two functions, so neither side can change the form alone.
        void a_lock_message_gives_back_the_process_it_names() {
            namespace locks = ssa::ports::lock_failure;
            const auto named = locks::message(locks::kImportRunning, 4242);
            QVERIFY(named.starts_with(locks::kImportRunning));
            QCOMPARE(locks::holderPid(named + " ignored=0"), std::int64_t{4242});
            QCOMPARE(locks::message(locks::kImportRunning, 0), std::string{locks::kImportRunning});
            QCOMPARE(locks::holderPid(locks::kImportRunning), std::int64_t{0});
        }

        // Review 2026-12-24: "source_in_use" and "source_changed_during_read" reached the report as
        // the code itself.
        void every_reason_of_a_file_not_applied_has_a_text() {
            const auto& codes = ssa::ports::import_reason::kAll;
            auto importPort = std::make_shared<ReportImportPort>();
            for (const auto* code : codes) {
                ssa::ports::ImportFileResult file;
                file.source = std::string{code} + ".xlsx";
                file.status = ssa::ports::ImportFileStatus::Rejected;
                file.reason = code;
                importPort->summary.files.push_back(std::move(file));
            }
            ssa::presentation::WorkflowCommandViewModel model(
                std::make_shared<ssa::application::SsaWorkflowService>(importPort));
            QSignalSpy finished(
                &model, &ssa::presentation::WorkflowCommandViewModel::progressSessionFinished);

            model.importExternalFiles({QUrl::fromLocalFile("/tmp/import.xlsx")});
            QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 1000);

            const auto rows = model.fileReportRows();
            QCOMPARE(rows.size(), static_cast<qsizetype>(codes.size()));
            for (std::size_t index = 0; index < codes.size(); ++index) {
                const auto detail =
                    rows.at(static_cast<qsizetype>(index)).toMap().value("detail").toString();
                QVERIFY2(!detail.isEmpty() && detail != QString::fromLatin1(codes[index]),
                         codes[index]);
            }
        }

        // Review 2026-12-24 (gui-behavior.md, public errors): an operation without a progress
        // window put the English text of the port in the status bar.
        void a_failure_without_a_progress_window_points_to_the_log() {
            auto port = std::make_shared<SizingMaintenancePort>();
            port->lockCheck = {ssa::ports::WorkflowStatus::Failed, "sqlite maintenance failed",
                               false, "disk I/O error"};
            // No derivadas port: the orphan count fails with the text of the service.
            ssa::presentation::WorkflowCommandViewModel model(
                std::make_shared<ssa::application::SsaWorkflowService>(nullptr, nullptr, port));
            QSignalSpy results(&model,
                               &ssa::presentation::WorkflowCommandViewModel::lastResultChanged);
            QSignalSpy log(&model, &ssa::presentation::WorkflowCommandViewModel::logEntryRequested);

            model.checkWriteLock();
            QTRY_COMPARE_WITH_TIMEOUT(results.count(), 1, 1000);
            QTRY_VERIFY_WITH_TIMEOUT(!model.running(), 1000);
            QCOMPARE(model.lastMessage(),
                     QStringLiteral("Falha ao verificar trava do banco: detalhe no log"));
            QCOMPARE(log.count(), 1);
            QCOMPARE(log.at(0).at(2).toString(), QStringLiteral("sqlite maintenance failed"));
            QCOMPARE(log.at(0).at(3).toString(), QStringLiteral("disk I/O error"));

            model.cleanOrphanDerivations();
            QTRY_COMPARE_WITH_TIMEOUT(results.count(), 2, 1000);
            QTRY_VERIFY_WITH_TIMEOUT(!model.running(), 1000);
            QCOMPARE(model.lastMessage(),
                     QStringLiteral("Falha ao contar refer\u00EAncias \u00F3rf\u00E3s: detalhe no "
                                    "log"));
            QCOMPARE(log.count(), 2);
        }

        // Review 2026-12-24: the list of a canceled session showed "workflow canceled".
        void a_canceled_session_lists_its_text_not_the_code_of_the_port() {
            auto importPort = std::make_shared<BlockingImportPort>();
            const auto releaseTerminal = qScopeGuard([&] { importPort->releaseTerminal(); });
            ssa::presentation::WorkflowCommandViewModel model(
                std::make_shared<ssa::application::SsaWorkflowService>(importPort));
            QSignalSpy finished(
                &model, &ssa::presentation::WorkflowCommandViewModel::progressSessionFinished);

            model.rescanIncremental();
            QVERIFY(importPort->waitUntilStarted(std::chrono::seconds{1}));
            model.cancel();
            QTRY_VERIFY_WITH_TIMEOUT(importPort->stopObserved(), 1000);
            importPort->releaseTerminal();
            QTRY_COMPARE_WITH_TIMEOUT(finished.count(), 1, 1000);

            QCOMPARE(model.reportIssues(), QStringList{QStringLiteral("Reescaneamento cancelado")});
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

        void a_stopped_sam_timer_stays_stopped_and_keeps_the_saved_option() {
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(
                nullptr, nullptr, nullptr, nullptr, std::make_shared<BlockingSamPort>());
            ssa::presentation::WorkflowCommandViewModel model(workflows);
            ssa::ports::UserPreferencesSnapshot preferences;
            preferences.samRefresh.enabled = true;
            preferences.samRefresh.autoRefreshEnabled = true;
            model.applyPreferences(preferences);
            const auto timers = model.findChildren<QTimer*>();
            QCOMPARE(timers.size(), 1);
            QVERIFY(timers.front()->isActive());

            model.stopAutomaticSamRefresh();
            QVERIFY(!timers.front()->isActive());
            // Options that arrive while the program closes do not start it again.
            model.setSamIntervalMinutes(model.samIntervalMinutes() + 1);
            QVERIFY(!timers.front()->isActive());
            model.applyPreferences(preferences);
            QVERIFY(!timers.front()->isActive());

            // The next start still refreshes: the option of the user was not turned off.
            ssa::ports::UserPreferencesSnapshot written;
            model.writePreferences(written);
            QCOMPARE(written.samRefresh, preferences.samRefresh);
        }

        // HoldTheDoor: the status bar says why the SAM refresh was held and when the next one may
        // start, never the code; the log gets a line of information, no error.
        void a_held_sam_refresh_says_when_the_next_one_may_start() {
            namespace codes = ssa::ports::sam_hold;
            auto port = std::make_shared<HeldSamPort>();
            auto workflows = std::make_shared<ssa::application::SsaWorkflowService>(
                nullptr, nullptr, nullptr, nullptr, port);
            ssa::presentation::WorkflowCommandViewModel model(workflows);
            QSignalSpy results(&model,
                               &ssa::presentation::WorkflowCommandViewModel::lastResultChanged);
            QSignalSpy entries(&model,
                               &ssa::presentation::WorkflowCommandViewModel::logEntryRequested);
            // A day long gone: the date is shown, whatever the day of the run.
            const QDateTime next{QDate{2020, 1, 4}, QTime{12, 0, 1}};
            const std::pair<std::string_view, QString> cases[]{
                {codes::kAnotherRunning,
                 QStringLiteral("Outra atualiza\u00E7\u00E3o do SAM est\u00E1 em andamento. Espere "
                                "terminar e tente de novo.")},
                {codes::kTooSoon, QStringLiteral("Espera entre atualiza\u00E7\u00F5es do SAM. "
                                                 "Pr\u00F3xima a partir de 04/01 12:01.")},
                {codes::kAfterFailure, QStringLiteral("O SAM falhou ou demorou. Nova tentativa a "
                                                      "partir de 04/01 12:01.")},
                {codes::kDailyLimit,
                 QStringLiteral("Limite de atualiza\u00E7\u00F5es do SAM em 24 horas. "
                                "Pr\u00F3xima a partir de 04/01 12:01.")},
            };
            int expected = 0;
            for (const auto& [code, text] : cases) {
                port->message = codes::message(
                    code, ssa::ports::SamActionTime{std::chrono::seconds{next.toSecsSinceEpoch()}});
                ++expected;
                model.refreshSamNow();
                QTRY_COMPARE_WITH_TIMEOUT(results.count(), expected, 1000);
                QTRY_VERIFY_WITH_TIMEOUT(!model.running(), 1000);
                QCOMPARE(model.lastMessage(), text);
                QVERIFY(!model.lastSucceeded());
                QCOMPARE(entries.last().at(0).toString(), QStringLiteral("Info"));
                QCOMPARE(entries.last().at(2).toString(), text);
            }
        }
    };

} // namespace

QTEST_GUILESS_MAIN(WorkflowCommandRunnerTest)

#include "WorkflowCommandRunnerTest.moc"
