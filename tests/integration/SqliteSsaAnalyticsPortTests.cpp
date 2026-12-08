// Catch2 tests of the SQLite analytics port: event and stock metrics, deadlines, dimensions.
#include "domain/ActivityAnalyticsTypes.h"
#include "infra/sqlite/SqliteActivityAnalyticsProjection.h"
#include "infra/sqlite/SqliteDatabaseWriteLock.h"
#include "infra/sqlite/SqliteSsaAnalyticsPort.h"
#include "ports/IActivityAnalyticsSettingsPort.h"
#include "ports/OperationError.h"
#include "query/ActivityAnalyticsSqlBuilder.h"

#include <QTemporaryDir>

#include <catch2/catch_test_macros.hpp>
#include <sqlite3.h>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <numeric>
#include <stop_token>
#include <string>
#include <system_error>

namespace {

    using ssa::domain::AnalyticsMetric;
    using ssa::domain::AnalyticsMetricAvailability;
    using ssa::domain::AnalyticsRequest;
    using ssa::domain::AnalyticsSeriesResult;
    using ssa::domain::Breakdown;
    using ssa::domain::DeadlineClass;
    using ssa::domain::PersonRole;
    using ssa::domain::RegistrationCohort;
    using ssa::domain::TimeGrain;

    void execute(sqlite3* db, const std::string& sql) {
        char* error = nullptr;
        const int result = sqlite3_exec(db, sql.c_str(), nullptr, nullptr, &error);
        const std::string message = error == nullptr ? "" : error;
        sqlite3_free(error);
        INFO(message);
        REQUIRE(result == SQLITE_OK);
    }

    class AnalyticsFixture final {
      public:
        AnalyticsFixture() {
            REQUIRE(directory_.isValid());
            dbPath_ = std::filesystem::path{directory_.path().toStdString()} / "analytics.sqlite";
            sqlite3* db = nullptr;
            REQUIRE(sqlite3_open(dbPath_.string().c_str(), &db) == SQLITE_OK);
            execute(db,
                    "CREATE TABLE ssa_table("
                    "numero_ssa TEXT, situacao TEXT, setor_emissor TEXT, setor_executor TEXT, "
                    "semana_cadastro INTEGER, semana_programada INTEGER, semana_executada INTEGER, "
                    "solicitante TEXT, responsavel_programacao TEXT, responsavel_execucao TEXT, "
                    "data_limite TEXT, status_execucao_prazo TEXT)");
            execute(db, "INSERT INTO ssa_table VALUES"
                        "('001','SPG','EEE-OPS','AAA-MECH',202552,202553,202601,'Req A','Plan A',"
                        "'Exec A','2026-02-02','Dentro do Prazo'),"
                        "('002','APG','FFF-OPS','AAA-MECH',202601,202601,202602,'Req B','Plan B',"
                        "'Exec B','2026-01-28','Fora de Prazo'),"
                        "('003','APL','EEE-OPS','BBB-ELEC',NULL,NULL,202602,'Req C','Plan C','',"
                        "NULL,'Nao Se Aplica'),"
                        "('004','SES','FFF-OPS','BBB-ELEC',202602,202602,NULL,'Req D','Plan D',"
                        "'Exec D','2026-02-10','Dentro do Prazo'),"
                        "('005','ADM','EEE-OPS','BBB-ELEC',202603,202603,202603,'Req E','Plan E',"
                        "'Exec E','2026-03-01','Dentro do Prazo')");
            REQUIRE(sqlite3_close(db) == SQLITE_OK);
        }

        [[nodiscard]] const std::filesystem::path& dbPath() const noexcept {
            return dbPath_;
        }

        void executeSql(const std::string& sql) const {
            sqlite3* db = nullptr;
            REQUIRE(sqlite3_open(dbPath_.string().c_str(), &db) == SQLITE_OK);
            ssa::infra::sqlite::SqliteActivityAnalyticsProjection::attachSidecar(db);
            execute(db, sql);
            REQUIRE(sqlite3_close(db) == SQLITE_OK);
        }

