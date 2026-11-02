#include "presentation/WorkflowCommandViewModel.h"

#include "presentation/TextFileWriter.h"
#include "qt/FilesystemPath.h"

#include <QLocale>
#include <QLoggingCategory>
#include <QScreen>
#include <QStringList>
#include <QUrl>

#include <algorithm>
#include <array>
#include <exception>
#include <utility>
#include <vector>

namespace ssa::presentation {

    namespace {

        // Activity journal: Info lines reach logs/ssa.log only (see DesktopLogSink).
        Q_LOGGING_CATEGORY(workflowJournal, "ssa.workflow")

        enum class FileSelectionError { None, EmptySelection, NonLocalFile };

        FileSelectionError localFilePathsFromUrls(const QVariantList& selectedFiles,
                                                  std::vector<QString>& files) {
            if (selectedFiles.empty()) {
                return FileSelectionError::EmptySelection;
            }
            files.reserve(static_cast<std::size_t>(selectedFiles.size()));
            for (const auto& selectedFile : selectedFiles) {
                const QUrl url = selectedFile.toUrl();
                if (!url.isLocalFile()) {
                    return FileSelectionError::NonLocalFile;
                }
                files.push_back(url.toLocalFile());
            }
            return FileSelectionError::None;
        }

        QString localizedNumber(const std::size_t value) {
            static const QLocale locale{QLocale::Portuguese, QLocale::Brazil};
            return locale.toString(static_cast<qulonglong>(value));
        }

        QString counted(const std::size_t value, const QString& singular, const QString& plural) {
            return localizedNumber(value) + QStringLiteral(" ") + (value == 1 ? singular : plural);
        }

        QString workflowDetail(const std::string& detail) {
            if (detail == "consolidation canceled") {
                return QStringLiteral("consolidacao cancelada");
            }
            return QString::fromStdString(detail);
        }

        QString importResultMessage(const ports::WorkflowResult& result, QString prefix,
                                    const bool hideTechnicalWithoutSummary) {
            if (!result.importSummary.has_value()) {
                if (hideTechnicalWithoutSummary && result.ok() && result.warning &&
                    !result.message.empty()) {
                    return prefix + QStringLiteral(" com avisos: ") +
                           workflowDetail(result.message);
                }
                if (hideTechnicalWithoutSummary || result.message.empty()) {
                    return prefix;
                }
                return QString::fromStdString(result.message);
            }
            const auto& summary = *result.importSummary;
            if (result.ok() && result.warning) {
                if (summary.rejected > 0 || summary.failed > 0) {
                    prefix.replace(QStringLiteral(" concluida"),
                                   QStringLiteral(" parcial concluida"));
                    prefix.replace(QStringLiteral(" concluido"),
                                   QStringLiteral(" parcial concluido"));
                } else {
                    prefix += QStringLiteral(" com avisos");
                }
            }
            QStringList facts{
                counted(summary.discovered, QStringLiteral("arquivo examinado"),
                        QStringLiteral("arquivos examinados")),
                counted(summary.accepted, QStringLiteral("aplicado"), QStringLiteral("aplicados"))};
            if (summary.ignored > 0) {
                facts.push_back(counted(summary.ignored, QStringLiteral("ignorado"),
                                        QStringLiteral("ignorados")));
            }
            if (summary.rejected > 0) {
                facts.push_back(counted(summary.rejected, QStringLiteral("rejeitado"),
                                        QStringLiteral("rejeitados")));
            }
            if (summary.failed > 0) {
                facts.push_back(
                    counted(summary.failed, QStringLiteral("falhou"), QStringLiteral("falharam")));
            }
            if (summary.inserts > 0) {
                facts.push_back(counted(summary.inserts, QStringLiteral("SSA inserida"),
                                        QStringLiteral("SSAs inseridas")));
            }
            if (summary.updates > 0) {
                facts.push_back(counted(summary.updates, QStringLiteral("SSA atualizada"),
                                        QStringLiteral("SSAs atualizadas")));
            }
            if (summary.verified > 0) {
                facts.push_back(counted(summary.verified, QStringLiteral("SSA verificada"),
                                        QStringLiteral("SSAs verificadas")));
            }
            if (summary.unchangedRows > 0) {
                facts.push_back(counted(summary.unchangedRows, QStringLiteral("SSA sem alteracao"),
                                        QStringLiteral("SSAs sem alteracao")));
            }
            if (summary.openAfterTerminalRows > 0) {
                facts.push_back(counted(summary.openAfterTerminalRows,
                                        QStringLiteral("SSA aberta mais nova que STE/SCA"),
                                        QStringLiteral("SSAs abertas mais novas que STE/SCA")) +
                                QStringLiteral(" (arquivo suspeito, ver log)"));
            }
            if (summary.failed == 0 && summary.rejected == 0 && summary.invalidRows == 0 &&
                summary.conflicts == 0) {
                facts.push_back(QStringLiteral("nenhuma falha"));
            }
            return prefix + QStringLiteral(": ") + facts.join(QStringLiteral("; "));
        }

