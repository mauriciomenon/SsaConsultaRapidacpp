#include "domain/SsaTimeline.h"

#include <catch2/catch_test_macros.hpp>

#include <map>
#include <string>
#include <vector>

namespace {

    using ssa::domain::SsaEventObservation;
    using ssa::domain::SsaSituationObservation;
    using ssa::domain::SsaTimelineEntry;

    // SSA 202505410, Parcial #14, as stored on 2026-11-09: 11 snapshots of the open partial
    // (ate = desde + 3 years, only the running times change) and 1 of the closed one.
    SsaEventObservation partial14(const std::string& seenAt, const std::string& until,
                                  const std::string& runningTime) {
        return {"parciais",
                14,
                "Parcial #14",
                {{"desde", "09/07/2026 11:07:52"},
                 {"ate", until},
                 {"parciais", "Parcial #14"},
                 {"tempo_total", runningTime},
                 {"tempo_disponivel", runningTime}},
                seenAt};
    }

} // namespace

TEST_CASE("P102 timeline folds report-day repeats and keeps each state change of an event") {
    std::vector<SsaEventObservation> rows;
    const std::vector<std::string> openSnapshots{
        "2026-07-10T14:09:00", "2026-07-10T16:46:00", "2026-07-13T11:26:00", "2026-07-14T10:42:00",
        "2026-07-15T08:33:00", "2026-07-16T09:43:00", "2026-07-17T09:09:00", "2026-07-24T08:06:00",
        "2026-08-03T09:30:00", "2026-08-04T10:16:00", "2026-08-06T09:19:00"};
    for (std::size_t index = 0; index < openSnapshots.size(); ++index) {
        rows.push_back(
            partial14(openSnapshots[index], "09/07/2029 11:07:52", std::to_string(index) + "d"));
    }
    // Stored order is not time order.
    rows.insert(rows.begin(), partial14("2026-11-04T09:18:00", "28/08/2026 09:16:37", "50d"));

    const auto timeline = ssa::domain::buildSsaTimeline({}, rows);

    REQUIRE(timeline.size() == 2);
    const auto& open = timeline[0];
    const auto& closed = timeline[1];
    CHECK(open.kind == SsaTimelineEntry::Kind::Event);
    CHECK(open.fields.at("ate") == "09/07/2029 11:07:52");
    CHECK(open.firstSeen == "2026-07-10T14:09:00");
    CHECK(open.lastSeen == "2026-08-06T09:19:00");
    CHECK(open.version == 1);
    CHECK(open.versionCount == 2);
    CHECK(closed.fields.at("ate") == "28/08/2026 09:16:37");
    CHECK(closed.firstSeen == "2026-11-04T09:18:00");
    CHECK(closed.version == 2);
    CHECK(open.when == "2026-07-09T11:07:52");
}

TEST_CASE("P102 timeline treats a label in another language without a state change as a repeat") {
    const std::map<std::string, std::string> state{
        {"data_reprogramacao", "2022-03-10 13:40:58"},
        {"data_inicio_programada", "2022-03-21 00:00:00"}};
    auto portuguese = state;
    portuguese["num_reprogramacoes"] = "Reprogramacao #1";
    auto english = state;
    english["num_reprogramacoes"] = "Reschedule #1";

    const auto timeline = ssa::domain::buildSsaTimeline(
        {}, {{"num_reprogramacoes", 1, "Reprogramacao #1", portuguese, "2022-07-14 10:10:00"},
             {"num_reprogramacoes", 1, "Reschedule #1", english, "2022-08-18 11:44:00"}});

    REQUIRE(timeline.size() == 1);
    CHECK(timeline[0].versionCount == 1);
    CHECK(timeline[0].firstSeen == "2022-07-14T10:10:00");
    CHECK(timeline[0].lastSeen == "2022-08-18T11:44:00");
    CHECK(timeline[0].when == "2022-03-10T13:40:58");
}

