// Catch2 tests of the SQLite stage indicator port: the stages of the searched rows, the late line
// of each rule, "sem dado" for a search without rows, the weekly trend of the whole base and the
// SSA list of a card.
#include "domain/StageIndicators.h"
#include "infra/sqlite/SqliteActivityAnalyticsProjection.h"
#include "infra/sqlite/SqliteStageIndicatorPort.h"

#include <QTemporaryDir>

#include <catch2/catch_test_macros.hpp>
#include <sqlite3.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <future>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

    using ssa::domain::SsaPageRequest;
    using ssa::domain::SsaStage;
    using ssa::domain::StageIndicator;
    using Trend = std::vector<std::int64_t>;

    void execute(sqlite3* db, const std::string& sql) {
        char* error = nullptr;
        const int result = sqlite3_exec(db, sql.c_str(), nullptr, nullptr, &error);
        const std::string message = error == nullptr ? "" : error;
        sqlite3_free(error);
        INFO(message);
        REQUIRE(result == SQLITE_OK);
    }

    class StageFixture final {
      public:
        StageFixture() {
            REQUIRE(directory_.isValid());
            dbPath_ = std::filesystem::path{directory_.path().toStdString()} / "stages.sqlite";
            executeSql(
                "CREATE TABLE ssa_table("
                "numero_ssa TEXT, situacao TEXT, setor_emissor TEXT, setor_executor TEXT, "
                "semana_cadastro INTEGER, semana_programada INTEGER, semana_executada INTEGER, "
                "solicitante TEXT, responsavel_programacao TEXT, responsavel_execucao TEXT, "
                "data_limite TEXT, status_execucao_prazo TEXT)");
            // 007 is overdue by its date, 008 by its status, 009 is on time and 010 has no
            // known class (contract 9.7).
            executeSql("INSERT INTO ssa_table VALUES"
                       "('001','ASE','EEE','IEE3',202601,NULL,NULL,'Req','Plan','Exec',NULL,''),"
                       "('002','ADI','EEE','IEE3',202601,NULL,NULL,'Req','Plan','Exec',NULL,''),"
                       "('003','APL','EEE','MEC1',202601,NULL,NULL,'Req','Plan','',NULL,''),"
                       "('004','APG','EEE','IEE3',202601,NULL,NULL,'Req','Plan','Exec',NULL,''),"
                       "('005','ALE','EEE','IEE3',202601,NULL,NULL,'Req','Plan','Exec',NULL,''),"
                       "('006',' asl ','EEE','MEC1',202601,NULL,NULL,'Req','Plan','Exec',NULL,''),"
                       "('007','SPG','EEE','IEE3',202601,NULL,NULL,'Req','Plan','Exec',"
                       "'2026-01-10','Dentro do Prazo'),"
                       "('008','spg','EEE','IEE3',202601,NULL,NULL,'Req','Plan','Exec',NULL,"
                       "'Fora de Prazo'),"
                       "('009','SPG','EEE','MEC1',202601,NULL,NULL,'Req','Plan','Exec',"
                       "'2026-03-01','Dentro do Prazo'),"
                       "('010','SPG','EEE','MEC1',202601,NULL,NULL,'Req','Plan','Exec',"
                       "'2026-01-10','Nao Aplica'),"
                       "('011','STE','EEE','IEE3',202601,NULL,NULL,'Req','Plan','Exec',NULL,'')");
            // P196: SAM marks 005 and 006 as in programming deviation (R02).
            executeSql("ALTER TABLE ssa_table ADD COLUMN situacao_de_desvio TEXT");
            executeSql("ALTER TABLE ssa_table ADD COLUMN situacao_da_parcial TEXT");
            executeSql("UPDATE ssa_table SET situacao_de_desvio = '(' || UPPER(TRIM(situacao)) || "
                       "')' WHERE numero_ssa IN ('005', '006')");
        }

        void executeSql(const std::string& sql) const {
            sqlite3* db = nullptr;
            REQUIRE(sqlite3_open(dbPath_.string().c_str(), &db) == SQLITE_OK);
            execute(db, sql);
            REQUIRE(sqlite3_close(db) == SQLITE_OK);
        }

        void capture(const int isoYearWeek, std::string observedDate) const {
            sqlite3* db = nullptr;
            REQUIRE(sqlite3_open(dbPath_.string().c_str(), &db) == SQLITE_OK);
            ssa::infra::sqlite::SqliteActivityAnalyticsProjection::attachSidecar(db);
            const auto revision = "r" + std::to_string(isoYearWeek);
            const ssa::infra::sqlite::ActivityAnalyticsCaptureContext context{
                .observedIsoYearWeek = isoYearWeek,
                .observedDate = std::move(observedDate),
                .sourceRevision = revision,
                .sourceFingerprint = revision,
            };
            const auto result = ssa::infra::sqlite::SqliteActivityAnalyticsProjection::capture(
                db, "ssa_table", context);
            REQUIRE(result.changed);
            REQUIRE(sqlite3_close(db) == SQLITE_OK);
        }

        // One more APL row before each capture: the planning stock grows by one each week.
        void captureWeeks(const std::vector<std::pair<int, std::string>>& weeks) const {
            int added = 0;
            for (const auto& [week, date] : weeks) {
                if (added > 0) {
                    executeSql("INSERT INTO ssa_table(numero_ssa, situacao, setor_executor) "
                               "VALUES('1" +
                               std::to_string(added) + "', 'APL', 'MEC1')");
                }
                ++added;
                capture(week, date);
            }
        }

        [[nodiscard]] std::vector<StageIndicator>
        count(const SsaPageRequest& request = {},
              const std::string& observedDate = "2026-02-01") const {
            const ssa::infra::sqlite::SqliteStageIndicatorPort port{dbPath_};
            auto indicators = port.stageIndicators(request, observedDate);
            REQUIRE(indicators.size() == ssa::domain::kStageDefinitions.size());
            return indicators;
        }

        [[nodiscard]] const std::filesystem::path& path() const noexcept {
            return dbPath_;
        }

      private:
        QTemporaryDir directory_;
        std::filesystem::path dbPath_;
    };

    SsaPageRequest filtered(const std::string& column, const std::string& value) {
        SsaPageRequest request;
        request.columnFilters[column] = value;
        return request;
    }

    // ISO weeks 1 to 6 of 2026, one Thursday each.
    std::vector<std::pair<int, std::string>> sixWeeks() {
        return {{202601, "2026-01-01"}, {202602, "2026-01-08"}, {202603, "2026-01-15"},
                {202604, "2026-01-22"}, {202605, "2026-01-29"}, {202606, "2026-02-05"}};
    }

    // The fixture with the two text columns of a card's list, filled from the SSA number.
    void addListColumns(const StageFixture& fixture) {
        fixture.executeSql("ALTER TABLE ssa_table ADD COLUMN localizacao_codigo TEXT");
        fixture.executeSql("ALTER TABLE ssa_table ADD COLUMN descricao_ssa TEXT");
        fixture.executeSql("UPDATE ssa_table SET localizacao_codigo = 'LOC' || numero_ssa, "
                           "descricao_ssa = 'Desc ' || numero_ssa");
    }

    std::vector<std::string> numbersOf(const ssa::domain::StageSsaList& list) {
        std::vector<std::string> numbers;
        for (const auto& entry : list.rows) {
            numbers.push_back(entry.number);
        }
        return numbers;
    }

} // namespace

