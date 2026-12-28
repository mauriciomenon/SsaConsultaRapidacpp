// MainPreferenceFlowCoordinator: builds, applies and saves the user preferences snapshot across
// the view models, manages the saved filters (save, apply, remove, export and import of preset
// files) and the option sections ("meu padrao", program defaults, restore all, import).
#pragma once

#include "application/FilterPresetService.h"
#include "ports/IFilterPresetStore.h"
#include "ports/IUserPreferencesStore.h"
#include "presentation/BrowseViewModel.h"
#include "presentation/ColumnSettingsModel.h"
#include "presentation/UiSettingsViewModel.h"
#include "presentation/WorkflowCommandViewModel.h"

#include <QFutureWatcher>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QUrl>
#include <QVariantList>

#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <stop_token>
#include <string>
#include <vector>

namespace ssa::presentation {

    class UserPreferencesCoordinator;

    struct FilterPresetLoadResult {
        ports::FilterPresetSnapshot snapshot;
        std::string error;
    };

    class MainPreferenceFlowCoordinator final : public QObject {
        Q_OBJECT
        Q_PROPERTY(QVariantList savedFilters READ savedFilters NOTIFY savedFiltersChanged)
        // Owner 2026-12-03 (A27, A30, A33, A34): the last result of the option sections, in
        // Portuguese, for the Preferencias screen.
        Q_PROPERTY(QString defaultsMessage READ defaultsMessage NOTIFY defaultsMessageChanged)

      public:
        // The search tab on screen (the live search or a search tab): its browse view and its
        // column list, which Preferencias shows as a draft until "Aplicar colunas".
        struct TableOnScreen final {
            BrowseViewModel& browse;
            ColumnSettingsModel& columns;
        };

        MainPreferenceFlowCoordinator(BrowseViewModel& browse, UiSettingsViewModel& ui,
                                      ColumnSettingsModel& columns,
                                      WorkflowCommandViewModel& workflows,
                                      UserPreferencesCoordinator& preferences,
                                      std::shared_ptr<ports::IFilterPresetStore> presetStore,
                                      application::FilterPresetService& presetService,
                                      std::function<TableOnScreen()> tableOnScreen,
                                      QObject* parent = nullptr);
        ~MainPreferenceFlowCoordinator() override;

        [[nodiscard]] ports::UserPreferencesSnapshot buildPreferencesSnapshot() const;
        // Snapshot persisted on shutdown or user-default save: while Preferencias has an open
        // draft, keeps the pre-edit options so unapplied edits are never written to disk.
        [[nodiscard]] ports::UserPreferencesSnapshot buildFinalPreferencesSnapshot() const;
        [[nodiscard]] QVariantList savedFilters() const;
        [[nodiscard]] bool running() const;
        [[nodiscard]] bool canceling() const;
        [[nodiscard]] bool canCancel() const;
        void shutdown();
        void cancel();
        void applyStoredPreferences(const ports::UserPreferencesSnapshot& snapshot);
        void scheduleSavePreferences();
        void saveAppliedColumnPreferences(std::vector<std::string> visibleColumns,
                                          std::map<std::string, int> columnWidths);
        void saveNowOrSchedule();
        Q_INVOKABLE void savePreferences();
        Q_INVOKABLE QString suggestedFilterName() const;
        // True when the current filter state has at least one active filter
        // (search/column/advanced/exclusion). Used by QML to validate BEFORE
        // opening the save-filter dialog, mirroring the Python reference.
        Q_INVOKABLE bool hasActiveFilter() const;
        // Emits statusMessageRequested("Aplique algum filtro antes de salvar")
        // so QML can call it when hasActiveFilter() is false, without opening
        // the save dialog. Mirrors the Python QMessageBox.information flow.
        Q_INVOKABLE void notifyNoActiveFilter();
        Q_INVOKABLE void saveCurrentFilter(const QString& name);
        Q_INVOKABLE void applySavedFilter(const QString& name);
        Q_INVOKABLE void removeSavedFilter(const QString& name);
        Q_INVOKABLE void exportFilterPreset(const QUrl& outputUrl);
        Q_INVOKABLE void importFilterPreset(const QUrl& inputUrl);
        [[nodiscard]] const QString& defaultsMessage() const {
            return defaultsMessage_;
        }
        // Owner 2026-12-03 (A33): copies the preferences file first; only then every section
        // takes the code defaults. "Meu padrao", saved filters, column widths and SAM stay.
        // [note 2026-12-09] "SAM" is the SAM refresh settings: the Navegador do SAM options (page,
        // zoom, column width) are a section since 2026-12-08 and take the defaults too (design
        // choice, not asked to the owner).
        // Owner 2026-12-04 (P148 o1, o7): the copy runs on a worker and the sections change when
        // it is done; with no file there is nothing to copy and the defaults apply.
        Q_INVOKABLE void restoreEverything();
        // Owner 2026-12-03 (A34): the sections and "meu padrao" of another preferences file. A
        // file this version does not read whole (unreadable, newer, wrong-typed key) changes
        // nothing. The file is read, and the options copied, on a worker (P148 o7).
        Q_INVOKABLE void importFrom(const QUrl& fileUrl);
        // P154 (questionnaire 4): "Aplicar" or "Descartar" was requested by the owner; showing
        // each change immediately as an in-memory draft is a design choice 2026-12-07, not asked
        // to the owner (P154 (a) is another point, the "Carregar padrao").
        // "Aplicar" persists the draft; "Descartar" or closing puts every section, "Filtros" and
        // SAM back as they were at the opening. A restore or import of Padroes globais stays.
        Q_INVOKABLE void beginOptionsEdit();
        Q_INVOKABLE void applyOptionsEdit();
        Q_INVOKABLE void discardOptionsEdit();
        // Owner 2026-12-03 (A27, A30): "meu padrao" of every section (ports::kPreferenceSections)
        // at once. Restoring with no "meu padrao" changes nothing and says so in defaultsMessage.
        // Owner 2026-12-04 (P148 o8, o10): the table section saves what Preferencias shows (the
        // column list as it stands) of the search tab on screen, and a restore changes only that
        // tab; on a search tab the saved options, which follow the live search, stay.
        // Owner 2026-12-08 (item 25): the calls for one section alone, which no screen used, are
        // gone.
        Q_INVOKABLE void saveAllAsUserDefault();
        Q_INVOKABLE void restoreAllUserDefaults();
        Q_INVOKABLE bool hasAnyUserDefault() const {
            return !userDefaults_.empty();
        }

