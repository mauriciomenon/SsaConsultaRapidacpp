// Catch2 tests of the SSA timeline: bands, event versions and transitions.
#include "domain/SsaTimeline.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <map>
#include <string>
#include <utility>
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

    // A closed deviation record of a wait, as the report stores it ("ate_2" is the real end).
    SsaEventObservation closedWait(const long long order, const std::string& situacao,
                                   const std::string& since, const std::string& end) {
        const auto label = "Desvio #" + std::to_string(order);
        return {"numero_desvios",
                order,
                label,
                {{"desde", since},
                 {"ate_2", end},
                 {"numero_desvios", label},
                 {"situacao_de_desvio", "(" + situacao + ")"}},
                "2026-11-25T09:07:00"};
    }

    std::vector<SsaTimelineEntry> situationsOf(std::vector<SsaTimelineEntry> timeline) {
        std::erase_if(timeline, [](const SsaTimelineEntry& entry) {
            return entry.kind != SsaTimelineEntry::Kind::Situation;
        });
        return timeline;
    }

    // Band codes in order; "*" marks a band known only from its record (P122).
    std::string codesOf(const std::vector<SsaTimelineEntry>& bands) {
        std::string codes;
        for (const auto& band : bands) {
            codes += band.situacao + (band.fromRecord ? "*|" : "|");
        }
        return codes;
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

// P1 (owner, 2026-11-24): the report's "Tempo Total / Desde" starts a band when it falls after
// the last snapshot of the previous state and not after the band's first snapshot.
TEST_CASE("P1 a band starts at the report entry time when it falls between the two snapshots") {
    // SSA 202610534 of the audit: SEE first seen on 03/08, the report says it entered 29/07.
    const auto timeline =
        ssa::domain::buildSsaTimeline({{"2026-07-27 09:00:00", "SPG", ""},
                                       {"2026-07-28 09:00:00", "SPG", ""},
                                       {"2026-08-03 09:30:00", "SEE", "2026-07-29 08:03:45"},
                                       {"2026-08-04 09:30:00", "SEE", "2026-07-29 08:03:45"}},
                                      {});

    REQUIRE(timeline.size() == 2);
    CHECK(timeline[0].when == "2026-07-27T09:00:00");
    CHECK_FALSE(timeline[0].whenFromReport);
    CHECK(timeline[1].when == "2026-07-29T08:03:45");
    CHECK(timeline[1].whenFromReport);
    CHECK(timeline[1].firstSeen == "2026-08-03T09:30:00"); // the snapshot fact stays
    const auto transitions = ssa::domain::situationTransitions(timeline);
    REQUIRE(transitions.size() == 1);
    CHECK(transitions[0].fromSeen == "2026-07-27T09:00:00");
    CHECK_FALSE(transitions[0].fromReport);
    CHECK(transitions[0].toSeen == "2026-07-29T08:03:45");
    CHECK(transitions[0].toReport);
    CHECK(transitions[0].seconds == 2 * 86400 - (56 * 60 + 15));
}

TEST_CASE("P1 the report entry time is ignored when it is not plausible") {
    const auto start = [](const std::string& situacao, const std::string& enteredAt) {
        const auto timeline =
            ssa::domain::buildSsaTimeline({{"2026-07-27 09:00:00", "SPG", ""},
                                           {"2026-07-28 09:00:00", "SPG", ""},
                                           {"2026-08-03 09:30:00", situacao, enteredAt}},
                                          {});
        REQUIRE(timeline.size() == 2);
        return std::pair{timeline[1].when, timeline[1].whenFromReport};
    };
    const std::pair sheet{std::string{"2026-08-03T09:30:00"}, false};
    CHECK(start("SEE", "2026-07-28 09:00:00") == sheet); // not after the previous snapshot
    CHECK(start("SEE", "2026-08-03 09:30:01") == sheet); // after the first snapshot
    CHECK(start("SEE", "") == sheet);
    CHECK(start("SEE", "sem data") == sheet);
    CHECK(start("SEE", "2026-13-40 09:00:00") == sheet); // not a date
    // Owner D2a: STE and SCA keep the snapshot. Owner 2026-11-25: AAT, a wait, now takes the
    // report time (was the snapshot until the survey of the waits).
    CHECK(start("STE", "2026-07-30 10:00:00") == sheet);
    CHECK(start("AAT", "2026-07-30 10:00:00") ==
          std::pair{std::string{"2026-07-30T10:00:00"}, true});
    // Survey 2026-11-24: in APG the "Desde" is the emission, in SAD the approval phase clock.
    CHECK(start("APG", "2026-07-30 10:00:00") == sheet);
    CHECK(start("SAD", "2026-07-30 10:00:00") == sheet);
    CHECK(start("APL", "2026-07-30 10:00:00") ==
          std::pair{std::string{"2026-07-30T10:00:00"}, true});
    CHECK(start("SAS", "2026-07-30 10:00:00") ==
          std::pair{std::string{"2026-07-30T10:00:00"}, true});
    // The upper bound is inclusive; the state code ignores letter case.
    CHECK(start("see", "2026-08-03 09:30:00") ==
          std::pair{std::string{"2026-08-03T09:30:00"}, true});

    // Owner D4a: the first band of an SSA keeps its snapshot.
    const auto first =
        ssa::domain::buildSsaTimeline({{"2026-08-03 09:30:00", "SEE", "2026-07-29 08:03:45"}}, {});
    REQUIRE(first.size() == 1);
    CHECK(first[0].when == "2026-08-03T09:30:00");
    CHECK_FALSE(first[0].whenFromReport);
}

TEST_CASE("P1 a return to an earlier state takes the entry time of its own first report") {
    const auto timeline =
        ssa::domain::buildSsaTimeline({{"2026-07-01 09:00:00", "SPG", ""},
                                       {"2026-07-10 09:00:00", "SEE", "2026-07-05 10:00:00"},
                                       {"2026-07-20 09:00:00", "SPG", "2026-07-18 07:00:00"},
                                       {"2026-07-21 09:00:00", "SPG", "2026-07-18 07:00:00"}},
                                      {});

    REQUIRE(timeline.size() == 3);
    CHECK(timeline[1].when == "2026-07-05T10:00:00");
    CHECK(timeline[2].when == "2026-07-18T07:00:00");
    CHECK(timeline[2].lastSeen == "2026-07-21T09:00:00");
}

// Owner 2026-11-25: the first snapshot of a state is often a general report without "Desde".
TEST_CASE("P1 a band takes the report entry time from a later snapshot of the same state") {
    // SSA 202615340: SPG first seen on 02/11 11:50 without "Desde", the 04/11 report has it.
    const auto timeline =
        ssa::domain::buildSsaTimeline({{"2026-11-02 11:06:00", "APG", ""},
                                       {"2026-11-02 11:50:00", "SPG", ""},
                                       {"2026-11-03 11:12:00", "SPG", ""},
                                       {"2026-11-04 09:17:00", "SPG", "2026-11-02 11:49:43"},
                                       {"2026-11-18 08:54:00", "SPG", "2026-11-10 10:00:00"}},
                                      {});

    REQUIRE(timeline.size() == 2);
    CHECK(timeline[1].when == "2026-11-02T11:49:43");
    CHECK(timeline[1].whenFromReport);
    CHECK(timeline[1].firstSeen == "2026-11-02T11:50:00");
    CHECK(timeline[1].lastSeen == "2026-11-18T08:54:00");

    // A later "Desde" outside the span between the two states changes nothing.
    const auto outside =
        ssa::domain::buildSsaTimeline({{"2026-11-02 11:06:00", "APG", ""},
                                       {"2026-11-02 11:50:00", "SPG", ""},
                                       {"2026-11-04 09:17:00", "SPG", "2026-11-01 10:00:00"}},
                                      {});
    REQUIRE(outside.size() == 2);
    CHECK(outside[1].when == "2026-11-02T11:50:00");
    CHECK_FALSE(outside[1].whenFromReport);
}

// Owner 2026-11-25: a wait without the report time takes the start of the open record of the
// same wait already stored as an event (SSA 202616541 of the survey of 2026-11-24).
TEST_CASE("P1 a wait band starts at its open deviation record when the report gives no time") {
    // As the report stores them: "ate" is the deadline (start + 3 years) and "ate_2" the real end,
    // absent (null) while the record is open.
    const auto desvio = [](const std::string& situacao, const std::string& since,
                           const std::string& realEnd) {
        std::map<std::string, std::string> fields{{"desde", since},
                                                  {"ate", "20/11/2029 14:46:24"},
                                                  {"numero_desvios", "Desvio #1"},
                                                  {"situacao_de_desvio", situacao}};
        if (!realEnd.empty()) {
            fields.emplace("ate_2", realEnd);
        }
        return SsaEventObservation{"numero_desvios", 1, "Desvio #1", fields, "2026-11-23T08:42:00"};
    };
    const auto start = [](const std::vector<SsaEventObservation>& events) {
        const auto timeline = ssa::domain::buildSsaTimeline({{"2026-11-20 11:43:00", "APL", ""},
                                                             {"2026-11-23 08:41:00", "AAT", ""},
                                                             {"2026-11-24 08:31:00", "AAT", ""}},
                                                            events);
        // Events share the timeline: pick the AAT band itself.
        const auto band = std::ranges::find_if(timeline, [](const SsaTimelineEntry& entry) {
            return entry.kind == SsaTimelineEntry::Kind::Situation && entry.situacao == "AAT";
        });
        REQUIRE(band != timeline.end());
        return std::pair{band->when, band->whenFromReport};
    };
    const std::pair sheet{std::string{"2026-11-23T08:41:00"}, false};

    // Two open records of the wait: the earliest plausible start wins.
    CHECK(start({desvio("(AAT)", "20/11/2026 14:46:24", ""),
                 desvio("(AAT)", "21/11/2026 09:00:00", "")}) ==
          std::pair{std::string{"2026-11-20T14:46:24"}, true});
    // Ended (ate_2) before the band's first snapshot while its deadline is years ahead: a past
    // wait, not this entry.
    CHECK(start({desvio("(AAT)", "20/11/2026 14:46:24", "22/11/2026 10:00:00")}) == sheet);
    // Ended after the first snapshot: it was open then.
    CHECK(start({desvio("(AAT)", "20/11/2026 14:46:24", "24/11/2026 10:00:00")}) ==
          std::pair{std::string{"2026-11-20T14:46:24"}, true});
    // Another wait, or a start outside the span between the two states.
    CHECK(start({desvio("(AMP)", "20/11/2026 14:46:24", "")}) == sheet);
    CHECK(start({desvio("(AAT)", "19/11/2026 08:00:00", "")}) == sheet);
    // A state that is not a wait never takes a record.
    const auto programmed = ssa::domain::buildSsaTimeline(
        {{"2026-11-20 11:43:00", "APL", ""}, {"2026-11-23 08:41:00", "SPG", ""}},
        {desvio("(SPG)", "20/11/2026 14:46:24", "")});
    const auto spg = std::ranges::find_if(programmed, [](const SsaTimelineEntry& entry) {
        return entry.kind == SsaTimelineEntry::Kind::Situation && entry.situacao == "SPG";
    });
    REQUIRE(spg != programmed.end());
    CHECK(spg->when == "2026-11-23T08:41:00");
    CHECK_FALSE(spg->whenFromReport);
}

TEST_CASE("timeline bands keep the previous state's last snapshot and how long they lasted") {
    const auto timeline =
        ssa::domain::buildSsaTimeline({{"2026-07-27 09:00:00", "SPG", ""},
                                       {"2026-07-28 09:00:00", "SPG", ""},
                                       {"2026-07-29 09:40:00", "SEE", ""},
                                       {"2026-07-30 10:00:00", "SEE", ""}},
                                      {{"parciais", 1, "Parcial #1", {}, "2026-07-29T12:00:00"}});

    REQUIRE(timeline.size() == 3);
    CHECK(timeline[0].notBefore.empty()); // the first band has no earlier state
    CHECK(timeline[0].stayedSeconds == 2 * 86400 + 40 * 60);
    CHECK(timeline[1].notBefore == "2026-07-28T09:00:00");
    CHECK(timeline[1].stayedSeconds == 86400 + 20 * 60); // the latest band up to its last snapshot
    CHECK(timeline[2].kind == SsaTimelineEntry::Kind::Event);
    CHECK(timeline[2].stayedSeconds == -1);
    const auto transitions = ssa::domain::situationTransitions(timeline);
    REQUIRE(transitions.size() == 1);
    CHECK(transitions[0].fromNotBefore.empty());
    CHECK(transitions[0].toNotBefore == "2026-07-28T09:00:00");
    CHECK(transitions[0].seconds == timeline[0].stayedSeconds);
}

TEST_CASE("P1 two states seen at the same instant keep one order whatever the input order") {
    const std::vector<SsaSituationObservation> rows{{"2026-07-27 09:00:00", "SPG", ""},
                                                    {"2026-07-28 09:00:00", "SEE", ""},
                                                    {"2026-07-28 09:00:00", "APG", ""}};
    const auto order = [](const std::vector<SsaSituationObservation>& input) {
        std::string codes;
        for (const auto& entry : ssa::domain::buildSsaTimeline(input, {})) {
            codes += entry.situacao + "|";
        }
        return codes;
    };
    auto reversed = rows;
    std::ranges::reverse(reversed);

    CHECK(order(rows) == "SPG|APG|SEE|");
    CHECK(order(reversed) == "SPG|APG|SEE|");
}

TEST_CASE("P102 timeline sort key reads the report and database date formats") {
    CHECK(ssa::domain::timelineSortKey("09/07/2026 11:07:52") == "2026-07-09T11:07:52");
    CHECK(ssa::domain::timelineSortKey("2022-03-10 13:40:58") == "2022-03-10T13:40:58");
    CHECK(ssa::domain::timelineSortKey("2026-11-04T09:18:00") == "2026-11-04T09:18:00");
    CHECK(ssa::domain::timelineSortKey("2026-11-04").empty());
    CHECK(ssa::domain::timelineSortKey("sem data").empty());
}

// P123, owner 2026-11-29: two states of one snapshot instant follow the report "Desde" where it
// is the entry time (SEE then the wait AAT, alphabetical would put AAT first).
TEST_CASE("P123 two states seen at the same instant follow their report entry times") {
    const std::vector<SsaSituationObservation> rows{
        {"2026-10-19 09:00:00", "SPG", ""},
        {"2026-10-20 11:24:00", "SEE", "20/10/2026 10:00:00"},
        {"2026-10-20 11:24:00", "AAT", "20/10/2026 11:00:00"}};
    const auto order = [](const std::vector<SsaSituationObservation>& input) {
        std::string codes;
        for (const auto& entry : ssa::domain::buildSsaTimeline(input, {})) {
            codes += entry.situacao + "|";
        }
        return codes;
    };
    auto reversed = rows;
    std::ranges::reverse(reversed);

    CHECK(order(rows) == "SPG|SEE|AAT|");
    CHECK(order(reversed) == "SPG|SEE|AAT|");
}

// P122, owner 2026-11-29: a closed wait record whose whole period no snapshot saw becomes a band
// of its own, "pelo registro" (SSA 202615865 of the audit of 2026-11-25: AMP between SPG and SEE).
TEST_CASE("P122 a closed wait record no snapshot saw becomes a band from its start to its end") {
    const auto desvio = [](const std::string& situacao, const std::string& realEnd) {
        std::map<std::string, std::string> fields{{"desde", "09/11/2026 07:50:39"},
                                                  {"ate", "09/11/2029 07:50:39"},
                                                  {"numero_desvios", "Desvio #1"},
                                                  {"situacao_de_desvio", situacao}};
        if (!realEnd.empty()) {
            fields.emplace("ate_2", realEnd);
        }
        return SsaEventObservation{"numero_desvios", 1, "Desvio #1", fields, "2026-11-25T09:07:00"};
    };
    const auto bands = [](const std::vector<SsaSituationObservation>& rows,
                          const std::vector<SsaEventObservation>& events) {
        std::string codes;
        for (const auto& entry : ssa::domain::buildSsaTimeline(rows, events)) {
            if (entry.kind == SsaTimelineEntry::Kind::Situation) {
                codes += entry.situacao + (entry.fromRecord ? "*|" : "|");
            }
        }
        return codes;
    };
    const std::vector<SsaSituationObservation> sheets{{"2026-11-08 09:00:00", "SPG", ""},
                                                      {"2026-11-11 10:00:00", "SEE", ""}};
    const auto amp = desvio("(AMP)", "10/11/2026 09:39:02");

    const auto timeline = ssa::domain::buildSsaTimeline(sheets, {amp});

    const auto wait = std::ranges::find_if(
        timeline, [](const SsaTimelineEntry& entry) { return entry.fromRecord; });
    REQUIRE(wait != timeline.end());
    CHECK(wait->situacao == "AMP");
    CHECK(wait->when == "2026-11-09T07:50:39");
    CHECK(wait->whenFromReport);
    CHECK(wait->lastSeen == "2026-11-10T09:39:02");
    CHECK(wait->stayedSeconds == 86400 + 3600 + 48 * 60 + 23); // up to its own end
    const auto transitions = ssa::domain::situationTransitions(timeline);
    REQUIRE(transitions.size() == 2);
    CHECK(transitions[0].toRecord);
    CHECK(transitions[1].fromRecord);
    CHECK(transitions[1].toNotBefore == "2026-11-10T09:39:02");

    // The same record in every snapshot stays one band; it splits a state it falls inside of.
    CHECK(bands(sheets, {amp, amp, amp}) == "SPG|AMP*|SEE|");
    CHECK(bands({{"2026-11-08 09:00:00", "SPG", ""}, {"2026-11-12 09:00:00", "SPG", ""}}, {amp}) ==
          "SPG|AMP*|SPG|");
    // No band: the snapshot right before or after shows the same wait (a past wait of that band).
    CHECK(bands({{"2026-11-08 09:00:00", "SPG", ""}, {"2026-11-11 10:00:00", "AMP", ""}}, {amp}) ==
          "SPG|AMP|");
    CHECK(bands({{"2026-11-08 09:00:00", "AMP", ""}, {"2026-11-11 10:00:00", "SEE", ""}}, {amp}) ==
          "AMP|SEE|");
    // No band: a snapshot inside the period, a record still open, a state that is not a wait.
    CHECK(bands({{"2026-11-08 09:00:00", "SPG", ""},
                 {"2026-11-10 08:00:00", "SPG", ""},
                 {"2026-11-11 10:00:00", "SEE", ""}},
                {amp}) == "SPG|SEE|");
    CHECK(bands(sheets, {desvio("(AMP)", "")}) == "SPG|SEE|");
    CHECK(bands(sheets, {desvio("(SPG)", "10/11/2026 09:39:02")}) == "SPG|SEE|");
}

// agy audit 2A (0.9.105, AI reviewer, verified by Claude); fixed under the owner's go-ahead of
// 2026-11-30: the second state of one snapshot instant began after the first one's start, not
// after that shared snapshot, so its own report "Desde" still counts.
TEST_CASE("P123 the second state of one instant keeps its report entry time") {
    const auto bands = situationsOf(
        ssa::domain::buildSsaTimeline({{"2026-10-19 09:00:00", "SPG", ""},
                                       {"2026-10-20 11:24:00", "SEE", "20/10/2026 10:00:00"},
                                       {"2026-10-20 11:24:00", "AAT", "20/10/2026 11:00:00"}},
                                      {}));

    REQUIRE(codesOf(bands) == "SPG|SEE|AAT|");
    CHECK(bands[1].when == "2026-10-20T10:00:00");
    CHECK(bands[2].notBefore == "2026-10-20T10:00:00");
    CHECK(bands[2].when == "2026-10-20T11:00:00");
    CHECK(bands[2].whenFromReport);
    CHECK(bands[1].stayedSeconds == 3600);
}

// Owner 2026-11-30 (0.9.105, agy audit 2B, then the review): in one instant a terminal state
// comes last and an open state without report entry time comes first, as up to 0.9.104. Name and
// comment fixed 2026-11-30 (external audit): they said the open state came last, which the
// assertions below never checked; no assertion changed.
TEST_CASE("P123 in one instant a terminal state comes last and an open one without entry time "
          "first") {
    const auto codes = [](std::vector<SsaSituationObservation> rows) {
        const auto inOrder = codesOf(situationsOf(ssa::domain::buildSsaTimeline(rows, {})));
        std::ranges::reverse(rows);
        CHECK(codesOf(situationsOf(ssa::domain::buildSsaTimeline(rows, {}))) == inOrder);
        return inOrder;
    };

    const std::vector<SsaSituationObservation> closedRows{
        {"2026-10-19 09:00:00", "SPG", ""},
        {"2026-10-20 11:24:00", "SEE", "20/10/2026 10:00:00"},
        {"2026-10-20 11:24:00", "STE", ""}};

    CHECK(codes(closedRows) == "SPG|SEE|STE|");
    const auto closed = situationsOf(ssa::domain::buildSsaTimeline(closedRows, {}));
    REQUIRE(closed.size() == 3);
    CHECK(closed[1].when == "2026-10-20T10:00:00");
    CHECK(closed[1].whenFromReport);
    // Owner 2026-11-30, after the review: an open state without entry time still comes first in
    // its instant, as up to 0.9.104 (the one with a "Desde" before the snapshot is current there).
    CHECK(codes({{"2026-10-19 09:00:00", "SPG", ""},
                 {"2026-10-20 11:24:00", "APG", ""},
                 {"2026-10-20 11:24:00", "SEE", "20/10/2026 10:00:00"}}) == "SPG|APG|SEE|");
    // Without any entry time a terminal state still closes the instant (alphabetical: SCA first).
    CHECK(codes({{"2026-10-19 09:00:00", "SPG", ""},
                 {"2026-10-20 11:24:00", "SCA", ""},
                 {"2026-10-20 11:24:00", "SEE", ""}}) == "SPG|SEE|SCA|");
}

// Owner 2026-11-30 (0.9.105, agy audit 3A): overlapping wait records are each a band from its
// own start to its own end, with no zero-length piece left at either side.
TEST_CASE("P122 overlapping wait records each keep their own exact band") {
    const auto bands = situationsOf(ssa::domain::buildSsaTimeline(
        {{"2026-11-08 09:00:00", "SPG", ""}, {"2026-11-13 09:00:00", "SEE", ""}},
        {closedWait(1, "AMP", "09/11/2026 08:00:00", "12/11/2026 08:00:00"),
         closedWait(2, "AAT", "10/11/2026 08:00:00", "11/11/2026 08:00:00")}));

    REQUIRE(codesOf(bands) == "SPG|AMP*|AAT*|SEE|");
    CHECK(bands[1].when == "2026-11-09T08:00:00");
    CHECK(bands[1].lastSeen == "2026-11-12T08:00:00");
    CHECK(bands[1].stayedSeconds == 3 * 86400);
    CHECK(bands[2].when == "2026-11-10T08:00:00");
    CHECK(bands[2].lastSeen == "2026-11-11T08:00:00");
    CHECK(bands[2].stayedSeconds == 86400);
    CHECK(bands[3].notBefore == "2026-11-12T08:00:00"); // after the later end
}

// agy audit 3B (0.9.105, AI reviewer, verified by Claude); fixed under the owner's go-ahead of
// 2026-11-30: two records of the same wait are two bands, while the same record seen in several
// snapshots is still one.
TEST_CASE("P122 two wait records of the same state stay two bands") {
    const auto first = closedWait(1, "AMP", "02/11/2026 08:00:00", "05/11/2026 08:00:00");
    const auto second = closedWait(2, "AMP", "10/11/2026 08:00:00", "15/11/2026 08:00:00");

    const auto bands = situationsOf(ssa::domain::buildSsaTimeline(
        {{"2026-11-01 09:00:00", "SPG", ""}, {"2026-11-16 09:00:00", "SEE", ""}},
        {first, second, first, second}));

    REQUIRE(codesOf(bands) == "SPG|AMP*|AMP*|SEE|");
    CHECK(bands[1].when == "2026-11-02T08:00:00");
    CHECK(bands[1].stayedSeconds == 3 * 86400);
    CHECK(bands[2].when == "2026-11-10T08:00:00");
    CHECK(bands[2].stayedSeconds == 5 * 86400);
    CHECK(bands[3].notBefore == "2026-11-15T08:00:00");
}

// Owner 2026-11-30 (0.9.105, agy audit 11a): the end of a wait record is exact, so the next
// state may have entered at that very second.
TEST_CASE("P122 a report entry time equal to the end of the previous wait record counts") {
    const auto start = [](const std::string& enteredAt) {
        const auto bands = situationsOf(ssa::domain::buildSsaTimeline(
            {{"2026-11-08 09:00:00", "SPG", ""}, {"2026-11-11 10:00:00", "SEE", enteredAt}},
            {closedWait(1, "AMP", "09/11/2026 07:50:39", "10/11/2026 09:39:02")}));
        REQUIRE(codesOf(bands) == "SPG|AMP*|SEE|");
        return std::pair{bands[2].when, bands[2].whenFromReport};
    };

    CHECK(start("10/11/2026 09:39:02") == std::pair{std::string{"2026-11-10T09:39:02"}, true});
    CHECK(start("10/11/2026 09:39:01") == std::pair{std::string{"2026-11-11T10:00:00"}, false});
}

// agy audit 11b (AI reviewer, verified by Claude); fixed under the owner's go-ahead of
// 2026-11-30: a time key with a sign or an hour, minute or second out of range is not a time.
TEST_CASE("P1 a report entry time with a field out of range is not a time") {
    const auto start = [](const std::string& enteredAt) {
        const auto bands =
            situationsOf(ssa::domain::buildSsaTimeline({{"2026-07-27 09:00:00", "SPG", ""},
                                                        {"2026-07-28 09:00:00", "SPG", ""},
                                                        {"2026-08-03 09:30:00", "SEE", enteredAt}},
                                                       {}));
        REQUIRE(bands.size() == 2);
        return std::pair{bands[1].when, bands[1].whenFromReport};
    };
    const std::pair sheet{std::string{"2026-08-03T09:30:00"}, false};

    CHECK(start("2026-07-30 24:00:00") == sheet);
    CHECK(start("2026-07-30 10:60:00") == sheet);
    CHECK(start("2026-07-30 10:00:60") == sheet);
    CHECK(start("2026-07-30 -1:00:00") == sheet);
    CHECK(start("2026-07-30 10:-5:00") == sheet);
    CHECK(start("2026-07-30 23:59:59") == std::pair{std::string{"2026-07-30T23:59:59"}, true});
}

// Review 2026-11-30: a report entry time with other separators is not a time either.
TEST_CASE("P1 a report entry time with other separators is not a time") {
    const auto start = [](const std::string& enteredAt) {
        const auto bands =
            situationsOf(ssa::domain::buildSsaTimeline({{"2026-07-27 09:00:00", "SPG", ""},
                                                        {"2026-07-28 09:00:00", "SPG", ""},
                                                        {"2026-08-03 09:30:00", "SEE", enteredAt}},
                                                       {}));
        REQUIRE(bands.size() == 2);
        return bands[1].whenFromReport;
    };

    CHECK_FALSE(start("2026-07-30 12X34Y56"));
    CHECK_FALSE(start("2026-07-30 12:34Y56"));
    CHECK_FALSE(start("2026/07/30 12:34:56"));
    CHECK(start("2026-07-30 12:34:56"));
}

// agy audit 11c (AI reviewer, verified by Claude); fixed under the owner's go-ahead of
// 2026-11-30: a wait record whose start or end is not a readable time gives no band, not only
// when it is empty.
TEST_CASE("P122 a wait record whose start or end is not a time gives no band") {
    const auto codes = [](const std::string& since, const std::string& end) {
        return codesOf(situationsOf(ssa::domain::buildSsaTimeline(
            {{"2026-11-08 09:00:00", "SPG", ""}, {"2026-11-11 10:00:00", "SEE", ""}},
            {closedWait(1, "AMP", since, end)})));
    };

    CHECK(codes("09/11/2026 07:50:39", "10/11/2026 09:39:02") == "SPG|AMP*|SEE|");
    CHECK(codes("09/11/2026 07:5x:39", "10/11/2026 09:39:02") == "SPG|SEE|");
    CHECK(codes("09/11/2026 07:50:39", "10/11/2026 0x:39:02") == "SPG|SEE|");
}
