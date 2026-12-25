// Sort key of the durations SAM writes as text (P197, owner 2026-12-17: "ordenar ... nao listou
// corretamente"): "2a, 10m, 24d 7h : 28mi" (anos, meses, dias, horas, minutos; the minutes may
// carry decimals, "19.3mi") and ISO 8601 "P7M8DT10H58M". The result is minutes with a year of 365
// days and a month of 30, only to order rows; it is never shown. Any other text ("Fora de Prazo")
// has no value and sorts with the empty ones.
#pragma once

#include "domain/SsaImportPolicy.h"

#include <cstddef>
#include <limits>
#include <optional>
#include <string_view>

namespace ssa::domain {

    namespace sam_duration {
        inline constexpr double kMinutesPerHour = 60.0;
        inline constexpr double kMinutesPerDay = 24.0 * kMinutesPerHour;
        inline constexpr double kMinutesPerWeek = 7.0 * kMinutesPerDay;
        inline constexpr double kMinutesPerMonth = 30.0 * kMinutesPerDay;
        inline constexpr double kMinutesPerYear = 365.0 * kMinutesPerDay;

        // The number at `at` (digits and one decimal point), moving `at` past it. Not
        // std::from_chars: Apple libc++ only ships its floating-point form from macOS 26 (see
        // SsaImportPolicy::parseDouble). Up to 15 digits both whole numbers below are exact in a
        // double, so their one division gives the rounded value from_chars gave. A longer number
        // (SAM writes minutes with up to 28 decimals) goes to parseDouble, which takes more
        // digits (no value when the number does not fit in a double) but builds a stream, so it
        // allocates. A sign, an exponent, "inf" and "nan" are not read as part of the number: a
        // duration that has one gets no value.
        inline std::optional<double> readNumber(const std::string_view text, std::size_t& at) {
            constexpr int kExactDigits = std::numeric_limits<double>::digits10;
            constexpr double kDecimalBase = 10.0;
            double digits = 0.0; // the digits read, as one whole number
            double scale = 1.0;  // 10 to the count of those after the point
            int digitCount = 0;
            bool pastPoint = false;
            auto next = at;
            for (; next < text.size(); ++next) {
                const char character = text[next];
                if (character == '.' && !pastPoint) {
                    pastPoint = true;
                } else if (character < '0' || character > '9') {
                    break;
                } else if (++digitCount <= kExactDigits) {
                    digits = digits * kDecimalBase + (character - '0');
                    scale *= pastPoint ? kDecimalBase : 1.0;
                }
            }
            if (digitCount == 0) {
                return std::nullopt;
            }
            double value = 0.0;
            if (digitCount <= kExactDigits) {
                value = digits / scale;
            } else if (!SsaImportPolicy::parseDouble(text.substr(at, next - at), value)) {
                return std::nullopt;
            }
            at = next;
            return value;
        }

        // ISO 8601: P[nY][nM][nW][nD][T[nH][nM][nS]]; months before T, minutes after it.
        inline std::optional<double> isoMinutes(const std::string_view text) {
            std::size_t at = 1;
            bool inTime = false;
            bool any = false;
            double minutes = 0.0;
            while (at < text.size()) {
                if (text[at] == 'T' && !inTime) {
                    inTime = true;
                    ++at;
                    continue;
                }
                const auto value = readNumber(text, at);
                if (!value || at >= text.size()) {
                    return std::nullopt;
                }
                switch (text[at]) {
                case 'Y':
                    minutes += *value * kMinutesPerYear;
                    break;
                case 'M':
                    minutes += *value * (inTime ? 1.0 : kMinutesPerMonth);
                    break;
                case 'W':
                    minutes += *value * kMinutesPerWeek;
                    break;
                case 'D':
                    minutes += *value * kMinutesPerDay;
                    break;
                case 'H':
                    minutes += *value * kMinutesPerHour;
                    break;
                case 'S':
                    minutes += *value / kMinutesPerHour;
                    break;
                default:
                    return std::nullopt;
                }
                ++at;
                any = true;
            }
            return any ? std::optional<double>{minutes} : std::nullopt;
        }

        // SAM: number and unit pairs ("a", "m", "d", "h", "mi") separated by spaces, commas and
        // colons.
        inline std::optional<double> samMinutes(const std::string_view text) {
            std::size_t at = 0;
            bool any = false;
            double minutes = 0.0;
            while (at < text.size()) {
                if (text[at] == ' ' || text[at] == ',' || text[at] == ':') {
                    ++at;
                    continue;
                }
                const auto value = readNumber(text, at);
                if (!value) {
                    return std::nullopt;
                }
                const auto unit = text.substr(at);
                if (unit.starts_with("mi")) {
                    minutes += *value;
                    at += 2;
                } else if (unit.starts_with('a')) {
                    minutes += *value * kMinutesPerYear;
                    ++at;
                } else if (unit.starts_with('m')) {
                    minutes += *value * kMinutesPerMonth;
                    ++at;
                } else if (unit.starts_with('d')) {
                    minutes += *value * kMinutesPerDay;
                    ++at;
                } else if (unit.starts_with('h')) {
                    minutes += *value * kMinutesPerHour;
                    ++at;
                } else {
                    return std::nullopt;
                }
                any = true;
            }
            return any ? std::optional<double>{minutes} : std::nullopt;
        }
    } // namespace sam_duration

    [[nodiscard]] inline std::optional<double> samDurationMinutes(std::string_view text) {
        while (!text.empty() && text.front() == ' ') {
            text.remove_prefix(1);
        }
        while (!text.empty() && text.back() == ' ') {
            text.remove_suffix(1);
        }
        if (text.empty()) {
            return std::nullopt;
        }
        return text.front() == 'P' ? sam_duration::isoMinutes(text)
                                   : sam_duration::samMinutes(text);
    }

} // namespace ssa::domain
