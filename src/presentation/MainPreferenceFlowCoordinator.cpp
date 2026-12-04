// Implementation of MainPreferenceFlowCoordinator: preferences snapshot, saved filters, presets
// and the option sections (save and restore "meu padrao", program defaults, restore all, import).
#include "presentation/MainPreferenceFlowCoordinator.h"

#include "presentation/FilterPreferencesNormalizer.h"
#include "presentation/UserPreferencesCoordinator.h"
#include "qt/FilesystemPath.h"

#include <QDebug>
#include <QStringList>
#include <QVariantMap>
#include <QtConcurrentRun>

#include <algorithm>
#include <filesystem>
#include <memory>
#include <span>
#include <stdexcept>
#include <system_error>
#include <utility>

namespace ssa::presentation {

    namespace {
        std::filesystem::path localFilePath(const QUrl& url) {
            return qt::toFileSystemPath(url.toLocalFile());
        }

        std::string savePresetFile(const std::shared_ptr<ports::IFilterPresetStore>& store,
                                   const std::filesystem::path& path,
                                   const ports::FilterPresetSnapshot& snapshot,
                                   const std::stop_token& stopToken, bool& canceled) {
            try {
                store->save(path, snapshot, stopToken);
                return {};
            } catch (const std::system_error& exc) {
                if (exc.code() == std::errc::operation_canceled) {
                    canceled = true;
                    return {};
                }
                qWarning() << "MainPreferenceFlowCoordinator::savePresetFile" << qt::toQString(path)
                           << exc.what();
                return exc.what();
            } catch (const std::exception& exc) {
                qWarning() << "MainPreferenceFlowCoordinator::savePresetFile" << qt::toQString(path)
                           << exc.what();
                return exc.what();
            } catch (...) {
                qWarning() << "MainPreferenceFlowCoordinator::savePresetFile" << qt::toQString(path)
                           << "unknown error";
                return "Erro desconhecido ao exportar filtros";
            }
        }

        FilterPresetLoadResult
        loadPresetFile(const std::shared_ptr<ports::IFilterPresetStore>& store,
                       const std::filesystem::path& path, const std::stop_token& stopToken,
                       bool& canceled) {
            try {
                return {store->load(path, stopToken), {}};
            } catch (const std::system_error& exc) {
                if (exc.code() == std::errc::operation_canceled) {
                    canceled = true;
                    return {};
                }
                qWarning() << "MainPreferenceFlowCoordinator::loadPresetFile" << qt::toQString(path)
                           << exc.what();
                return {{}, exc.what()};
            } catch (const std::exception& exc) {
                qWarning() << "MainPreferenceFlowCoordinator::loadPresetFile" << qt::toQString(path)
                           << exc.what();
                return {{}, exc.what()};
            } catch (...) {
                qWarning() << "MainPreferenceFlowCoordinator::loadPresetFile" << qt::toQString(path)
                           << "unknown error";
                return {{}, "Erro desconhecido ao importar filtros"};
            }
        }

        bool hasFilterState(const ports::FilterPreferencesSnapshot& filters) {
            return !filters.searchText.empty() || !filters.quickSector.empty() ||
                   !filters.columnFilters.empty() || !filters.advancedTextFilters.empty() ||
                   !filters.advancedYear.empty() || !filters.advancedWeek.empty() ||
                   !filters.issueYear.empty() || !filters.executionYear.empty() ||
                   !filters.reprogrammingValues.empty() || !filters.issueWeekStart.empty() ||
                   !filters.issueWeekEnd.empty() || !filters.executionWeekStart.empty() ||
                   !filters.executionWeekEnd.empty() || filters.derivationMode != "all" ||
                   filters.excludeScaSesSte || filters.onlyReprogrammed;
        }

        QString normalizedName(const QString& name) {
            return name.trimmed();
        }

        bool savedFilterNameEquals(const ports::SavedFilterSnapshot& filter, const QString& name) {
            return QString::fromStdString(filter.name).compare(name, Qt::CaseInsensitive) == 0;
        }

        void sortSavedFilters(std::vector<ports::SavedFilterSnapshot>& filters) {
            std::ranges::sort(filters, [](const auto& lhs, const auto& rhs) {
                return QString::fromStdString(lhs.name).localeAwareCompare(
                           QString::fromStdString(rhs.name)) < 0;
            });
        }