TEST_CASE("stage indicators count each stage of the whole base by its situation codes",
          "[infra][stages]") {
    const StageFixture fixture;
    const auto indicators = fixture.count();

    CHECK(indicators[0].stage == SsaStage::Emission);
    CHECK(indicators[0].value == 2);
    CHECK(!indicators[0].late.has_value());
    CHECK(indicators[1].stage == SsaStage::Planning);
    CHECK(indicators[1].value == 1);
    CHECK(!indicators[1].late.has_value());
    CHECK(indicators[2].stage == SsaStage::Programming);
    CHECK(indicators[2].value == 1);
    // R02: ALE and " asl " are waiting/deviation states, read trimmed and without case.
    CHECK(indicators[2].late == 2);
    CHECK(indicators[3].stage == SsaStage::Execution);
    CHECK(indicators[3].value == 4);
    // 007 by its past data_limite, 008 by "Fora de Prazo"; 009 is on time, 010 not applicable.
    CHECK(indicators[3].late == 2);
    // No weekly snapshot was ever captured: no trend.
    for (const auto& indicator : indicators) {
        CHECK(indicator.trend.empty());
    }
}

// Owner 2026-12-17 (P196, "sim"): a waiting-state SSA counts in deviation only with the SAM
// deviation mark; one waiting after a partial execution counts in a line of its own; one with
// neither mark counts in neither.
TEST_CASE("stage indicators split deviation from the wait after a partial execution",
          "[infra][stages]") {
    const StageFixture fixture;
    fixture.executeSql(
        "INSERT INTO ssa_table(numero_ssa, situacao, setor_executor, situacao_de_desvio, "
        "situacao_da_parcial) VALUES ('012', 'APV', 'MEC1', NULL, 'APV'), "
        "('013', 'AAT', 'IEE3', NULL, '  '), ('014', 'AMP', 'IEE3', '(AMP)', 'AMP')");
    const auto indicators = fixture.count();
    CHECK(indicators[2].value == 1);
    // 005, 006 and 014 (both marks: the deviation mark wins); not 012 nor 013.
    CHECK(indicators[2].late == 3);
    CHECK(indicators[2].partial == 1);
    for (const std::size_t other : {0U, 1U, 3U}) {
        CHECK(!indicators[other].partial.has_value());
    }
    const auto mec1 = fixture.count(filtered("setor_executor", "MEC1"));
    CHECK(mec1[2].late == 1);
    CHECK(mec1[2].partial == 1);
    CHECK(!fixture.count(filtered("setor_executor", "NADA"))[2].partial.has_value());
}