        void capture(const int isoYearWeek, std::string observedDate, std::string revision) const {
            sqlite3* db = nullptr;
            REQUIRE(sqlite3_open(dbPath_.string().c_str(), &db) == SQLITE_OK);
            ssa::infra::sqlite::SqliteActivityAnalyticsProjection::attachSidecar(db);
            const ssa::infra::sqlite::ActivityAnalyticsCaptureContext context{
                .observedIsoYearWeek = isoYearWeek,
                .observedDate = std::move(observedDate),
                .sourceRevision = revision,
                .sourceFingerprint = std::move(revision),
            };
            const auto result = ssa::infra::sqlite::SqliteActivityAnalyticsProjection::capture(
                db, "ssa_table", context);
            REQUIRE(result.changed);
            REQUIRE(sqlite3_close(db) == SQLITE_OK);
        }

        void captureHistory() const {
            capture(202605, "2026-01-29", "r1");
            executeSql("UPDATE ssa_table SET situacao='SES' WHERE numero_ssa='001'");
            capture(202606, "2026-02-05", "r2");
            executeSql("UPDATE ssa_table SET situacao='SES' WHERE numero_ssa='005'");
            capture(202609, "2026-02-26", "r3");
        }

      private:
        QTemporaryDir directory_;
        std::filesystem::path dbPath_;
    };

    AnalyticsRequest requestFor(const AnalyticsMetric metric) {
        AnalyticsRequest request;
        request.metric = metric;
        request.period = {{2026, 1}, {2026, 9}};
        request.breakdown = Breakdown::Division;
        request.warningWindowDays =
            metric == AnalyticsMetric::PendingDeadline ? std::optional<int>{7} : std::nullopt;
        return request;
    }

    std::int64_t total(const AnalyticsSeriesResult& result, const std::string& bucket = {}) {
        return std::accumulate(
            result.points.begin(), result.points.end(), std::int64_t{0},
            [&bucket](const std::int64_t sum, const ssa::domain::AnalyticsPoint& point) {
                return sum + (bucket.empty() || point.bucketKey == bucket ? point.count
                                                                          : std::int64_t{0});
            });
    }

    const AnalyticsMetricAvailability&
    availabilityFor(const std::vector<AnalyticsMetricAvailability>& values,
                    const AnalyticsMetric metric) {
        const auto found = std::ranges::find(values, metric, &AnalyticsMetricAvailability::metric);
        REQUIRE(found != values.end());
        return *found;
    }

} // namespace

TEST_CASE("analytics sqlite port executes events by executor person and cohort") {
    AnalyticsFixture fixture;
    fixture.executeSql("UPDATE ssa_table SET situacao='STE' WHERE numero_ssa='001'");
    const ssa::infra::sqlite::SqliteSsaAnalyticsPort port(fixture.dbPath());
    auto request = requestFor(AnalyticsMetric::Executed);
    request.period = {{2026, 1}, {2026, 3}};
    request.grain = TimeGrain::IsoWeek;
    request.breakdown = Breakdown::DivisionSectorPerson;
    request.personRole = PersonRole::Executor;
    request.people = {"Exec A"};

    const auto result = port.series(request);

    REQUIRE(result.points.size() == 1);
    const auto& point = result.points.front();
    CHECK(point.bucketKey == "202601");
    CHECK(point.division == "AAA");
    CHECK(point.sector == "AAA-MECH");
    CHECK(point.person == "Exec A");
    CHECK(point.cohort == RegistrationCohort::RegisteredBeforePeriod);
    CHECK(point.count == 1);
}

