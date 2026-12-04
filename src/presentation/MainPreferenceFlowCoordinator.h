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
#include <QString>
#include <QUrl>
#include <QVariantList>

#include <filesystem>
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
        MainPreferenceFlowCoordinator(BrowseViewModel& browse, UiSettingsViewModel& ui,
                                      ColumnSettingsModel& columns,
                                      WorkflowCommandViewModel& workflows,
                                      UserPreferencesCoordinator& preferences,
                                      std::shared_ptr<ports::IFilterPresetStore> presetStore,
                                      application::FilterPresetService& presetService,
                                      QObject* parent = nullptr);
        ~MainPreferenceFlowCoordinator() override;

        [[nodiscard]] ports::UserPreferencesSnapshot buildPreferencesSnapshot() const;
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
        [[nodiscard]] QString defaultsMessage() const {
            return defaultsMessage_;
        }
        // Owner 2026-12-03 (A27, A30): section is "appearance", "details", "table",
        // "advanced_filters" or "import" (ports::kPreferenceSections); another name changes
        // nothing and says so in defaultsMessage. Restoring with no "meu padrao" changes nothing.
        Q_INVOKABLE void saveSectionAsUserDefault(const QString& section);
        Q_INVOKABLE void restoreSectionUserDefault(const QString& section);
        Q_INVOKABLE void restoreSectionFactoryDefault(const QString& section);
        Q_INVOKABLE bool hasUserDefault(const QString& section) const;
        // Owner 2026-12-03 (A33): copies the preferences file first; only then every section
        // takes the code defaults. "Meu padrao", saved filters, column widths and SAM stay.
        Q_INVOKABLE void restoreEverything();
        // Owner 2026-12-03 (A34): the sections and "meu padrao" of another preferences file. A
        // file this version does not read whole (unreadable, newer, wrong-typed key) changes
        // nothing.
        Q_INVOKABLE void importFrom(const QUrl& fileUrl);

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

      private:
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

        void finishExportFilterPreset();
        void finishImportFilterPreset();
        void setSavedFilters(std::vector<ports::SavedFilterSnapshot> filters);
        // Null, with the message set, for a name that is not a section.
        const ports::PreferenceSection* knownSection(const QString& name);
        void applySections(const ports::UserPreferencesSnapshot& values,
                           std::span<const ports::PreferenceSection> sections);
        // Copies the preferences file before every section changes; on failure the message
        // starts with `refusal` and nothing may change.
        std::optional<std::filesystem::path> backupBeforeReplacing(const QString& refusal);
        void setDefaultsMessage(const QString& message);

        BrowseViewModel& browse_;
        UiSettingsViewModel& ui_;
        ColumnSettingsModel& columns_;
        WorkflowCommandViewModel& workflows_;
        UserPreferencesCoordinator& preferences_;
        std::shared_ptr<ports::IFilterPresetStore> presetStore_;
        application::FilterPresetService& presetService_;
        std::vector<ports::SavedFilterSnapshot> savedFilters_;
        std::map<std::string, std::shared_ptr<const ports::UserPreferencesSnapshot>> userDefaults_;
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
