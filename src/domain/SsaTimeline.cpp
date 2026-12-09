// Implementation of the SSA timeline: band building, event versions, sort keys and transitions.
#include "domain/SsaTimeline.h"

#include "domain/AsciiText.h"
#include "domain/SsaImportPolicy.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <functional>
#include <iterator>
#include <optional>
#include <string_view>
#include <tuple>
#include <utility>

namespace ssa::domain {

    namespace {

        // Fields the report recomputes every day; a change there is not a change of state.
        constexpr std::array<std::string_view, 3> kRunningTimeFields{
            "tempo_total", "tempo_disponivel", "tempo_excedido"};

        // Where each event type keeps its own start; the snapshot date is the fallback.
        constexpr std::array<std::string_view, 3> kStartFields{"desde", "data_reprogramacao",
                                                               "data_inicio_programada"};

        std::string normalizedTime(const std::string& text) {
            auto key = timelineSortKey(text);
            return key.empty() ? text : key;
        }

        std::optional<long long> keySeconds(const std::string& key); // defined below

        // P1, owner decision D2a (2026-11-24): the states whose report "Desde" the audit showed
        // to be the entry into the state (docs/audits/2026-11-23-hora-exata-de-entrada-na-
        // situacao.md). STE and SCA stay on the snapshot (AAT joined with the waits below).
        // Survey of 2026-11-24 (owner approved): APG ("Desde" repeats the emission in every row of
        // "Pendentes de Programar") and SAD (the clock of the approval phase, started in SAS) out.
        constexpr std::array<std::string_view, 4> kEntryByReport{"SEE", "SPG", "SAS", "APL"};

        // Owner decision 2026-11-25: the waits too. Their report "Desde" (from "Execucao
        // Parcial") is the entry, and so is the start of the deviation, partial or wait record
        // of the same state still open (survey of 2026-11-24, both sources agree to the minute
        // in 95% of the bands that have both).
        constexpr std::array<std::string_view, 11> kWaits{"AAD", "AAT", "ACC", "ACS", "ADM", "AIM",
                                                          "ALE", "AMP", "APV", "ASL", "ASO"};

        bool sameCode(const std::string_view left, const std::string_view right) {
            return std::ranges::equal(left, right, {}, ascii::toUpper, ascii::toUpper);
        }

        bool isWait(const std::string& situacao) {
            return std::ranges::any_of(kWaits, [&situacao](const std::string_view code) {
                return sameCode(code, situacao);
            });
        }

        bool entersByReport(const std::string& situacao) {
            return isWait(situacao) ||
                   std::ranges::any_of(kEntryByReport, [&situacao](const std::string_view code) {
                       return sameCode(code, situacao);
                   });
        }

        // A start the reports give a band counts only when it falls after the band's notBefore
        // (at or after it when that is the exact end of a wait record, owner 2026-11-30) and not
        // after the band's first snapshot; the first band of an SSA has nothing to check against
        // and keeps its snapshot (owner decision D4a, 2026-11-24). Empty when it does not count.
        std::string plausibleStart(const SsaTimelineEntry& band, const std::string& text) {
            auto since = timelineSortKey(text);
            const auto sinceSeconds = keySeconds(since);
            const auto after = keySeconds(band.notBefore);
            const auto upTo = keySeconds(band.firstSeen);
            const bool plausible =
                sinceSeconds && after && upTo &&
                (band.notBeforeExact ? *after <= *sinceSeconds : *after < *sinceSeconds) &&
                *sinceSeconds <= *upTo;
            return plausible ? since : std::string{};
        }

        // Owner 2026-11-25: any snapshot of the band may carry the report "Desde" (the first one
        // is often a general report without the column); the first plausible one wins.
        void takeReportStart(SsaTimelineEntry& band, const SsaSituationObservation& row) {
            if (band.whenFromReport || !entersByReport(band.situacao)) {
                return;
            }
            if (auto since = plausibleStart(band, row.enteredAt); !since.empty()) {
                band.when = std::move(since);
                band.whenFromReport = true;
            }
        }

        // The state an event record says the SSA waits in ("(AAT)" in deviations, "AAT" in
        // partials); empty when the record has none.
        std::string recordState(const SsaEventObservation& event) {
            const auto found = std::ranges::find_if(event.fields, [](const auto& field) {
                return field.first.starts_with("situacao");
            });
            std::string code;
            if (found != event.fields.end()) {
                std::ranges::copy_if(
                    found->second, std::back_inserter(code),
                    [](const char letter) { return letter != '(' && letter != ')'; });
            }
            return code;
        }

