// Catch2 tests of SqliteSamActionLog: the record outlives the window, two windows never start
// together, and the main database is never touched.
#include "infra/sqlite/SqliteConnection.h"
#include "infra/sqlite/SqliteSamActionLog.h"
#include "qt/FilesystemPath.h"

#include <catch2/catch_test_macros.hpp>

#include <QTemporaryDir>

#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <thread>
#include <vector>

namespace {

    using namespace std::chrono_literals;
    using ssa::infra::sqlite::SqliteSamActionLog;
    using ssa::ports::SamAction;
    using ssa::ports::SamActionOutcome;
    using ssa::ports::SamActionSource;
    using ssa::ports::SamActionTime;

    constexpr SamActionTime kNow{std::chrono::sys_days{std::chrono::year{2027} / 1 / 4} + 12h};

    class TemporaryDatabase final {
      public:
        TemporaryDatabase() {
            REQUIRE(directory_.isValid());
        }

        [[nodiscard]] std::filesystem::path path() const {
            return ssa::qt::toFileSystemPath(directory_.path()) / "ssas.db";
        }

      private:
        QTemporaryDir directory_;
    };

    std::vector<SamAction> actionsSince(SqliteSamActionLog& log, const SamActionTime since) {
        std::vector<SamAction> seen;
        CHECK_FALSE(log.start(SamActionSource::Api, kNow, since, [&](const auto& recent) {
            seen = recent;
            return false;
        }));
        return seen;
    }

} // namespace

TEST_CASE("the SAM action record outlives the window and leaves the main database alone") {
    const TemporaryDatabase database;
    {
        SqliteSamActionLog log(database.path());
        const auto id = log.start(SamActionSource::Spreadsheet, kNow - 2h, kNow - 24h,
                                  [](const auto& recent) { return recent.empty(); });
        REQUIRE(id);
        log.finish(*id, kNow - 1h, SamActionOutcome::Failed);
        REQUIRE(log.start(SamActionSource::Api, kNow - 30min, kNow - 24h,
                          [](const auto& recent) { return recent.size() == 1; }));
    }
    SqliteSamActionLog reopened(database.path());
    const auto seen = actionsSince(reopened, kNow - 24h);
    REQUIRE(seen.size() == 2);
    CHECK(seen[0].source == SamActionSource::Spreadsheet);
    CHECK(seen[0].startedAt == kNow - 2h);
    CHECK(seen[0].endedAt == kNow - 1h);
    CHECK(seen[0].outcome == SamActionOutcome::Failed);
    CHECK(seen[1].source == SamActionSource::Api);
    CHECK(seen[1].endedAt == kNow - 30min);
    CHECK(seen[1].outcome == SamActionOutcome::Running);
    // Only the actions after `since`, and a held one leaves no row.
    CHECK(actionsSince(reopened, kNow - 2h).size() == 1);
    CHECK(actionsSince(reopened, kNow - 24h).size() == 2);

    CHECK(SqliteSamActionLog::sidecarPath(database.path()).filename() == "ssas.sam.db");
    CHECK_FALSE(std::filesystem::exists(database.path()));
}

TEST_CASE("two windows at once start one SAM action") {
    constexpr int kWindows = 4;
    const TemporaryDatabase database;
    std::atomic_int started = 0;
    std::atomic_int held = 0;
    {
        std::vector<std::jthread> windows;
        for (int window = 0; window < kWindows; ++window) {
            windows.emplace_back([&] {
                SqliteSamActionLog log(database.path());
                const auto id = log.start(SamActionSource::Api, kNow, kNow - 24h,
                                          [](const auto& recent) { return recent.empty(); });
                ++(id ? started : held);
            });
        }
    }
    CHECK(started == 1);
    CHECK(held == kWindows - 1);
}

TEST_CASE("a damaged SAM action record is an error, never an empty one") {
    const TemporaryDatabase database;
    const auto start = [&] {
        SqliteSamActionLog log(database.path());
        return log.start(SamActionSource::Api, kNow, kNow - 24h, [](const auto&) { return true; });
    };
    const auto file = SqliteSamActionLog::sidecarPath(database.path());
    std::ofstream{file} << "this file is not a database, and it is long enough to be read as one";
    CHECK_THROWS(start());

    std::filesystem::remove(file);
    REQUIRE(start());
    {
        const ssa::infra::sqlite::SqliteConnection connection(
            file, ssa::infra::sqlite::SqliteOpenMode::ReadWrite);
        ssa::infra::sqlite::executeSqlScript(connection.handle(),
                                             "UPDATE sam_action_log SET result = 'other'");
    }
    CHECK_THROWS(start());
}