        bool sameSavedFilters(const std::vector<ports::SavedFilterSnapshot>& lhs,
                              const std::vector<ports::SavedFilterSnapshot>& rhs) {
            if (lhs.size() != rhs.size()) {
                return false;
            }
            for (std::size_t index = 0; index < lhs.size(); ++index) {
                if (lhs[index].name != rhs[index].name ||
                    lhs[index].filters != rhs[index].filters) {
                    return false;
                }
            }
            return true;
        }

    } // namespace

    MainPreferenceFlowCoordinator::MainPreferenceFlowCoordinator(
        BrowseViewModel& browse, UiSettingsViewModel& ui, ColumnSettingsModel& columns,
        WorkflowCommandViewModel& workflows, UserPreferencesCoordinator& preferences,
        std::shared_ptr<ports::IFilterPresetStore> presetStore,
        application::FilterPresetService& presetService, QObject* parent)
        : QObject(parent), browse_(browse), ui_(ui), columns_(columns), workflows_(workflows),
          preferences_(preferences), presetStore_(std::move(presetStore)),
          presetService_(presetService) {
        connect(&exportPresetWatcher_, &QFutureWatcher<void>::finished, this,
                &MainPreferenceFlowCoordinator::finishExportFilterPreset);
        connect(&importPresetWatcher_, &QFutureWatcher<void>::finished, this,
                &MainPreferenceFlowCoordinator::finishImportFilterPreset);
    }

    MainPreferenceFlowCoordinator::~MainPreferenceFlowCoordinator() {
        shutdown();
    }

    void MainPreferenceFlowCoordinator::shutdown() {
        if (shuttingDown_) {
            return;
        }
        shuttingDown_ = true;
        emit shutdownStarted();
        disconnect(&exportPresetWatcher_, nullptr, this, nullptr);
        disconnect(&importPresetWatcher_, nullptr, this, nullptr);
        cancel();
    }

    bool MainPreferenceFlowCoordinator::running() const {
        return exportPresetWatcher_.isRunning() || importPresetWatcher_.isRunning();
    }

    bool MainPreferenceFlowCoordinator::canceling() const {
        return (exportPresetWatcher_.isRunning() && exportPresetStopSource_.stop_requested()) ||
               (importPresetWatcher_.isRunning() && importPresetStopSource_.stop_requested());
    }

    bool MainPreferenceFlowCoordinator::canCancel() const {
        return running() && !canceling();
    }

    void MainPreferenceFlowCoordinator::cancel() {
        if (!canCancel()) {
            return;
        }
        exportPresetStopSource_.request_stop();
        importPresetStopSource_.request_stop();
        emit stateChanged();
    }

    ports::UserPreferencesSnapshot MainPreferenceFlowCoordinator::buildPreferencesSnapshot() const {
        ports::UserPreferencesSnapshot snapshot;
        ui_.writePreferences(snapshot);
        // Applied columns only: browse_ already wrote them; the column popup draft is not state.
        browse_.writePreferences(snapshot);
        snapshot.savedFilters = savedFilters_;
        snapshot.userDefaults = userDefaults_;
        workflows_.writePreferences(snapshot);
        normalizeFilterPreferences(snapshot.filters);
        normalizeSavedFilterPreferences(snapshot.savedFilters);
        return snapshot;
    }

    QVariantList MainPreferenceFlowCoordinator::savedFilters() const {
        QVariantList filters;
        filters.reserve(static_cast<qsizetype>(savedFilters_.size()));
        for (const auto& saved : savedFilters_) {
            QVariantMap item;
            item.insert(QStringLiteral("name"), QString::fromStdString(saved.name));
            filters.push_back(item);
        }
        return filters;
    }

    void MainPreferenceFlowCoordinator::applyStoredPreferences(
        const ports::UserPreferencesSnapshot& snapshot) {
        ui_.applyPreferences(snapshot);
        browse_.applyPreferences(snapshot);
        columns_.applyPreferences(snapshot);
        workflows_.applyPreferences(snapshot);
        auto storedSavedFilters = snapshot.savedFilters;
        normalizeSavedFilterPreferences(storedSavedFilters);
        setSavedFilters(std::move(storedSavedFilters));
        userDefaults_ = snapshot.userDefaults;
        emit userDefaultsChanged();
    }

