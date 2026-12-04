// runInBackground: one piece of work off the GUI thread with its answer back on it (owner
// 2026-12-04, P148 o7: no file, database or process work on the GUI thread).
#pragma once

#include "presentation/AsyncOperationErrorLog.h"

#include <QFutureWatcher>
#include <QObject>
#include <QScopeGuard>
#include <QThreadPool>
#include <QtConcurrentRun>

#include <atomic>
#include <exception>
#include <memory>
#include <mutex>
#include <utility>

namespace ssa::presentation {

    // Work of runInBackground not ended yet: closing the program waits for it, so an export or
    // a history line is not cut by the exit (owner 2026-12-04, GUI-thread sweep item 7).
    inline std::atomic_int& backgroundTasksRunning() {
        static std::atomic_int count{0};
        return count;
    }

    // work() runs on a worker and must hold copies only, never owner. done(result) runs on the
    // thread of owner, and not at all once owner is destroyed (the work still ends). An
    // exception in work is caught on the worker, logged with context and answered with failed:
    // read on the GUI thread, it would be rethrown there. Void watcher and a mutex-guarded
    // result, for the reason in UserPreferencesCoordinator.h (typed result store race). A pool of
    // one thread keeps the order of the calls.
    template <typename Result, typename Work, typename Done>
    void runInBackground(QObject& owner, const char* context, Work work, Result failed, Done done,
                         QThreadPool* pool = QThreadPool::globalInstance()) {
        struct State final {
            explicit State(Result initial) : result(std::move(initial)) {}
            std::mutex mutex;
            Result result;
        };
        auto state = std::make_shared<State>(std::move(failed));
        auto* watcher = new QFutureWatcher<void>(&owner);
        QObject::connect(watcher, &QFutureWatcher<void>::finished, &owner,
                         [watcher, state, done = std::move(done)]() mutable {
                             watcher->deleteLater();
                             Result result = [&state] {
                                 const std::scoped_lock lock(state->mutex);
                                 return std::move(state->result);
                             }();
                             done(std::move(result));
                         });
        ++backgroundTasksRunning();
        watcher->setFuture(
            QtConcurrent::run(pool, [context, state, work = std::move(work)]() mutable {
                // Down on every way out, so the exit drain never waits for a finished task.
                const auto ended = qScopeGuard([] { --backgroundTasksRunning(); });
                try {
                    Result result = work();
                    const std::scoped_lock lock(state->mutex);
                    state->result = std::move(result);
                } catch (...) {
                    logAsyncOperationError(context, std::current_exception());
                }
            }));
    }

} // namespace ssa::presentation