TEST_CASE("stage indicators measure the deadline to the observed day", "[infra][stages]") {
    const StageFixture fixture;

    // On 2026-01-05 the data_limite of 007 is still five days ahead: only 008 is late.
    CHECK(fixture.count({}, "2026-01-05")[3].late == 1);
}

TEST_CASE("stage indicators count only the rows of the search", "[infra][stages]") {
    const StageFixture fixture;
    const auto indicators = fixture.count(filtered("setor_executor", "MEC1"));

    CHECK(indicators[0].value == 0);
    CHECK(indicators[1].value == 1);
    CHECK(indicators[2].value == 0);
    CHECK(indicators[2].late == 1);
    CHECK(indicators[3].value == 2);
    // 009 has a known class (on time), so zero late is a count, not a missing value.
    CHECK(indicators[3].late == 0);
}

TEST_CASE("stage indicators give no late count when no SSA of the stage has a known class",
          "[infra][stages]") {
    const StageFixture fixture;

    const auto unknown = fixture.count(filtered("numero_ssa", "010"));
    CHECK(unknown[3].value == 1);
    CHECK(!unknown[3].late.has_value());

    // Without SSAs in the stage there is nothing late: zero, not unknown.
    const auto none = fixture.count(filtered("numero_ssa", "001"));
    CHECK(none[3].value == 0);
    CHECK(none[3].late == 0);
}

TEST_CASE("stage indicators have no data for a search without rows, never zero",
          "[infra][stages]") {
    const StageFixture fixture;

    for (const auto& indicator : fixture.count(filtered("setor_executor", "NADA"))) {
        CHECK(!indicator.value.has_value());
        CHECK(!indicator.late.has_value());
        CHECK(indicator.trend.empty());
    }
    fixture.executeSql("DELETE FROM ssa_table");
    for (const auto& indicator : fixture.count()) {
        CHECK(!indicator.value.has_value());
    }
}

TEST_CASE("stage trend reads six consecutive weekly snapshots of the whole base, oldest first",
          "[infra][stages]") {
    const StageFixture fixture;
    fixture.captureWeeks(sixWeeks());

    const auto indicators = fixture.count();
    // Nothing keeps the emission approval stock.
    CHECK(indicators[0].trend.empty());
    CHECK(indicators[1].trend == Trend{1, 2, 3, 4, 5, 6});
    CHECK(indicators[1].value == 6);
    CHECK(indicators[2].trend == Trend{1, 1, 1, 1, 1, 1});
    CHECK(indicators[3].trend == Trend{4, 4, 4, 4, 4, 4});

    // Page, sort and columns select the same rows.
    SsaPageRequest paged;
    paged.pageIndex = 3;
    paged.sort.columnKey = "situacao";
    paged.sort.ascending = true;
    paged.visibleColumns = {"numero_ssa", "situacao"};
    CHECK(fixture.count(paged)[1].trend == Trend{1, 2, 3, 4, 5, 6});
}