        // A wait band without the report time takes the earliest plausible start of a record of
        // the same wait still open at the band's first snapshot (no "ate_2", or one after it).
        void takeRecordStarts(std::vector<SsaTimelineEntry>& bands,
                              const std::vector<SsaEventObservation>& events) {
            for (auto& band : bands) {
                if (band.whenFromReport || !isWait(band.situacao)) {
                    continue;
                }
                std::string earliest;
                for (const auto& event : events) {
                    const auto start = event.fields.find("desde");
                    // "ate" is the record deadline (start + 1 to 3 years); the real end is
                    // "ate_2", null while the record is open (data survey of 2026-11-25).
                    const auto until = event.fields.find("ate_2");
                    const auto closedAt = until == event.fields.end()
                                              ? std::string{}
                                              : timelineSortKey(until->second);
                    if (start == event.fields.end() ||
                        !sameCode(recordState(event), band.situacao) ||
                        (!closedAt.empty() && closedAt <= band.firstSeen)) {
                        continue;
                    }
                    if (auto since = plausibleStart(band, start->second);
                        !since.empty() && (earliest.empty() || since < earliest)) {
                        earliest = std::move(since);
                    }
                }
                if (!earliest.empty()) {
                    band.when = std::move(earliest);
                    band.whenFromReport = true;
                }
            }
        }

        long long secondsBetween(const std::string& from, const std::string& to) {
            const auto start = keySeconds(from);
            const auto end = keySeconds(to);
            return start && end ? *end - *start : -1;
        }

        // Band start to the next band's start, or to its own last snapshot for the latest band; a
        // band known only from its record (P122) runs to the record end.
        void measureStays(std::vector<SsaTimelineEntry>& bands) {
            for (std::size_t index = 0; index < bands.size(); ++index) {
                const bool ownEnd = index + 1 == bands.size() || bands[index].fromRecord;
                bands[index].stayedSeconds = secondsBetween(
                    bands[index].when, ownEnd ? bands[index].lastSeen : bands[index + 1].when);
            }
        }

        // The state of an event: its fields without the running times and without the label
        // field (named like the record type), whose language varies between reports.
        std::map<std::string, std::string> stateOf(const SsaEventObservation& event) {
            auto state = event.fields;
            for (const auto field : kRunningTimeFields) {
                state.erase(std::string{field});
            }
            state.erase(event.recordType);
            return state;
        }

        std::string eventStart(const std::map<std::string, std::string>& fields,
                               const std::string& firstSeen) {
            for (const auto field : kStartFields) {
                if (const auto value = fields.find(std::string{field}); value != fields.end()) {
                    if (auto key = timelineSortKey(value->second); !key.empty()) {
                        return key;
                    }
                }
            }
            return firstSeen;
        }

        // P122, owner 2026-11-29: a closed wait record (deviation, partial or wait) whose whole
        // period, "desde" to "ate_2", holds no snapshot of the SSA gives one row with both ends,
        // unless the snapshot right before or right after shows the same state (that band already
        // shows the wait; the record is a past one, as in the P1 rule). Owner 2026-11-30: each
        // period is its own band; the same period seen in several snapshots is one row. rows
        // sorted by observedAt.
        std::vector<SsaSituationObservation>
        unseenWaitRows(const std::vector<SsaSituationObservation>& rows,
                       const std::vector<SsaEventObservation>& events) {
            std::vector<SsaSituationObservation> waits;
            for (const auto& event : events) {
                const auto start = event.fields.find("desde");
                const auto until = event.fields.find("ate_2");
                auto state = recordState(event);
                if (start == event.fields.end() || until == event.fields.end() || !isWait(state)) {
                    continue;
                }
                auto since = timelineSortKey(start->second);
                auto end = timelineSortKey(until->second);
                const auto after =
                    std::ranges::lower_bound(rows, since, {}, &SsaSituationObservation::observedAt);
                const bool inside = after != rows.end() && after->observedAt <= end;
                const bool nextSame = after != rows.end() && sameCode(after->situacao, state);
                const bool previousSame =
                    after != rows.begin() && sameCode(std::prev(after)->situacao, state);
                const bool repeated = std::ranges::any_of(waits, [&](const auto& wait) {
                    return wait.observedAt == since && wait.recordEnd == end &&
                           sameCode(wait.situacao, state);
                });
                if (!keySeconds(since) || !keySeconds(end) || end < since || inside || nextSame ||
                    previousSame || repeated) {
                    continue;
                }
                waits.push_back({.observedAt = std::move(since),
                                 .situacao = std::move(state),
                                 .enteredAt = {},
                                 .recordEnd = std::move(end)});
            }
            return waits;
        }

