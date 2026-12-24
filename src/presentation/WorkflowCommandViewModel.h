// WorkflowCommandViewModel: data workflows for QML (file and derivation imports, rescan, SAM
// refresh, orphan cleanup, database compaction). Gives QML the progress session, the result
// report and the SAM refresh and import execution settings.
#pragma once

#include "application/SsaWorkflowService.h"
#include "ports/ITextFileWriter.h"
#include "ports/IUserPreferencesStore.h"
#include "presentation/WorkflowCommandRunner.h"

#include <QElapsedTimer>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QWindow>

#include <memory>

namespace ssa::presentation {

    class WorkflowCommandViewModel final : public QObject {
        Q_OBJECT
        Q_PROPERTY(QString lastMessage READ lastMessage NOTIFY lastResultChanged)
        Q_PROPERTY(bool lastSucceeded READ lastSucceeded NOTIFY lastResultChanged)
        Q_PROPERTY(bool running READ running NOTIFY runningChanged)
        Q_PROPERTY(bool canceling READ canceling NOTIFY stateChanged)
        Q_PROPERTY(bool canCancel READ canCancel NOTIFY stateChanged)
        Q_PROPERTY(QVariantList fileReportRows READ fileReportRows NOTIFY reportChanged)
        Q_PROPERTY(QVariantList importSummaryRows READ importSummaryRows NOTIFY reportChanged)
        Q_PROPERTY(QStringList reportIssues READ reportIssues NOTIFY reportChanged)
        Q_PROPERTY(QString fileReportText READ fileReportText NOTIFY reportChanged)
        Q_PROPERTY(QUrl suggestedReportUrl READ suggestedReportUrl NOTIFY reportChanged)
        Q_PROPERTY(bool samRefreshEnabled READ samRefreshEnabled WRITE setSamRefreshEnabled NOTIFY
                       samRefreshSettingsChanged)
        Q_PROPERTY(bool samAutoRefreshEnabled READ samAutoRefreshEnabled WRITE
                       setSamAutoRefreshEnabled NOTIFY samRefreshSettingsChanged)
        Q_PROPERTY(int samIntervalMinutes READ samIntervalMinutes WRITE setSamIntervalMinutes NOTIFY
                       samRefreshSettingsChanged)
        Q_PROPERTY(QString samScrapReportRoot READ samScrapReportRoot WRITE setSamScrapReportRoot
                       NOTIFY samRefreshSettingsChanged)
        Q_PROPERTY(
            QString samCaFile READ samCaFile WRITE setSamCaFile NOTIFY samRefreshSettingsChanged)
        Q_PROPERTY(
            QString samBaseUrl READ samBaseUrl WRITE setSamBaseUrl NOTIFY samRefreshSettingsChanged)
        Q_PROPERTY(QString samExecutorSectors READ samExecutorSectors WRITE setSamExecutorSectors
                       NOTIFY samRefreshSettingsChanged)
        Q_PROPERTY(
            QString samScope READ samScope WRITE setSamScope NOTIFY samRefreshSettingsChanged)
        Q_PROPERTY(int importRowsPerChunk READ importRowsPerChunk WRITE setImportRowsPerChunk NOTIFY
                       importExecutionSettingsChanged)
        Q_PROPERTY(int importSqliteBusyWaitMs READ importSqliteBusyWaitMs WRITE
                       setImportSqliteBusyWaitMs NOTIFY importExecutionSettingsChanged)

      public:
        explicit WorkflowCommandViewModel(
            std::shared_ptr<application::SsaWorkflowService> workflows, QObject* parent = nullptr,
            std::shared_ptr<const ports::ITextFileWriter> textWriter = nullptr);

