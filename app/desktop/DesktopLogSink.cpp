// Installs the message handler, appends each record to the rotating log file and forwards it to
// the attached log model.
#include "DesktopLogSink.h"

#include "platform/RotatingLogWriter.h"
#include "presentation/RecentLogModel.h"

#include <QDateTime>
#include <QMetaObject>

#include <condition_variable>
#include <cstdio>
#include <exception>
#include <stdexcept>
#include <utility>
#include <vector>

namespace ssa::app::desktop {

    namespace {

        // The log file rotates when a record would take it past this size; this many files are
        // kept, the current one included.
        constexpr std::uintmax_t logFileMaximumBytes = 1024ULL * 1024ULL;
        constexpr std::size_t logFileMaximumCount = 3;

    } // namespace

    class DesktopLogSink::HandlerState final {
      public:
        class Reservation final {
          public:
            explicit Reservation(std::shared_ptr<HandlerState> state) noexcept
                : state_(std::move(state)) {}

            ~Reservation() {
                state_->releaseHandler();
            }

            Reservation(const Reservation&) = delete;
            Reservation& operator=(const Reservation&) = delete;

          private:
            std::shared_ptr<HandlerState> state_;
        };

        explicit HandlerState(const std::filesystem::path& configDirectory)
            : writer_(DesktopLogSink::logFilePath(configDirectory), logFileMaximumBytes,
                      logFileMaximumCount) {}

        void reserveHandler() {
            const std::scoped_lock lock(handlerMutex_);
            ++handlersInFlight_;
        }

        void waitForHandlers() {
            std::unique_lock lock(handlerMutex_);
            handlerCondition_.wait(lock, [this] { return handlersInFlight_ == 0; });
        }

        void record(const QtMsgType type, const QMessageLogContext& context,
                    const QString& message) {
            if (type == QtDebugMsg) {
                return;
            }
            const QString severity = type == QtInfoMsg      ? QStringLiteral("Info")
                                     : type == QtWarningMsg ? QStringLiteral("Warning")
                                                            : QStringLiteral("Error");
            QString detail =
                QString::fromUtf8(context.category == nullptr ? "default" : context.category);
            if (context.file != nullptr) {
                detail += QStringLiteral(" ") + QString::fromUtf8(context.file) +
                          QStringLiteral(":") + QString::number(context.line);
            }
            const QString line = QStringLiteral("%1 [%2] %3 | %4")
                                     .arg(QDateTime::currentDateTime().toString(Qt::ISODateWithMs),
                                          severity, message, detail);
            try {
                writer_.append(line.toUtf8().toStdString());
            } catch (const std::exception& exception) {
                // Calling qWarning from a Qt message handler would recursively enter it.
                std::fprintf(stderr, "DesktopLogSink::record: %s\n", exception.what());
                publish({QStringLiteral("Error"), QStringLiteral("Log"),
                         QStringLiteral("Failed to write rotating log"),
                         QString::fromUtf8(exception.what())});
            } catch (...) {
                std::fputs("DesktopLogSink::record: unknown rotating log error\n", stderr);
                publish({QStringLiteral("Error"), QStringLiteral("Log"),
                         QStringLiteral("Failed to write rotating log"),
                         QStringLiteral("Unknown rotating log error")});
            }
            // Info is the file-only activity journal; the in-app list keeps warnings and errors.
            if (type != QtInfoMsg) {
                publish({severity, QStringLiteral("Qt"), message, detail});
            }
        }

        // Startup logs before the view model exists; they reach its log list once attached, in
        // order (the replay holds the lock, so a worker entry cannot jump ahead).
        void attachModel(ssa::presentation::RecentLogModel& model) {
            const std::scoped_lock lock(modelMutex_);
            model_ = &model;
            attached_ = true;
            for (auto& entry : pending_) {
                postLocked(std::move(entry));
            }
            pending_.clear();
        }

