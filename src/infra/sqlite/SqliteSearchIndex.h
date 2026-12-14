// SqliteSearchIndex: disposable FTS5 trigram index of the SSA table in a sidecar database,
// rebuilt on a worker thread and attached to a reader only when it matches the database.

#pragma once

#include <sqlite3.h>

#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <functional>
#include <mutex>
#include <set>
#include <stop_token>
#include <string>
#include <string_view>
#include <thread>

namespace ssa::infra::sqlite {

    // Disposable trigram projection. Every caller still applies the original LIKE predicate.
    class SqliteSearchIndex final {
      public:
        explicit SqliteSearchIndex(std::filesystem::path databasePath, bool enabled = true);
        ~SqliteSearchIndex();
        SqliteSearchIndex(const SqliteSearchIndex&) = delete;
        SqliteSearchIndex& operator=(const SqliteSearchIndex&) = delete;

        [[nodiscard]] static bool supportsFts5();
        [[nodiscard]] static std::filesystem::path sidecarPath(const std::filesystem::path& path);

        // Called inside the reader's transaction, before any main-table read.
        [[nodiscard]] bool attachIfCurrent(sqlite3* db, const std::stop_token& stopToken = {});
        void requestRebuild();

        // Synchronous worker primitive, also used by integration tests and benchmarks.
        [[nodiscard]] bool rebuild(const std::stop_token& stopToken = {});

      private:
        void run(const std::stop_token& stopToken);
        void logFallback(std::string_view reason);

        std::filesystem::path databasePath_;
        bool enabled_;
        std::mutex mutex_;
        std::condition_variable_any wake_;
        bool pending_{false};
        bool running_{false};
        // The reasons logged since the index last served a search.
        std::set<std::string, std::less<>> loggedFallbackReasons_;
        std::chrono::steady_clock::time_point retryAfter_{};
        std::jthread worker_;
    };

} // namespace ssa::infra::sqlite