// Slice 5 (owner rule "semana_programada is never execution"): was "counts STE without
// semana_executada via week fallback" and expected 2 in the period and 1 for week 202610, counting
// the programmed week of SSAs 010 and 011 as if it were their execution.
TEST_CASE("analytics sqlite port never counts an STE without semana_executada in any week") {
    AnalyticsFixture fixture;
    fixture.executeSql(
        "INSERT INTO ssa_table VALUES"
        "('010','STE','EEE-OPS','IEE3',202601,202610,NULL,'Req F','Plan F','Exec F',NULL,"
        "'Nao Se Aplica'),"
        "('011','STE','EEE-OPS','IEE3',202601,202601,NULL,'Req G','Plan G','Exec G',NULL,"
        "'Nao Se Aplica'),"
        "('012','STE','EEE-OPS','IEE3',202601,202601,202603,'Req H','Plan H','Exec H',NULL,"
        "'Nao Se Aplica'),"
        "('013','APV','EEE-OPS','IEE3',202601,202601,202601,'Req I','Plan I','Exec I',NULL,"
        "'Nao Se Aplica')");
    const ssa::infra::sqlite::SqliteSsaAnalyticsPort port(fixture.dbPath());
    auto request = requestFor(AnalyticsMetric::Executed);
    request.period = {{2026, 1}, {2026, 3}};
    request.grain = TimeGrain::WholePeriod;
    request.breakdown = Breakdown::Division;
    // IEE3 belongs to the official division SMIN.
    request.divisions = {"SMIN"};

    // Only 012 has an execution week (202603); 010 and 011 have none.
    const auto inPeriod = port.series(request);
    CHECK(total(inPeriod) == 1);

    // 010 was programmed for 202610: that is a plan, so week 202610 has no execution.
    request.period = {{2026, 10}, {2026, 10}};
    const auto programmedWeek = port.series(request);
    CHECK(total(programmedWeek) == 0);

    request.period = {{2026, 1}, {2026, 3}};
    request.grain = TimeGrain::IsoWeek;
    const auto byWeek = port.series(request);
    const auto week603 =
        std::ranges::find(byWeek.points, "202603", &ssa::domain::AnalyticsPoint::bucketKey);
    REQUIRE(week603 != byWeek.points.end());
    CHECK(week603->count == 1);
}

TEST_CASE("analytics sqlite port uses emitter dimensions for issued events") {
    const AnalyticsFixture fixture;
    const ssa::infra::sqlite::SqliteSsaAnalyticsPort port(fixture.dbPath());
    auto request = requestFor(AnalyticsMetric::Issued);
    request.period = {{2025, 52}, {2026, 3}};

    const auto result = port.series(request);

    REQUIRE(result.points.size() == 2);
    const auto eee =
        std::ranges::find(result.points, "EEE", &ssa::domain::AnalyticsPoint::division);
    const auto fff =
        std::ranges::find(result.points, "FFF", &ssa::domain::AnalyticsPoint::division);
    REQUIRE(eee != result.points.end());
    REQUIRE(fff != result.points.end());
    CHECK(eee->count == 2);
    CHECK(fff->count == 2);
}

// Control list item 8: number of SSAs per division in a state, for one or more areas.
TEST_CASE("analytics sqlite port counts SSAs per division in the chosen current states") {
    AnalyticsFixture fixture;
    fixture.executeSql(
        "INSERT INTO ssa_table VALUES"
        "('030','ADM','EEE-OPS','IEE1',202602,NULL,NULL,'Req A','Plan A','Exec A',NULL,"
        "'Nao Se Aplica'),"
        "('031',' adm ','EEE-OPS','IEE3',202603,NULL,NULL,'Req B','Plan B','Exec B',NULL,"
        "'Nao Se Aplica'),"
        "('032','AAD','EEE-OPS','MEL2',202603,NULL,NULL,'Req C','Plan C','Exec C',NULL,"
        "'Nao Se Aplica'),"
        "('033','SEE','EEE-OPS','MEL2',202603,NULL,NULL,'Req D','Plan D','Exec D',NULL,"
        "'Nao Se Aplica'),"
        "('034','ADM','EEE-OPS','MEL1',202604,NULL,NULL,'Req E','Plan E','Exec E',NULL,"
        "'Nao Se Aplica'),"
        "('035','ADM','EEE-OPS','IEE1',202540,NULL,NULL,'Req F','Plan F','Exec F',NULL,"
        "'Nao Se Aplica')");
    const ssa::infra::sqlite::SqliteSsaAnalyticsPort port(fixture.dbPath());
    const auto countOf = [](const AnalyticsSeriesResult& result, const std::string& division) {
        return std::accumulate(
            result.points.begin(), result.points.end(), std::int64_t{0},
            [&division](const std::int64_t sum, const ssa::domain::AnalyticsPoint& point) {
                return sum + (point.division == division ? point.count : std::int64_t{0});
            });
    };
    auto request = requestFor(AnalyticsMetric::Registered);

    // One state, every area: 035 was registered before the period, 005 is the fixture ADM.
    request.states = {"adm"};
    const auto everyArea = port.series(request);
    CHECK(countOf(everyArea, "SMIN") == 2);
    CHECK(countOf(everyArea, "SMME") == 1);
    CHECK(countOf(everyArea, "BBB") == 1);
    CHECK(total(everyArea) == 4);

    // Two states, two chosen areas.
    request.states = {"ADM", "AAD"};
    request.divisions = {"SMIN", "SMME"};
    const auto chosenAreas = port.series(request);
    CHECK(countOf(chosenAreas, "SMIN") == 2);
    CHECK(countOf(chosenAreas, "SMME") == 2);
    CHECK(total(chosenAreas) == 4);

    // Without the state the same areas count every registered SSA.
    request.states.clear();
    CHECK(total(port.series(request)) == 5);

    // A stock snapshot does not keep the state: the request is refused, never ignored.
    auto stock = requestFor(AnalyticsMetric::Pending);
    stock.states = {"ADM"};
    CHECK_THROWS_AS(port.series(stock), std::invalid_argument);
}