        QString fileReason(const std::string& reason) {
            if (reason == "header_not_recognized") {
                return QStringLiteral("cabecalho SSA nao reconhecido; planilha ignorada");
            }
            if (reason == "required_columns_missing") {
                return QStringLiteral("colunas obrigatorias ausentes");
            }
            if (reason == "ambiguous_headers") {
                return QStringLiteral("cabecalhos ambiguos");
            }
            if (reason == "duplicate_conflict") {
                return QStringLiteral("conflito entre linhas duplicadas");
            }
            if (reason == "invalid_rows") {
                return QStringLiteral("linhas invalidas");
            }
            if (reason == "no_valid_rows") {
                return QStringLiteral("nenhuma linha valida");
            }
            if (reason == "sam_rejected") {
                return QStringLiteral("arquivo rejeitado pelo SAM");
            }
            if (reason == "batch_rejected") {
                return QStringLiteral("lote revertido por erro em outro arquivo");
            }
            if (reason == "operation_failed") {
                return QStringLiteral("falha operacional");
            }
            if (reason == "canceled") {
                return QStringLiteral("operacao cancelada");
            }
            if (reason == "derivadas_not_run") {
                return QStringLiteral("nao importada: a importacao das SSAs nao foi concluida");
            }
            return QStringLiteral("motivo disponivel no log tecnico");
        }

        QString seconds(const qint64 milliseconds) {
            static const QLocale locale{QLocale::Portuguese, QLocale::Brazil};
            return locale.toString(static_cast<double>(milliseconds) / 1000.0, 'f', 1) +
                   QStringLiteral(" s");
        }

        QString fileStatusTag(const ports::ImportFileStatus status) {
            switch (status) {
            case ports::ImportFileStatus::Applied:
                return QStringLiteral("[OK]");
            case ports::ImportFileStatus::NoChanges:
                return QStringLiteral("[SEM ALTERACAO]");
            case ports::ImportFileStatus::NoValidRows:
                return QStringLiteral("[SEM LINHAS VALIDAS]");
            case ports::ImportFileStatus::Ignored:
                return QStringLiteral("[IGNORADO]");
            case ports::ImportFileStatus::Rejected:
                return QStringLiteral("[REJEITADO]");
            case ports::ImportFileStatus::Failed:
                return QStringLiteral("[FALHOU]");
            case ports::ImportFileStatus::Canceled:
                return QStringLiteral("[CANCELADO]");
            }
            return QStringLiteral("[?]");
        }

        // One report line per file, shared by the dialog and the activity journal.
        QStringList fileReportColumns(const ports::ImportFileResult& file) {
            QStringList facts;
            if (file.inserts > 0) {
                facts.push_back(counted(file.inserts, QStringLiteral("SSA nova"),
                                        QStringLiteral("SSAs novas")));
            }
            if (file.updates > 0) {
                facts.push_back(counted(file.updates, QStringLiteral("SSA atualizada"),
                                        QStringLiteral("SSAs atualizadas")));
            }
            if (file.verified > 0) {
                facts.push_back(counted(file.verified, QStringLiteral("SSA verificada"),
                                        QStringLiteral("SSAs verificadas")));
            }
            if (file.unchangedRows > 0) {
                facts.push_back(counted(file.unchangedRows, QStringLiteral("SSA sem alteracao"),
                                        QStringLiteral("SSAs sem alteracao")));
            }
            if (file.invalidRows > 0) {
                facts.push_back(counted(file.invalidRows, QStringLiteral("linha invalida"),
                                        QStringLiteral("linhas invalidas")));
            }
            if (file.conflicts > 0) {
                facts.push_back(counted(file.conflicts, QStringLiteral("conflito"),
                                        QStringLiteral("conflitos")));
            }
            QString result;
            const bool applied = file.status == ports::ImportFileStatus::Applied ||
                                 file.status == ports::ImportFileStatus::NoChanges;
            if (applied) {
                if (file.derivadas) {
                    facts = {file.status == ports::ImportFileStatus::Applied
                                 ? QStringLiteral("derivadas sincronizadas")
                                 : QStringLiteral("derivadas sem alteracao"),
                             counted(file.derivadas->acceptedEdges,
                                     QStringLiteral("ligacao aceita"),
                                     QStringLiteral("ligacoes aceitas"))};
                    if (file.status == ports::ImportFileStatus::NoChanges) {
                        facts.back() =
                            counted(file.derivadas->acceptedEdges, QStringLiteral("ligacao"),
                                    QStringLiteral("ligacoes"));
                    }
                    if (file.status == ports::ImportFileStatus::Applied ||
                        file.derivadas->droppedEdges > 0) {
                        facts.push_back(counted(file.derivadas->droppedEdges,
                                                QStringLiteral("descartada"),
                                                QStringLiteral("descartadas")));
                    }
                }
                result = (facts.empty() ? QStringLiteral("sem alteracoes")
                                        : facts.join(QStringLiteral("; ")));
            } else {
                std::string reason = file.reason;
                if (reason.empty() && file.status == ports::ImportFileStatus::NoValidRows) {
                    reason = "no_valid_rows";
                } else if (reason.empty() && file.status == ports::ImportFileStatus::Canceled) {
                    reason = "canceled";
                }
                result = fileReason(reason);
                if (!facts.empty()) {
                    result += QStringLiteral(" (") + facts.join(QStringLiteral("; ")) +
                              QStringLiteral(")");
                }
            }
            return {fileStatusTag(file.status),
                    QString::fromStdString(file.source),
                    result,
                    file.sizeBytes > 0
                        ? QLocale{QLocale::Portuguese, QLocale::Brazil}.formattedDataSize(
                              static_cast<qint64>(file.sizeBytes))
                        : QStringLiteral("-"),
                    file.duration.count() > 0 ? seconds(file.duration.count())
                                              : QStringLiteral("-"),
                    QString::fromStdString(file.sourceModified)};
        }

