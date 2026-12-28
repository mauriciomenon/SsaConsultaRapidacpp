// Implementation of MainPreferenceFlowCoordinator: preferences snapshot, saved filters, presets
// and the option sections (save and restore "meu padrao", program defaults, restore all, import).
#include "presentation/MainPreferenceFlowCoordinator.h"
#include "domain/ColumnCatalog.h"
#include "domain/TextFilterToken.h"

#include "presentation/AsyncOperationErrorLog.h"
#include "presentation/FilterPreferencesNormalizer.h"
#include "presentation/UserPreferencesCoordinator.h"
#include "qt/FilesystemPath.h"

#include <QDebug>
#include <QStringList>
#include <QVariantMap>
#include <QtConcurrentRun>

#include <algorithm>
#include <filesystem>
#include <iterator>
#include <memory>
#include <span>
#include <stdexcept>
#include <string_view>
#include <system_error>
#include <utility>

namespace ssa::presentation {

    namespace {
        // The ignored key of a user theme left out on reading (UserPreferencesJsonCodec).
        constexpr std::string_view kUserThemeKeyPrefix{"user_themes."};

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
                return failureText(exc);
            } catch (const std::exception& exc) {
                qWarning() << "MainPreferenceFlowCoordinator::savePresetFile" << qt::toQString(path)
                           << exc.what();
                return failureText(exc);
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
                return {{}, failureText(exc)};
            } catch (const std::exception& exc) {
                qWarning() << "MainPreferenceFlowCoordinator::loadPresetFile" << qt::toQString(path)
                           << exc.what();
                return {{}, failureText(exc)};
            } catch (...) {
                qWarning() << "MainPreferenceFlowCoordinator::loadPresetFile" << qt::toQString(path)
                           << "unknown error";
                return {{}, "Erro desconhecido ao importar filtros"};
            }
        }

        bool sameTable(const ports::UserPreferencesSnapshot& left,
                       const ports::UserPreferencesSnapshot& right) {
            const auto& table = *ports::findPreferenceSection("table");
            ports::UserPreferencesSnapshot leftTable;
            ports::UserPreferencesSnapshot rightTable;
            ports::copyPreferenceSection(table, left, leftTable);
            ports::copyPreferenceSection(table, right, rightTable);
            return leftTable == rightTable;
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
        application::FilterPresetService& presetService,
        std::function<TableOnScreen()> tableOnScreen, QObject* parent)
        : QObject(parent), browse_(browse), ui_(ui), columns_(columns), workflows_(workflows),
          preferences_(preferences), presetStore_(std::move(presetStore)),
          presetService_(presetService), tableOnScreen_(std::move(tableOnScreen)) {
        connect(&exportPresetWatcher_, &QFutureWatcher<void>::finished, this,
                &MainPreferenceFlowCoordinator::finishExportFilterPreset);
        connect(&importPresetWatcher_, &QFutureWatcher<void>::finished, this,
                &MainPreferenceFlowCoordinator::finishImportFilterPreset);
        connect(&preferences_, &UserPreferencesCoordinator::fileRead, this,
                &MainPreferenceFlowCoordinator::finishRead);
        connect(&preferences_, &UserPreferencesCoordinator::backupFinished, this,
                &MainPreferenceFlowCoordinator::finishBackup);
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

    ports::UserPreferencesSnapshot
    MainPreferenceFlowCoordinator::buildFinalPreferencesSnapshot() const {
        auto snapshot = buildPreferencesSnapshot();
        if (!editStart_) {
            return snapshot;
        }
        for (const auto& section : ports::kPreferenceSections) {
            ports::copyPreferenceSection(section, *editStart_, snapshot);
        }
        snapshot.filtersVisible = editStart_->filtersVisible;
        snapshot.bottomPaneHeight = editStart_->bottomPaneHeight;
        snapshot.samRefresh = editStart_->samRefresh;
        return snapshot;
    }

    void MainPreferenceFlowCoordinator::followUserTheme(const QString& from, const QString& to) {
        const auto oldName = from.toStdString();
        if (editStart_ && editStart_->theme == oldName) {
            editStart_->theme = to.toStdString();
        }
        if (const auto saved = userDefaults_.find("appearance");
            saved != userDefaults_.end() && saved->second->theme == oldName) {
            auto values = *saved->second;
            values.theme = to.toStdString();
            saved->second =
                std::make_shared<const ports::UserPreferencesSnapshot>(std::move(values));
            emit userDefaultsChanged();
        }
        saveNowOrSchedule();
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
        preferences_.scheduleSave([this] { return buildFinalPreferencesSnapshot(); });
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
        preferences_.saveNowOrSchedule(buildFinalPreferencesSnapshot());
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
        // The snapshot holds the quick sector as a value of the executor filter.
        const auto executor = snapshot.filters.advancedTextFilters.find(
            std::string{domain::ColumnCatalog::executorColumnKey()});
        if (executor != snapshot.filters.advancedTextFilters.end()) {
            const auto tokens = domain::parseTextFilterTokens(executor->second);
            if (tokens.ordered.size() == 1 &&
                tokens.ordered.front().filterOperator == domain::TextFilterOperator::Equals) {
                return QString::fromStdString(tokens.ordered.front().value);
            }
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
        static_assert(ports::kMaxSavedFilterNameLength == 128U &&
                          ports::kMaxSavedFilterCount == 200U,
                      "the two messages below spell these limits");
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
            emit this->statusMessageRequested("Filtro salvo com este nome j\xC3\xA1 existe");
            return;
        }
        const auto stateExists = std::ranges::any_of(savedFilters_, [&snapshot](const auto& item) {
            return item.filters == snapshot.filters;
        });
        if (stateExists) {
            emit this->statusMessageRequested("Este filtro j\xC3\xA1 est\xC3\xA1 salvo");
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
            emit this->statusErrorRequested("Filtro salvo n\xC3\xA3o encontrado");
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
            emit this->statusErrorRequested("Filtro salvo n\xC3\xA3o encontrado");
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
            emit this->statusErrorRequested(
                "Exporta\xC3\xA7\xC3\xA3o de filtros n\xC3\xA3o configurada");
            return;
        }
        if (!outputUrl.isLocalFile()) {
            emit this->statusErrorRequested("Preset de filtros deve ser arquivo local");
            return;
        }
        if (exportPresetWatcher_.isRunning() || importPresetWatcher_.isRunning()) {
            emit this->statusErrorRequested("Opera\xC3\xA7\xC3\xA3o de filtros em andamento");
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
            emit this->statusErrorRequested(
                "Importa\xC3\xA7\xC3\xA3o de filtros n\xC3\xA3o configurada");
            return;
        }
        if (!inputUrl.isLocalFile()) {
            emit this->statusErrorRequested("Preset de filtros deve ser arquivo local");
            return;
        }
        if (exportPresetWatcher_.isRunning() || importPresetWatcher_.isRunning()) {
            emit this->statusErrorRequested("Opera\xC3\xA7\xC3\xA3o de filtros em andamento");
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

    void MainPreferenceFlowCoordinator::storeUserDefault(const ports::PreferenceSection& section) {
        auto values = std::make_shared<ports::UserPreferencesSnapshot>();
        ports::copyPreferenceSection(section, shownValues(section), *values);
        userDefaults_[std::string{section.name}] = std::move(values);
    }

    void MainPreferenceFlowCoordinator::saveAllAsUserDefault() {
        if (shuttingDown_) {
            return;
        }
        for (const auto& section : ports::kPreferenceSections) {
            storeUserDefault(section);
        }
        emit userDefaultsChanged();
        preferences_.saveNowOrSchedule(buildFinalPreferencesSnapshot());
        // Owner 2026-12-04 (P148 o8): "Meu padrao salvo" before.
        setDefaultsMessage(QStringLiteral("Padr\u00E3o do usu\u00E1rio salvo"));
    }

    void MainPreferenceFlowCoordinator::restoreAllUserDefaults() {
        if (shuttingDown_) {
            return;
        }
        if (userDefaults_.empty()) {
            setDefaultsMessage(QStringLiteral("Nenhum padr\u00E3o do usu\u00E1rio salvo"));
            return;
        }
        const auto now = optionsOnScreen();
        auto values = now;
        for (const auto& section : ports::kPreferenceSections) {
            if (const auto saved = userDefaults_.find(std::string{section.name});
                saved != userDefaults_.end()) {
                ports::copyPreferenceSection(section, *saved->second, values);
            }
        }
        applyAllSectionsOnScreen(values, now);
        setDefaultsMessage(QStringLiteral("Padr\u00E3o do usu\u00E1rio carregado"));
    }

    void MainPreferenceFlowCoordinator::applyAllSectionsOnScreen(
        const ports::UserPreferencesSnapshot& values, const ports::UserPreferencesSnapshot& now) {
        applyOtherSections(values);
        // The table only when it changed: applying it loads the first page again.
        if (!sameTable(values, now)) {
            applySectionOnScreen(values, *ports::findPreferenceSection("table"));
        }
    }

    void MainPreferenceFlowCoordinator::applyOtherSections(
        const ports::UserPreferencesSnapshot& values) {
        std::vector<ports::PreferenceSection> others;
        std::ranges::copy_if(ports::kPreferenceSections, std::back_inserter(others),
                             [](const auto& section) { return section.name != "table"; });
        applySections(values, others);
    }

    ports::UserPreferencesSnapshot MainPreferenceFlowCoordinator::optionsOnScreen() const {
        auto snapshot = buildPreferencesSnapshot();
        tableOnScreen_().browse.writePreferences(snapshot);
        return snapshot;
    }

    void MainPreferenceFlowCoordinator::beginOptionsEdit() {
        editStart_ = buildPreferencesSnapshot();
        editedTab_.reset();
        if (const auto table = tableOnScreen_(); &table.browse != &browse_) {
            editedTab_ = EditedTab{&table.browse, &table.columns, {}};
            table.browse.writePreferences(editedTab_->start);
        }
    }

    void MainPreferenceFlowCoordinator::applyOptionsEdit() {
        if (!editStart_) {
            return;
        }
        const auto start = std::move(*editStart_);
        editStart_.reset();
        editedTab_.reset();
        if (buildPreferencesSnapshot() != start) {
            saveNowOrSchedule();
        }
    }

    void MainPreferenceFlowCoordinator::discardOptionsEdit() {
        if (shuttingDown_ || !editStart_) {
            return;
        }
        const auto start = *editStart_;
        const auto putTableBack = [this](const ports::UserPreferencesSnapshot& table,
                                         BrowseViewModel& browse, ColumnSettingsModel& columns) {
            ports::UserPreferencesSnapshot shown;
            browse.writePreferences(shown);
            if (!sameTable(table, shown)) {
                applyTableTo(table, browse, columns);
            }
        };
        // The search tab of the opening, in front or not by now, takes its own table back.
        const auto tab = std::exchange(editedTab_, std::nullopt);
        if (tab && tab->browse) {
            putTableBack(tab->start, *tab->browse, *tab->columns);
        }
        // Another tab in front is a copy of the current search that ended with Preferencias open.
        if (const auto table = tableOnScreen_();
            &table.browse != &browse_ && (!tab || tab->browse != &table.browse)) {
            putTableBack(start, table.browse, table.columns);
        }
        const auto now = buildPreferencesSnapshot();
        // Nothing changed since the opening: no signal to the screen and no save.
        if (now == start) {
            editStart_.reset();
            return;
        }
        // Keep editStart_ set while restoring the screen so no signal writes the draft to disk.
        // Not in a section: a restore or an import never changes it (preferences-schema.md).
        ui_.setFiltersVisible(start.filtersVisible);
        ui_.setBottomPaneHeight(start.bottomPaneHeight);
        // The SAM tab writes its options at once; its timer restarts only when they changed.
        if (now.samRefresh != start.samRefresh) {
            workflows_.applyPreferences(start);
        }
        applyOtherSections(start);
        if (!sameTable(start, now)) {
            applySections(start, std::span{ports::findPreferenceSection("table"), 1});
        }
        editStart_.reset();
    }

    ports::UserPreferencesSnapshot
    MainPreferenceFlowCoordinator::shownValues(const ports::PreferenceSection& section) const {
        auto snapshot = buildPreferencesSnapshot();
        if (section.name == "table") {
            // The tab on screen and its column list as Preferencias shows it, applied or not.
            const auto table = tableOnScreen_();
            table.browse.writePreferences(snapshot);
            // The columns checked in the list, in the order of the table on screen (the user may
            // have dragged them); a column checked but not applied yet goes at the end.
            const auto checked = table.columns.visibleKeys();
            std::vector<std::string> shown;
            for (const auto& key : snapshot.visibleColumns) {
                if (std::ranges::find(checked, key) != checked.end()) {
                    shown.push_back(key);
                }
            }
            for (const auto& key : checked) {
                if (std::ranges::find(shown, key) == shown.end()) {
                    shown.push_back(key);
                }
            }
            snapshot.visibleColumns = std::move(shown);
        }
        return snapshot;
    }

    void MainPreferenceFlowCoordinator::applySectionOnScreen(
        const ports::UserPreferencesSnapshot& values, const ports::PreferenceSection& section) {
        const auto table = section.name == "table" ? std::optional{tableOnScreen_()} : std::nullopt;
        if (!table || &table->browse == &browse_) {
            applySections(values, std::span{&section, 1});
            return;
        }
        // A search tab: only its own view changes; the saved options follow the live search.
        applyTableTo(values, table->browse, table->columns);
    }

    void MainPreferenceFlowCoordinator::applyTableTo(const ports::UserPreferencesSnapshot& values,
                                                     BrowseViewModel& browse,
                                                     ColumnSettingsModel& columns) {
        ports::UserPreferencesSnapshot state;
        browse.writePreferences(state);
        ports::copyPreferenceSection(*ports::findPreferenceSection("table"), values, state);
        browse.applyPreferences(state);
        columns.applyPreferences(state);
        browse.apply();
    }

    void MainPreferenceFlowCoordinator::restoreEverything() {
        if (shuttingDown_ || replacementBusy()) {
            return;
        }
        replacement_ = Replacement{ports::defaultUserPreferences(), {}};
        preferences_.requestBackup(buildFinalPreferencesSnapshot());
    }

    bool MainPreferenceFlowCoordinator::replacementBusy() {
        if (!replacement_ && !importing_) {
            return false;
        }
        setDefaultsMessage(
            QStringLiteral("Aguarde: a opera\u00E7\u00E3o anterior ainda est\u00E1 em andamento"));
        return true;
    }

    void MainPreferenceFlowCoordinator::importFrom(const QUrl& fileUrl) {
        if (shuttingDown_) {
            return;
        }
        if (!fileUrl.isLocalFile()) {
            setDefaultsMessage(
                QStringLiteral("Arquivo recusado: n\u00E3o \u00E9 um arquivo local"));
            return;
        }
        if (replacementBusy()) {
            return;
        }
        importing_ = localFilePath(fileUrl);
        preferences_.requestRead(*importing_);
    }

    void MainPreferenceFlowCoordinator::finishRead(const ports::UserPreferencesSnapshot& snapshot,
                                                   const QString& error) {
        if (shuttingDown_ || !importing_) {
            return;
        }
        const auto path = std::move(*importing_);
        importing_.reset();
        if (!error.isEmpty()) {
            qWarning() << "MainPreferenceFlowCoordinator::importFrom" << qt::toQString(path)
                       << error;
            setDefaultsMessage(QStringLiteral("Arquivo recusado: %1").arg(error));
            return;
        }
        // PR #18 review: a user theme this version cannot read does not refuse the file (the
        // message after the recovery names it); any other ignored key still does.
        QStringList keys;
        for (const auto& key : snapshot.ignoredKeys) {
            if (!key.starts_with(kUserThemeKeyPrefix)) {
                keys << QString::fromStdString(key);
            }
        }
        if (!keys.isEmpty()) {
            setDefaultsMessage(QStringLiteral("Arquivo recusado: valor de tipo errado em %1")
                                   .arg(keys.join(QStringLiteral(", "))));
            return;
        }
        // Review 2026-12-04: the file replaces every section, so the current options are copied
        // first, as for "Restaurar tudo".
        replacement_ = Replacement{snapshot, qt::toQString(path.filename())};
        preferences_.requestBackup(buildFinalPreferencesSnapshot());
    }

    void MainPreferenceFlowCoordinator::finishBackup(const QString& copyName,
                                                     const QString& error) {
        if (shuttingDown_ || !replacement_) {
            return;
        }
        const auto replacement = std::move(*replacement_);
        replacement_.reset();
        const bool imported = !replacement.source.isEmpty();
        if (!error.isEmpty()) {
            qWarning() << "MainPreferenceFlowCoordinator backup before replacing" << error;
            setDefaultsMessage(
                QStringLiteral("%1: c\u00F3pia n\u00E3o criada (%2)")
                    .arg(imported ? QStringLiteral("Op\u00E7\u00F5es n\u00E3o recuperadas")
                                  : QStringLiteral("Op\u00E7\u00F5es n\u00E3o restauradas"),
                         error));
            return;
        }
        // A file without "meu padrao" keeps the current one.
        if (imported && !replacement.values.userDefaults.empty()) {
            userDefaults_ = replacement.values.userDefaults;
            emit userDefaultsChanged();
        }
        // Review 2026-12-24: the themes of the user in the file come too, before the sections,
        // which may put one of them on screen. A theme with the same name stays as it is here.
        const auto themesWithoutRoom =
            imported ? ui_.addUserThemes(replacement.values.userThemes) : QStringList{};
        applySections(replacement.values, ports::kPreferenceSections);
        // Design choice 2026-12-07, not asked to the owner (P154 (a) is another point, the
        // "Carregar padrao"): confirmed on its own, so closing Preferencias does not undo it, and
        // it persists immediately.
        if (editStart_) {
            auto start = buildPreferencesSnapshot();
            // No section holds these three: an edit of them still waits for "Aplicar".
            start.filtersVisible = editStart_->filtersVisible;
            start.bottomPaneHeight = editStart_->bottomPaneHeight;
            start.samRefresh = editStart_->samRefresh;
            editStart_ = std::move(start);
            saveNowOrSchedule();
        }
        // Owner 2026-12-04 (P148 o1): with no options file there was nothing to copy.
        const auto copied =
            copyName.isEmpty() ? QString{} : QStringLiteral(" C\u00F3pia em %1.").arg(copyName);
        if (imported) {
            // finishRead let through only the ignored keys of user themes. A theme named there
            // that is among the values came without some of its colors.
            QStringList unread;
            QStringList partlyRead;
            for (const auto& key : replacement.values.ignoredKeys) {
                const auto themeName = key.substr(kUserThemeKeyPrefix.size());
                const auto shownName = QString::fromStdString(themeName);
                if (!replacement.values.userThemes.contains(themeName)) {
                    unread << shownName;
                } else if (!themesWithoutRoom.contains(shownName)) {
                    partlyRead << shownName;
                }
            }
            unread << themesWithoutRoom;
            const auto note = [](const QString& text, const QStringList& names) {
                return names.isEmpty() ? QString{} : text.arg(names.join(QStringLiteral(", ")));
            };
            // Design choice (PR #18 review and review 2026-12-24, not asked to the owner): the
            // wording of these notes.
            setDefaultsMessage(
                QStringLiteral("Op\u00E7\u00F5es recuperadas de %1.%2%3%4")
                    .arg(replacement.source, copied,
                         note(QStringLiteral(" Temas n\u00E3o lidos: %1."), unread),
                         note(QStringLiteral(" Temas lidos em parte: %1."), partlyRead)));
        } else if (copyName.isEmpty()) {
            setDefaultsMessage(QStringLiteral(
                "Nenhuma prefer\u00EAncia salva; padr\u00E3o do programa aplicado."));
        } else {
            setDefaultsMessage(QStringLiteral("Op\u00E7\u00F5es restauradas.%1").arg(copied));
        }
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
        if (!editStart_) {
            saveNowOrSchedule();
        }
    }

    void MainPreferenceFlowCoordinator::setDefaultsMessage(const QString& message) {
        if (defaultsMessage_ == message) {
            return;
        }
        defaultsMessage_ = message;
        emit defaultsMessageChanged();
    }

    void MainPreferenceFlowCoordinator::requestSaveFromSignal() {
        if (shuttingDown_ || editStart_) {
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
