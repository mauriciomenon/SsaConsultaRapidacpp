// SsaTimelineViewModel: timeline of one SSA for the details. Gives QML the timeline entries, the
// situation transitions and their SVG diagram, loaded off the GUI thread.
#pragma once

#include "ports/ISsaTimelinePort.h"

#include <QFutureWatcher>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QVariantList>

#include <memory>
#include <mutex>
#include <optional>
#include <stop_token>
#include <vector>

namespace ssa::presentation {

    // P102: the "Linha do tempo" tab of the details panel. Loads off the GUI thread; the latest
    // request wins and an earlier one never publishes over it.
    class SsaTimelineViewModel final : public QObject {
        Q_OBJECT
        Q_PROPERTY(QVariantList entries READ entries NOTIFY changed)
        // Changes of situation, oldest first: fromCode/fromName/fromWhen, toCode/..., elapsed.
        Q_PROPERTY(QVariantList transitions READ transitions NOTIFY changed)
        Q_PROPERTY(QString transitionsSvg READ transitionsSvg NOTIFY changed)
        Q_PROPERTY(bool loading READ loading NOTIFY changed)
        Q_PROPERTY(QString error READ error NOTIFY changed)
        Q_PROPERTY(QString ssaNumber READ ssaNumber NOTIFY changed)

      public:
        explicit SsaTimelineViewModel(std::shared_ptr<const ports::ISsaTimelinePort> port,
                                      QObject* parent = nullptr);
        ~SsaTimelineViewModel() override;

        [[nodiscard]] QVariantList entries() const;
        [[nodiscard]] QVariantList transitions() const;
        [[nodiscard]] QString transitionsSvg() const;
        [[nodiscard]] bool loading() const;
        [[nodiscard]] QString error() const;
        [[nodiscard]] QString ssaNumber() const;

        Q_INVOKABLE void load(const QString& ssaNumber);
        // A timeline of its own for a details window, on the same port; the window owns it and
        // its destruction stops the query without waiting for it (owner 2026-12-04, item 6.3).
        Q_INVOKABLE ssa::presentation::SsaTimelineViewModel* createForWindow(QObject* window);
        // Cancel All and shutdown: stops the query, and those of the windows made by
        // createForWindow (P151, item 14); a late result is never published.
        void cancel();
        // The worker is still running, even after cancel (shutdown waits for it).
        [[nodiscard]] bool running() const;

        // Display rows of one SSA (kind, when, title, detail, version), newest first.
        [[nodiscard]] static QVariantList
        displayRows(const std::vector<domain::SsaTimelineEntry>& timeline);

      signals:
        void changed();
        // The worker finished (published or not); MainViewModel rechecks its activity.
        void runningChanged();

      private:
        struct Loaded {
            ports::SsaTimelineData data;
            QString error;
            QString ssaNumber;
        };
        // Void watcher and a mutex-guarded result, as BackgroundTask.h explains.
        struct LoadState final {
            std::mutex mutex;
            std::optional<Loaded> loaded;
        };

        std::shared_ptr<const ports::ISsaTimelinePort> port_;
        QFutureWatcher<void> watcher_;
        std::shared_ptr<LoadState> loadState_;
        std::stop_source stopSource_;
        QVariantList entries_;
        QVariantList transitions_;
        QString error_;
        QString ssaNumber_;
        bool loading_ = false;
        // Owned by their windows; a closed window leaves a null here.
        std::vector<QPointer<SsaTimelineViewModel>> windows_;
    };

} // namespace ssa::presentation
