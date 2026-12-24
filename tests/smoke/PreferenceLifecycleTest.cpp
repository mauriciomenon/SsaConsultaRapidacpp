// QtTest smoke tests of the preference lifecycle: unreadable file, failed snapshot, shutdown flush.
#include "PresentationSmokeFakes.h"

#include "presentation/MainPreferenceFlowCoordinator.h"
#include "presentation/MainViewModel.h"
#include "presentation/UserPreferencesCoordinator.h"
#include "query/SsaQueryService.h"

#include <QCoreApplication>
#include <QObject>
#include <QRegularExpression>
#include <QScopeGuard>
#include <QSignalSpy>
#include <QTest>
#include <QTimer>
#include <QUrl>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

namespace {

    using ssa::tests::presentation_smoke::FakeCommands;
    using ssa::tests::presentation_smoke::FakePreferences;
    using ssa::tests::presentation_smoke::FakeRepository;

    class BlockingFilterPresetStore final : public ssa::ports::IFilterPresetStore {
      public:
        ssa::ports::FilterPresetSnapshot load(std::filesystem::path,
                                              const std::stop_token stopToken = {}) const override {
            std::unique_lock lock(mutex_);
            importStarted_ = true;
            condition_.notify_all();
            condition_.wait(lock, [this] { return releaseImport_; });
            if (stopToken.stop_requested()) {
                throw std::system_error(std::make_error_code(std::errc::operation_canceled));
            }
            return {};
        }

        void save(std::filesystem::path, const ssa::ports::FilterPresetSnapshot&,
                  const std::stop_token stopToken = {}) const override {
            std::unique_lock lock(mutex_);
            exportStarted_ = true;
            condition_.notify_all();
            condition_.wait(lock, [this] { return releaseExport_; });
            if (stopToken.stop_requested()) {
                throw std::system_error(std::make_error_code(std::errc::operation_canceled));
            }
        }

        [[nodiscard]] bool waitForImportStart(const std::chrono::milliseconds timeout) const {
            std::unique_lock lock(mutex_);
            return condition_.wait_for(lock, timeout, [this] { return importStarted_; });
        }

        [[nodiscard]] bool waitForExportStart(const std::chrono::milliseconds timeout) const {
            std::unique_lock lock(mutex_);
            return condition_.wait_for(lock, timeout, [this] { return exportStarted_; });
        }

        void releaseImport() const {
            {
                const std::scoped_lock lock(mutex_);
                releaseImport_ = true;
            }
            condition_.notify_all();
        }

        void releaseExport() const {
            {
                const std::scoped_lock lock(mutex_);
                releaseExport_ = true;
            }
            condition_.notify_all();
        }

      private:
        mutable std::mutex mutex_;
        mutable std::condition_variable condition_;
        mutable bool importStarted_ = false;
        mutable bool exportStarted_ = false;
        mutable bool releaseImport_ = false;
        mutable bool releaseExport_ = false;
    };

    class BlockingPreferencesStore final : public ssa::ports::IUserPreferencesStore {
      public:
        ssa::ports::UserPreferencesSnapshot load(std::stop_token = {}) const override {
            return {};
        }

        void save(const ssa::ports::UserPreferencesSnapshot& snapshot,
                  const std::stop_token stopToken = {}) const override {
            std::unique_lock lock(mutex_);
            const auto call = ++saveCalls_;
            if (call == 1) {
                firstSaveStarted_ = true;
                condition_.notify_all();
                condition_.wait(lock, [this] { return releaseFirstSave_; });
            }
            stopObserved_ = stopObserved_ || stopToken.stop_requested();
            savedDensities_.push_back(snapshot.density);
        }

        // A save that ended was asked to stop.
        [[nodiscard]] bool stopObserved() const {
            const std::scoped_lock lock(mutex_);
            return stopObserved_;
        }

        [[nodiscard]] bool waitForFirstSave(const std::chrono::milliseconds timeout) const {
            std::unique_lock lock(mutex_);
            return condition_.wait_for(lock, timeout, [this] { return firstSaveStarted_; });
        }

        void releaseFirstSave() const {
            {
                const std::scoped_lock lock(mutex_);
                releaseFirstSave_ = true;
            }
            condition_.notify_all();
        }

        [[nodiscard]] std::vector<std::string> savedDensities() const {
            const std::scoped_lock lock(mutex_);
            return savedDensities_;
        }