TEST_CASE("analytics sqlite port keeps named divisions where their prefixes sorted") {
    AnalyticsFixture fixture;
    fixture.executeSql(
        "INSERT INTO ssa_table VALUES"
        "('020','STE','EEE-OPS','MEL4',202601,202601,202601,'Req A','Plan A','Exec A',NULL,"
        "'Nao Se Aplica'),"
        "('021','STE','EEE-OPS','OUO5',202601,202601,202601,'Req B','Plan B','Exec B',NULL,"
        "'Nao Se Aplica'),"
        "('022','STE','EEE-OPS','IEQ1',202601,202601,202601,'Req C','Plan C','Exec C',NULL,"
        "'Nao Se Aplica'),"
        "('023','STE','EEE-OPS','IEE3',202601,202601,202601,'Req D','Plan D','Exec D',NULL,"
        "'Nao Se Aplica')");
    const ssa::infra::sqlite::SqliteSsaAnalyticsPort port(fixture.dbPath());
    auto request = requestFor(AnalyticsMetric::Executed);
    request.period = {{2026, 1}, {2026, 1}};

    const auto values = port.dimensionValues(request);

    // IEE (SMIN) first, then IEQ (SMIE), MEL (SMME), as the prefixes always sorted.
    const auto smin = std::ranges::find(values.divisions, "SMIN");
    const auto smie = std::ranges::find(values.divisions, "SMIE");
    const auto smme = std::ranges::find(values.divisions, "SMME");
    REQUIRE(smin != values.divisions.end());
    REQUIRE(smie != values.divisions.end());
    REQUIRE(smme != values.divisions.end());
    CHECK(smin == values.divisions.begin());
    CHECK(smin < smie);
    CHECK(smie < smme);
}

TEST_CASE("analytics sqlite port selects the latest stock snapshot before period end") {
    AnalyticsFixture fixture;
    fixture.captureHistory();
    const ssa::infra::sqlite::SqliteSsaAnalyticsPort port(fixture.dbPath());
    auto request = requestFor(AnalyticsMetric::Pending);
    request.period = {{2026, 1}, {2026, 7}};

    const auto result = port.series(request);

    CHECK(result.available());
    CHECK(result.sourceRevision == "r2");
    CHECK(result.observedIsoYearWeek == 202606);
    REQUIRE(result.observations.size() == 1);
    CHECK(result.observations.front().bucketKey.empty());
    CHECK(result.observations.front().observedIsoYearWeek == 202606);
    CHECK(result.observations.front().sourceRevision == "r2");
    CHECK(total(result) == 3);
}

