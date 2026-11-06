#include "domain/SsaSourceValues.h"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <utility>
#include <vector>

namespace {
    using ssa::domain::SsaSourceOccurrence;
    using ssa::domain::SsaSourceValueKey;
    using ssa::domain::SsaSourceValueSet;

    using Observation = std::pair<SsaSourceValueKey, SsaSourceOccurrence>;

    SsaSourceValueKey key(const std::string& value,
                          const std::string& column = "semana_executada") {
        return {.numeroSsa = "202607918",
                .columnKey = column,
                .sourceHeader = "Semana Executada",
                .headerContext = "",
                .headerOccurrence = 1,
                .value = value};
    }

    SsaSourceOccurrence at(const std::string& timestamp, const std::string& file, long long row) {
        return {.timestamp = timestamp, .file = file, .sheet = "Sheet1", .row = row};
    }

    SsaSourceValueSet collect(const std::vector<Observation>& observations) {
        SsaSourceValueSet set;
        for (const auto& [valueKey, occurrence] : observations) {
            set.add(valueKey, occurrence);
        }
        return set;
    }

    // Real sequence of SSA 202607918: same week in two Executadas files, then a blank cell.
    const std::vector<Observation> kObservations{
        {key("202623"), at("2026-06-08 10:32:00", "aa", 181)},
        {key("202623"), at("2026-06-11 09:29:00", "bb", 194)},
        {key("202623"), at("2026-06-11 08:27:00", "cc", 194)},
        {key(""), at("2026-07-01 09:00:00", "dd", 3204)},
        {key("202623"), at("", "ee", 7)},
    };
} // namespace

TEST_CASE("Source values keep the first and last occurrence of each distinct value",
          "[domain][source-values]") {
    const auto set = collect(kObservations);
    REQUIRE(set.values().size() == 2);
    const auto& week = set.values().at(key("202623"));
    REQUIRE(week.first == at("", "ee", 7));
    REQUIRE(week.last == at("2026-06-11 09:29:00", "bb", 194));
    const auto& blank = set.values().at(key(""));
    REQUIRE(blank.first == at("2026-07-01 09:00:00", "dd", 3204));
    REQUIRE(blank.last == blank.first);
}

TEST_CASE("Source values do not depend on order, repetition or grouping",
          "[domain][source-values]") {
    const auto expected = collect(kObservations).values();
    auto permutation = kObservations;
    std::ranges::sort(permutation, [](const auto& left, const auto& right) {
        return std::tie(left.second, left.first) < std::tie(right.second, right.first);
    });
    do {
        REQUIRE(collect(permutation).values() == expected);
    } while (std::ranges::next_permutation(permutation, [](const auto& left, const auto& right) {
                 return std::tie(left.second, left.first) < std::tie(right.second, right.first);
             }).found);

    auto repeated = kObservations;
    repeated.insert(repeated.end(), kObservations.begin(), kObservations.end());
    REQUIRE(collect(repeated).values() == expected);

    for (std::size_t split = 0; split <= kObservations.size(); ++split) {
        auto left = collect({kObservations.begin(), kObservations.begin() + split});
        const auto right = collect({kObservations.begin() + split, kObservations.end()});
        left.merge(right);
        REQUIRE(left.values() == expected);
    }
}

TEST_CASE("Source values replace the whole occurrence, never column by column",
          "[domain][source-values]") {
    SsaSourceValueSet set;
    // Same timestamp: the file decides the order, and sheet and row travel with it.
    set.add(key("1"), {.timestamp = "2026-06-11 09:29:00", .file = "bb", .sheet = "B", .row = 1});
    set.add(key("1"), {.timestamp = "2026-06-11 09:29:00", .file = "aa", .sheet = "Z", .row = 900});
    const auto& span = set.values().at(key("1"));
    REQUIRE(span.first ==
            SsaSourceOccurrence{
                .timestamp = "2026-06-11 09:29:00", .file = "aa", .sheet = "Z", .row = 900});
    REQUIRE(span.last ==
            SsaSourceOccurrence{
                .timestamp = "2026-06-11 09:29:00", .file = "bb", .sheet = "B", .row = 1});
}

TEST_CASE("Source files keep one identity per content and the smallest name",
          "[domain][source-values]") {
    SsaSourceValueSet set;
    set.addFile({.fileSha256 = "aa",
                 .sheet = "Sheet1",
                 .fileName = "x__1.xlsx",
                 .fileTimestamp = "2026-06-11 09:29:00",
                 .headers = {"Numero da SSA"}});
    set.addFile({.fileSha256 = "aa",
                 .sheet = "Sheet1",
                 .fileName = "x.xlsx",
                 .fileTimestamp = "2026-06-11 09:29:00",
                 .headers = {"Numero da SSA"}});
    REQUIRE(set.files().size() == 1);
    REQUIRE(set.files().begin()->second.fileName == "x.xlsx");
    // Same content, name with another date: a separate entry, never a contest between dates.
    set.addFile({.fileSha256 = "aa",
                 .sheet = "Sheet1",
                 .fileName = "x_12-06-2026.xlsx",
                 .fileTimestamp = "2026-06-12 08:00:00",
                 .headers = {"Numero da SSA"}});
    REQUIRE(set.files().size() == 2);
}