        std::vector<SsaTimelineEntry>
        situationBands(std::vector<SsaSituationObservation> rows,
                       const std::vector<SsaEventObservation>& events) {
            for (auto& row : rows) {
                row.observedAt = normalizedTime(row.observedAt);
                // P123, owner 2026-11-29: the report "Desde" orders two states of one instant,
                // only where it means the entry.
                row.enteredAt =
                    entersByReport(row.situacao) ? timelineSortKey(row.enteredAt) : std::string{};
            }
            // Owner 2026-11-30: a terminal state (STE, SCA) comes after every open one of its
            // instant. Among open ones a row without "Desde" still comes first (as up to 0.9.104):
            // a state whose "Desde" is earlier than the snapshot is still the current one there.
            const auto order = [](const SsaSituationObservation& row) {
                return std::make_tuple(
                    std::cref(row.observedAt), SsaImportPolicy::isTerminalStatus(row.situacao),
                    std::cref(row.enteredAt), std::cref(row.situacao), std::cref(row.recordEnd));
            };
            std::ranges::sort(rows, {}, order);
            auto waits = unseenWaitRows(rows, events);
            rows.insert(rows.end(), std::make_move_iterator(waits.begin()),
                        std::make_move_iterator(waits.end()));
            std::ranges::sort(rows, {}, order);
            std::vector<SsaTimelineEntry> bands;
            std::string reached; // the latest snapshot or record end of the bands so far
            std::string earlier; // reached before the instant of the row at hand
            for (const auto& row : rows) {
                if (row.observedAt > reached) {
                    earlier = reached;
                }
                const bool fromRecord = !row.recordEnd.empty();
                // Status codes compare case-insensitively ("ste" == "STE"); the band keeps the
                // spelling SAM sent first. A record band (P122) never takes another row.
                if (!bands.empty() && !fromRecord && !bands.back().fromRecord &&
                    sameCode(bands.back().situacao, row.situacao)) {
                    bands.back().lastSeen = row.observedAt;
                    takeReportStart(bands.back(), row);
                } else {
                    SsaTimelineEntry band;
                    band.kind = SsaTimelineEntry::Kind::Situation;
                    band.when = row.observedAt;
                    // A record start is the exact time SAM gives, as a report entry time.
                    band.whenFromReport = fromRecord;
                    band.fromRecord = fromRecord;
                    if (!bands.empty()) {
                        // agy audit 2A (AI reviewer, verified by Claude), fixed under the owner's
                        // go-ahead of 2026-11-30: a second state of one instant began after the
                        // first one's start, not after that shared snapshot.
                        band.notBefore = std::max(bands.back().when, earlier);
                        band.notBeforeExact = bands.back().fromRecord;
                    }
                    band.situacao = row.situacao;
                    band.firstSeen = row.observedAt;
                    band.lastSeen = fromRecord ? row.recordEnd : row.observedAt;
                    takeReportStart(band, row);
                    bands.push_back(std::move(band));
                }
                reached = std::max(reached, bands.back().lastSeen);
            }
            return bands;
        }

        std::vector<SsaTimelineEntry> eventVersions(std::vector<SsaEventObservation> rows) {
            for (auto& row : rows) {
                row.observedAt = normalizedTime(row.observedAt);
            }
            std::ranges::sort(rows, [](const auto& left, const auto& right) {
                return std::tie(left.recordType, left.recordOrder, left.observedAt) <
                       std::tie(right.recordType, right.recordOrder, right.observedAt);
            });
            std::vector<SsaTimelineEntry> versions;
            std::size_t groupStart = 0;
            std::map<std::string, std::string> currentState;
            for (const auto& row : rows) {
                auto state = stateOf(row);
                const bool sameEvent = !versions.empty() &&
                                       versions.back().recordType == row.recordType &&
                                       versions.back().recordOrder == row.recordOrder;
                if (sameEvent && state == currentState) {
                    versions.back().lastSeen = row.observedAt;
                    versions.back().label = row.label;
                    continue;
                }
                if (!sameEvent) {
                    groupStart = versions.size();
                }
                SsaTimelineEntry version;
                version.kind = SsaTimelineEntry::Kind::Event;
                version.recordType = row.recordType;
                version.recordOrder = row.recordOrder;
                version.label = row.label;
                version.fields = row.fields;
                version.firstSeen = row.observedAt;
                version.lastSeen = row.observedAt;
                version.version = static_cast<int>(versions.size() - groupStart) + 1;
                version.when = eventStart(row.fields, row.observedAt);
                currentState = std::move(state);
                versions.push_back(std::move(version));
                for (auto index = groupStart; index < versions.size(); ++index) {
                    versions[index].versionCount = versions.back().version;
                }
            }
            return versions;
        }

    } // namespace

