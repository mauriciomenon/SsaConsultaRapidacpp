#pragma once

#include "ports/ISsaTimelinePort.h"

#include <QFutureWatcher>
#include <QObject>
#include <QString>
#include <QVariantList>

#include <memory>
#include <stop_token>

namespace ssa::presentation {

    // P102: the "Linha do tempo" tab of the details panel. Loads off the GUI thread; the latest
    // request wins and an earlier one never publishes over it.
    class SsaTimelineViewModel final : public QObject {
        Q_OBJECT
        Q_PROPERTY(QVariantList entries READ entries NOTIFY changed)
        Q_PROPERTY(bool loading READ loading NOTIFY changed)
        Q_PROPERTY(QString error READ error NOTIFY changed)
        Q_PROPERTY(QString ssaNumber READ ssaNumber NOTIFY changed)

      public:
        explicit SsaTimelineViewModel(std::shared_ptr<const ports::ISsaTimelinePort> port,
                                      QObject* parent = nullptr);
        ~SsaTimelineViewModel() override;

        [[nodiscard]] QVariantList entries() const;
        [[nodiscard]] bool loading() const;
        [[nodiscard]] QString error() const;
        [[nodiscard]] QString ssaNumber() const;

        Q_INVOKABLE void load(const QString& ssaNumber);
        // Cancel All and shutdown: stops the query; its late result is never published.
        void cancel();
        // The worker is still running, even after cancel (shutdown waits for it).
        [[nodiscard]] bool running() const;

        // Display rows of one SSA (kind, when, title, detail, seen), oldest first.
        [[nodiscard]] static QVariantList displayRows(const ports::SsaTimelineData& data);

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

        std::shared_ptr<const ports::ISsaTimelinePort> port_;
        QFutureWatcher<Loaded> watcher_;
        std::stop_source stopSource_;
        QVariantList entries_;
        QString error_;
        QString ssaNumber_;
        bool loading_ = false;
    };

} // namespace ssa::presentation