TEST_CASE("stage trend is empty for a filtered search", "[infra][stages]") {
    const StageFixture fixture;
    fixture.captureWeeks(sixWeeks());

    for (const auto& indicator : fixture.count(filtered("setor_executor", "MEC1"))) {
        CHECK(indicator.trend.empty());
    }
}

// Claude choice 2026-12-04 (P148 o5), proposed and not answered by the owner: the trend shows
// only while the newest imported week is the week of the observed day or the one before it.
TEST_CASE("stage trend is empty when the newest week is older than the previous week",
          "[infra][stages]") {
    const StageFixture fixture;
    fixture.captureWeeks(sixWeeks());

    // Newest snapshot: ISO week 6 (Monday 2026-02-02). 2026-02-15 is in week 7: the week before.
    CHECK(fixture.count({}, "2026-02-15")[1].trend == Trend{1, 2, 3, 4, 5, 6});
    // 2026-02-16 opens week 8: week 6 is two weeks old.
    for (const auto& indicator : fixture.count({}, "2026-02-16")) {
        CHECK(indicator.trend.empty());
    }
    CHECK(fixture.count({}, "2026-03-01")[1].trend.empty());
}

TEST_CASE("stage trend is empty with fewer than six weeks or a week missing", "[infra][stages]") {
    SECTION("five weeks") {
        const StageFixture fixture;
        auto weeks = sixWeeks();
        weeks.pop_back();
        fixture.captureWeeks(weeks);
        CHECK(fixture.count()[1].trend.empty());
    }
    SECTION("ISO week 4 missing") {
        const StageFixture fixture;
        fixture.captureWeeks({{202601, "2026-01-01"},
                              {202602, "2026-01-08"},
                              {202603, "2026-01-15"},
                              {202605, "2026-01-29"},
                              {202606, "2026-02-05"},
                              {202607, "2026-02-12"}});
        // A week without a snapshot is missing data, never a zero stock (contract 6.3).
        CHECK(fixture.count()[1].trend.empty());
    }
}

// Owner 2026-12-09 (analytics menu disabled at the first start of a week): the whole-base count
// held the sidecar read lock for its whole length, so the startup capture of the new week could not
// commit within its wait. A sidecar writer must commit while the count runs.
TEST_CASE("stage count of the whole base lets a sidecar writer commit while it counts",
          "[infra][stages]") {
    const StageFixture fixture;
    fixture.captureWeeks(sixWeeks());
    // Enough execution rows for the count to last while the writer commits several times.
    fixture.executeSql("WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i + 1 FROM n "
                       "WHERE i < 300000) INSERT INTO ssa_table(numero_ssa, situacao, "
                       "setor_executor, data_limite, status_execucao_prazo) SELECT 'b' || i, "
                       "'SPG', 'MEC1', '2026-01-10', 'Dentro do Prazo' FROM n");

    sqlite3* writer = nullptr;
    const auto sidecar =
        ssa::infra::sqlite::SqliteActivityAnalyticsProjection::sidecarPath(fixture.path());
    REQUIRE(sqlite3_open(sidecar.string().c_str(), &writer) == SQLITE_OK);
    // Long enough for the short trend read, far shorter than the count.
    REQUIRE(sqlite3_busy_timeout(writer, 200) == SQLITE_OK);
    execute(writer, "PRAGMA synchronous=OFF");
    execute(writer, "CREATE TABLE writer_probe(x INTEGER)");

    const ssa::infra::sqlite::SqliteStageIndicatorPort port{fixture.path()};
    auto counting =
        std::async(std::launch::async, [&port] { return port.stageIndicators({}, "2026-02-01"); });
    int commitsWhileCounting = 0;
    int refused = 0;
    while (counting.wait_for(std::chrono::milliseconds{0}) != std::future_status::ready) {
        const bool committed =
            sqlite3_exec(writer, "BEGIN IMMEDIATE; INSERT INTO writer_probe VALUES(1); COMMIT",
                         nullptr, nullptr, nullptr) == SQLITE_OK;
        if (!committed) {
            ++refused;
            sqlite3_exec(writer, "ROLLBACK", nullptr, nullptr, nullptr);
        } else if (counting.wait_for(std::chrono::milliseconds{0}) != std::future_status::ready) {
            ++commitsWhileCounting;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds{2});
    }
    const auto indicators = counting.get();
    REQUIRE(sqlite3_close(writer) == SQLITE_OK);

    CHECK(refused == 0);
    // The writer did overlap the count; a count too short would prove nothing.
    CHECK(commitsWhileCounting >= 3);
    CHECK(indicators[3].value == 300004);
    // The trend is still read, after the count.
    CHECK(indicators[1].trend == Trend{1, 2, 3, 4, 5, 6});
}