      private:
        mutable std::mutex mutex_;
        mutable std::condition_variable condition_;
        mutable std::vector<std::string> savedDensities_;
        mutable int saveCalls_ = 0;
        mutable bool firstSaveStarted_ = false;
        mutable bool releaseFirstSave_ = false;
        mutable bool stopObserved_ = false;
    };

    // P114: the first load fails until the file is set aside, like a corrupt preferences.json.
    class UnreadablePreferencesStore final : public ssa::ports::IUserPreferencesStore {
      public:
        explicit UnreadablePreferencesStore(const bool canSetAside) : canSetAside_(canSetAside) {}

        ssa::ports::UserPreferencesSnapshot load(std::stop_token = {}) const override {
            if (!setAside_) {
                throw std::runtime_error("invalid preferences json");
            }
            ssa::ports::UserPreferencesSnapshot defaults;
            defaults.density = "defaults";
            return defaults;
        }

        void save(const ssa::ports::UserPreferencesSnapshot&, std::stop_token = {}) const override {
        }

        [[nodiscard]] std::optional<ssa::ports::SetAsidePreferencesFile>
        setAsideUnreadable() const override {
            if (!canSetAside_) {
                return std::nullopt;
            }
            setAside_ = true;
            return ssa::ports::SetAsidePreferencesFile{"cfg/preferences.json",
                                                       "cfg/preferences.json.invalido-1"};
        }

      private:
        bool canSetAside_;
        mutable bool setAside_ = false;
    };

    class PreferenceLifecycleTest final : public QObject {
        Q_OBJECT

      private slots:
        void unreadable_preferences_open_with_defaults_and_a_notice() {
            ssa::presentation::UserPreferencesCoordinator coordinator(
                std::make_shared<UnreadablePreferencesStore>(true));
            QTest::ignoreMessage(QtWarningMsg,
                                 QRegularExpression("Preferences unreadable, defaults used:.*"));

            const auto snapshot = coordinator.loadInitial();

            QCOMPARE(QString::fromStdString(snapshot.density), QStringLiteral("defaults"));
            const auto notice = coordinator.loadNotice();
            QVERIFY(notice.contains(QStringLiteral("invalid preferences json")));
            QVERIFY(notice.contains(QStringLiteral("preferences.json")));
            QVERIFY(notice.contains(QStringLiteral("preferences.json.invalido-1")));
        }

        void unreadable_preferences_that_cannot_be_set_aside_keep_the_startup_failure() {
            ssa::presentation::UserPreferencesCoordinator coordinator(
                std::make_shared<UnreadablePreferencesStore>(false));

            QVERIFY_THROWS_EXCEPTION(std::runtime_error,
                                     static_cast<void>(coordinator.loadInitial()));
            QVERIFY(coordinator.loadNotice().isEmpty());
        }

        void throwing_snapshot_provider_reports_error_and_allows_next_save_data() {
            QTest::addColumn<bool>("standard");
            QTest::newRow("standard") << true;
            QTest::newRow("unknown") << false;
        }

        void throwing_snapshot_provider_reports_error_and_allows_next_save() {
            QFETCH(bool, standard);
            auto preferences = std::make_shared<FakePreferences>();
            ssa::presentation::UserPreferencesCoordinator coordinator(preferences);
            QSignalSpy failed(&coordinator,
                              &ssa::presentation::UserPreferencesCoordinator::saveFailed);
            QTest::ignoreMessage(
                QtWarningMsg,
                QRegularExpression("UserPreferencesCoordinator::flushPendingSave snapshot.*"));
            coordinator.scheduleSave([standard]() -> ssa::ports::UserPreferencesSnapshot {
                if (standard) {
                    throw std::runtime_error("snapshot failed");
                }
                throw 42;
            });

            QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 1500);
            QVERIFY(failed.first().first().toString().contains("Falha"));
            QVERIFY(!coordinator.running());
            QCOMPARE(preferences->saveCount(), 0);
            coordinator.saveNowOrSchedule({});
            QTRY_COMPARE_WITH_TIMEOUT(preferences->saveCount(), 1, 1000);
        }