        // Every counter of the run, including those the status bar message leaves out.
        QString importSummaryLine(const ports::ImportSummary& summary, const qint64 elapsedMs) {
            const QStringList facts{
                counted(summary.discovered, QStringLiteral("arquivo examinado"),
                        QStringLiteral("arquivos examinados")),
                counted(summary.accepted, QStringLiteral("aplicado"), QStringLiteral("aplicados")),
                counted(summary.ignored, QStringLiteral("ignorado"), QStringLiteral("ignorados")),
                counted(summary.rejected, QStringLiteral("rejeitado"),
                        QStringLiteral("rejeitados")),
                counted(summary.failed, QStringLiteral("falhou"), QStringLiteral("falharam")),
                counted(summary.pending, QStringLiteral("pendente"), QStringLiteral("pendentes")),
                counted(summary.inserts, QStringLiteral("SSA nova"), QStringLiteral("SSAs novas")),
                counted(summary.updates, QStringLiteral("SSA atualizada"),
                        QStringLiteral("SSAs atualizadas")),
                counted(summary.verified, QStringLiteral("SSA verificada"),
                        QStringLiteral("SSAs verificadas")),
                counted(summary.unchangedRows, QStringLiteral("SSA sem alteracao"),
                        QStringLiteral("SSAs sem alteracao")),
                counted(summary.validRows, QStringLiteral("linha valida"),
                        QStringLiteral("linhas validas")),
                // Only a row without a valid number is dropped; the other two are kept SSAs.
                counted(summary.invalidRows, QStringLiteral("linha descartada sem numero valido"),
                        QStringLiteral("linhas descartadas sem numero valido")),
                counted(summary.invalidDescriptionRows, QStringLiteral("SSA sem descricao"),
                        QStringLiteral("SSAs sem descricao")),
                counted(summary.invalidDateRows, QStringLiteral("SSA sem data de cadastro"),
                        QStringLiteral("SSAs sem data de cadastro")),
                counted(summary.skippedRows, QStringLiteral("linha pulada"),
                        QStringLiteral("linhas puladas")),
                counted(summary.duplicateRows, QStringLiteral("linha duplicada"),
                        QStringLiteral("linhas duplicadas")),
                counted(summary.conflicts, QStringLiteral("conflito"), QStringLiteral("conflitos")),
                counted(summary.consolidated, QStringLiteral("arquivo consolidado"),
                        QStringLiteral("arquivos consolidados")),
                counted(summary.preserved, QStringLiteral("arquivo preservado"),
                        QStringLiteral("arquivos preservados")),
                QStringLiteral("duracao ") + seconds(elapsedMs)};
            return QStringLiteral("Resumo: ") + facts.join(QStringLiteral("; "));
        }

    } // namespace