// Owner 2026-12-16: a click on a card lists the SSAs it counts.
TEST_CASE("stage list holds exactly the SSAs each card counts, newest number first",
          "[infra][stages]") {
    const StageFixture fixture;
    addListColumns(fixture);
    const ssa::infra::sqlite::SqliteStageIndicatorPort port{fixture.path()};
    using Numbers = std::vector<std::string>;
    const auto listOf = [&port](const SsaPageRequest& request, const SsaStage stage) {
        return port.stageSsas(request, stage, ssa::domain::kStageSsaListLimit);
    };

    // The whole base, a filtered search and a search without rows: each list is as long as the
    // number of its card.
    for (const auto& request : {SsaPageRequest{}, filtered("setor_executor", "MEC1"),
                                filtered("setor_executor", "NADA")}) {
        for (const auto& indicator : fixture.count(request)) {
            const auto list = listOf(request, indicator.stage);
            CHECK(list.total == indicator.value.value_or(0));
            CHECK(list.rows.size() == static_cast<std::size_t>(list.total));
        }
    }

    CHECK(numbersOf(listOf({}, SsaStage::Emission)) == Numbers{"002", "001"});
    CHECK(numbersOf(listOf({}, SsaStage::Planning)) == Numbers{"003"});
    CHECK(numbersOf(listOf({}, SsaStage::Programming)) == Numbers{"004"});
    // 008 ("spg") is read trimmed and without case, as the count reads it.
    CHECK(numbersOf(listOf({}, SsaStage::Execution)) == Numbers{"010", "009", "008", "007"});

    // The filters of the search apply.
    const auto mec1 = filtered("setor_executor", "MEC1");
    CHECK(listOf(mec1, SsaStage::Emission).rows.empty());
    CHECK(numbersOf(listOf(mec1, SsaStage::Planning)) == Numbers{"003"});
    CHECK(listOf(mec1, SsaStage::Programming).rows.empty());
    CHECK(numbersOf(listOf(mec1, SsaStage::Execution)) == Numbers{"010", "009"});

    // Page, sort and columns select the same rows in the same order.
    SsaPageRequest paged;
    paged.pageIndex = 3;
    paged.sort.columnKey = "situacao";
    paged.sort.ascending = true;
    paged.visibleColumns = {"numero_ssa", "situacao"};
    CHECK(numbersOf(listOf(paged, SsaStage::Execution)) == Numbers{"010", "009", "008", "007"});

    // Location and description as stored.
    const auto planning = listOf({}, SsaStage::Planning);
    REQUIRE(planning.rows.size() == 1);
    CHECK(planning.rows[0].location == "LOC003");
    CHECK(planning.rows[0].description == "Desc 003");
}

TEST_CASE("stage list stops at the row limit and still counts every SSA of the card",
          "[infra][stages]") {
    const StageFixture fixture;
    addListColumns(fixture);
    const ssa::infra::sqlite::SqliteStageIndicatorPort port{fixture.path()};

    const auto cut = port.stageSsas({}, SsaStage::Execution, 2);
    CHECK(numbersOf(cut) == std::vector<std::string>{"010", "009"});
    CHECK(cut.total == 4);

    // A limit as long as the list cuts nothing.
    const auto whole = port.stageSsas({}, SsaStage::Execution, 4);
    CHECK(whole.rows.size() == 4);
    CHECK(whole.total == 4);
}