    void MainPreferenceFlowCoordinator::scheduleSavePreferences() {
        if (shuttingDown_) {
            return;
        }
        preferences_.scheduleSave([this] { return buildPreferencesSnapshot(); });
    }

    void MainPreferenceFlowCoordinator::saveAppliedColumnPreferences(
        std::vector<std::string> visibleColumns, std::map<std::string, int> columnWidths) {
        if (shuttingDown_) {
            return;
        }
        auto snapshot = buildPreferencesSnapshot();
        snapshot.visibleColumns = std::move(visibleColumns);
        snapshot.columnWidths = std::move(columnWidths);
        preferences_.saveNowOrSchedule(std::move(snapshot));
    }

    void MainPreferenceFlowCoordinator::saveNowOrSchedule() {
        if (shuttingDown_) {
            return;
        }
        preferences_.saveNowOrSchedule(buildPreferencesSnapshot());
    }

    void MainPreferenceFlowCoordinator::savePreferences() {
        if (shuttingDown_) {
            return;
        }
        saveNowOrSchedule();
        emit this->statusMessageRequested("Salvamento solicitado");
    }

    bool MainPreferenceFlowCoordinator::hasActiveFilter() const {
        const auto snapshot = buildPreferencesSnapshot();
        auto filters = snapshot.filters;
        normalizeFilterPreferences(filters);
        return hasFilterState(filters);
    }

    void MainPreferenceFlowCoordinator::notifyNoActiveFilter() {
        if (shuttingDown_) {
            return;
        }
        emit this->statusMessageRequested("Aplique algum filtro antes de salvar");
    }

    QString MainPreferenceFlowCoordinator::suggestedFilterName() const {
        const auto snapshot = buildPreferencesSnapshot();
        auto searchText = QString::fromStdString(snapshot.filters.searchText).trimmed();
        if (!searchText.isEmpty()) {
            return searchText;
        }
        if (!snapshot.filters.quickSector.empty()) {
            return QString::fromStdString(snapshot.filters.quickSector);
        }
        return QStringLiteral("Filtro combinado %1").arg(savedFilters_.size() + 1);
    }

    void MainPreferenceFlowCoordinator::saveCurrentFilter(const QString& name) {
        if (shuttingDown_) {
            return;
        }
        const auto filterName = normalizedName(name);
        if (filterName.isEmpty()) {
            emit this->statusErrorRequested("Informe um nome para salvar o filtro");
            return;
        }
        if (filterName.size() > static_cast<qsizetype>(ports::kMaxSavedFilterNameLength)) {
            emit this->statusErrorRequested("Nome do filtro excede 128 caracteres");
            return;
        }
        if (savedFilters_.size() >= ports::kMaxSavedFilterCount) {
            emit this->statusErrorRequested("Limite de 200 filtros salvos atingido");
            return;
        }
        auto snapshot = buildPreferencesSnapshot();
        normalizeFilterPreferences(snapshot.filters);
        if (!hasFilterState(snapshot.filters)) {
            emit this->statusMessageRequested("Aplique algum filtro antes de salvar");
            return;
        }
        const auto nameExists = std::ranges::any_of(savedFilters_, [&filterName](const auto& item) {
            return savedFilterNameEquals(item, filterName);
        });
        if (nameExists) {
            emit this->statusMessageRequested("Filtro salvo com este nome ja existe");
            return;
        }
        const auto stateExists = std::ranges::any_of(savedFilters_, [&snapshot](const auto& item) {
            return item.filters == snapshot.filters;
        });
        if (stateExists) {
            emit this->statusMessageRequested("Este filtro ja esta salvo");
            return;
        }
        savedFilters_.push_back(
            ports::SavedFilterSnapshot{filterName.toStdString(), std::move(snapshot.filters)});
        sortSavedFilters(savedFilters_);
        emit savedFiltersChanged();
        saveNowOrSchedule();
        emit this->statusErrorClearRequested();
        emit this->statusMessageRequested("Filtro salvo");
    }