    WorkflowCommandViewModel::WorkflowCommandViewModel(
        std::shared_ptr<application::SsaWorkflowService> workflows, QObject* parent)
        : QObject(parent), runner_(std::move(workflows), this), samRefreshTimer_(this) {
        connect(&runner_, &WorkflowCommandRunner::stateChanged, this,
                &WorkflowCommandViewModel::handleRunnerStateChanged);
        connect(&runner_, &WorkflowCommandRunner::finished, this,
                &WorkflowCommandViewModel::applyResult);
        connect(&runner_, &WorkflowCommandRunner::progressReported, this,
                &WorkflowCommandViewModel::handleProgress);
        connect(&samRefreshTimer_, &QTimer::timeout, this,
                &WorkflowCommandViewModel::refreshSamNow);
    }

    bool WorkflowCommandViewModel::saveReport(const QUrl& file, const QString& text) const {
        return file.isLocalFile() && writeTextFileAtomically(file.toLocalFile(), text);
    }

    QRect WorkflowCommandViewModel::availableWindowGeometry(QWindow* window) const {
        if (window == nullptr || window->screen() == nullptr) {
            qWarning() << "WorkflowCommandViewModel::availableWindowGeometry: window has no screen";
            return {};
        }
        const auto margins = window->frameMargins();
        return window->screen()->availableGeometry().adjusted(margins.left(), margins.top(),
                                                              -margins.right(), -margins.bottom());
    }

    QString WorkflowCommandViewModel::lastMessage() const {
        return lastMessage_;
    }

    bool WorkflowCommandViewModel::lastSucceeded() const {
        return lastSucceeded_;
    }

    bool WorkflowCommandViewModel::lastWarning() const {
        return lastWarning_;
    }

    bool WorkflowCommandViewModel::lastCanceled() const {
        return lastCanceled_;
    }

    bool WorkflowCommandViewModel::lastDataChanged() const {
        return lastDataChanged_;
    }

    bool WorkflowCommandViewModel::running() const {
        return running_;
    }

    bool WorkflowCommandViewModel::canceling() const {
        return canceling_;
    }

    bool WorkflowCommandViewModel::canCancel() const {
        return runner_.canCancel();
    }

    WorkflowCommandViewModel::OperationMessages
    WorkflowCommandViewModel::messagesForCurrentOperation() const {
        switch (operation_) {
        case Operation::Rescan:
            return {tr("Reescaneando dados..."), tr("Reescaneamento concluido"),
                    tr("Falha ao reescanear dados"), tr("Reescaneamento cancelado")};
        case Operation::ImportExternalFiles:
            return {tr("Importando arquivos..."), tr("Importacao concluida"),
                    tr("Falha ao importar arquivos"), tr("Importacao cancelada")};
        case Operation::ImportDerivations:
            return {tr("Importando derivadas..."), tr("Importacao de derivadas concluida"),
                    tr("Falha ao importar derivadas"), tr("Importacao de derivadas cancelada")};
        case Operation::CleanOrphanDerivations:
            return {tr("Limpando referencias orfas..."),
                    tr("Limpeza de referencias orfas concluida"),
                    tr("Falha ao limpar referencias orfas"), tr("Limpeza cancelada")};
        case Operation::CompactDatabase:
            return {tr("Compactando banco..."), tr("Banco compactado"),
                    tr("Falha ao compactar banco"), tr("Compactacao cancelada")};
        case Operation::SamRefresh:
            return {tr("Atualizando dados do SAM..."), tr("Atualizacao do SAM concluida"),
                    tr("Falha ao atualizar dados do SAM"), tr("Atualizacao do SAM cancelada")};
        }
        return {tr("Reescaneando dados..."), tr("Reescaneamento concluido"),
                tr("Falha ao reescanear dados"), tr("Reescaneamento cancelado")};
    }

    QString WorkflowCommandViewModel::runningMessage() const {
        return canceling_ ? tr("Cancelando...") : messagesForCurrentOperation().running;
    }

    QString WorkflowCommandViewModel::successMessage() const {
        return messagesForCurrentOperation().success;
    }

    QString WorkflowCommandViewModel::failureMessage() const {
        return messagesForCurrentOperation().failure;
    }

    bool WorkflowCommandViewModel::samRefreshEnabled() const {
        return samRefreshEnabled_;
    }

    bool WorkflowCommandViewModel::samAutoRefreshEnabled() const {
        return samAutoRefreshEnabled_;
    }

    int WorkflowCommandViewModel::samIntervalMinutes() const {
        return samIntervalMinutes_;
    }

    QString WorkflowCommandViewModel::samScrapReportRoot() const {
        return samScrapReportRoot_;
    }

    QString WorkflowCommandViewModel::samCaFile() const {
        return samCaFile_;
    }

    QString WorkflowCommandViewModel::samBaseUrl() const {
        return samBaseUrl_;
    }

    QString WorkflowCommandViewModel::samExecutorSectors() const {
        return samExecutorSectors_;
    }