    std::string timelineSortKey(const std::string& text) {
        if (text.size() < 19) {
            return {};
        }
        if (text[2] == '/' && text[5] == '/' && text[10] == ' ') {
            return text.substr(6, 4) + '-' + text.substr(3, 2) + '-' + text.substr(0, 2) + 'T' +
                   text.substr(11, 8);
        }
        if (text[4] == '-' && text[7] == '-' && (text[10] == ' ' || text[10] == 'T')) {
            auto key = text.substr(0, 19);
            key[10] = 'T';
            return key;
        }
        return {};
    }

    namespace {

        // Seconds since the epoch of a "yyyy-MM-ddTHH:mm:ss" key; nullopt when not one (another
        // separator, a sign, an hour over 23, a minute or second over 59, a day the month does
        // not have).
        std::optional<long long> keySeconds(const std::string& key) {
            int values[6]{};
            const std::array<std::pair<std::size_t, std::size_t>, 6> parts{
                {{0, 4}, {5, 2}, {8, 2}, {11, 2}, {14, 2}, {17, 2}}};
            // The separators too: "2026-01-01 12X34Y56" is not a time (review 2026-11-30).
            if (key.size() < 19 || key[4] != '-' || key[7] != '-' ||
                (key[10] != 'T' && key[10] != ' ') || key[13] != ':' || key[16] != ':') {
                return std::nullopt;
            }
            for (std::size_t index = 0; index < parts.size(); ++index) {
                const auto [offset, length] = parts[index];
                const auto* first = key.data() + offset;
                if (*first == '-' ||
                    std::from_chars(first, first + length, values[index]).ptr != first + length) {
                    return std::nullopt;
                }
            }
            const std::chrono::year_month_day date{
                std::chrono::year{values[0]}, std::chrono::month{static_cast<unsigned>(values[1])},
                std::chrono::day{static_cast<unsigned>(values[2])}};
            if (!date.ok() || values[3] > 23 || values[4] > 59 || values[5] > 59) {
                return std::nullopt;
            }
            const auto days = std::chrono::sys_days{date}.time_since_epoch().count();
            return days * 86400LL + values[3] * 3600LL + values[4] * 60LL + values[5];
        }

    } // namespace

    std::vector<SsaSituationTransition>
    situationTransitions(const std::vector<SsaTimelineEntry>& timeline) {
        std::vector<SsaSituationTransition> transitions;
        const SsaTimelineEntry* previous = nullptr;
        for (const auto& entry : timeline) {
            if (entry.kind != SsaTimelineEntry::Kind::Situation) {
                continue;
            }
            if (previous != nullptr) {
                transitions.push_back({.fromSituacao = previous->situacao,
                                       .fromSeen = previous->when,
                                       .fromNotBefore = previous->notBefore,
                                       .toSituacao = entry.situacao,
                                       .toSeen = entry.when,
                                       .toNotBefore = entry.notBefore,
                                       .seconds = previous->stayedSeconds,
                                       .fromReport = previous->whenFromReport,
                                       .toReport = entry.whenFromReport,
                                       .fromRecord = previous->fromRecord,
                                       .toRecord = entry.fromRecord});
            }
            previous = &entry;
        }
        return transitions;
    }

    std::vector<SsaTimelineEntry> buildSsaTimeline(std::vector<SsaSituationObservation> situations,
                                                   std::vector<SsaEventObservation> events) {
        auto entries = situationBands(std::move(situations), events);
        takeRecordStarts(entries, events);
        measureStays(entries);
        auto versions = eventVersions(std::move(events));
        entries.insert(entries.end(), std::make_move_iterator(versions.begin()),
                       std::make_move_iterator(versions.end()));
        // Stable: a band before an event at the same instant, versions of one event in order.
        std::ranges::stable_sort(entries, {}, &SsaTimelineEntry::when);
        return entries;
    }

} // namespace ssa::domain