    void MainPreferenceFlowCoordinator::applySavedFilter(const QString& name) {
        if (shuttingDown_) {
            return;
        }
        const auto filterName = normalizedName(name);
        const auto filter = std::ranges::find_if(savedFilters_, [&filterName](const auto& item) {
            return savedFilterNameEquals(item, filterName);
        });
        if (filter == savedFilters_.end()) {
            emit this->statusErrorRequested("Filtro salvo nao encontrado");
            return;
        }
        ports::UserPreferencesSnapshot snapshot;
        snapshot.filters = filter->filters;
        normalizeFilterPreferences(snapshot.filters);
        browse_.setFilterPreferences(snapshot);
        browse_.apply();
        emit this->statusErrorClearRequested();
        emit this->statusMessageRequested("Filtro aplicado");
    }

    void MainPreferenceFlowCoordinator::removeSavedFilter(const QString& name) {
        if (shuttingDown_) {
            return;
        }
        const auto filterName = normalizedName(name);
        const auto previousSize = savedFilters_.size();
        std::erase_if(savedFilters_, [&filterName](const auto& item) {
            return savedFilterNameEquals(item, filterName);
        });
        if (savedFilters_.size() == previousSize) {
            emit this->statusErrorRequested("Filtro salvo nao encontrado");
            return;
        }
        emit savedFiltersChanged();
        saveNowOrSchedule();
        emit this->statusErrorClearRequested();
        emit this->statusMessageRequested("Filtro removido");
    }

    void MainPreferenceFlowCoordinator::exportFilterPreset(const QUrl& outputUrl) {
        if (shuttingDown_) {
            return;
        }
        if (!presetStore_) {
            emit this->statusErrorRequested("Exportacao de filtros nao configurada");
            return;
        }
        if (!outputUrl.isLocalFile()) {
            emit this->statusErrorRequested("Preset de filtros deve ser arquivo local");
            return;
        }
        if (exportPresetWatcher_.isRunning() || importPresetWatcher_.isRunning()) {
            emit this->statusErrorRequested("Operacao de filtros em andamento");
            return;
        }

        const auto store = presetStore_;
        const auto task = std::make_shared<ExportPresetTaskState>();
        exportPresetTask_ = task;
        exportPresetStopSource_ = std::stop_source{};
        const auto stopToken = exportPresetStopSource_.get_token();
        exportPresetWatcher_.setFuture(QtConcurrent::run(
            [store, path = localFilePath(outputUrl),
             snapshot = presetService_.createPresetWithClearedSearch(buildPreferencesSnapshot()),
             task, stopToken] {
                bool canceled = false;
                auto error = savePresetFile(store, path, snapshot, stopToken, canceled);
                const std::scoped_lock lock(task->mutex);
                task->error = std::move(error);
                task->canceled = canceled;
            }));
        emit stateChanged();
        emit this->statusMessageRequested("Exportando filtros");
    }

    void MainPreferenceFlowCoordinator::importFilterPreset(const QUrl& inputUrl) {
        if (shuttingDown_) {
            return;
        }
        if (!presetStore_) {
            emit this->statusErrorRequested("Importacao de filtros nao configurada");
            return;
        }
        if (!inputUrl.isLocalFile()) {
            emit this->statusErrorRequested("Preset de filtros deve ser arquivo local");
            return;
        }
        if (exportPresetWatcher_.isRunning() || importPresetWatcher_.isRunning()) {
            emit this->statusErrorRequested("Operacao de filtros em andamento");
            return;
        }

        const auto store = presetStore_;
        const auto task = std::make_shared<ImportPresetTaskState>();
        importPresetTask_ = task;
        importPresetStopSource_ = std::stop_source{};
        const auto stopToken = importPresetStopSource_.get_token();
        importPresetWatcher_.setFuture(
            QtConcurrent::run([store, path = localFilePath(inputUrl), task, stopToken] {
                bool canceled = false;
                auto result = loadPresetFile(store, path, stopToken, canceled);
                const std::scoped_lock lock(task->mutex);
                task->snapshot = std::move(result.snapshot);
                task->error = std::move(result.error);
                task->canceled = canceled;
            }));
        emit stateChanged();
        emit this->statusMessageRequested("Importando filtros");
    }

