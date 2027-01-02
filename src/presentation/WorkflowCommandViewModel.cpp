// Implementation of WorkflowCommandViewModel: operation messages, progress session and reports.
#include "presentation/WorkflowCommandViewModel.h"

#include "ports/ISamActionLog.h"
#include "ports/WorkflowCodes.h"
#include "presentation/BackgroundTask.h"
#include "qt/FilesystemPath.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDebug>
#include <QDir>
#include <QLocale>
#include <QLoggingCategory>
#include <QScreen>
#include <QStandardPaths>
#include <QStringList>
#include <QUrl>
#include <QVariantMap>

#include <algorithm>
#include <array>
#include <exception>
#include <optional>
#include <ranges>
#include <string_view>
#include <utility>
#include <vector>

namespace ssa::presentation {

    namespace {

        namespace reasons = ports::import_reason;

        // Activity journal: Info lines reach logs/ssa.log only (see DesktopLogSink).
        Q_LOGGING_CATEGORY(workflowJournal, "ssa.workflow")

        // Relations that would leave named in the replacement preview; the rest only counted.
        constexpr std::size_t kReplacementSampleSize = 20;

        // Texts of the Status column of the file report; WorkflowProgressDialog.qml sizes the
        // column by them (statusTexts). Owner 2026-12-24 (P204): a sheet that is not of SSA is
        // "Ignorado", no error of the import.
        constexpr QLatin1StringView kStatusOk{"OK"};
        constexpr QLatin1StringView kStatusIgnored{"Ignorado"};
        constexpr QLatin1StringView kStatusError{"Erro"};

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
                return QStringLiteral("consolida\u00E7\u00E3o cancelada");
            }
            return QString::fromStdString(detail);
        }

        // Owner 2026-12-17 (P185): who holds the lock. This program itself
        // (another task of it) must never be sent to the Task Manager.
        QString lockHolderNote(const std::string& message) {
            const auto pid = ports::lock_failure::holderPid(message);
            if (pid <= 0) {
                return {};
            }
            if (pid == QCoreApplication::applicationPid()) {
                return QStringLiteral(" Quem segura a trava \u00E9 este programa (outra tarefa "
                                      "dele).");
            }
            return QStringLiteral(" Quem segura a trava \u00E9 o processo %1; se ele n\u00E3o "
                                  "responder, feche-o no Gerenciador de Tarefas.")
                .arg(pid);
        }

        // Lock review 2026-12-17 (P1-3): what the user can do when an import, SAM import or rescan
        // cannot take its locks, and who holds them. Empty for any other result.
        QString lockFailureText(const std::string& message) {
            namespace codes = ports::lock_failure;
            if (message.starts_with(codes::kImportRunning)) {
                return QStringLiteral(
                           "Outra importa\u00E7\u00E3o ou reescaneamento j\u00E1 est\u00E1 "
                           "em andamento. Espere terminar e tente de novo.") +
                       lockHolderNote(message);
            }
            if (message.starts_with(codes::kDatabaseWriteLock)) {
                return QStringLiteral(
                           "O banco est\u00E1 em uso por outra grava\u00E7\u00E3o (este programa "
                           "ou "
                           "outra c\u00F3pia aberta). Espere terminar e tente de novo.") +
                       lockHolderNote(message);
            }
            if (message.starts_with(codes::kDatabaseBusy)) {
                return QStringLiteral(
                    "O banco est\u00E1 em uso: outro programa grava nele agora (a vers\u00E3o "
                    "em Python ou um editor de SQLite). Feche-o e tente de novo.");
            }
            if (message.starts_with(codes::kImportLockUnavailable)) {
                return QStringLiteral(
                    "N\u00E3o foi poss\u00EDvel criar a trava da "
                    "importa\u00E7\u00E3o (permiss\u00E3o ou disco); veja o log.");
            }
            // Design choice 2026-12-24: the text of the import lock above.
            if (message.starts_with(codes::kDatabaseLockUnavailable)) {
                return QStringLiteral("N\u00E3o foi poss\u00EDvel criar a trava do banco "
                                      "(permiss\u00E3o ou disco); veja o log.");
            }
            return {};
        }

        // Why HoldTheDoor held a SAM refresh and when the next one may start. Empty for any other
        // result.
        QString samHeldText(const std::string& message) {
            namespace codes = ports::sam_hold;
            const auto next = codes::nextAt(message);
            if (!next) {
                return {};
            }
            // The next whole minute: the time shown is never too early.
            constexpr qint64 kSecondsPerMinute = 60;
            const auto at = QDateTime::fromSecsSinceEpoch(
                (next->time_since_epoch().count() + kSecondsPerMinute - 1) / kSecondsPerMinute *
                kSecondsPerMinute);
            const auto time =
                at.toString(at.date() == QDate::currentDate() ? QStringLiteral("HH:mm")
                                                              : QStringLiteral("dd/MM HH:mm"));
            if (message.starts_with(codes::kAnotherRunning)) {
                return QStringLiteral("Outra atualiza\u00E7\u00E3o do SAM est\u00E1 em andamento. "
                                      "Espere terminar e tente de novo.");
            }
            if (message.starts_with(codes::kTooSoon)) {
                return QStringLiteral("Espera entre atualiza\u00E7\u00F5es do SAM. Pr\u00F3xima "
                                      "a partir de %1.")
                    .arg(time);
            }
            if (message.starts_with(codes::kAfterFailure)) {
                return QStringLiteral("O SAM falhou ou demorou. Nova tentativa a partir de %1.")
                    .arg(time);
            }
            if (message.starts_with(codes::kDailyLimit)) {
                return QStringLiteral("Limite de atualiza\u00E7\u00F5es do SAM em 24 horas. "
                                      "Pr\u00F3xima a partir de %1.")
                    .arg(time);
            }
            return {};
        }

        // Owner 2026-12-24 (P204): an import that applied files and failed on others is told as
        // partial, not as a failure of the whole run; "Falha" is left for a run that applied
        // nothing. The port and the command line still answer Failed.
        bool appliedInPart(const ports::WorkflowResult& result) {
            return result.status == ports::WorkflowStatus::Failed &&
                   result.importSummary.has_value() && result.importSummary->accepted > 0 &&
                   result.importSummary->failed > 0;
        }

        // The success text of a run that left files out (partial) or only warned.
        QString qualifiedSuccess(QString text, const bool partial) {
            if (!partial) {
                return text + QStringLiteral(" com avisos");
            }
            text.replace(QStringLiteral(" conclu\u00EDda"),
                         QStringLiteral(" parcial conclu\u00EDda"));
            text.replace(QStringLiteral(" conclu\u00EDdo"),
                         QStringLiteral(" parcial conclu\u00EDdo"));
            return text;
        }

        // Owner 2026-12-24 (P204): which SSA and which files are behind "aberta mais nova que
        // STE/SCA". "Aberta" there is every situation but STE and SCA, an empty one and SCC
        // included (SsaImportPolicy::isOpenAfterTerminal), so the line tells the situation and
        // does not call it open. It ends with the situation the SSA is left with, which a newer
        // terminal row may have decided; a situation the import could not read when the run
        // ended is left out. Design choice: the wording.
        QString openAfterTerminalText(const ports::ImportOpenAfterTerminal& example) {
            const auto file = [](const std::string& name) {
                return name.empty() ? QStringLiteral("arquivo sem nome")
                                    : QString::fromStdString(name);
            };
            const auto situation = example.openSituation.empty()
                                       ? QStringLiteral("vazia")
                                       : QString::fromStdString(example.openSituation);
            const auto line =
                QStringLiteral("SSA %1: %2 traz a situa\u00E7\u00E3o %3, com data posterior "
                               "\u00E0 de %4, que trouxe %5")
                    .arg(QString::fromStdString(example.ssa), file(example.openFile), situation,
                         file(example.terminalFile),
                         QString::fromStdString(example.terminalSituation));
            return example.finalSituation.empty()
                       ? line
                       : line + QStringLiteral("; vale %1")
                                    .arg(QString::fromStdString(example.finalSituation));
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
            if (appliedInPart(result) || (result.ok() && result.warning)) {
                prefix =
                    qualifiedSuccess(std::move(prefix), summary.rejected > 0 || summary.failed > 0);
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
                facts.push_back(counted(summary.unchangedRows,
                                        QStringLiteral("SSA sem altera\u00E7\u00E3o"),
                                        QStringLiteral("SSAs sem altera\u00E7\u00E3o")));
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
            if (reason == reasons::kHeaderNotRecognized) {
                return QStringLiteral("cabe\u00E7alho SSA n\u00E3o reconhecido; planilha ignorada");
            }
            if (reason == reasons::kDamagedWorkbook) {
                return QStringLiteral("planilha danificada (n\u00E3o abre); ignorada e preservada");
            }
            if (reason == reasons::kRequiredColumnsMissing) {
                return QStringLiteral("colunas obrigat\u00F3rias ausentes");
            }
            if (reason == reasons::kAmbiguousHeaders) {
                return QStringLiteral("cabe\u00E7alhos amb\u00EDguos");
            }
            if (reason == reasons::kDuplicateConflict) {
                return QStringLiteral("conflito entre linhas duplicadas");
            }
            if (reason == reasons::kNoValidRows) {
                return QStringLiteral("nenhuma linha v\u00E1lida");
            }
            if (reason == reasons::kSamRejected) {
                return QStringLiteral("arquivo rejeitado pelo SAM");
            }
            if (reason == reasons::kBatchRejected) {
                return QStringLiteral("lote revertido por erro em outro arquivo");
            }
            if (reason == reasons::kOperationFailed) {
                return QStringLiteral("falha operacional");
            }
            if (reason == reasons::kCanceled) {
                return QStringLiteral("opera\u00E7\u00E3o cancelada");
            }
            // Design choice 2026-12-24: these two showed the code.
            if (reason == reasons::kSourceInUse) {
                return QStringLiteral("arquivo aberto em outro programa; feche-o e importe de "
                                      "novo");
            }
            if (reason == reasons::kSourceChangedDuringRead) {
                return QStringLiteral("arquivo alterado durante a leitura; importe de novo");
            }
            return QString::fromStdString(reason);
        }

        QString seconds(const qint64 milliseconds) {
            static const QLocale locale{QLocale::Portuguese, QLocale::Brazil};
            return locale.toString(static_cast<double>(milliseconds) / 1000.0, 'f', 1) +
                   QStringLiteral(" s");
        }

        // Owner 2026-12-17 (P184 "b"): an SSA in SCC, ASE or ADI without data_cadastro stays in
        // the summary count but is no warning of its file.
        std::size_t warnedNoDateRows(const ports::ImportFileResult& file) {
            return file.invalidDateRows - (std::min)(file.expectedNoDateRows, file.invalidDateRows);
        }

        QVariantMap fileReportRow(const ports::ImportFileResult& file) {
            const bool applied = file.status == ports::ImportFileStatus::Applied ||
                                 file.status == ports::ImportFileStatus::NoChanges;
            // The damaged workbook a rescan sets aside is also Ignored, and stays an error.
            const bool notOfSsa = file.status == ports::ImportFileStatus::Ignored &&
                                  file.reason == reasons::kHeaderNotRecognized;
            QStringList details;
            if (!applied || !file.reason.empty()) {
                const auto reason = !file.reason.empty() ? file.reason
                                    : file.status == ports::ImportFileStatus::NoValidRows
                                        ? std::string{reasons::kNoValidRows}
                                    : file.status == ports::ImportFileStatus::Canceled
                                        ? std::string{reasons::kCanceled}
                                        : std::string{reasons::kOperationFailed};
                details.push_back(file.detail.empty() ? fileReason(reason)
                                                      : fileReason(reason) + QStringLiteral(": ") +
                                                            QString::fromStdString(file.detail));
            }
            if (file.derivadas) {
                details.push_back(counted(file.derivadas->acceptedEdges,
                                          QStringLiteral("liga\u00E7\u00E3o aceita"),
                                          QStringLiteral("liga\u00E7\u00F5es aceitas")));
                details.push_back(counted(file.derivadas->droppedEdges,
                                          QStringLiteral("liga\u00E7\u00E3o descartada"),
                                          QStringLiteral("liga\u00E7\u00F5es descartadas")));
            }
            if (file.invalidRows > 0) {
                details.push_back(counted(file.invalidRows, QStringLiteral("linha inv\u00E1lida"),
                                          QStringLiteral("linhas inv\u00E1lidas")));
            }
            if (file.invalidDescriptionRows > 0) {
                details.push_back(counted(file.invalidDescriptionRows,
                                          QStringLiteral("SSA sem descri\u00E7\u00E3o"),
                                          QStringLiteral("SSAs sem descri\u00E7\u00E3o")));
            }
            if (warnedNoDateRows(file) > 0) {
                details.push_back(counted(warnedNoDateRows(file),
                                          QStringLiteral("SSA sem data de cadastro"),
                                          QStringLiteral("SSAs sem data de cadastro")));
            }
            if (file.conflicts > 0) {
                details.push_back(counted(file.conflicts, QStringLiteral("conflito"),
                                          QStringLiteral("conflitos")));
            }
            const auto counter = [&](const std::size_t value) {
                return file.derivadas ? QStringLiteral("-") : localizedNumber(value);
            };
            const auto status = applied ? kStatusOk : notOfSsa ? kStatusIgnored : kStatusError;
            return {{QStringLiteral("status"), QString(status)},
                    {QStringLiteral("fileName"), QString::fromStdString(file.source)},
                    {QStringLiteral("inserted"), counter(file.inserts)},
                    {QStringLiteral("updated"), counter(file.updates)},
                    {QStringLiteral("verified"), counter(file.verified)},
                    {QStringLiteral("unchanged"), counter(file.unchangedRows)},
                    {QStringLiteral("elapsed"), seconds(file.duration.count())},
                    {QStringLiteral("detail"), details.join(QStringLiteral("; "))}};
        }

        QString fileSize(const std::uintmax_t bytes) {
            if (bytes == 0) {
                return QStringLiteral("-");
            }
            constexpr std::array<std::uintmax_t, 3> units{1024ULL, 1024ULL * 1024,
                                                          1024ULL * 1024 * 1024};
            const QStringList labels{QStringLiteral("KB"), QStringLiteral("MB"),
                                     QStringLiteral("GB")};
            std::size_t unit = 0;
            while (unit + 1 < units.size() && bytes >= units[unit + 1]) {
                ++unit;
            }
            const auto rounded =
                bytes / units[unit] + (bytes % units[unit] >= units[unit] / 2 ? 1 : 0);
            return localizedNumber(rounded) + QStringLiteral(" ") +
                   labels[static_cast<qsizetype>(unit)];
        }

        QVariantList summaryReportRows(const ports::ImportSummary& summary,
                                       const qint64 elapsedMs) {
            const std::array<std::pair<const char*, std::size_t>, 18> counters{
                {{"Arquivos examinados", summary.discovered},
                 {"Aplicados", summary.accepted},
                 {"Ignorados", summary.ignored},
                 {"Rejeitados", summary.rejected},
                 {"Falharam", summary.failed},
                 {"Pendentes", summary.pending},
                 {"SSAs verificadas", summary.verified},
                 {"SSAs sem altera\xC3\xA7\xC3\xA3o", summary.unchangedRows},
                 {"Linhas lidas", summary.validRows + summary.invalidRows + summary.skippedRows},
                 {"Linhas descartadas sem n\xC3\xBAmero v\xC3\xA1lido", summary.invalidRows},
                 {"SSAs sem descri\xC3\xA7\xC3\xA3o", summary.invalidDescriptionRows},
                 {"SSAs sem data de cadastro", summary.invalidDateRows},
                 {"Linhas puladas", summary.skippedRows},
                 {"Linhas duplicadas", summary.duplicateRows},
                 {"Conflitos", summary.conflicts},
                 {"SSAs abertas mais novas que STE/SCA", summary.openAfterTerminalRows},
                 {"Arquivos consolidados", summary.consolidated},
                 {"Arquivos preservados", summary.preserved}}};
            // The first counters always show; the detail counters only when they happened.
            constexpr std::size_t kAlwaysShown = 9;
            QVariantList rows;
            rows.reserve(static_cast<qsizetype>(std::size(counters)) + 6);
            const auto add = [&rows](const QString& label, const QString& value, const bool key) {
                rows.push_back(QVariantMap{{QStringLiteral("label"), label},
                                           {QStringLiteral("value"), value},
                                           {QStringLiteral("key"), key}});
            };
            for (std::size_t index = 0; index < std::size(counters); ++index) {
                const auto& [label, value] = counters[index];
                if (index < kAlwaysShown || value != 0) {
                    add(QString::fromUtf8(label), localizedNumber(value), false);
                }
            }
            // Key facts close the summary, below a separator in the window.
            add(QStringLiteral("Total de SSAs"), localizedNumber(summary.validRows), true);
            add(QStringLiteral("SSAs atualizadas"), localizedNumber(summary.updates), true);
            add(QStringLiteral("SSAs novas"), localizedNumber(summary.inserts), true);
            if (summary.databaseSsasBefore) {
                add(QStringLiteral("SSAs no banco antes"),
                    localizedNumber(*summary.databaseSsasBefore), true);
            }
            if (summary.databaseSsasAfter) {
                add(QStringLiteral("SSAs no banco depois"),
                    localizedNumber(*summary.databaseSsasAfter), true);
            }
            if (summary.activeDerivations) {
                add(QStringLiteral("Deriva\u00E7\u00F5es ativas"),
                    localizedNumber(*summary.activeDerivations), true);
            }
            add(QStringLiteral("Tempo total"), seconds(elapsedMs), true);
            return rows;
        }
    } // namespace

    WorkflowCommandViewModel::WorkflowCommandViewModel(
        std::shared_ptr<application::SsaWorkflowService> workflows, QObject* parent,
        std::shared_ptr<const ports::ITextFileWriter> textWriter)
        : QObject(parent), runner_(std::move(workflows), this), samRefreshTimer_(this),
          textWriter_(std::move(textWriter)) {
        connect(&runner_, &WorkflowCommandRunner::stateChanged, this,
                &WorkflowCommandViewModel::handleRunnerStateChanged);
        connect(&runner_, &WorkflowCommandRunner::finished, this,
                &WorkflowCommandViewModel::applyResult);
        connect(&runner_, &WorkflowCommandRunner::progressReported, this,
                &WorkflowCommandViewModel::handleProgress);
        connect(&samRefreshTimer_, &QTimer::timeout, this,
                &WorkflowCommandViewModel::refreshSamNow);
    }

    void WorkflowCommandViewModel::saveReport(const QUrl& file, const QString& text) {
        if (!file.isLocalFile()) {
            emit reportSaved(false);
            return;
        }
        if (!textWriter_) {
            qWarning() << "Workflow report save failed: no text file writer";
            emit reportSaved(false);
            return;
        }
        runInBackground(
            *this, "Workflow report save failed:",
            // The UTF-8 copy is made in the worker: a long report never encodes on the GUI thread.
            [writer = textWriter_, path = qt::toFileSystemPath(file.toLocalFile()), text] {
                const auto utf8 = text.toUtf8();
                return writer->writeText(
                    path,
                    std::string_view{utf8.constData(), static_cast<std::size_t>(utf8.size())});
            },
            false, [this](const bool succeeded) { emit reportSaved(succeeded); });
    }

    QVariantList WorkflowCommandViewModel::fileReportRows() const {
        return fileReportRows_;
    }

    QVariantList WorkflowCommandViewModel::importSummaryRows() const {
        return importSummaryRows_;
    }

    const QStringList& WorkflowCommandViewModel::reportIssues() const {
        return reportIssues_;
    }

    const QString& WorkflowCommandViewModel::fileReportText() const {
        return fileReportText_;
    }

    QUrl WorkflowCommandViewModel::suggestedReportUrl() const {
        return suggestedReportUrl_;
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

    const QString& WorkflowCommandViewModel::lastMessage() const {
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
            return {tr("Reescaneando dados..."),
                    tr("Reescaneamento conclu\xC3\xAD"
                       "do"),
                    tr("Falha ao reescanear dados"), tr("Reescaneamento cancelado")};
        case Operation::ImportExternalFiles:
            return {tr("Importando arquivos..."),
                    tr("Importa\xC3\xA7\xC3\xA3o conclu\xC3\xAD"
                       "da"),
                    tr("Falha ao importar arquivos"), tr("Importa\xC3\xA7\xC3\xA3o cancelada")};
        case Operation::ImportDerivations:
            return {tr("Importando derivadas..."),
                    tr("Importa\xC3\xA7\xC3\xA3o de derivadas conclu\xC3\xAD"
                       "da"),
                    tr("Falha ao importar derivadas"),
                    tr("Importa\xC3\xA7\xC3\xA3o de derivadas cancelada")};
        case Operation::PreviewReplaceDerivations:
            return {tr("Lendo planilha de rela\xC3\xA7\xC3\xB5"
                       "es..."),
                    tr("Pr\xC3\xA9via da substitui\xC3\xA7\xC3\xA3o pronta"),
                    tr("Falha ao ler planilha de rela\xC3\xA7\xC3\xB5"
                       "es"),
                    tr("Leitura cancelada")};
        case Operation::ReplaceDerivations:
            return {tr("Substituindo rela\xC3\xA7\xC3\xB5"
                       "es..."),
                    tr("Rela\xC3\xA7\xC3\xB5"
                       "es substitu\xC3\xAD"
                       "das"),
                    tr("Falha ao substituir rela\xC3\xA7\xC3\xB5"
                       "es"),
                    tr("Substitui\xC3\xA7\xC3\xA3o cancelada")};
        case Operation::CleanOrphanDerivations:
            return {tr("Contando refer\xC3\xAAncias \xC3\xB3rf\xC3\xA3s..."),
                    tr("Contagem de refer\xC3\xAAncias \xC3\xB3rf\xC3\xA3s conclu\xC3\xAD"
                       "da"),
                    tr("Falha ao contar refer\xC3\xAAncias \xC3\xB3rf\xC3\xA3s"),
                    tr("Contagem cancelada")};
        case Operation::CompactDatabase:
            return {tr("Compactando banco..."), tr("Banco compactado"),
                    tr("Falha ao compactar banco"), tr("Compacta\xC3\xA7\xC3\xA3o cancelada")};
        case Operation::CheckWriteLock:
            return {tr("Verificando trava do banco..."),
                    tr("Banco livre: nenhuma grava\xC3\xA7\xC3\xA3o em andamento"),
                    tr("Banco em uso"), tr("Verifica\xC3\xA7\xC3\xA3o cancelada")};
        case Operation::SamRefresh:
            return {tr("Atualizando dados do SAM..."),
                    tr("Atualiza\xC3\xA7\xC3\xA3o do SAM conclu\xC3\xAD"
                       "da"),
                    tr("Falha ao atualizar dados do SAM"),
                    tr("Atualiza\xC3\xA7\xC3\xA3o do SAM cancelada")};
        }
        return {tr("Reescaneando dados..."),
                tr("Reescaneamento conclu\xC3\xAD"
                   "do"),
                tr("Falha ao reescanear dados"), tr("Reescaneamento cancelado")};
    }

    QString WorkflowCommandViewModel::runningMessage() const {
        return canceling_ ? tr("Cancelando...") : messagesForCurrentOperation().running;
    }

    QString WorkflowCommandViewModel::successMessage() const {
        return resultSuccessMessage_.isEmpty() ? messagesForCurrentOperation().success
                                               : resultSuccessMessage_;
    }

    QString WorkflowCommandViewModel::resultSuccessText(const ports::WorkflowResult& result) {
        constexpr double kBytesPerMegabyte = 1024.0 * 1024.0;
        if (result.orphanReferences.has_value()) {
            const auto orphans = static_cast<std::size_t>(*result.orphanReferences);
            return orphans == 0
                       ? QStringLiteral(
                             "Contagem conclu\u00EDda: nenhuma refer\u00EAncia \u00F3rf\u00E3")
                       : QStringLiteral("Contagem conclu\u00EDda: ") +
                             counted(orphans, QStringLiteral("refer\u00EAncia \u00F3rf\u00E3"),
                                     QStringLiteral("refer\u00EAncias \u00F3rf\u00E3s"));
        }
        if (result.compaction.has_value()) {
            static const QLocale locale{QLocale::Portuguese, QLocale::Brazil};
            const auto megabytes = [](const std::uintmax_t bytes) {
                return locale.toString(static_cast<double>(bytes) / kBytesPerMegabyte, 'f', 1) +
                       QStringLiteral(" MB");
            };
            return QStringLiteral("Banco compactado: %1 para %2")
                .arg(megabytes(result.compaction->before), megabytes(result.compaction->after));
        }
        return {};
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

    const QString& WorkflowCommandViewModel::samScrapReportRoot() const {
        return samScrapReportRoot_;
    }

    const QString& WorkflowCommandViewModel::samCaFile() const {
        return samCaFile_;
    }

    const QString& WorkflowCommandViewModel::samBaseUrl() const {
        return samBaseUrl_;
    }

    const QString& WorkflowCommandViewModel::samExecutorSectors() const {
        return samExecutorSectors_;
    }

    const QString& WorkflowCommandViewModel::samScope() const {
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
        samIntervalMinutes_ = ports::clampSamRefreshIntervalMinutes(preferences.intervalMinutes);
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

    void WorkflowCommandViewModel::stopAutomaticSamRefresh() {
        automaticSamRefreshStopped_ = true;
        samRefreshTimer_.stop();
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
            setResult(
                tr("Falha ao importar arquivos: apenas arquivos locais s\xC3\xA3o suportados"),
                false);
            return;
        }
        startProgressSession(tr("Importa\xC3\xA7\xC3\xA3o em andamento"));
        runner_.importExternalFiles(files, importExecutionOptions());
    }

    void WorkflowCommandViewModel::rescanIncremental() {
        startRescan(ports::RescanMode::Incremental);
    }

    void WorkflowCommandViewModel::importDerivations(const QVariantList& selectedFiles) {
        startDerivations(selectedFiles, ports::DerivationsSheetMode::Add);
    }

    void WorkflowCommandViewModel::previewReplaceDerivations(const QVariantList& selectedFiles) {
        startDerivations(selectedFiles, ports::DerivationsSheetMode::PreviewReplace);
    }

    void WorkflowCommandViewModel::replaceDerivations(const QVariantList& selectedFiles) {
        startDerivations(selectedFiles, ports::DerivationsSheetMode::Replace);
    }

    void WorkflowCommandViewModel::startDerivations(const QVariantList& selectedFiles,
                                                    const ports::DerivationsSheetMode mode) {
        if (runner_.running()) {
            return;
        }

        operation_ = mode == ports::DerivationsSheetMode::Add ? Operation::ImportDerivations
                     : mode == ports::DerivationsSheetMode::Replace
                         ? Operation::ReplaceDerivations
                         : Operation::PreviewReplaceDerivations;
        std::vector<QString> files;
        const auto parseError = localFilePathsFromUrls(selectedFiles, files);
        if (parseError == FileSelectionError::EmptySelection) {
            setResult(messagesForCurrentOperation().failure + tr(": nenhum arquivo selecionado"),
                      false);
            return;
        }
        if (parseError == FileSelectionError::NonLocalFile) {
            setResult(messagesForCurrentOperation().failure +
                          tr(": apenas arquivos locais s\xC3\xA3o suportados"),
                      false);
            return;
        }
        // The preview only reads: no progress window for it.
        if (mode == ports::DerivationsSheetMode::Add) {
            startProgressSession(tr("Importa\xC3\xA7\xC3\xA3o de derivadas em andamento"));
        } else if (mode == ports::DerivationsSheetMode::Replace) {
            startProgressSession(tr("Substitui\xC3\xA7\xC3\xA3o de rela\xC3\xA7\xC3\xB5"
                                    "es em andamento"));
        }
        runner_.importDerivations(files, importExecutionOptions(), mode);
    }

    void WorkflowCommandViewModel::checkLegacyDerivadasConverter() {
        runner_.checkLegacySpreadsheetConverter([this](const std::optional<bool> available) {
            if (!available) {
                // The exception text is already in the log (runInBackground).
                setResult(tr("Falha ao verificar conversor XLS: detalhe no log"), false);
            }
            emit legacyDerivadasConverterChecked(available.value_or(false));
        });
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

    void WorkflowCommandViewModel::checkWriteLock() {
        if (runner_.running()) {
            return;
        }
        operation_ = Operation::CheckWriteLock;
        runner_.checkWriteLock();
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
        const auto value = ports::clampSamRefreshIntervalMinutes(minutes);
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
        constexpr int kMsPerMinute = 60'000;
        samRefreshTimer_.setInterval(samIntervalMinutes_ * kMsPerMinute);
        if (samRefreshEnabled_ && samAutoRefreshEnabled_ && !automaticSamRefreshStopped_) {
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
        fileReportRows_.clear();
        importSummaryRows_.clear();
        reportIssues_.clear();
        fileReportText_.clear();
        suggestedReportUrl_ = QUrl::fromLocalFile(
            QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation))
                .filePath(
                    QStringLiteral("relatorio-importacao-") +
                    QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd_HH-mm-ss")) +
                    QStringLiteral(".txt")));
        emit reportChanged();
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
            if (!progressFileName_.isEmpty()) {
                line.prepend(progressFileName_ + QStringLiteral(": "));
            }
            if (!reportIssues_.contains(line)) {
                reportIssues_.push_back(line);
                emit reportChanged();
            }
            emit progressErrorLine(line);
        }
    }

    void WorkflowCommandViewModel::addReportIssue(const QString& line) {
        if (!reportIssues_.contains(line)) {
            reportIssues_.push_back(line);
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
        const bool partial = appliedInPart(result);
        const bool succeeded = result.ok() || partial;
        if (succeeded) {
            progressPercentage_ = 100;
        }
        emit progressChanged(progressPercentage_, message, static_cast<int>(progressCurrentFile_),
                             static_cast<int>(progressTotalFiles_), progressFileName_);
        if (result.importSummary.has_value()) {
            const auto& summary = *result.importSummary;
            importSummaryRows_ = summaryReportRows(summary, progressSessionTimer_.elapsed());
            QStringList exportLines{
                QString::fromUtf8("Status\tArquivo\tNovas\tAtualizadas\tVerificadas\tSem "
                                  "altera\xC3\xA7\xC3\xA3o\tTempo\tTamanho\tModificado\tDetalhes")};
            fileReportRows_.reserve(static_cast<qsizetype>(summary.files.size()));
            for (const auto& file : summary.files) {
                auto row = fileReportRow(file);
                const auto prefix = QString::fromStdString(file.source) + QStringLiteral(": ");
                QStringList details;
                const auto detail = row.value(QStringLiteral("detail")).toString();
                if (!detail.isEmpty()) {
                    details.push_back(detail);
                }
                bool hadWarning = false;
                for (auto issue = reportIssues_.begin(); issue != reportIssues_.end();) {
                    if (issue->startsWith(prefix)) {
                        const auto warning = issue->mid(prefix.size());
                        if (!details.contains(warning)) {
                            details.push_back(warning);
                        }
                        issue = reportIssues_.erase(issue);
                        hadWarning = true;
                    } else {
                        ++issue;
                    }
                }
                row.insert(QStringLiteral("detail"), details.join(QStringLiteral("; ")));
                fileReportRows_.push_back(row);
                const QStringList columns{row.value(QStringLiteral("status")).toString(),
                                          row.value(QStringLiteral("fileName")).toString(),
                                          row.value(QStringLiteral("inserted")).toString(),
                                          row.value(QStringLiteral("updated")).toString(),
                                          row.value(QStringLiteral("verified")).toString(),
                                          row.value(QStringLiteral("unchanged")).toString(),
                                          row.value(QStringLiteral("elapsed")).toString(),
                                          fileSize(file.sizeBytes),
                                          QString::fromStdString(file.sourceModified),
                                          row.value(QStringLiteral("detail")).toString()};
                exportLines.push_back(columns.join(QLatin1Char('\t')));
                qCInfo(workflowJournal).noquote() << exportLines.back();
                // A sheet that is not of SSA stays in the table only (P204), unless the port
                // warned about it.
                const auto status = row.value(QStringLiteral("status")).toString();
                const bool issue =
                    hadWarning || status == kStatusError ||
                    (status != kStatusIgnored && !file.reason.empty()) || file.invalidRows > 0 ||
                    file.invalidDescriptionRows > 0 || warnedNoDateRows(file) > 0 ||
                    file.conflicts > 0 ||
                    (file.derivadas.value_or(ports::ImportDerivadasResult{}).droppedEdges > 0);
                if (issue) {
                    addReportIssue(prefix + row.value(QStringLiteral("detail")).toString());
                }
            }
            fileReportText_ = exportLines.join(QLatin1Char('\n'));
            for (const auto& example : summary.openAfterTerminalExamples) {
                addReportIssue(openAfterTerminalText(example));
            }
            if (const auto named = summary.openAfterTerminalExamples.size();
                named > 0 && summary.openAfterTerminalRows > named) {
                addReportIssue(QStringLiteral("e mais %1 (no log)")
                                   .arg(counted(summary.openAfterTerminalRows - named,
                                                QStringLiteral("SSA aberta mais nova que STE/SCA"),
                                                QStringLiteral("SSAs abertas mais novas que "
                                                               "STE/SCA"))));
            }
        }
        if (const auto lockText = lockFailureText(result.message);
            !lockText.isEmpty() && !reportIssues_.contains(lockText)) {
            reportIssues_.prepend(lockText);
            emit progressErrorLine(lockText);
        }
        // With a per-file report the technical diagnostic goes to the log and export only.
        const auto diagnostic = QString::fromStdString(result.diagnostic);
        if (!diagnostic.isEmpty() && !reportIssues_.contains(diagnostic)) {
            if (fileReportRows_.isEmpty()) {
                reportIssues_.push_back(diagnostic);
            }
            emit progressErrorLine(diagnostic);
        }
        if (reportIssues_.isEmpty() && (!succeeded || canceled)) {
            // A cancel is told by its text, never by the code of the port (review 2026-12-24).
            const auto reason =
                canceled || result.message.empty() ? message : workflowDetail(result.message);
            reportIssues_.push_back(reason);
            emit progressErrorLine(reason);
        }
        emit reportChanged();
        const auto messages = messagesForCurrentOperation();
        QString title = canceled    ? messages.canceled
                        : succeeded ? messages.success
                                    : messages.failure;
        if (partial || (result.ok() && result.warning && !reportIssues_.isEmpty())) {
            title = qualifiedSuccess(std::move(title), result.importSummary.has_value() &&
                                                           (result.importSummary->rejected > 0 ||
                                                            result.importSummary->failed > 0));
        }
        qCInfo(workflowJournal).noquote()
            << "Fim:" << title << "-" << message << "-" << seconds(progressSessionTimer_.elapsed());
        emit progressSessionFinished(succeeded, canceled, title, message);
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
        if (result.ok() && result.derivationsReplacement.has_value()) {
            const auto& preview = *result.derivationsReplacement;
            QVariantList removedSample;
            for (const auto& [parent, child] :
                 preview.removed | std::views::take(kReplacementSampleSize)) {
                removedSample.push_back(
                    QVariantMap{{QStringLiteral("parent"), QString::fromStdString(parent)},
                                {QStringLiteral("child"), QString::fromStdString(child)}});
            }
            std::vector<std::pair<std::string, std::size_t>> byType(preview.removedByType.begin(),
                                                                    preview.removedByType.end());
            std::ranges::stable_sort(byType, std::ranges::greater{},
                                     &std::pair<std::string, std::size_t>::second);
            QVariantList removedByType;
            for (const auto& [type, count] : byType) {
                removedByType.push_back(QVariantMap{
                    {QStringLiteral("type"),
                     type.empty() ? QStringLiteral("Sem tipo") : QString::fromStdString(type)},
                    {QStringLiteral("count"), static_cast<int>(count)}});
            }
            setResult(messagesForCurrentOperation().success, true);
            emit derivationsReplacementPreviewed(
                static_cast<int>(preview.kept), static_cast<int>(preview.added),
                static_cast<int>(preview.removed.size()), removedSample,
                static_cast<int>(preview.reportsRetired), removedByType);
            return;
        }
        // P204: a run that applied files and failed on others is shown as a partial success; its
        // log entry stays an error.
        const bool partial = appliedInPart(result);
        if (result.ok() || partial) {
            resultSuccessMessage_ = resultSuccessText(result);
            const auto message =
                importResultMessage(result, successMessage(), progressSessionActive_);
            finishProgressSession(result, message, false);
            emit logEntryRequested(partial          ? QStringLiteral("Error")
                                   : result.warning ? QStringLiteral("Warning")
                                                    : QStringLiteral("Info"),
                                   QStringLiteral("Workflow"),
                                   QString::fromStdString(result.message),
                                   QString::fromStdString(result.diagnostic));
            setResult(message, true, result.warning || partial, false, dataChanged);
            return;
        }
        // A held SAM refresh is an answer with the time of the next one, not an error.
        if (const auto heldText = samHeldText(result.message); !heldText.isEmpty()) {
            emit logEntryRequested(QStringLiteral("Info"), QStringLiteral("Workflow"), heldText,
                                   QString::fromStdString(result.diagnostic));
            setResult(heldText, false);
            return;
        }
        // The code and the reason go to the log entry below, not to the status bar (review
        // 2026-12-24; gui-behavior.md, public errors).
        auto message = importResultMessage(result, failureMessage(), true);
        // Without a progress window (it lists the guidance itself) a lock in use shows what to
        // do instead of the technical code.
        if (!progressSessionActive_) {
            if (const auto lockText = lockFailureText(result.message); !lockText.isEmpty()) {
                message = lockText;
            } else if (!result.importSummary) {
                // "Banco em uso" is an answer of the lock check, not the check that failed.
                message = (operation_ == Operation::CheckWriteLock
                               ? tr("Falha ao verificar trava do banco")
                               : message) +
                          tr(": detalhe no log");
            }
        }
        finishProgressSession(result, message, false);
        emit logEntryRequested(QStringLiteral("Error"), QStringLiteral("Workflow"),
                               QString::fromStdString(result.message),
                               QString::fromStdString(result.diagnostic));
        setResult(message, false, false, false, dataChanged);
    }

    void
    WorkflowCommandViewModel::handleRunnerStateChanged(const WorkflowCommandRunner::State state) {
        const bool nowRunning = state != WorkflowCommandRunner::State::Idle;
        const bool nowCanceling = state == WorkflowCommandRunner::State::Canceling;
        if (running_ != nowRunning) {
            if (nowRunning) {
                resultSuccessMessage_.clear();
            }
            running_ = nowRunning;
            emit runningChanged();
        }
        canceling_ = nowCanceling;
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