        void throwing_snapshot_provider_still_saves_the_snapshot_queued_before_it() {
            auto preferences = std::make_shared<BlockingPreferencesStore>();
            ssa::presentation::UserPreferencesCoordinator coordinator(preferences);
            QSignalSpy failed(&coordinator,
                              &ssa::presentation::UserPreferencesCoordinator::saveFailed);
            ssa::ports::UserPreferencesSnapshot first;
            first.density = "first";
            ssa::ports::UserPreferencesSnapshot queued;
            queued.density = "queued";

            coordinator.saveNowOrSchedule(first);
            QVERIFY(preferences->waitForFirstSave(std::chrono::seconds{1}));
            coordinator.saveNowOrSchedule(queued);
            coordinator.scheduleSave([]() -> ssa::ports::UserPreferencesSnapshot {
                throw std::runtime_error("snapshot failed");
            });
            // The 500 ms debounce fires while the first save runs, so only the save-finished
            // flush is left to pick up the queued snapshot.
            QTest::qWait(700);
            QTest::ignoreMessage(
                QtWarningMsg,
                QRegularExpression("UserPreferencesCoordinator::flushPendingSave snapshot.*"));
            preferences->releaseFirstSave();

            QTRY_COMPARE_WITH_TIMEOUT(failed.count(), 1, 1500);
            QTRY_COMPARE_WITH_TIMEOUT(preferences->savedDensities(),
                                      std::vector<std::string>({"first", "queued"}), 1500);
        }

        void main_view_model_graceful_shutdown_flushes_latest_snapshot() {
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            auto preferences = std::make_shared<FakePreferences>();

            {
                ssa::presentation::MainViewModel model(service, commands, preferences);
                model.ui()->setDensity("comfortable");
                model.requestShutdown();
                QTRY_VERIFY_WITH_TIMEOUT(model.shutdownReady(), 1000);
            }

            QCOMPARE(preferences->saveCount(), 1);
            QCOMPARE(QString::fromStdString(preferences->snapshot().density),
                     QString("comfortable"));
        }

        // Review 2026-12-24: "Cancelar" stops the running work (an import, a query), never the
        // write of an option just chosen; alone, that write offers nothing to cancel.
        void cancel_all_lets_a_running_save_of_the_options_end() {
            auto preferences = std::make_shared<BlockingPreferencesStore>();
            ssa::presentation::MainViewModel model(
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>()),
                std::make_shared<FakeCommands>(), preferences);
            const auto release = qScopeGuard([&] { preferences->releaseFirstSave(); });
            model.ui()->setDensity("comfortable");
            QTRY_VERIFY_WITH_TIMEOUT(preferences->waitForFirstSave(std::chrono::milliseconds{0}),
                                     2000);
            QVERIFY(!model.canCancelActivity());

            model.requestCancelAll();
            QVERIFY(!model.browse()->status()->canceling());
            preferences->releaseFirstSave();

