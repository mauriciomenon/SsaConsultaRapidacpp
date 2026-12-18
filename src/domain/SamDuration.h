// Sort key of the durations SAM writes as text (P197, owner 2026-12-17: "ordenar ... nao listou
// corretamente"): "2a, 10m, 24d 7h : 28mi" (anos, meses, dias, horas, minutos; the minutes may
// carry decimals, "19.3mi") and ISO 8601 "P7M8DT10H58M". The result is minutes with a year of 365
// days and a month of 30, only to order rows; it is never shown. Any other text ("Fora de Prazo")
// has no value and sorts with the empty ones.
#pragma once

#include <charconv>
#include <cstddef>
#include <optional>
#include <string_view>
#include <system_error>

namespace ssa::domain {

    namespace sam_duration {
        inline constexpr double kMinutesPerHour = 60.0;
        inline constexpr double kMinutesPerDay = 24.0 * kMinutesPerHour;
        inline constexpr double kMinutesPerWeek = 7.0 * kMinutesPerDay;
        inline constexpr double kMinutesPerMonth = 30.0 * kMinutesPerDay;
        inline constexpr double kMinutesPerYear = 365.0 * kMinutesPerDay;

        // The number at `at` (digits and one decimal point), moving `at` past it.
        inline std::optional<double> readNumber(const std::string_view text, std::size_t& at) {
            double value = 0.0;
            const auto* first = text.data() + at;
            const auto [end, error] = std::from_chars(first, text.data() + text.size(), value);
            if (error != std::errc{} || end == first) {
                return std::nullopt;
            }
            at += static_cast<std::size_t>(end - first);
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
