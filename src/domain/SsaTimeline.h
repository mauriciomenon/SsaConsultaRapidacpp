// Timeline of one SSA: situation observations become bands, event rows become versions, and
// consecutive bands give the situation transitions. Domain rule, pure computation.
#pragma once

#include <map>
#include <string>
#include <vector>

namespace ssa::domain {

    // One daily snapshot that saw the SSA in a state (ssa_situacao_observations).
    struct SsaSituationObservation {
        std::string observedAt; // ISO "yyyy-MM-ddTHH:mm:ss" or "yyyy-MM-dd HH:mm:ss"
        std::string situacao;
        // P1: "Tempo Total / Desde" of the same report row (entered_at); empty when none.
        std::string enteredAt;
        // P122: an end of a closed wait record that no snapshot saw, not a snapshot.
        bool fromRecord = false;
    };

    // One stored row of ssa_event_records, payload already flattened to text.
    struct SsaEventObservation {
        std::string recordType;
        long long recordOrder = 0;
        std::string label;
        std::map<std::string, std::string> fields;
        std::string observedAt; // data_planilha of the snapshot that carried it
    };

    struct SsaTimelineEntry {
        enum class Kind { Situation, Event };
        Kind kind = Kind::Situation;
        std::string when; // ISO sort key: band start, or the event's own start
        // P1: the band start came from the report's "Desde" instead of its first snapshot.
        bool whenFromReport = false;
        // P122, owner 2026-11-29: the band exists only in a closed wait record (deviation,
        // partial or wait) with no snapshot inside; it runs from "desde" to "ate_2".
        bool fromRecord = false;
        // Owner 2026-11-25: a band seen first in a snapshot began after this instant, the last
        // snapshot of the previous state; empty for the first band of the SSA.
        std::string notBefore;
        // Band start to the next band's start, or to its own last snapshot for the latest band;
        // -1 for events and unreadable times.
        long long stayedSeconds = -1;
        std::string situacao;
        std::string recordType;
        long long recordOrder = 0;
        std::string label;
        std::map<std::string, std::string> fields;
        std::string firstSeen;
        std::string lastSeen;
        int version = 1;      // 1-based state of the same event
        int versionCount = 1; // states the same event went through
    };

    // P102, owner rule (2026-11-09): an event has a new version only when its state changes;
    // rows that differ only in the running times of the report day or in the label language
    // are the same version seen again. Situations become bands of consecutive snapshots; a
    // return to an earlier state is a new band. Nothing is dropped: every stored row lands in
    // exactly one entry's seen range. Entries come out in time order.
    [[nodiscard]] std::vector<SsaTimelineEntry>
    buildSsaTimeline(std::vector<SsaSituationObservation> situations,
                     std::vector<SsaEventObservation> events);

    // "dd/MM/yyyy HH:mm:ss" or "yyyy-MM-dd HH:mm:ss" to "yyyy-MM-ddTHH:mm:ss"; empty if neither.
    [[nodiscard]] std::string timelineSortKey(const std::string& text);

    // One change of situation: from a band to the next one, each at its start (the band's when:
    // the report's "Desde" when P1 accepted it, else the first snapshot that showed it). seconds
    // is the time between those starts (-1 when a time is unreadable). The notBefore of each side
    // is the one of its band.
    struct SsaSituationTransition {
        std::string fromSituacao;
        std::string fromSeen;
        std::string fromNotBefore;
        std::string toSituacao;
        std::string toSeen;
        std::string toNotBefore;
        long long seconds = -1;
        bool fromReport = false;
        bool toReport = false;
        bool fromRecord = false;
        bool toRecord = false;
    };

    // Consecutive situation bands of a timeline (events ignored), oldest first.
    [[nodiscard]] std::vector<SsaSituationTransition>
    situationTransitions(const std::vector<SsaTimelineEntry>& timeline);

} // namespace ssa::domain