    void MainPreferenceFlowCoordinator::finishExportFilterPreset() {
        if (shuttingDown_) {
            return;
        }
        std::string error;
        bool canceled = false;
        const auto task = exportPresetTask_;
        if (task) {
            const std::scoped_lock lock(task->mutex);
            error = task->error;
            canceled = task->canceled;
        }
        exportPresetTask_.reset();
        emit stateChanged();
        if (canceled) {
            return;
        }
        if (error.empty()) {
            emit this->statusErrorClearRequested();
            emit this->statusMessageRequested("Filtros exportados");
        } else {
            emit this->statusErrorRequested("Falha ao exportar filtros");
        }
    }

    void MainPreferenceFlowCoordinator::finishImportFilterPreset() {
        if (shuttingDown_) {
            return;
        }
        FilterPresetLoadResult result;
        bool canceled = false;
        const auto task = importPresetTask_;
        if (task) {
            const std::scoped_lock lock(task->mutex);
            if (task->snapshot) {
                result.snapshot = *task->snapshot;
            }
            result.error = task->error;
            canceled = task->canceled;
        }
        importPresetTask_.reset();
        emit stateChanged();
        if (canceled) {
            return;
        }
        if (!result.error.empty()) {
            emit this->statusErrorRequested("Falha ao importar filtros");
            return;
        }
        auto baseSnapshot = buildPreferencesSnapshot();
        presetService_.applyPresetPreservingSearch(result.snapshot, baseSnapshot);
        normalizeFilterPreferences(baseSnapshot.filters);
        browse_.setFilterPreferences(baseSnapshot);
        browse_.apply();
        emit this->statusErrorClearRequested();
        emit this->statusMessageRequested("Filtros importados");
    }

    void MainPreferenceFlowCoordinator::saveSectionAsUserDefault(const QString& name) {
        if (shuttingDown_) {
            return;
        }
        const auto* section = knownSection(name);
        if (section == nullptr) {
            return;
        }
        auto values = std::make_shared<ports::UserPreferencesSnapshot>();
        ports::copyPreferenceSection(*section, buildPreferencesSnapshot(), *values);
        userDefaults_[std::string{section->name}] = std::move(values);
        emit userDefaultsChanged();
        saveNowOrSchedule();
        setDefaultsMessage(QStringLiteral("Meu padrao salvo"));
    }

    void MainPreferenceFlowCoordinator::restoreSectionUserDefault(const QString& name) {
        if (shuttingDown_) {
            return;
        }
        const auto* section = knownSection(name);
        if (section == nullptr) {
            return;
        }
        const auto saved = userDefaults_.find(std::string{section->name});
        if (saved == userDefaults_.end()) {
            setDefaultsMessage(QStringLiteral("Nenhum padrao salvo nesta secao"));
            return;
        }
        applySections(*saved->second, std::span{section, 1});
        setDefaultsMessage(QStringLiteral("Meu padrao aplicado"));
    }

    void MainPreferenceFlowCoordinator::restoreSectionFactoryDefault(const QString& name) {
        if (shuttingDown_) {
            return;
        }
        const auto* section = knownSection(name);
        if (section == nullptr) {
            return;
        }
        applySections(ports::defaultUserPreferences(), std::span{section, 1});
        setDefaultsMessage(QStringLiteral("Padrao do programa aplicado"));
    }

    bool MainPreferenceFlowCoordinator::hasUserDefault(const QString& section) const {
        return userDefaults_.contains(section.toStdString());
    }

    void MainPreferenceFlowCoordinator::restoreEverything() {
        if (shuttingDown_) {
            return;
        }
        const auto copy = backupBeforeReplacing(QStringLiteral("Opcoes nao restauradas"));
        if (!copy) {
            return;
        }
        applySections(ports::defaultUserPreferences(), ports::kPreferenceSections);
        setDefaultsMessage(QStringLiteral("Opcoes restauradas. Copia em %1.")
                               .arg(qt::toQString(copy->filename())));
    }

    std::optional<std::filesystem::path>
    MainPreferenceFlowCoordinator::backupBeforeReplacing(const QString& refusal) {
        try {
            return preferences_.backupFile();
        } catch (const std::exception& error) {
            qWarning() << "MainPreferenceFlowCoordinator backup before replacing" << error.what();
            setDefaultsMessage(QStringLiteral("%1: copia nao criada (%2)")
                                   .arg(refusal, QString::fromUtf8(error.what())));
            return std::nullopt;
        }
    }