        [[nodiscard]] const QString& lastMessage() const;
        [[nodiscard]] bool lastSucceeded() const;
        [[nodiscard]] bool lastWarning() const;
        [[nodiscard]] bool lastCanceled() const;
        // True when the last result committed rows, even if it ended failed or canceled.
        [[nodiscard]] bool lastDataChanged() const;
        [[nodiscard]] bool running() const;
        [[nodiscard]] bool canceling() const;
        [[nodiscard]] bool canCancel() const;
        [[nodiscard]] QVariantList fileReportRows() const;
        [[nodiscard]] QVariantList importSummaryRows() const;
        [[nodiscard]] const QStringList& reportIssues() const;
        [[nodiscard]] const QString& fileReportText() const;
        [[nodiscard]] QUrl suggestedReportUrl() const;
        // Looks for LibreOffice on a worker; legacyDerivadasConverterChecked(available) follows
        // (owner 2026-12-04, P148 o7: no file system work on the GUI thread).
        Q_INVOKABLE void checkLegacyDerivadasConverter();
        // Saves the progress dialog report as UTF-8 text on a worker; reportSaved(false) when
        // nothing was written (owner 2026-12-04: no file work on the GUI thread).
        Q_INVOKABLE void saveReport(const QUrl& file, const QString& text);
        Q_INVOKABLE [[nodiscard]] QRect availableWindowGeometry(QWindow* window) const;
        [[nodiscard]] QString runningMessage() const;
        [[nodiscard]] QString successMessage() const;
        [[nodiscard]] QString failureMessage() const;
        [[nodiscard]] bool samRefreshEnabled() const;
        [[nodiscard]] bool samAutoRefreshEnabled() const;
        [[nodiscard]] int samIntervalMinutes() const;
        [[nodiscard]] const QString& samScrapReportRoot() const;
        [[nodiscard]] const QString& samCaFile() const;
        [[nodiscard]] const QString& samBaseUrl() const;
        [[nodiscard]] const QString& samExecutorSectors() const;
        [[nodiscard]] const QString& samScope() const;
        [[nodiscard]] int importRowsPerChunk() const;
        [[nodiscard]] int importSqliteBusyWaitMs() const;
        void applyPreferences(const ports::UserPreferencesSnapshot& snapshot);
        void writePreferences(ports::UserPreferencesSnapshot& snapshot) const;
        // The program is closing: the timed SAM refresh stops, and no setting starts it again.
        void stopAutomaticSamRefresh();

      signals:
        void lastResultChanged();
        void runningChanged();
        void stateChanged();
        void samRefreshSettingsChanged();
        void importExecutionSettingsChanged();
        void preferencesSaveRequested();
        void reportChanged();
        void reportSaved(bool succeeded);
        void legacyDerivadasConverterChecked(bool available);
        void progressSessionStarted(const QString& operationLabel);
        void progressChanged(int percentage, const QString& status, int currentFile, int totalFiles,
                             const QString& fileName);
        void progressOutputLine(const QString& line);
        void progressErrorLine(const QString& line);
        void progressSessionFinished(bool succeeded, bool canceled, const QString& title,
                                     const QString& message);
        void logEntryRequested(const QString& severity, const QString& source,
                               const QString& message, const QString& detail);
        // Owner 2026-12-17 (P191): what "Substituir relacoes" would do with the files of
        // previewReplaceDerivations: the active relations that stay, the new ones, and the ones
        // that would leave (count, and the first of them as {parent, child}); and the other
        // relation reports that would move to docs_entrada\derivadas\substituidos; removedByType
        // splits the ones that would leave by relation type, as {type, count}, most first
        // ("Sem tipo" for an edge stored without type).
        void derivationsReplacementPreviewed(int kept, int added, int removed,
                                             const QVariantList& removedSample, int reportsRetired,
                                             const QVariantList& removedByType);

      public slots:
        void importExternalFiles(const QVariantList& selectedFiles);
        void importDerivations(const QVariantList& selectedFiles);
        // Owner 2026-12-17 (P191): reads the files and reports, through
        // derivationsReplacementPreviewed, what replacing the relation report would remove;
        // writes nothing. replaceDerivations then replaces it.
        void previewReplaceDerivations(const QVariantList& selectedFiles);
        void replaceDerivations(const QVariantList& selectedFiles);
        void rescanIncremental();
        void rescanFull();
        void cleanOrphanDerivations();
        void compactDatabase();
        // Owner 2026-12-17 ("de banco travado etc tambem ali", Preferencias > Outros): says in
        // the status bar whether the database is free or who holds it; writes nothing.
        void checkWriteLock();
        void refreshSamNow();
        void cancel();
        void setSamRefreshEnabled(bool enabled);
        void setSamAutoRefreshEnabled(bool enabled);
        void setSamIntervalMinutes(int minutes);
        void setSamScrapReportRoot(const QString& path);
        void setSamCaFile(const QString& path);
        void setSamBaseUrl(const QString& url);
        void setSamExecutorSectors(const QString& sectors);
        void setSamScope(const QString& scope);
        void setImportRowsPerChunk(int rows);
        void setImportSqliteBusyWaitMs(int milliseconds);