TEST_CASE("P102 timeline turns snapshots into situation bands and keeps a return to a state") {
    const auto timeline = ssa::domain::buildSsaTimeline({{"2026-07-29 09:00:00", "SEE"},
                                                         {"2026-07-28 09:28:00", "SPG"},
                                                         {"2026-07-27 09:00:00", "SPG"},
                                                         {"2026-08-03 09:00:00", "SPG"}},
                                                        {});

    REQUIRE(timeline.size() == 3);
    CHECK(timeline[0].situacao == "SPG");
    CHECK(timeline[0].firstSeen == "2026-07-27T09:00:00");
    CHECK(timeline[0].lastSeen == "2026-07-28T09:28:00");
    CHECK(timeline[1].situacao == "SEE");
    CHECK(timeline[2].situacao == "SPG");
    CHECK(timeline[2].when == "2026-08-03T09:00:00");
}

TEST_CASE("situation transitions pair consecutive bands with the time between first sightings") {
    const auto timeline =
        ssa::domain::buildSsaTimeline({{"2026-07-29 09:00:00", "SEE"},
                                       {"2026-07-28 09:28:00", "SPG"},
                                       {"2026-07-27 09:00:00", "SPG"},
                                       {"2026-08-03 10:30:15", "SPG"}},
                                      {{"parciais", 1, "Parcial #1", {}, "2026-07-30T08:00:00"}});

    const auto transitions = ssa::domain::situationTransitions(timeline);

    // Events are not situations; a return to SPG is a transition of its own.
    REQUIRE(transitions.size() == 2);
    CHECK(transitions[0].fromSituacao == "SPG");
    CHECK(transitions[0].fromSeen == "2026-07-27T09:00:00");
    CHECK(transitions[0].toSituacao == "SEE");
    CHECK(transitions[0].toSeen == "2026-07-29T09:00:00");
    CHECK(transitions[0].seconds == 2 * 86400);
    CHECK(transitions[1].fromSituacao == "SEE");
    CHECK(transitions[1].toSituacao == "SPG");
    CHECK(transitions[1].seconds == 5 * 86400 + 3600 + 30 * 60 + 15);

    CHECK(ssa::domain::situationTransitions(
              ssa::domain::buildSsaTimeline({{"2026-07-27 09:00:00", "SPG"}}, {}))
              .empty());
}

TEST_CASE("timeline keeps one band when SAM changes only the letter case of a status") {
    // Scan 2026-11-11: "ste" then "STE" showed a false change of state.
    const auto timeline = ssa::domain::buildSsaTimeline(
        {{"2026-07-27 09:00:00", "ste"}, {"2026-07-28 09:00:00", "STE"}}, {});

    REQUIRE(timeline.size() == 1);
    CHECK(timeline[0].situacao == "ste");
    CHECK(timeline[0].lastSeen == "2026-07-28T09:00:00");
}

TEST_CASE("P102 timeline orders several partial executions and situations by time") {
    const auto timeline = ssa::domain::buildSsaTimeline(
        {{"2026-01-05 08:00:00", "SEE"}},
        {{"parciais", 2, "Parcial #2", {{"desde", "10/02/2026 08:00:00"}}, "2026-02-11T08:00:00"},
         {"parciais", 1, "Parcial #1", {{"desde", "03/01/2026 08:00:00"}}, "2026-02-11T08:00:00"},
         {"parciais", 3, "Parcial #3", {{"desde", "20/03/2026 08:00:00"}}, "2026-03-21T08:00:00"}});

    REQUIRE(timeline.size() == 4);
    CHECK(timeline[0].label == "Parcial #1");
    CHECK(timeline[1].situacao == "SEE");
    CHECK(timeline[2].label == "Parcial #2");
    CHECK(timeline[3].label == "Parcial #3");
}

TEST_CASE("P102 timeline sort key reads the report and database date formats") {
    CHECK(ssa::domain::timelineSortKey("09/07/2026 11:07:52") == "2026-07-09T11:07:52");
    CHECK(ssa::domain::timelineSortKey("2022-03-10 13:40:58") == "2022-03-10T13:40:58");
    CHECK(ssa::domain::timelineSortKey("2026-11-04T09:18:00") == "2026-11-04T09:18:00");
    CHECK(ssa::domain::timelineSortKey("2026-11-04").empty());
    CHECK(ssa::domain::timelineSortKey("sem data").empty());
}