    void MainPreferenceFlowCoordinator::importFrom(const QUrl& fileUrl) {
        if (shuttingDown_) {
            return;
        }
        if (!fileUrl.isLocalFile()) {
            setDefaultsMessage(QStringLiteral("Arquivo recusado: nao e um arquivo local"));
            return;
        }
        const auto path = localFilePath(fileUrl);
        ports::UserPreferencesSnapshot imported;
        try {
            imported = preferences_.readFile(path);
        } catch (const std::exception& error) {
            qWarning() << "MainPreferenceFlowCoordinator::importFrom" << qt::toQString(path)
                       << error.what();
            setDefaultsMessage(
                QStringLiteral("Arquivo recusado: %1").arg(QString::fromUtf8(error.what())));
            return;
        }
        if (!imported.ignoredKeys.empty()) {
            QStringList keys;
            for (const auto& key : imported.ignoredKeys) {
                keys << QString::fromStdString(key);
            }
            setDefaultsMessage(QStringLiteral("Arquivo recusado: valor de tipo errado em %1")
                                   .arg(keys.join(QStringLiteral(", "))));
            return;
        }
        // Review 2026-12-04: the file replaces every section, so the current options are copied
        // first, as for "Restaurar tudo".
        const auto copy = backupBeforeReplacing(QStringLiteral("Opcoes nao recuperadas"));
        if (!copy) {
            return;
        }
        // A file without "meu padrao" keeps the current one.
        if (!imported.userDefaults.empty()) {
            userDefaults_ = imported.userDefaults;
            emit userDefaultsChanged();
        }
        applySections(imported, ports::kPreferenceSections);
        setDefaultsMessage(
            QStringLiteral("Opcoes recuperadas de %1. Copia em %2.")
                .arg(qt::toQString(path.filename()), qt::toQString(copy->filename())));
    }

    const ports::PreferenceSection*
    MainPreferenceFlowCoordinator::knownSection(const QString& name) {
        const auto* section = ports::findPreferenceSection(name.toStdString());
        if (section == nullptr) {
            setDefaultsMessage(QStringLiteral("Secao de opcoes desconhecida: %1").arg(name));
        }
        return section;
    }

    // Owner 2026-12-03: restored or imported sections reach the view models that show them and
    // are saved through the queue of the preferences coordinator, so a delayed save still pending
    // builds its snapshot from these values and never writes an older one back.
    void MainPreferenceFlowCoordinator::applySections(
        const ports::UserPreferencesSnapshot& values,
        const std::span<const ports::PreferenceSection> sections) {
        auto snapshot = buildPreferencesSnapshot();
        bool tableChanged = false;
        for (const auto& section : sections) {
            ports::copyPreferenceSection(section, values, snapshot);
            tableChanged = tableChanged || section.name == "table";
        }
        ui_.applyPreferences(snapshot);
        // The setters, not applyPreferences: that one also restarts the SAM refresh timer.
        workflows_.setImportRowsPerChunk(snapshot.importExecution.rowsPerChunk);
        workflows_.setImportSqliteBusyWaitMs(snapshot.importExecution.sqliteBusyWaitMs);
        if (tableChanged) {
            // As at startup: the filter state goes back unchanged (its undo list is cleared),
            // then the first page loads with the new size, columns and sort.
            browse_.applyPreferences(snapshot);
            columns_.applyPreferences(snapshot);
            browse_.apply();
        }
        saveNowOrSchedule();
    }

    void MainPreferenceFlowCoordinator::setDefaultsMessage(const QString& message) {
        if (defaultsMessage_ == message) {
            return;
        }
        defaultsMessage_ = message;
        emit defaultsMessageChanged();
    }

    void MainPreferenceFlowCoordinator::requestSaveFromSignal() {
        if (shuttingDown_) {
            return;
        }
        scheduleSavePreferences();
    }

    void MainPreferenceFlowCoordinator::setSavedFilters(
        std::vector<ports::SavedFilterSnapshot> filters) {
        sortSavedFilters(filters);
        normalizeSavedFilterPreferences(filters);
        if (sameSavedFilters(savedFilters_, filters)) {
            return;
        }
        savedFilters_ = std::move(filters);
        emit savedFiltersChanged();
    }

} // namespace ssa::presentation