    QString WorkflowCommandViewModel::samScope() const {
        return samScope_;
    }

    int WorkflowCommandViewModel::importRowsPerChunk() const {
        return importRowsPerChunk_;
    }

    int WorkflowCommandViewModel::importSqliteBusyWaitMs() const {
        return importSqliteBusyWaitMs_;
    }

    void
    WorkflowCommandViewModel::applyPreferences(const ports::UserPreferencesSnapshot& snapshot) {
        const auto& preferences = snapshot.samRefresh;
        samRefreshEnabled_ = preferences.enabled;
        samAutoRefreshEnabled_ = preferences.autoRefreshEnabled;
        samIntervalMinutes_ = std::clamp(preferences.intervalMinutes, 1, 30'000);
        samScrapReportRoot_ = QString::fromStdString(preferences.scrapReportRoot);
        samCaFile_ = QString::fromStdString(preferences.caFile);
        samBaseUrl_ = QString::fromStdString(preferences.baseUrl);
        samExecutorSectors_ = QString::fromStdString(preferences.executorSectors);
        samScope_ = QString::fromStdString(preferences.scope);
        importRowsPerChunk_ =
            std::clamp(snapshot.importExecution.rowsPerChunk, 1,
                       ports::ImportExecutionPreferencesSnapshot::kMaxRowsPerChunk);
        const auto busyWait =
            std::clamp(snapshot.importExecution.sqliteBusyWaitMs, 0,
                       ports::ImportExecutionPreferencesSnapshot::kMaxSqliteBusyWaitMs);
        importSqliteBusyWaitMs_ =
            busyWait -
            busyWait % ports::ImportExecutionPreferencesSnapshot::kSqliteBusyRetryGranularityMs;
        syncSamRefreshTimer();
        emit samRefreshSettingsChanged();
        emit importExecutionSettingsChanged();
    }

    void
    WorkflowCommandViewModel::writePreferences(ports::UserPreferencesSnapshot& snapshot) const {
        snapshot.samRefresh.enabled = samRefreshEnabled_;
        snapshot.samRefresh.autoRefreshEnabled = samAutoRefreshEnabled_;
        snapshot.samRefresh.intervalMinutes = samIntervalMinutes_;
        snapshot.samRefresh.scrapReportRoot = samScrapReportRoot_.toStdString();
        snapshot.samRefresh.caFile = samCaFile_.toStdString();
        snapshot.samRefresh.baseUrl = samBaseUrl_.toStdString();
        snapshot.samRefresh.executorSectors = samExecutorSectors_.toStdString();
        snapshot.samRefresh.scope = samScope_.toStdString();
        snapshot.importExecution.rowsPerChunk = importRowsPerChunk_;
        snapshot.importExecution.sqliteBusyWaitMs = importSqliteBusyWaitMs_;
    }

    void WorkflowCommandViewModel::importExternalFiles(const QVariantList& selectedFiles) {
        if (runner_.running()) {
            return;
        }

        operation_ = Operation::ImportExternalFiles;
        std::vector<QString> files;
        const auto parseError = localFilePathsFromUrls(selectedFiles, files);
        if (parseError == FileSelectionError::EmptySelection) {
            setResult(tr("Falha ao importar arquivos: nenhum arquivo selecionado"), false);
            return;
        }
        if (parseError == FileSelectionError::NonLocalFile) {
            setResult(tr("Falha ao importar arquivos: apenas arquivos locais sao suportados"),
                      false);
            return;
        }
        startProgressSession(tr("Importacao em andamento"));
        runner_.importExternalFiles(files, importExecutionOptions());
    }

    void WorkflowCommandViewModel::rescanIncremental() {
        startRescan(ports::RescanMode::Incremental);
    }

    void WorkflowCommandViewModel::importDerivations(const QVariantList& selectedFiles) {
        if (runner_.running()) {
            return;
        }

        operation_ = Operation::ImportDerivations;
        std::vector<QString> files;
        const auto parseError = localFilePathsFromUrls(selectedFiles, files);
        if (parseError == FileSelectionError::EmptySelection) {
            setResult(tr("Falha ao importar derivadas: nenhum arquivo selecionado"), false);
            return;
        }
        if (parseError == FileSelectionError::NonLocalFile) {
            setResult(tr("Falha ao importar derivadas: apenas arquivos locais sao suportados"),
                      false);
            return;
        }
        startProgressSession(tr("Importacao de derivadas em andamento"));
        runner_.importDerivations(files, importExecutionOptions());
    }

    bool WorkflowCommandViewModel::legacyDerivadasConverterAvailable() {
        try {
            return runner_.legacySpreadsheetConverterAvailable();
        } catch (const std::exception& error) {
            qWarning() << "WorkflowCommandViewModel::legacyDerivadasConverterAvailable:"
                       << error.what();
            setResult(
                tr("Falha ao verificar conversor XLS: %1").arg(QString::fromUtf8(error.what())),
                false);
        } catch (...) {
            qWarning()
                << "WorkflowCommandViewModel::legacyDerivadasConverterAvailable: unknown exception";
            setResult(tr("Falha ao verificar conversor XLS: erro desconhecido"), false);
        }
        return false;
    }

    void WorkflowCommandViewModel::rescanFull() {
        startRescan(ports::RescanMode::Full);
    }

    void WorkflowCommandViewModel::cleanOrphanDerivations() {
        if (runner_.running()) {
            return;
        }
        operation_ = Operation::CleanOrphanDerivations;
        runner_.cleanOrphanDerivations();
    }

    void WorkflowCommandViewModel::compactDatabase() {
        if (runner_.running()) {
            return;
        }
        operation_ = Operation::CompactDatabase;
        runner_.compactDatabase();
    }

    void WorkflowCommandViewModel::refreshSamNow() {
        if (runner_.running()) {
            return;
        }
        operation_ = Operation::SamRefresh;
        runner_.refreshSam(samRefreshRequest());
    }

    void WorkflowCommandViewModel::cancel() {
        runner_.cancel();
    }

    void WorkflowCommandViewModel::setSamRefreshEnabled(const bool enabled) {
        if (samRefreshEnabled_ == enabled) {
            return;
        }
        samRefreshEnabled_ = enabled;
        syncSamRefreshTimer();
        emit samRefreshSettingsChanged();
        emit preferencesSaveRequested();
    }

    void WorkflowCommandViewModel::setSamAutoRefreshEnabled(const bool enabled) {
        if (samAutoRefreshEnabled_ == enabled) {
            return;
        }
        samAutoRefreshEnabled_ = enabled;
        syncSamRefreshTimer();
        emit samRefreshSettingsChanged();
        emit preferencesSaveRequested();
    }

    void WorkflowCommandViewModel::setSamIntervalMinutes(const int minutes) {
        const auto value = std::clamp(minutes, 1, 30'000);
        if (samIntervalMinutes_ == value) {
            return;
        }
        samIntervalMinutes_ = value;
        syncSamRefreshTimer();
        emit samRefreshSettingsChanged();
        emit preferencesSaveRequested();
    }

    void WorkflowCommandViewModel::setSamTextSetting(QString& target, const QString& value) {
        if (target == value) {
            return;
        }
        target = value;
        emit samRefreshSettingsChanged();
        emit preferencesSaveRequested();
    }

    void WorkflowCommandViewModel::setSamScrapReportRoot(const QString& path) {
        setSamTextSetting(samScrapReportRoot_, path.trimmed());
    }

    void WorkflowCommandViewModel::setSamCaFile(const QString& path) {
        setSamTextSetting(samCaFile_, path.trimmed());
    }

    void WorkflowCommandViewModel::setSamBaseUrl(const QString& url) {
        setSamTextSetting(samBaseUrl_, url.trimmed());
    }

    void WorkflowCommandViewModel::setSamExecutorSectors(const QString& sectors) {
        setSamTextSetting(samExecutorSectors_, sectors.trimmed());
    }

    void WorkflowCommandViewModel::setSamScope(const QString& scope) {
        setSamTextSetting(samScope_, scope.trimmed());
    }

    void WorkflowCommandViewModel::setImportRowsPerChunk(const int rows) {
        const auto value =
            std::clamp(rows, 1, ports::ImportExecutionPreferencesSnapshot::kMaxRowsPerChunk);
        if (importRowsPerChunk_ == value) {
            return;
        }
        importRowsPerChunk_ = value;
        emit importExecutionSettingsChanged();
        emit preferencesSaveRequested();
    }

    void WorkflowCommandViewModel::setImportSqliteBusyWaitMs(const int milliseconds) {
        const auto clamped = std::clamp(
            milliseconds, 0, ports::ImportExecutionPreferencesSnapshot::kMaxSqliteBusyWaitMs);
        const auto value =
            clamped -
            clamped % ports::ImportExecutionPreferencesSnapshot::kSqliteBusyRetryGranularityMs;
        if (importSqliteBusyWaitMs_ == value) {
            return;
        }
        importSqliteBusyWaitMs_ = value;
        emit importExecutionSettingsChanged();
        emit preferencesSaveRequested();
    }

    void WorkflowCommandViewModel::syncSamRefreshTimer() {
        samRefreshTimer_.setInterval(samIntervalMinutes_ * 60'000);
        if (samRefreshEnabled_ && samAutoRefreshEnabled_) {
            samRefreshTimer_.start();
        } else {
            samRefreshTimer_.stop();
        }
    }

    ports::SamRefreshRequest WorkflowCommandViewModel::samRefreshRequest() const {
        ports::SamRefreshRequest request;
        request.enabled = samRefreshEnabled_;
        request.scrapReportRoot = qt::toFileSystemPath(samScrapReportRoot_);
        request.caFile = qt::toFileSystemPath(samCaFile_);
        request.baseUrl = samBaseUrl_.toStdString();
        const auto sectors = samExecutorSectors_.split(',', Qt::SkipEmptyParts);
        request.executorSectors.reserve(static_cast<std::size_t>(sectors.size()));
        for (const auto& sector : sectors) {
            request.executorSectors.push_back(sector.trimmed().toStdString());
        }
        request.scope = samScope_.toStdString();
        request.intervalMinutes = samIntervalMinutes_;
        request.rowsPerChunk = static_cast<std::size_t>(importRowsPerChunk_);
        request.sqliteBusyWait = std::chrono::milliseconds{importSqliteBusyWaitMs_};
        return request;
    }

    ports::ImportExecutionOptions WorkflowCommandViewModel::importExecutionOptions() const {
        ports::ImportExecutionOptions options;
        options.rowsPerChunk = static_cast<std::size_t>(importRowsPerChunk_);
        options.sqliteBusyWait = std::chrono::milliseconds{importSqliteBusyWaitMs_};
        return options;
    }

    void WorkflowCommandViewModel::startRescan(const ports::RescanMode mode) {
        if (runner_.running()) {
            return;
        }
        operation_ = Operation::Rescan;
        startProgressSession(tr("Reescaneamento em andamento"));
        runner_.rescan(mode, importExecutionOptions());
    }

    void WorkflowCommandViewModel::startProgressSession(const QString& operationLabel) {
        progressSessionActive_ = true;
        progressPercentage_ = 0;
        progressCurrentFile_ = 0;
        progressTotalFiles_ = 0;
        progressFileName_.clear();
        progressSessionTimer_.start();
        qCInfo(workflowJournal).noquote() << "Inicio:" << operationLabel;
        emit progressSessionStarted(operationLabel);
    }

    void WorkflowCommandViewModel::handleProgress(const ports::WorkflowProgress& progress) {
        if (!progressSessionActive_) {
            return;
        }
        progressPercentage_ = progress.percentage;
        progressCurrentFile_ = progress.currentFile;
        progressTotalFiles_ = progress.totalFiles;
        progressFileName_ = QString::fromStdString(progress.fileName);
        if (progress.stage == ports::WorkflowProgressStage::Completed) {
            return;
        }
        const auto status = QString::fromStdString(progress.status);
        emit progressChanged(progressPercentage_, status, static_cast<int>(progressCurrentFile_),
                             static_cast<int>(progressTotalFiles_), progressFileName_);
        auto line = status;
        const auto detail = QString::fromStdString(progress.detail);
        if (!detail.isEmpty()) {
            line = line.isEmpty() ? detail : line + QStringLiteral(": ") + detail;
        }
        if (line.isEmpty()) {
            return;
        }
        if (progress.level == ports::WorkflowProgressLevel::Information) {
            emit progressOutputLine(line);
        } else {
            emit progressErrorLine(line);
        }
    }

    void WorkflowCommandViewModel::finishProgressSession(const ports::WorkflowResult& result,
                                                         const QString& message,
                                                         const bool canceled) {
        if (!progressSessionActive_) {
            return;
        }
        progressSessionActive_ = false;
        if (result.ok()) {
            progressPercentage_ = 100;
        }
        emit progressChanged(progressPercentage_, message, static_cast<int>(progressCurrentFile_),
                             static_cast<int>(progressTotalFiles_), progressFileName_);
        bool terminalDetailEmitted = false;
        QStringList deferredErrorLines;
        if (result.importSummary.has_value()) {
            const QStringList headings{QStringLiteral("Status"),    QStringLiteral("Arquivo"),
                                       QStringLiteral("Resultado"), QStringLiteral("Tamanho"),
                                       QStringLiteral("Tempo"),     QStringLiteral("Modificado")};
            std::array<qsizetype, 6> widths{};
            QList<QStringList> rows{headings};
            for (const auto& file : result.importSummary->files) {
                rows.push_back(fileReportColumns(file));
            }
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
            if (!result.importSummary->files.empty()) {
                emit progressOutputLine(rows.front().join(QStringLiteral(" | ")));
            }
            qsizetype rowIndex = 1;
            for (const auto& file : result.importSummary->files) {
                const auto line = rows[rowIndex++].join(QStringLiteral(" | "));
                qCInfo(workflowJournal).noquote() << line;
                if (file.status == ports::ImportFileStatus::Ignored ||
                    file.status == ports::ImportFileStatus::Rejected ||
                    file.status == ports::ImportFileStatus::Failed) {
                    deferredErrorLines.push_back(line);
                    terminalDetailEmitted = true;
                } else {
                    emit progressOutputLine(line);
                }
            }
            const auto summaryLine =
                importSummaryLine(*result.importSummary, progressSessionTimer_.elapsed());
            qCInfo(workflowJournal).noquote() << summaryLine;
            emit progressOutputLine(summaryLine);
        }
        for (const auto& line : deferredErrorLines) {
            emit progressErrorLine(line);
        }
        const auto diagnostic = QString::fromStdString(result.diagnostic);
        if (!diagnostic.isEmpty()) {
            emit progressErrorLine(diagnostic);
            terminalDetailEmitted = true;
        }
        if (!terminalDetailEmitted && (!result.ok() || canceled || result.warning)) {
            emit progressErrorLine(message);
        }
        const auto messages = messagesForCurrentOperation();
        QString title = canceled      ? messages.canceled
                        : result.ok() ? messages.success
                                      : messages.failure;
        if (result.ok() && result.warning) {
            const bool partial =
                result.importSummary.has_value() &&
                (result.importSummary->rejected > 0 || result.importSummary->failed > 0);
            if (partial) {
                title.replace(QStringLiteral(" concluida"), QStringLiteral(" parcial concluida"));
                title.replace(QStringLiteral(" concluido"), QStringLiteral(" parcial concluido"));
            } else {
                title += QStringLiteral(" com avisos");
            }
        }
        qCInfo(workflowJournal).noquote()
            << "Fim:" << title << "-" << message << "-" << seconds(progressSessionTimer_.elapsed());
        emit progressSessionFinished(result.ok(), canceled, title, message);
    }

    void WorkflowCommandViewModel::applyResult(const ports::WorkflowResult& result) {
        // A failed or canceled import may have committed earlier blocks.
        const bool committedRows = result.importSummary.has_value() &&
                                   result.importSummary->inserts + result.importSummary->updates +
                                           result.importSummary->verified >
                                       0;
        // Only an explicit NoChanges keeps the grid: a success may change data outside the SSA
        // counters (derivadas, analytics snapshots, reset, cleanup).
        const bool dataChanged =
            result.ok() ? result.status != ports::WorkflowStatus::NoChanges : committedRows;
        if (result.status == ports::WorkflowStatus::Canceled) {
            const auto message = messagesForCurrentOperation().canceled;
            finishProgressSession(result, message, true);
            emit logEntryRequested(QStringLiteral("Warning"), QStringLiteral("Workflow"), message,
                                   QString::fromStdString(result.diagnostic));
            setResult(message, false, false, true, dataChanged);
            return;
        }
        if (result.ok()) {
            const auto message =
                importResultMessage(result, successMessage(), progressSessionActive_);
            finishProgressSession(result, message, false);
            emit logEntryRequested(
                result.warning ? QStringLiteral("Warning") : QStringLiteral("Info"),
                QStringLiteral("Workflow"), QString::fromStdString(result.message),
                QString::fromStdString(result.diagnostic));
            setResult(message, true, result.warning, false, dataChanged);
            return;
        }
        const auto message = importResultMessage(result, failureMessage(), progressSessionActive_);
        finishProgressSession(result, message, false);
        emit logEntryRequested(QStringLiteral("Error"), QStringLiteral("Workflow"),
                               QString::fromStdString(result.message),
                               QString::fromStdString(result.diagnostic));
        setResult(message, false, false, false, dataChanged);
    }

    void
    WorkflowCommandViewModel::handleRunnerStateChanged(const WorkflowCommandRunner::State state) {
        const bool running = state != WorkflowCommandRunner::State::Idle;
        const bool canceling = state == WorkflowCommandRunner::State::Canceling;
        if (running_ != running) {
            running_ = running;
            emit runningChanged();
        }
        canceling_ = canceling;
        emit stateChanged();
    }

    void WorkflowCommandViewModel::setResult(QString message, const bool succeeded,
                                             const bool warning, const bool canceled,
                                             const bool dataChanged) {
        lastMessage_ = std::move(message);
        lastSucceeded_ = succeeded;
        lastWarning_ = warning;
        lastCanceled_ = canceled;
        lastDataChanged_ = dataChanged;
        emit lastResultChanged();
    }

} // namespace ssa::presentation