TEST_CASE("analytics sqlite port selects one final stock observation per month") {
    AnalyticsFixture fixture;
    fixture.captureHistory();
    const ssa::infra::sqlite::SqliteSsaAnalyticsPort port(fixture.dbPath());
    auto request = requestFor(AnalyticsMetric::Pending);
    request.period = {{2026, 5}, {2026, 9}};
    request.grain = TimeGrain::IsoReferenceMonth;

    const auto result = port.series(request);

    CHECK(result.sourceRevision == "r3");
    CHECK(result.observedIsoYearWeek == 202609);
    REQUIRE(result.observations.size() == 2);
    CHECK(result.observations[0].bucketKey == "2026-01");
    CHECK(result.observations[0].observedIsoYearWeek == 202605);
    CHECK(result.observations[0].sourceRevision == "r1");
    CHECK(result.observations[1].bucketKey == "2026-02");
    CHECK(result.observations[1].observedIsoYearWeek == 202609);
    CHECK(result.observations[1].sourceRevision == "r3");
    CHECK(total(result, "2026-01") == 4);
    CHECK(total(result, "2026-02") == 2);
    CHECK(total(result) == 6);
}

TEST_CASE("analytics sqlite port classifies deadline quality explicitly") {
    AnalyticsFixture fixture;
    fixture.capture(202605, "2026-01-29", "r1");
    const ssa::infra::sqlite::SqliteSsaAnalyticsPort port(fixture.dbPath());
    auto request = requestFor(AnalyticsMetric::PendingDeadline);
    request.period = {{2026, 5}, {2026, 5}};

    const auto result = port.series(request);

    const auto countFor = [&result](const DeadlineClass value) {
        return std::accumulate(
            result.points.begin(), result.points.end(), std::int64_t{0},
            [value](const std::int64_t sum, const ssa::domain::AnalyticsPoint& point) {
                return sum + (point.deadlineClass == value ? point.count : 0);
            });
    };
    CHECK(countFor(DeadlineClass::OnTime) == 1);
    CHECK(countFor(DeadlineClass::Warning) == 1);
    CHECK(countFor(DeadlineClass::Overdue) == 1);
    CHECK(countFor(DeadlineClass::NotApplicableOrUnknown) == 1);
    CHECK(result.excludedForDataQuality == 1);
}

TEST_CASE("analytics sqlite port reads deadline state text when the SSA has no deadline date") {
    // Owner 2026-11-12: without data_limite the SAM text is a best effort, in its own class.
    AnalyticsFixture fixture;
    fixture.executeSql("UPDATE ssa_table SET data_limite=NULL, status_execucao_prazo='In Time' "
                       "WHERE numero_ssa='001';"
                       "UPDATE ssa_table SET data_limite=NULL, status_execucao_prazo='Exceed Time' "
                       "WHERE numero_ssa='002';"
                       "UPDATE ssa_table SET status_execucao_prazo='N' || char(227) || 'o Aplica' "
                       "WHERE numero_ssa='005';");
    fixture.capture(202605, "2026-01-29", "r1");
    const ssa::infra::sqlite::SqliteSsaAnalyticsPort port(fixture.dbPath());
    auto request = requestFor(AnalyticsMetric::PendingDeadline);
    request.period = {{2026, 5}, {2026, 5}};

    const auto result = port.series(request);

    const auto countFor = [&result](const DeadlineClass value) {
        return std::accumulate(
            result.points.begin(), result.points.end(), std::int64_t{0},
            [value](const std::int64_t sum, const ssa::domain::AnalyticsPoint& point) {
                return sum + (point.deadlineClass == value ? point.count : 0);
            });
    };
    CHECK(countFor(DeadlineClass::OnTimeByStatus) == 1);
    CHECK(countFor(DeadlineClass::OnTime) == 0);
    CHECK(countFor(DeadlineClass::Overdue) == 1);
    CHECK(countFor(DeadlineClass::NotApplicableOrUnknown) == 2);
    CHECK(result.excludedForDataQuality == 2);
}

