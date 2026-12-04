// SearchTabsViewModel: the live search plus the frozen search tabs. Captures the current result
// into a tab with its own browse view and column settings, and gives QML the active one.
// Contract: docs/contracts/frozen-search.md
#pragma once

#include "ports/IFrozenSearchPort.h"
#include "presentation/BrowseViewModel.h"
#include "presentation/ColumnSettingsModel.h"
#include "presentation/MainColumnFlowCoordinator.h"

#include <QFutureWatcher>
#include <QObject>
#include <QVariantList>

#include <exception>
#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <vector>

namespace ssa::presentation {

    // Warning only, never a limit: 101k rows measured 0.6 s per search in a Debug build.
    inline constexpr std::size_t kLargeFrozenSearchRowCount = 100'000;
    inline constexpr QLatin1StringView kLargeFrozenSearchWarning{
        " - pesquisa grande em aba: pode ficar lenta"};

    class SearchTabsViewModel final : public QObject {
        Q_OBJECT
        Q_PROPERTY(BrowseViewModel* activeBrowse READ activeBrowse NOTIFY changed)
        Q_PROPERTY(ColumnSettingsModel* activeColumns READ activeColumns NOTIFY changed)
        Q_PROPERTY(QObject* activeColumnFlow READ activeColumnFlow NOTIFY changed)
        Q_PROPERTY(int activeIndex READ activeIndex NOTIFY changed)
        Q_PROPERTY(bool frozenActive READ frozenActive NOTIFY changed)
        Q_PROPERTY(QVariantList entries READ entries NOTIFY entriesChanged)
        Q_PROPERTY(bool capturing READ capturing NOTIFY changed)
        Q_PROPERTY(bool canFreeze READ canFreeze NOTIFY changed)

      public:
        SearchTabsViewModel(BrowseViewModel& liveBrowse, ColumnSettingsModel& liveColumns,
                            MainColumnFlowCoordinator& liveColumnFlow,
                            std::shared_ptr<ports::IFrozenSearchPort> capturePort,
                            QObject* parent = nullptr);
        ~SearchTabsViewModel() override;
        [[nodiscard]] BrowseViewModel* activeBrowse() const;
        [[nodiscard]] ColumnSettingsModel* activeColumns() const;
        [[nodiscard]] QObject* activeColumnFlow() const;
        // The export port of the search tab in front; null on the live tab.
        [[nodiscard]] std::shared_ptr<ports::IExportPort> activeExportPort() const;
        [[nodiscard]] int activeIndex() const;
        [[nodiscard]] bool frozenActive() const;
        [[nodiscard]] QVariantList entries() const;
        [[nodiscard]] bool capturing() const;
        // A closed tab still deleting its snapshot file on a worker; closing the program waits.
        [[nodiscard]] bool releasing() const;
        [[nodiscard]] bool canFreeze() const;
        Q_INVOKABLE void freeze();
        Q_INVOKABLE void select(int index);
        Q_INVOKABLE void close(int index);
        Q_INVOKABLE void clear();
        // Shutdown path: closes every tab and stops a capture without waiting for it.
        void closeAll();

      signals:
        void changed();
        void entriesChanged();

      private:
        struct FrozenTab final {
            FrozenTab(ports::FrozenSearchSnapshot snapshot,
                      const ports::UserPreferencesSnapshot& state);
            QString title;
            QString tooltip;
            BrowseViewModel browse;
            ColumnSettingsModel columns;
            MainColumnFlowCoordinator columnFlow;
            std::shared_ptr<ports::IExportPort> exportPort;
            std::shared_ptr<const void> files;
        };
        struct CaptureState final {
            std::mutex mutex;
            std::optional<ports::FrozenSearchSnapshot> result;
            std::exception_ptr error;
        };
        void finishCapture();
        // Call after the tab holding these files is gone, so the worker drops the last copy.
        void releaseFiles(std::shared_ptr<const void> files);

        BrowseViewModel& liveBrowse_;
        ColumnSettingsModel& liveColumns_;
        MainColumnFlowCoordinator& liveColumnFlow_;
        std::shared_ptr<ports::IFrozenSearchPort> capturePort_;
        std::vector<std::unique_ptr<FrozenTab>> tabs_;
        QFutureWatcher<void> watcher_;
        std::shared_ptr<CaptureState> captureState_;
        std::stop_source stopSource_;
        ports::UserPreferencesSnapshot capturedState_;
        int activeIndex_{0};
        quint64 nextNumber_{0};
        int releasing_{0};
        bool capturing_{false};
    };

} // namespace ssa::presentation