            QTRY_COMPARE_WITH_TIMEOUT(preferences->savedDensities(),
                                      std::vector<std::string>({"comfortable"}), 1000);
            QVERIFY(!preferences->stopObserved());
        }

        void graceful_shutdown_persists_latest_snapshot_without_blocking() {
            auto preferences = std::make_shared<BlockingPreferencesStore>();
            ssa::presentation::UserPreferencesCoordinator coordinator(preferences);
            QSignalSpy savedSpy(&coordinator,
                                &ssa::presentation::UserPreferencesCoordinator::saved);
            QSignalSpy shutdownSpy(
                &coordinator, &ssa::presentation::UserPreferencesCoordinator::shutdownFinished);
            ssa::ports::UserPreferencesSnapshot first;
            first.density = "first";
            ssa::ports::UserPreferencesSnapshot latest;
            latest.density = "latest";

            coordinator.saveNowOrSchedule(first);
            QVERIFY(preferences->waitForFirstSave(std::chrono::seconds{1}));
            coordinator.saveNowOrSchedule(latest);

            coordinator.beginShutdown(latest);
            preferences->releaseFirstSave();
            QTRY_COMPARE_WITH_TIMEOUT(shutdownSpy.size(), 1, 1000);

            QCOMPARE(preferences->savedDensities(), std::vector<std::string>({"first", "latest"}));
            QCOMPARE(savedSpy.size(), 0);
        }

        void shutdown_without_valid_snapshot_preserves_preferences_file() {
            auto preferences = std::make_shared<FakePreferences>();
            ssa::presentation::UserPreferencesCoordinator coordinator(preferences);
            QSignalSpy shutdownSpy(
                &coordinator, &ssa::presentation::UserPreferencesCoordinator::shutdownFinished);

            coordinator.beginShutdown(std::nullopt);

            QTRY_COMPARE_WITH_TIMEOUT(shutdownSpy.size(), 1, 1000);
            QCOMPARE(preferences->saveCount(), 0);
        }

        // P151 (26), UI rule 32: a final save that fails holds the shutdown (before, only the log
        // knew); a retry writes the same options, closing without saving ends it with none.
        void failed_final_save_waits_for_retry_or_close() {
            for (const bool retry : {true, false}) {
                auto preferences = std::make_shared<FakePreferences>();
                preferences->failNextSave("disk full");
                ssa::presentation::UserPreferencesCoordinator coordinator(preferences);
                QSignalSpy shutdownSpy(
                    &coordinator, &ssa::presentation::UserPreferencesCoordinator::shutdownFinished);
                ssa::ports::UserPreferencesSnapshot snapshot;
                snapshot.density = "final";
                coordinator.beginShutdown(snapshot);
                QTRY_VERIFY_WITH_TIMEOUT(coordinator.finalSaveFailed(), 1000);
                QCOMPARE(shutdownSpy.size(), 0);
                if (retry) {
                    coordinator.retryFinalSave();
                    QVERIFY(!coordinator.finalSaveFailed());
                    QTRY_COMPARE_WITH_TIMEOUT(shutdownSpy.size(), 1, 1000);
                    QCOMPARE(preferences->snapshot().density, std::string{"final"});
                } else {
                    coordinator.closeWithoutFinalSave();
                    QCOMPARE(shutdownSpy.size(), 1);
                    QCOMPARE(preferences->saveCount(), 0);
                }
            }
        }

        // P151 (26): the main window is not released while the final save failed; closing
        // without the options releases it.
        void main_shutdown_waits_for_the_answer_to_a_failed_final_save() {
            auto preferences = std::make_shared<FakePreferences>();
            ssa::presentation::MainViewModel model(
                std::make_shared<ssa::query::SsaQueryService>(std::make_shared<FakeRepository>()),
                std::make_shared<FakeCommands>(), preferences);
            preferences->failNextSave("disk full");
            model.requestShutdown();
            QTRY_VERIFY_WITH_TIMEOUT(model.finalPreferencesSaveFailed(), 2000);
            QTest::qWait(300);
            QVERIFY(!model.shutdownReady());
            model.closeWithoutPreferences();
            QTRY_VERIFY_WITH_TIMEOUT(model.shutdownReady(), 2000);
            QVERIFY(!model.finalPreferencesSaveFailed());
        }

        void preference_failure_exposes_safe_message_only() {
            auto preferences = std::make_shared<FakePreferences>();
            preferences->failNextSave("sqlite path=/private/preferences.json rc=13");
            ssa::presentation::UserPreferencesCoordinator coordinator(preferences);
            QSignalSpy failedSpy(&coordinator,
                                 &ssa::presentation::UserPreferencesCoordinator::saveFailed);

            coordinator.saveNowOrSchedule({});

            QTRY_COMPARE_WITH_TIMEOUT(failedSpy.size(), 1, 1000);
            const auto message = failedSpy.takeFirst().at(0).toString();
            QCOMPARE(message, QString("Falha ao salvar prefer\xC3\xAAncias"));
            QVERIFY(!message.contains("/private"));
            QVERIFY(!message.contains("rc=13"));
        }

        void destruction_waits_for_active_save_without_callback() {
            auto preferences = std::make_shared<BlockingPreferencesStore>();
            auto coordinator =
                std::make_unique<ssa::presentation::UserPreferencesCoordinator>(preferences);
            QSignalSpy savedSpy(coordinator.get(),
                                &ssa::presentation::UserPreferencesCoordinator::saved);
            QSignalSpy failedSpy(coordinator.get(),
                                 &ssa::presentation::UserPreferencesCoordinator::saveFailed);
            ssa::ports::UserPreferencesSnapshot snapshot;
            snapshot.density = "active";

            coordinator->saveNowOrSchedule(snapshot);
            QVERIFY(preferences->waitForFirstSave(std::chrono::seconds{1}));
            std::mutex releaseMutex;
            std::condition_variable releaseCondition;
            bool destructionCallbackEntered = false;
            std::atomic_bool destructionFinished = false;
            std::thread releaser([&] {
                std::unique_lock lock(releaseMutex);
                releaseCondition.wait(lock, [&] { return destructionCallbackEntered; });
                preferences->releaseFirstSave();
            });
            connect(coordinator.get(),
                    &ssa::presentation::UserPreferencesCoordinator::shutdownStarted, this, [&] {
                        {
                            const std::scoped_lock lock(releaseMutex);
                            destructionCallbackEntered = true;
                        }
                        releaseCondition.notify_one();
                    });
            const auto coordinatorHolder =
                std::make_shared<decltype(coordinator)>(std::move(coordinator));
            QTimer::singleShot(0, QCoreApplication::instance(), [&, coordinatorHolder] {
                coordinatorHolder->reset();
                destructionFinished.store(true, std::memory_order_release);
            });

            QTRY_VERIFY_WITH_TIMEOUT(destructionFinished.load(std::memory_order_acquire), 1000);
            releaser.join();
            QCoreApplication::processEvents();

            QCOMPARE(preferences->savedDensities(), std::vector<std::string>({"active"}));
            QCOMPARE(savedSpy.size(), 0);
            QCOMPARE(failedSpy.size(), 0);
        }

        void preset_export_destruction_waits_without_terminal_callback() {
            runBlockingPresetDestruction(true);
        }

      private:
        void runBlockingPresetDestruction(const bool exportPreset) {
            auto repository = std::make_shared<FakeRepository>();
            auto service = std::make_shared<ssa::query::SsaQueryService>(repository);
            auto commands = std::make_shared<FakeCommands>();
            auto presets = std::make_shared<BlockingFilterPresetStore>();
            auto model = std::make_unique<ssa::presentation::MainViewModel>(service, commands,
                                                                            nullptr, presets);
            QSignalSpy statusSpy(model->preferenceFlow(), SIGNAL(statusMessageRequested(QString)));
            QSignalSpy errorSpy(model->preferenceFlow(), SIGNAL(statusErrorRequested(QString)));
            const char* method = exportPreset ? "exportFilterPreset" : "importFilterPreset";

            QVERIFY(QMetaObject::invokeMethod(
                model->preferenceFlow(), method, Qt::DirectConnection,
                Q_ARG(QUrl, QUrl::fromLocalFile("/tmp/ssa-filter-preset.json"))));
            if (exportPreset) {
                QVERIFY(presets->waitForExportStart(std::chrono::seconds{1}));
            } else {
                QVERIFY(presets->waitForImportStart(std::chrono::seconds{1}));
            }
            QCOMPARE(statusSpy.size(), 1);

            std::mutex releaseMutex;
            std::condition_variable releaseCondition;
            bool destructionCallbackEntered = false;
            std::atomic_bool destructionFinished = false;
            std::thread releaser([&] {
                std::unique_lock lock(releaseMutex);
                releaseCondition.wait(lock, [&] { return destructionCallbackEntered; });
                if (exportPreset) {
                    presets->releaseExport();
                } else {
                    presets->releaseImport();
                }
            });
            auto* preferenceFlow = qobject_cast<ssa::presentation::MainPreferenceFlowCoordinator*>(
                model->preferenceFlow());
            QVERIFY(preferenceFlow != nullptr);
            connect(preferenceFlow,
                    &ssa::presentation::MainPreferenceFlowCoordinator::shutdownStarted, this, [&] {
                        {
                            const std::scoped_lock lock(releaseMutex);
                            destructionCallbackEntered = true;
                        }
                        releaseCondition.notify_one();
                    });
            const auto modelHolder = std::make_shared<decltype(model)>(std::move(model));
            QTimer::singleShot(0, QCoreApplication::instance(), [&, modelHolder] {
                modelHolder->reset();
                destructionFinished.store(true, std::memory_order_release);
            });

            QTRY_VERIFY_WITH_TIMEOUT(destructionFinished.load(std::memory_order_acquire), 1000);
            releaser.join();
            QCoreApplication::processEvents();

            QCOMPARE(statusSpy.size(), 1);
            QCOMPARE(errorSpy.size(), 0);
        }
    };

} // namespace

QTEST_GUILESS_MAIN(PreferenceLifecycleTest)

#include "PreferenceLifecycleTest.moc"