// Owner 2026-12-17 (P182 (2)): the list marks the SSAs the "atrasadas" line counts.
TEST_CASE("stage list marks the overdue SSAs of the execution card only", "[infra][stages]") {
    const StageFixture fixture;
    addListColumns(fixture);
    const ssa::infra::sqlite::SqliteStageIndicatorPort port{fixture.path()};
    using Order = ssa::domain::StageSsaOrder;

    const auto execution =
        port.stageSsas({}, SsaStage::Execution, 10, Order::NumberAscending, "2026-02-01");
    REQUIRE(numbersOf(execution) == std::vector<std::string>{"007", "008", "009", "010"});
    // 007 by its past data_limite, 008 by "Fora de Prazo"; 009 on time, 010 not applicable:
    // the two the card counts (first TEST_CASE of this file).
    CHECK(execution.rows[0].overdue);
    CHECK(execution.rows[1].overdue);
    CHECK_FALSE(execution.rows[2].overdue);
    CHECK_FALSE(execution.rows[3].overdue);
    // Measured to the observed day: on 2026-01-05 the date of 007 is still ahead.
    const auto earlier =
        port.stageSsas({}, SsaStage::Execution, 10, Order::NumberAscending, "2026-01-05");
    CHECK_FALSE(earlier.rows[0].overdue);
    CHECK(earlier.rows[1].overdue);
    // A stage without the deadline rule marks nothing.
    const auto programming =
        port.stageSsas({}, SsaStage::Programming, 10, Order::NumberAscending, "2026-02-01");
    REQUIRE(programming.rows.size() == 1);
    CHECK_FALSE(programming.rows[0].overdue);
}

// Owner 2026-12-17 (P182 (3), "de acordo"): worst case first, then the headers sort A-Z/Z-A.
TEST_CASE("stage list opens worst case first and sorts by SSA and by location", "[infra][stages]") {
    const StageFixture fixture;
    addListColumns(fixture);
    fixture.executeSql("ALTER TABLE ssa_table ADD COLUMN data_cadastro TEXT");
    fixture.executeSql("UPDATE ssa_table SET data_cadastro = '2026-01-05 10:00:00' "
                       "WHERE numero_ssa = '001'");
    fixture.executeSql("INSERT INTO ssa_table(numero_ssa, situacao, data_cadastro) "
                       "VALUES('012', 'ASE', '2026-01-01 08:00:00')");
    fixture.executeSql("UPDATE ssa_table SET localizacao_codigo = 'A1' WHERE numero_ssa = '009'");
    const ssa::infra::sqlite::SqliteStageIndicatorPort port{fixture.path()};
    using Order = ssa::domain::StageSsaOrder;
    using Numbers = std::vector<std::string>;
    const auto listOf = [&port](const SsaStage stage, const Order order) {
        return numbersOf(port.stageSsas({}, stage, 10, order, "2026-02-01"));
    };

    // Execucao: the oldest data_limite first (007 and 010 tie: SSA number), 008 has none.
    // Owner 2026-12-17 (questionnaire P182 item 2, "Atrasadas primeiro"): the overdue ones (007 by
    // its date, 008 by "Fora de Prazo") come first, each part by the oldest data_limite; was
    // {"007", "010", "009", "008"}.
    CHECK(listOf(SsaStage::Execution, Order::WorstCase) == Numbers{"007", "008", "010", "009"});
    // Other stages: the oldest data_cadastro first, 002 has none.
    CHECK(listOf(SsaStage::Emission, Order::WorstCase) == Numbers{"012", "001", "002"});
    CHECK(listOf(SsaStage::Execution, Order::NumberAscending) ==
          Numbers{"007", "008", "009", "010"});
    CHECK(listOf(SsaStage::Execution, Order::NumberDescending) ==
          Numbers{"010", "009", "008", "007"});
    CHECK(listOf(SsaStage::Execution, Order::LocationAscending) ==
          Numbers{"009", "007", "008", "010"});
    CHECK(listOf(SsaStage::Execution, Order::LocationDescending) ==
          Numbers{"010", "008", "007", "009"});
}

// Owner 2026-12-17 (questionnaire P182 item 2): the limit cuts after the overdue rows moved up,
// so a short list still starts with every overdue SSA, and the total counts the whole card.
TEST_CASE("stage list limit keeps the overdue SSAs of the worst case first", "[infra][stages]") {
    const StageFixture fixture;
    addListColumns(fixture);
    const ssa::infra::sqlite::SqliteStageIndicatorPort port{fixture.path()};

    const auto cut = port.stageSsas({}, SsaStage::Execution, 2,
                                    ssa::domain::StageSsaOrder::WorstCase, "2026-02-01");

    CHECK(numbersOf(cut) == std::vector<std::string>{"007", "008"});
    CHECK(cut.rows[0].overdue);
    CHECK(cut.rows[1].overdue);
    CHECK(cut.total == 4);
}