        // Called before the model is destroyed; later entries still reach the file only.
        void detachModel() {
            const std::scoped_lock lock(modelMutex_);
            model_ = nullptr;
        }

        QtMessageHandler previousHandler{nullptr};

      private:
        struct Entry final {
            QString severity;
            QString source;
            QString message;
            QString detail;
        };

        void releaseHandler() {
            {
                const std::scoped_lock lock(handlerMutex_);
                --handlersInFlight_;
            }
            handlerCondition_.notify_all();
        }

        void publish(Entry entry) {
            const std::scoped_lock lock(modelMutex_);
            if (!attached_) {
                pending_.push_back(std::move(entry));
                return;
            }
            postLocked(std::move(entry));
        }

        // Posting under modelMutex_ keeps the model alive until the event is queued: detachModel()
        // waits for it, and Qt drops the queued events of a destroyed receiver.
        void postLocked(Entry entry) {
            if (model_ == nullptr) {
                return;
            }
            QMetaObject::invokeMethod(
                model_,
                [model = model_, entry = std::move(entry)] {
                    model->append(entry.severity, entry.source, entry.message, entry.detail);
                },
                Qt::QueuedConnection);
        }

        ssa::platform::RotatingLogWriter writer_;
        std::mutex modelMutex_;
        ssa::presentation::RecentLogModel* model_{nullptr};
        bool attached_{false};
        std::vector<Entry> pending_;
        std::mutex handlerMutex_;
        std::condition_variable handlerCondition_;
        std::size_t handlersInFlight_{0};
    };

    std::mutex DesktopLogSink::handlerMutex_;
    std::shared_ptr<DesktopLogSink::HandlerState> DesktopLogSink::active_;

    DesktopLogSink::DesktopLogSink(const std::filesystem::path& configDirectory)
        : state_(std::make_shared<HandlerState>(configDirectory)) {
        const std::scoped_lock lock(handlerMutex_);
        if (active_) {
            throw std::logic_error("desktop log sink is already installed");
        }
        state_->previousHandler = qInstallMessageHandler(&DesktopLogSink::messageHandler);
        active_ = state_;
    }

    void DesktopLogSink::attachModel(ssa::presentation::RecentLogModel& model) {
        state_->attachModel(model);
    }

    void DesktopLogSink::detachModel() {
        state_->detachModel();
    }

    DesktopLogSink::~DesktopLogSink() {
        std::shared_ptr<HandlerState> state;
        {
            const std::scoped_lock lock(handlerMutex_);
            if (active_ == state_) {
                qInstallMessageHandler(state_->previousHandler);
                state = std::move(active_);
            }
        }
        if (state) {
            state->waitForHandlers();
        }
    }

    void DesktopLogSink::messageHandler(const QtMsgType type, const QMessageLogContext& context,
                                        const QString& message) {
        std::shared_ptr<HandlerState> state;
        {
            const std::scoped_lock lock(handlerMutex_);
            state = active_;
            if (state) {
                state->reserveHandler();
            }
        }
        if (!state) {
            return;
        }
        const HandlerState::Reservation reservation{state};
        state->record(type, context, message);
        if (state->previousHandler != nullptr) {
            try {
                state->previousHandler(type, context, message);
            } catch (const std::exception& error) {
                std::fprintf(stderr, "DesktopLogSink::messageHandler previous handler: %s\n",
                             error.what());
                state->record(QtWarningMsg, context,
                              QStringLiteral("DesktopLogSink::messageHandler previous handler: ") +
                                  QString::fromUtf8(error.what()));
            } catch (...) {
                std::fputs("DesktopLogSink::messageHandler: unknown previous handler error\n",
                           stderr);
                state->record(QtWarningMsg, context,
                              QStringLiteral("DesktopLogSink::messageHandler: unknown previous "
                                             "handler error"));
            }
        }
    }

} // namespace ssa::app::desktop