TEST_CASE("analytics sqlite port excludes an invalid ISO week 53 event") {
    AnalyticsFixture fixture;
    fixture.executeSql(
        "INSERT INTO ssa_table VALUES('006','STE','EEE-OPS','AAA-MECH',NULL,NULL,202153,"
        "'Req Invalid','Plan Invalid','Exec Invalid',NULL,'Nao Se Aplica')");
    const ssa::infra::sqlite::SqliteSsaAnalyticsPort port(fixture.dbPath());
    auto request = requestFor(AnalyticsMetric::Executed);
    request.period = {{2021, 52}, {2022, 1}};
    request.grain = TimeGrain::IsoWeek;
    request.breakdown = Breakdown::DivisionPerson;
    request.people = {"Exec Invalid"};

    const auto result = port.series(request);

    CHECK(result.points.empty());
}

TEST_CASE("analytics sqlite port cascades dimension values") {
    AnalyticsFixture fixture;
    fixture.executeSql("UPDATE ssa_table SET situacao='STE' WHERE numero_ssa='001'");
    const ssa::infra::sqlite::SqliteSsaAnalyticsPort port(fixture.dbPath());
    auto request = requestFor(AnalyticsMetric::Executed);
    request.period = {{2026, 1}, {2026, 1}};
    request.breakdown = Breakdown::DivisionSectorPerson;
    request.personRole = PersonRole::Executor;

    const auto values = port.dimensionValues(request);

    CHECK(values.divisions == std::vector<std::string>{"AAA"});
    CHECK(values.sectors == std::vector<std::string>{"AAA-MECH"});
    CHECK(values.people == std::vector<std::string>{"Exec A"});
}

// P154 6 (symptom from owner 2026-12-07; same-period/metric/role scope is developer choice, open
// in P154 (d)): reads the areas of each chosen person for person breakdowns.
TEST_CASE("analytics sqlite port reads the areas of each chosen person") {
    AnalyticsFixture fixture;
    fixture.executeSql(
        "INSERT INTO ssa_table VALUES"
        "('030','STE','EEE-OPS','IEE3',202601,202601,202601,'Req Z','Plan Z','Exec Z',NULL,"
        "'Nao Se Aplica'),"
        "('031','STE','EEE-OPS','IEE1',202601,202601,202601,'Req Y','Plan Y','Exec Y',NULL,"
        "'Nao Se Aplica')");
    const ssa::infra::sqlite::SqliteSsaAnalyticsPort port(fixture.dbPath());
    auto request = requestFor(AnalyticsMetric::Executed);
    request.period = {{2026, 1}, {2026, 1}};
    request.breakdown = Breakdown::DivisionSectorPerson;
    request.personRole = PersonRole::Executor;
    request.sectors = {"IEE1", "IEE3"};
    request.people = {"Exec Y", "Exec Z"};

    std::vector<std::string> areas;
    for (const auto& area : port.personAreas(request)) {
        areas.push_back(area.division + "|" + area.sector + "|" + area.person);
    }
    std::ranges::sort(areas);
    request.breakdown = Breakdown::DivisionSector;

    CHECK(areas == std::vector<std::string>{"SMIN|IEE1|Exec Y", "SMIN|IEE3|Exec Z"});
    CHECK(port.personAreas(request).empty());
}

TEST_CASE("analytics sqlite port reports live and projected availability") {
    AnalyticsFixture fixture;
    fixture.captureHistory();
    const ssa::infra::sqlite::SqliteSsaAnalyticsPort port(fixture.dbPath());

    const auto values = port.availability();

    REQUIRE(values.size() == 9);
    const auto& executed = availabilityFor(values, AnalyticsMetric::Executed);
    CHECK(executed.available);
    // captureHistory promotes 001/005 to SES, so executed spans 202601..202603 by
    // semana_executada alone (slice 5: no programmed-week fallback).
    CHECK(executed.firstIsoYearWeek == 202601);
    CHECK(executed.lastIsoYearWeek == 202603);
    const auto& pending = availabilityFor(values, AnalyticsMetric::Pending);
    CHECK(pending.available);
    CHECK(pending.firstIsoYearWeek == 202605);
    CHECK(pending.lastIsoYearWeek == 202609);
    const auto& partial = availabilityFor(values, AnalyticsMetric::PartialAttention);
    CHECK_FALSE(partial.available);
    CHECK_FALSE(partial.reason.empty());
}

