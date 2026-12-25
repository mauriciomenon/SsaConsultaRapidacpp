// Implementation of DataSetupPort: source checks, private build area, database backup or import,
// and publication of the database, its sidecars and the processed workbooks.

#include "infra/import/DataSetupPort.h"

#include "domain/ColumnCatalog.h"
#include "infra/import/ImportFileConsolidator.h"
#include "infra/import/SpreadsheetImportWorkflowPort.h"
#include "infra/sqlite/SqliteActivityAnalyticsProjection.h"
#include "infra/sqlite/SqliteConnection.h"
#include "infra/sqlite/SqliteDatabaseBackup.h"
#include "infra/sqlite/SqliteDatabaseValidator.h"
#include "infra/sqlite/SqliteDatabaseWriteLock.h"
#include "infra/sqlite/SqliteImportRegistry.h"
#include "infra/sqlite/SqliteProgressHandler.h"
#include "infra/sqlite/SqliteSsaImportWriter.h"
#include "ports/OperationError.h"
#include "qt/FilesystemPath.h"

#include <QDateTime>
#include <QTemporaryDir>

#include <array>
#include <chrono>
#include <exception>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace ssa::infra::importing {

    // A source without it is refused before the setup touches the disk, with a message that
    // names the file, not the copy.
    bool hasSqliteHeader(const std::filesystem::path& path) {
        std::ifstream input(path, std::ios::binary);
        std::array<char, 16> header{};
        input.read(header.data(), static_cast<std::streamsize>(header.size()));
        constexpr std::string_view kMagic{"SQLite format 3\0", 16};
        return input.gcount() == static_cast<std::streamsize>(header.size()) &&
               std::string_view{header.data(), header.size()} == kMagic;
    }

    namespace {

        // As the consolidator does, a symlinked folder below the input root (processadas,
        // nosurvivor) is never followed out of the project tree.
        std::optional<std::filesystem::path> symlinkedFolderBelow(const std::filesystem::path& root,
                                                                  std::filesystem::path directory) {
            for (; directory != root && directory != directory.parent_path();
                 directory = directory.parent_path()) {
                if (std::filesystem::is_symlink(std::filesystem::symlink_status(directory))) {
                    return directory;
                }
            }
            return std::nullopt;
        }

        // Moves each file of the private input tree to the same place in the project input
        // tree, never over an existing file; `moved` lists what reached the project tree.
        std::optional<std::string> moveInputCopies(ports::ExclusiveFilePublisher& publisher,
                                                   const std::filesystem::path& from,
                                                   const std::filesystem::path& to,
                                                   std::vector<std::filesystem::path>& moved) {
            try {
                if (!std::filesystem::exists(from)) {
                    return std::nullopt;
                }
                std::vector<std::filesystem::path> copies;
                for (const auto& entry : std::filesystem::recursive_directory_iterator(from)) {
                    if (entry.is_regular_file()) {
                        copies.push_back(entry.path());
                    }
                }
                for (const auto& copy : copies) {
                    const auto target = to / copy.lexically_relative(from);
                    if (const auto link = symlinkedFolderBelow(to, target.parent_path())) {
                        return qt::toUtf8(*link) + ": the folder is a symlink";
                    }
                    std::filesystem::create_directories(target.parent_path());
                    // A name already in processadas (a database deleted, its files kept) takes
                    // the next free one, as the consolidation of an import does.
                    std::optional<std::filesystem::path> placed;
                    for (std::size_t attempt = 0;
                         !placed && attempt < kMaxConsolidationDestinationAttempts; ++attempt) {
                        const auto candidate = consolidationDestinationCandidate(
                            target.parent_path(), target.filename(), attempt);
                        const auto published = publisher(copy, candidate);
                        if (published.status == ports::ExclusiveFilePublishStatus::Succeeded) {
                            placed = candidate;
                        } else if (published.status !=
                                   ports::ExclusiveFilePublishStatus::DestinationExists) {
                            return qt::toUtf8(candidate) + ": " + published.diagnostic;
                        }
                    }
                    if (!placed) {
                        return qt::toUtf8(target) + ": no free consolidation name";
                    }
                    moved.push_back(*placed);
                }
                return std::nullopt;
            } catch (const std::filesystem::filesystem_error& error) {
                return error.what();
            }
        }

        // A journal next to the database, or next to one of the two files that travel with it, can
        // hold what another program (killed, or still open) was writing. SQLite applies it to
        // whatever file has that name at the next opening: a file published there would be
        // corrupted.
        std::optional<ports::DataSetupResult>
        pendingJournalRefusal(const std::filesystem::path& databasePath) {
            for (const auto& owner :
                 {databasePath,
                  sqlite::SqliteActivityAnalyticsProjection::sidecarPath(databasePath),
                  sqlite::SqliteImportRegistry::sidecarPath(databasePath)}) {
                for (const auto* suffix : {"-journal", "-wal"}) {
                    auto journal = owner;
                    journal += suffix;
                    if (std::filesystem::exists(journal)) {
                        return ports::DataSetupResult{
                            false,
                            "A pasta de dados tem um journal pendente de um arquivo anterior",
                            qt::toUtf8(journal), databasePath};
                    }
                }
            }
            return std::nullopt;
        }

        // On Windows a scanner or indexer can hold a file of the private area open for a moment
        // ("being used by another process", seen about 1 run in 8 of the suite), and the folder
        // cannot be removed until it lets go. Retry briefly; if the folder is still there the
        // error is returned and reported, and the next setup clears it.
        std::error_code removeAllWithRetry(const std::filesystem::path& directory) {
            constexpr int kAttempts = 10;
            constexpr std::chrono::milliseconds kPause{100};
            std::error_code error;
            for (int attempt = 0; attempt < kAttempts; ++attempt) {
                std::filesystem::remove_all(directory, error);
                if (!error) {
                    break;
                }
                std::this_thread::sleep_for(kPause);
            }
            return error;
        }

        void removeFiles(const std::vector<std::filesystem::path>& files, std::string& diagnostic) {
            for (const auto& path : files) {
                std::error_code error;
                std::filesystem::remove(path, error);
                if (error) {
                    diagnostic += (diagnostic.empty() ? "" : "; ") + std::string{"cannot remove "} +
                                  qt::toUtf8(path) + ": " + error.message();
                }
            }
        }

    } // namespace

    bool isEmptyRegularFile(const std::filesystem::path& path) {
        std::error_code error;
        return std::filesystem::is_regular_file(path, error) &&
               std::filesystem::file_size(path, error) == 0 && !error;
    }

    // cppcheck (inconclusive) compares the names of the parameters of the function type
    // ExclusiveFilePublisher with this one-parameter constructor; the names match in ports.
    // cppcheck-suppress funcArgNamesDifferentUnnamed
    DataSetupPort::DataSetupPort(ports::ExclusiveFilePublisher& filePublisher)
        : filePublisher_(filePublisher) {}

    ports::DataSetupResult DataSetupPort::execute(const ports::DataSetupRequest& request,
                                                  const std::stop_token stopToken) {
        if (request.projectRoot.empty()) {
            return {false, "A pasta raiz do projeto n\xC3\xA3o foi informada", {}, {}};
        }
        bool importsDatabase = false;
        bool importsXlsx = false;
        switch (request.action) {
        case ports::DataSetupAction::CreateEmpty:
            break;
        case ports::DataSetupAction::ImportDatabase:
            importsDatabase = true;
            break;
        case ports::DataSetupAction::ImportXlsx:
            importsXlsx = true;
            break;
        case ports::DataSetupAction::ImportDatabaseAndXlsx:
            importsDatabase = true;
            importsXlsx = true;
            break;
        default:
            return {false,
                    "A a\xC3\xA7\xC3\xA3o de configura\xC3\xA7\xC3\xA3o de dados n\xC3\xA3o "
                    "\xC3\xA9 v\xC3\xA1lida",
                    {},
                    {}};
        }
        if (importsDatabase && request.sourceDatabase.empty()) {
            return {false, "Selecione um banco de dados de origem", {}, {}};
        }
        if (importsXlsx && request.xlsxFiles.empty()) {
            return {false, "Selecione ao menos uma planilha XLSX", {}, {}};
        }
        if (stopToken.stop_requested()) {
            return {false, "Configura\xC3\xA7\xC3\xA3o de dados cancelada", {}, {}};
        }
        // A file that cannot be read is an access problem, not a file of the wrong kind.
        if (importsDatabase && !std::ifstream(request.sourceDatabase, std::ios::binary)) {
            return {false,
                    "Sem permiss\xC3\xA3o para ler o banco selecionado",
                    qt::toUtf8(request.sourceDatabase) + ": cannot open for reading",
                    {}};
        }
        if (importsDatabase && !hasSqliteHeader(request.sourceDatabase)) {
            return {false,
                    "O arquivo selecionado n\xC3\xA3o \xC3\xA9 um banco SQLite v\xC3\xA1lido",
                    qt::toUtf8(request.sourceDatabase) + ": no SQLite header",
                    {}};
        }

        const auto dataDirectory = request.projectRoot / "data";
        const auto inputDirectory = request.projectRoot / "docs_entrada";
        const auto databasePath = dataDirectory / "ssas.db";

        try {
            std::filesystem::create_directories(dataDirectory);
            std::filesystem::create_directories(request.projectRoot / "config");
            // Every later rescan refuses a symlinked processadas, so the setup does too.
            const auto noSurvivorDirectory = inputDirectory / "processadas" / "nosurvivor";
            if (const auto link = symlinkedFolderBelow(inputDirectory, noSurvivorDirectory)) {
                return {false, "A pasta docs_entrada cont\xC3\xA9m um atalho (symlink)",
                        qt::toUtf8(*link) + ": the folder is a symlink", databasePath};
            }
            std::filesystem::create_directories(noSurvivorDirectory);

            std::error_code existenceError;
            const bool destinationExists = std::filesystem::exists(databasePath, existenceError);
            if (existenceError) {
                return {false, "Falha ao verificar o banco de destino", existenceError.message(),
                        databasePath};
            }
            bool keepsNonSqliteFile = false;
            if (destinationExists) {
                if (isEmptyRegularFile(databasePath)) {
                    // A leftover of a failed first write; its sidecar, if any, goes with the
                    // publication below. An import that is creating it right now holds the
                    // write lock (P108), so the file is left alone.
                    const sqlite::SqliteDatabaseWriteLock writeLock(databasePath);
                    if (!writeLock.acquired()) {
                        return {false, "O banco est\xC3\xA1 em uso por outro programa",
                                std::string{writeLock.diagnostic()}, databasePath};
                    }
                    std::filesystem::remove(databasePath);
                } else if (std::filesystem::is_regular_file(databasePath) &&
                           !std::ifstream(databasePath, std::ios::binary)) {
                    // Review 2026-12-24: without a read it was taken for a file that is not
                    // SQLite, renamed aside and replaced by an empty database.
                    return {false, "Sem permiss\xC3\xA3o para ler o banco de destino",
                            qt::toUtf8(databasePath) + ": cannot open for reading", databasePath};
                } else if (std::filesystem::is_regular_file(databasePath) &&
                           !hasSqliteHeader(databasePath)) {
                    // Owner option A (P96 item 3): renamed just before the new database is
                    // published, so a failed setup leaves it where it was.
                    keepsNonSqliteFile = true;
                } else {
                    return {false, "O banco de destino j\xC3\xA1 existe", {}, databasePath};
                }
            }
            // An interrupted setup leaves its private areas behind, and with no database the
            // user can only run setup again: this run clears them (the GUI runs one at a time).
            for (const auto& folder : {dataDirectory, inputDirectory}) {
                for (const auto& entry : std::filesystem::directory_iterator(folder)) {
                    if (entry.is_directory() && !entry.is_symlink() &&
                        qt::toQString(entry.path().filename())
                            .startsWith(QLatin1StringView{".ssa-data-setup-"})) {
                        std::filesystem::remove_all(entry.path());
                    }
                }
            }
            // Said before the import, which can take minutes, and checked again before publishing.
            if (const auto refusal = pendingJournalRefusal(databasePath)) {
                return *refusal;
            }

            const auto temporaryTemplate = databasePath.parent_path() / ".ssa-data-setup-XXXXXX";
            QTemporaryDir temporaryDirectory(qt::toQString(temporaryTemplate));
            if (!temporaryDirectory.isValid()) {
                return {
                    false,
                    "Falha ao criar a \xC3\xA1rea tempor\xC3\xA1ria de configura\xC3\xA7\xC3\xA3o",
                    temporaryDirectory.errorString().toStdString(), databasePath};
            }
            const auto temporaryPath = qt::toFileSystemPath(temporaryDirectory.path());
            temporaryDirectory.setAutoRemove(false);
            const auto stagedDatabasePath = temporaryPath / "ssas.db";
            std::filesystem::path stagedInputDirectory;
            const auto complete = [&temporaryPath,
                                   &stagedInputDirectory](ports::DataSetupResult result) {
                for (const auto& directory : {temporaryPath, stagedInputDirectory}) {
                    std::error_code cleanupError;
                    if (!directory.empty()) {
                        cleanupError = removeAllWithRetry(directory);
                    }
                    if (cleanupError) {
                        if (!result.diagnostic.empty()) {
                            result.diagnostic += "; ";
                        }
                        result.diagnostic +=
                            "cannot remove private data setup directory: " + cleanupError.message();
                    }
                }
                return result;
            };
            // The private input tree lives in docs_entrada itself, so moving the processed copies
            // stays a rename on one volume even when docs_entrada links to another drive.
            if (importsXlsx) {
                QTemporaryDir inputArea(qt::toQString(inputDirectory / ".ssa-data-setup-XXXXXX"));
                if (!inputArea.isValid()) {
                    return complete({false,
                                     "Falha ao criar a \xC3\xA1rea tempor\xC3\xA1ria de "
                                     "configura\xC3\xA7\xC3\xA3o",
                                     inputArea.errorString().toStdString(), databasePath});
                }
                inputArea.setAutoRemove(false);
                stagedInputDirectory = qt::toFileSystemPath(inputArea.path());
            }

            // What the user must read before the app opens (P107, P96 item 5).
            std::vector<std::string> notices;
            // A failed setup undoes what it did to the project tree: the processed copies and the
            // sidecars it published go, each file kept aside takes its name back. What cannot be
            // undone is named in the diagnostic, and a file still kept aside keeps its notice.
            std::vector<std::filesystem::path> movedCopies;
            std::vector<std::filesystem::path> publishedSidecars;
            struct KeptLeftover {
                std::filesystem::path original;
                std::filesystem::path kept;
                // Shown after a successful setup; empty for the non-SQLite ssas.db, which is
                // named in the diagnostic only, as before.
                std::string notice;
            };
            std::vector<KeptLeftover> keptLeftovers;
            // Review 2026-11-30 (gui-behavior.md: a public error has no local path): the
            // warnings of a setup that did not happen are left out, and a file that could not
            // take its name back is named in the diagnostic (the log), not in the message.
            const auto failAndRollBack = [&](ports::DataSetupResult result) {
                removeFiles(movedCopies, result.diagnostic);
                removeFiles(publishedSidecars, result.diagnostic);
                bool keptAsideStill = false;
                for (const auto& leftover : keptLeftovers) {
                    if (const auto restored = filePublisher_(leftover.kept, leftover.original);
                        restored.status != ports::ExclusiveFilePublishStatus::Succeeded) {
                        result.diagnostic += (result.diagnostic.empty() ? "" : "; ") +
                                             std::string{"cannot restore "} +
                                             qt::toUtf8(leftover.original) + " from " +
                                             qt::toUtf8(leftover.kept) + ": " + restored.diagnostic;
                        keptAsideStill = true;
                    }
                }
                if (keptAsideStill) {
                    result.message += "\nUm arquivo anterior da pasta de dados ficou com outro "
                                      "nome; o caminho est\xC3\xA1 no log.";
                }
                return complete(std::move(result));
            };

            try {
                const auto columns = domain::ColumnCatalog::schemaColumns();
                if (importsDatabase) {
                    // SQLite backup, not a byte copy: committed pages may still be in the
                    // source -wal file while another app keeps the database open.
                    try {
                        sqlite::backupSqliteDatabase(request.sourceDatabase, stagedDatabasePath,
                                                     stopToken, sqlite::kDefaultBusyWait,
                                                     {"Falha ao copiar o banco de dados",
                                                      "sqlite backup data setup",
                                                      "sqlite backup data setup init"});
                        // The backup copies a WAL header; the private copy is used alone, so
                        // return it to a rollback journal before validation and publication.
                        const sqlite::SqliteConnection staged(stagedDatabasePath,
                                                              sqlite::SqliteOpenMode::ReadWrite);
                        sqlite::SqliteStatement journalMode(staged.handle(),
                                                            "PRAGMA journal_mode=DELETE");
                        // The pragma answers the mode now in force; anything but "delete" means
                        // the private copy would be published still in WAL mode.
                        if (!journalMode.step() || journalMode.columnText(0) != "delete") {
                            return complete({false, "Falha ao copiar o banco de dados",
                                             "journal_mode=DELETE was not applied to the copy",
                                             databasePath});
                        }
                        // The analytics sidecar holds weekly snapshots the database cannot
                        // rebuild; a source without one (a Python database) has none to carry.
                        const auto sourceSidecar =
                            sqlite::SqliteActivityAnalyticsProjection::sidecarPath(
                                request.sourceDatabase);
                        if (std::filesystem::exists(sourceSidecar)) {
                            sqlite::backupSqliteDatabase(
                                sourceSidecar,
                                sqlite::SqliteActivityAnalyticsProjection::sidecarPath(
                                    stagedDatabasePath),
                                stopToken, sqlite::kDefaultBusyWait,
                                {"Falha ao copiar o arquivo de analytics",
                                 "sqlite backup data setup analytics",
                                 "sqlite backup data setup analytics init"});
                        }
                        // P103: the import registry follows its database; without it the next
                        // import starts the registry over (generation mismatch).
                        const auto sourceRegistry =
                            sqlite::SqliteImportRegistry::sidecarPath(request.sourceDatabase);
                        if (std::filesystem::exists(sourceRegistry)) {
                            sqlite::backupSqliteDatabase(
                                sourceRegistry,
                                sqlite::SqliteImportRegistry::sidecarPath(stagedDatabasePath),
                                stopToken, sqlite::kDefaultBusyWait,
                                {"Falha ao copiar o banco de importa\xC3\xA7\xC3\xA3o",
                                 "sqlite backup data setup import registry",
                                 "sqlite backup data setup import registry init"});
                        }
                    } catch (const std::system_error& error) {
                        const bool canceled =
                            error.code() == std::make_error_code(std::errc::operation_canceled);
                        return complete({false,
                                         canceled ? "Configura\xC3\xA7\xC3\xA3o de dados cancelada"
                                                  : "Falha ao copiar o banco de dados",
                                         error.what(), databasePath});
                    } catch (const ports::OperationError& error) {
                        return complete({false, error.what(), error.diagnostic(), databasePath});
                    }

                    const sqlite::SqliteDatabaseValidator validator;
                    const auto validation = validator.validate(stagedDatabasePath, stopToken);
                    if (!validation.valid()) {
                        const auto canceled =
                            validation.status == ports::DatabaseValidationStatus::Canceled ||
                            stopToken.stop_requested();
                        return complete(
                            {false,
                             canceled
                                 ? "Configura\xC3\xA7\xC3\xA3o de dados cancelada"
                                 : "O banco de dados copiado n\xC3\xA3o \xC3\xA9 v\xC3\xA1lido",
                             validation.message + (validation.diagnostic.empty()
                                                       ? std::string{}
                                                       : "; " + validation.diagnostic),
                             databasePath});
                    }
                } else {
                    sqlite::SqliteSsaImportWriter::createEmpty(stagedDatabasePath, columns);
                }

                if (stopToken.stop_requested()) {
                    return complete(
                        {false, "Configura\xC3\xA7\xC3\xA3o de dados cancelada", {}, databasePath});
                }
                // Initial setup is all-or-nothing: the import runs in the private area, so a
                // rejected workbook fails the setup and leaves the project tree untouched.
                if (importsXlsx) {
                    SpreadsheetImportWorkflowPort workflow(stagedInputDirectory, stagedDatabasePath,
                                                           columns);
                    ports::ImportExternalFilesRequest importRequest;
                    importRequest.files = request.xlsxFiles;
                    // Warnings that do not block the setup (P88 invalid counts, folded repeats,
                    // new SAM sectors) otherwise reach only the log (P107).
                    std::mutex noticesMutex;
                    importRequest.progress = [&notices,
                                              &noticesMutex](const ports::WorkflowProgress& event) {
                        if (event.level != ports::WorkflowProgressLevel::Warning) {
                            return;
                        }
                        const std::scoped_lock lock(noticesMutex);
                        notices.push_back(event.fileName.empty()
                                              ? event.status
                                              : event.fileName + ": " + event.status);
                    };
                    const auto imported = workflow.importExternalFiles(importRequest, stopToken);
                    if (!imported.ok() ||
                        (imported.warning && !imported.informationalWarningOnly)) {
                        const auto canceled = imported.status == ports::WorkflowStatus::Canceled ||
                                              stopToken.stop_requested();
                        auto diagnostic = imported.message;
                        if (!imported.diagnostic.empty()) {
                            if (!diagnostic.empty()) {
                                diagnostic += "; ";
                            }
                            diagnostic += imported.diagnostic;
                        }
                        return complete({false,
                                         canceled ? "Configura\xC3\xA7\xC3\xA3o de dados cancelada"
                                                  : "Falha ao importar as planilhas selecionadas",
                                         std::move(diagnostic), databasePath});
                    }
                }

                if (stopToken.stop_requested()) {
                    return complete(
                        {false, "Configura\xC3\xA7\xC3\xA3o de dados cancelada", {}, databasePath});
                }

                // A sidecar left at the destination belongs to a removed database (the setup
                // refuses an existing one). It may hold what no rebuild recovers (weekly history;
                // since P103 step 3 the source values) or belong to a database created meanwhile
                // (P96 item 5): kept aside and reported, the user decides. Such a database can also
                // have brought a journal since the first check.
                if (const auto refusal = pendingJournalRefusal(databasePath)) {
                    return complete(*refusal);
                }
                const auto destinationSidecar =
                    sqlite::SqliteActivityAnalyticsProjection::sidecarPath(databasePath);
                struct Leftover {
                    std::filesystem::path path;
                    const char* what{};
                    const char* keeps{};
                };
                // std::array replaces the C-style array (DeepSource CXX-W2066).
                const std::array<Leftover, 2> leftovers{
                    {{destinationSidecar, "O arquivo de analytics",
                      "hist\xC3\xB3rico semanal preservado"},
                     {sqlite::SqliteImportRegistry::sidecarPath(databasePath),
                      "O banco de importa\xC3\xA7\xC3\xA3o",
                      "valores de origem das planilhas preservados"}}};
                const auto timestamp = QDateTime::currentDateTime()
                                           .toString(QStringLiteral("yyyyMMdd-HHmmss"))
                                           .toStdString();
                // A file kept by a setup in the same second has this name already: the publisher
                // never replaces it, the next free name is taken.
                const auto keepAside = [this](const std::filesystem::path& original,
                                              const std::string& suffix) {
                    std::filesystem::path kept;
                    ports::ExclusiveFilePublishResult moved{
                        ports::ExclusiveFilePublishStatus::DestinationExists, {}};
                    for (std::size_t attempt = 0;
                         moved.status == ports::ExclusiveFilePublishStatus::DestinationExists &&
                         attempt < kMaxConsolidationDestinationAttempts;
                         ++attempt) {
                        kept = original;
                        kept += suffix + (attempt == 0 ? "" : "-" + std::to_string(attempt));
                        moved = filePublisher_(original, kept);
                    }
                    return std::pair{moved, kept};
                };
                for (const auto& leftover : leftovers) {
                    if (!std::filesystem::exists(leftover.path)) {
                        continue;
                    }
                    const auto [moved, kept] = keepAside(leftover.path, ".anterior-" + timestamp);
                    if (moved.status != ports::ExclusiveFilePublishStatus::Succeeded) {
                        return failAndRollBack({false, "Falha ao configurar os dados",
                                                qt::toUtf8(kept) + ": " + moved.diagnostic,
                                                databasePath});
                    }
                    keptLeftovers.push_back(
                        {leftover.path, kept,
                         std::string{leftover.what} +
                             " que j\xC3\xA1 estava na pasta foi guardado como " +
                             qt::toUtf8(kept) + " (" + leftover.keeps +
                             "; apague-o ou restaure-o se for de outro banco)."});
                }
                // The staged one (copied or built by the import) travels ahead of its database;
                // without it the next start of the app builds the analytics again.
                if (const auto stagedSidecar =
                        sqlite::SqliteActivityAnalyticsProjection::sidecarPath(stagedDatabasePath);
                    std::filesystem::exists(stagedSidecar)) {
                    publishedSidecars.push_back(destinationSidecar);
                    sqlite::backupSqliteDatabase(stagedSidecar, destinationSidecar, stopToken,
                                                 sqlite::kDefaultBusyWait,
                                                 {"Falha ao publicar o arquivo de analytics",
                                                  "sqlite backup data setup analytics publication",
                                                  "sqlite backup data setup analytics "
                                                  "publication init"});
                }
                // P103: the staged import database (copied or built by the import) travels with
                // its database; since step 3 it holds the source values, so the XLSX setup
                // publishes it too. One left at the destination was kept aside above.
                if (const auto stagedRegistry =
                        sqlite::SqliteImportRegistry::sidecarPath(stagedDatabasePath);
                    std::filesystem::exists(stagedRegistry)) {
                    publishedSidecars.push_back(
                        sqlite::SqliteImportRegistry::sidecarPath(databasePath));
                    sqlite::backupSqliteDatabase(
                        stagedRegistry, publishedSidecars.back(), stopToken,
                        sqlite::kDefaultBusyWait,
                        {"Falha ao publicar o banco de importa\xC3\xA7\xC3\xA3o",
                         "sqlite backup data setup import registry publication",
                         "sqlite backup data setup import registry publication init"});
                }
                // The processed copies reach the project tree only together with the database.
                if (const auto moveError = moveInputCopies(filePublisher_, stagedInputDirectory,
                                                           inputDirectory, movedCopies)) {
                    return failAndRollBack({false, "Falha ao mover as planilhas processadas",
                                            *moveError, databasePath});
                }
                std::string keptDiagnostic;
                if (keepsNonSqliteFile) {
                    const auto [moved, kept] = keepAside(databasePath, ".corrompido-" + timestamp);
                    if (moved.status != ports::ExclusiveFilePublishStatus::Succeeded) {
                        return failAndRollBack({false,
                                                "Falha ao guardar o arquivo anterior, que "
                                                "n\xC3\xA3o \xC3\xA9 banco SQLite",
                                                qt::toUtf8(kept) + ": " + moved.diagnostic,
                                                databasePath});
                    }
                    // Review 2026-11-30: a failed publication below renames it back too.
                    keptLeftovers.push_back({databasePath, kept, {}});
                    keptDiagnostic = "previous file is not SQLite, kept as " + qt::toUtf8(kept);
                }
                const auto published = filePublisher_(stagedDatabasePath, databasePath);
                if (published.status != ports::ExclusiveFilePublishStatus::Succeeded) {
                    return failAndRollBack(
                        {false,
                         published.status == ports::ExclusiveFilePublishStatus::DestinationExists
                             ? "O banco de destino j\xC3\xA1 existe"
                             : "Falha ao publicar o banco de dados",
                         // The non-SQLite file is renamed back by the rollback, so it is not
                         // named as kept; a failed restore is in the diagnostic.
                         published.diagnostic, databasePath});
                }

                ports::DataSetupResult done{true,
                                            "Configura\xC3\xA7\xC3\xA3o de dados conclu\xC3\xAD"
                                            "da",
                                            keptDiagnostic, databasePath};
                for (const auto& leftover : keptLeftovers) {
                    if (!leftover.notice.empty()) {
                        notices.push_back(leftover.notice);
                    }
                }
                for (const auto& notice : notices) {
                    done.notice += (done.notice.empty() ? "" : "\n") + notice;
                }
                return complete(std::move(done));
            } catch (const std::exception& exception) {
                return failAndRollBack({false,
                                        stopToken.stop_requested()
                                            ? "Configura\xC3\xA7\xC3\xA3o de dados cancelada"
                                            : "Falha ao configurar os dados",
                                        exception.what(), databasePath});
            }
        } catch (const std::exception& exception) {
            return {false,
                    stopToken.stop_requested() ? "Configura\xC3\xA7\xC3\xA3o de dados cancelada"
                                               : "Falha ao configurar os dados",
                    exception.what(), databasePath};
        }
    }

} // namespace ssa::infra::importing