      signals:
        void shutdownStarted();
        void stateChanged();
        void savedFiltersChanged();
        void userDefaultsChanged();
        void defaultsMessageChanged();
        void statusMessageRequested(const QString& message);
        void statusErrorRequested(const QString& message);
        void statusErrorClearRequested();

      public slots:
        void requestSaveFromSignal();
        // A theme of the user renamed or deleted (UiSettingsViewModel::userThemeReplaced): the
        // theme of the opening of Preferencias and of "meu padrao" follow it, then it is written.
        void followUserTheme(const QString& from, const QString& to);

      private:
        // A search tab in front when Preferencias opened, and its table at that moment. The tab
        // owns the two objects, so both are gone when the first one is.
        struct EditedTab final {
            QPointer<BrowseViewModel> browse;
            ColumnSettingsModel* columns{nullptr};
            ports::UserPreferencesSnapshot start;
        };

        struct ExportPresetTaskState final {
            std::mutex mutex;
            std::string error;
            bool canceled{false};
        };

        struct ImportPresetTaskState final {
            std::mutex mutex;
            std::optional<ports::FilterPresetSnapshot> snapshot;
            std::string error;
            bool canceled{false};
        };

        // The values that replace every section once the options file is copied.
        struct Replacement final {
            ports::UserPreferencesSnapshot values;
            // The file name they came from; empty for "Restaurar tudo".
            QString source;
        };

        void finishExportFilterPreset();
        void finishImportFilterPreset();
        void setSavedFilters(std::vector<ports::SavedFilterSnapshot> filters);
        void applySections(const ports::UserPreferencesSnapshot& values,
                           std::span<const ports::PreferenceSection> sections);
        // The values one section shows now (the table: the tab on screen and its column list).
        [[nodiscard]] ports::UserPreferencesSnapshot
        shownValues(const ports::PreferenceSection& section) const;
        // One section back to `values`, on the tab on screen for the table section.
        void applySectionOnScreen(const ports::UserPreferencesSnapshot& values,
                                  const ports::PreferenceSection& section);
        // The table section of `values` on a search tab: only its own view changes.
        static void applyTableTo(const ports::UserPreferencesSnapshot& values,
                                 BrowseViewModel& browse, ColumnSettingsModel& columns);
        // Every section but the table.
        void applyOtherSections(const ports::UserPreferencesSnapshot& values);
        // True, with the message set, while a restore or an import is still copying or reading.
        bool replacementBusy();
        void finishRead(const ports::UserPreferencesSnapshot& snapshot, const QString& error);
        // Every section changes only after the copy; on failure nothing changes.
        void finishBackup(const QString& copyName, const QString& error);
        void setDefaultsMessage(const QString& message);
        // Every option with the applied table of the tab on screen.
        [[nodiscard]] ports::UserPreferencesSnapshot optionsOnScreen() const;
        // Every section to `values` in one pass; `now` is optionsOnScreen() before it.
        void applyAllSectionsOnScreen(const ports::UserPreferencesSnapshot& values,
                                      const ports::UserPreferencesSnapshot& now);
        void storeUserDefault(const ports::PreferenceSection& section);

        BrowseViewModel& browse_;
        UiSettingsViewModel& ui_;
        ColumnSettingsModel& columns_;
        WorkflowCommandViewModel& workflows_;
        UserPreferencesCoordinator& preferences_;
        std::shared_ptr<ports::IFilterPresetStore> presetStore_;
        application::FilterPresetService& presetService_;
        std::function<TableOnScreen()> tableOnScreen_;
        std::vector<ports::SavedFilterSnapshot> savedFilters_;
        std::map<std::string, std::shared_ptr<const ports::UserPreferencesSnapshot>> userDefaults_;
        std::optional<std::filesystem::path> importing_;
        std::optional<Replacement> replacement_;
        // The options at the opening of Preferencias, until it applies or discards them. The
        // table is the one of the live search, which the saved options follow.
        std::optional<ports::UserPreferencesSnapshot> editStart_;
        std::optional<EditedTab> editedTab_;
        QString defaultsMessage_;
        QFutureWatcher<void> exportPresetWatcher_;
        QFutureWatcher<void> importPresetWatcher_;
        std::shared_ptr<ExportPresetTaskState> exportPresetTask_;
        std::shared_ptr<ImportPresetTaskState> importPresetTask_;
        std::stop_source exportPresetStopSource_;
        std::stop_source importPresetStopSource_;
        bool shuttingDown_{false};
    };

} // namespace ssa::presentation