      private:
        struct OperationMessages {
            QString running;
            QString success;
            QString failure;
            QString canceled;
        };

        void startRescan(ports::RescanMode mode);
        void startDerivations(const QVariantList& selectedFiles, ports::DerivationsSheetMode mode);
        void startProgressSession(const QString& operationLabel);
        void handleProgress(const ports::WorkflowProgress& progress);
        // One line of "Erros e avisos", once, also sent to the log of the window.
        void addReportIssue(const QString& line);
        void finishProgressSession(const ports::WorkflowResult& result, const QString& message,
                                   bool canceled);
        void applyResult(const ports::WorkflowResult& result);
        void handleRunnerStateChanged(WorkflowCommandRunner::State state);
        void setResult(QString message, bool succeeded, bool warning = false, bool canceled = false,
                       bool dataChanged = false);
        void syncSamRefreshTimer();
        void setSamTextSetting(QString& target, const QString& value);
        [[nodiscard]] ports::SamRefreshRequest samRefreshRequest() const;
        [[nodiscard]] ports::ImportExecutionOptions importExecutionOptions() const;
        [[nodiscard]] OperationMessages messagesForCurrentOperation() const;
        // The count of the orphan check or the sizes of a compaction (owner 2026-12-17, P189 c
        // and e); empty for any other result.
        [[nodiscard]] static QString resultSuccessText(const ports::WorkflowResult& result);

        enum class Operation {
            Rescan,
            ImportExternalFiles,
            ImportDerivations,
            PreviewReplaceDerivations,
            ReplaceDerivations,
            CleanOrphanDerivations,
            CompactDatabase,
            CheckWriteLock,
            SamRefresh,
        };

        WorkflowCommandRunner runner_;
        QString lastMessage_;
        // resultSuccessText of the last result; cleared when the next operation starts.
        QString resultSuccessMessage_;
        Operation operation_{Operation::Rescan};
        bool lastSucceeded_{false};
        bool lastWarning_{false};
        bool lastDataChanged_{false};
        bool lastCanceled_{false};
        bool running_{false};
        bool canceling_{false};
        bool progressSessionActive_{false};
        QElapsedTimer progressSessionTimer_;
        int progressPercentage_{0};
        std::size_t progressCurrentFile_{0};
        std::size_t progressTotalFiles_{0};
        QString progressFileName_;
        QVariantList fileReportRows_;
        QVariantList importSummaryRows_;
        QStringList reportIssues_;
        QString fileReportText_;
        QUrl suggestedReportUrl_;
        QTimer samRefreshTimer_;
        // Writes the report saved from the progress dialog; none: reportSaved(false).
        std::shared_ptr<const ports::ITextFileWriter> textWriter_;
        QString samScrapReportRoot_;
        QString samCaFile_;
        QString samBaseUrl_;
        QString samExecutorSectors_;
        QString samScope_{QStringLiteral("consulta")};
        int samIntervalMinutes_{ports::kDefaultSamRefreshIntervalMinutes};
        bool samRefreshEnabled_{false};
        bool samAutoRefreshEnabled_{false};
        bool automaticSamRefreshStopped_{false};
        int importRowsPerChunk_{ports::ImportExecutionPreferencesSnapshot::kDefaultRowsPerChunk};
        int importSqliteBusyWaitMs_{
            ports::ImportExecutionPreferencesSnapshot::kDefaultSqliteBusyWaitMs};
    };

} // namespace ssa::presentation