TEST_CASE("analytics sqlite port keeps events available without projection schema") {
    const AnalyticsFixture fixture;
    const ssa::infra::sqlite::SqliteSsaAnalyticsPort port(fixture.dbPath());

    const auto values = port.availability();
    CHECK(availabilityFor(values, AnalyticsMetric::Registered).available);
    CHECK_FALSE(availabilityFor(values, AnalyticsMetric::Pending).available);

    const auto result = port.series(requestFor(AnalyticsMetric::Pending));
    CHECK_FALSE(result.available());
    CHECK(result.points.empty());
    CHECK_FALSE(result.unavailableReason.empty());
}

TEST_CASE("P104 analytics reads never create a missing sidecar file") {
    const AnalyticsFixture fixture;
    const auto sidecar =
        ssa::infra::sqlite::SqliteActivityAnalyticsProjection::sidecarPath(fixture.dbPath());
    const ssa::infra::sqlite::SqliteSsaAnalyticsPort port(fixture.dbPath());

    CHECK(availabilityFor(port.availability(), AnalyticsMetric::Registered).available);
    CHECK_FALSE(port.series(requestFor(AnalyticsMetric::Pending)).available());
    CHECK(total(port.series(requestFor(AnalyticsMetric::Registered))) > 0);

    CHECK_FALSE(std::filesystem::exists(sidecar));
}

TEST_CASE("analytics sqlite settings do not invent a warning window") {
    const AnalyticsFixture fixture;
    ssa::infra::sqlite::SqliteSsaAnalyticsPort port(fixture.dbPath());
    const ssa::ports::IActivityAnalyticsSettingsPort& settings = port;

    CHECK_FALSE(settings.warningWindowDays().has_value());

    fixture.capture(202605, "2026-01-29", "r1");
    CHECK_FALSE(settings.warningWindowDays().has_value());
}

TEST_CASE("analytics sqlite settings persist valid boundary values across reopen") {
    const AnalyticsFixture fixture;
    fixture.capture(202605, "2026-01-29", "r1");
    {
        ssa::infra::sqlite::SqliteSsaAnalyticsPort port(fixture.dbPath());
        ssa::ports::IActivityAnalyticsSettingsPort& settings = port;
        settings.setWarningWindowDays(0);
        CHECK(settings.warningWindowDays() == std::optional<int>{0});
        settings.setWarningWindowDays(365);
    }

    const ssa::infra::sqlite::SqliteSsaAnalyticsPort reopened(fixture.dbPath());
    CHECK(reopened.warningWindowDays() == std::optional<int>{365});
}

TEST_CASE("analytics sqlite settings reject invalid values without mutation") {
    const AnalyticsFixture fixture;
    fixture.capture(202605, "2026-01-29", "r1");
    ssa::infra::sqlite::SqliteSsaAnalyticsPort port(fixture.dbPath());
    port.setWarningWindowDays(21);

    CHECK_THROWS_AS(port.setWarningWindowDays(-1), std::invalid_argument);
    CHECK_THROWS_AS(port.setWarningWindowDays(366), std::invalid_argument);

    const ssa::infra::sqlite::SqliteSsaAnalyticsPort reopened(fixture.dbPath());
    CHECK(reopened.warningWindowDays() == std::optional<int>{21});
}

TEST_CASE("analytics sqlite settings require the database write lock") {
    const AnalyticsFixture fixture;
    fixture.capture(202605, "2026-01-29", "r1");
    ssa::infra::sqlite::SqliteSsaAnalyticsPort port(fixture.dbPath());
    const ssa::infra::sqlite::SqliteDatabaseWriteLock heldLock(fixture.dbPath());
    REQUIRE(heldLock.acquired());

    CHECK_THROWS_AS(port.setWarningWindowDays(14), ssa::ports::OperationError);
    CHECK_FALSE(port.warningWindowDays().has_value());
}
