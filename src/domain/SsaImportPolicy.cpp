#include "domain/SsaImportPolicy.h"

#include "domain/AsciiText.h"
#include "domain/SsaTypes.h"
#include "domain/WhitespaceTrim.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <limits>
#include <map>
#include <optional>
#include <ranges>
#include <regex>
#include <stdexcept>
#include <string_view>

namespace ssa::domain {

    namespace {

        std::string valueFor(const SsaImportPolicy::Values& values, const std::string_view key) {
            const auto found = values.find(std::string{key});
            return found == values.end() ? std::string{} : trimWhitespace(found->second);
        }

        std::string uppercase(std::string value) {
            std::ranges::transform(value, value.begin(), ascii::toUpper);
            return value;
        }

        bool isDateExemptStatus(const std::string& status) {
            static constexpr std::array<std::string_view, 3> exempt{"SCC", "ADI", "ASE"};
            const auto normalized = uppercase(trimWhitespace(status));
            return std::ranges::any_of(exempt, [&normalized](const std::string_view code) {
                return normalized == code || normalized.starts_with(std::string{code} + " ");
            });
        }

        bool isTerminalStatusValue(const std::string& status) {
            const auto normalized = uppercase(trimWhitespace(status));
            return normalized == "STE" || normalized.starts_with("STE ") || normalized == "SCA" ||
                   normalized.starts_with("SCA ");
        }

        bool isMetadataField(const std::string_view key) {
            return key == "arquivo_origem" || key == "data_planilha" ||
                   key == "data_criacao_arquivo" || key == "data_arquivo_origem";
        }

        // Coded fields compare without case (Python parity): "ADM" and "adm" are one value.
        bool isCodedField(const std::string_view key) {
            static constexpr std::array<std::string_view, 7> coded{
                "situacao",           "setor_emissor",           "setor_executor",
                "localizacao_codigo", "grau_prioridade_emissao", "grau_prioridade_planejamento",
                "execucao_simples"};
            return std::ranges::find(coded, key) != coded.end();
        }

        std::string lowercase(std::string value);

        // Canonical content (Python parity, _canonical_row_content): decides between rows of
        // equal precedence by content only, never by the order they were read.
        std::string canonicalNumber(const std::string& text, const int maximumExponent = 308) {
            std::size_t index = 0;
            const bool negative = !text.empty() && text[0] == '-';
            if (negative || (!text.empty() && text[0] == '+')) {
                ++index;
            }
            std::string integer;
            std::string fraction;
            bool dot = false;
            bool digits = false;
            const auto exponentAt = text.find_first_of("eE", index);
            const auto mantissaEnd = exponentAt == std::string::npos ? text.size() : exponentAt;
            for (; index < mantissaEnd; ++index) {
                const char character = text[index];
                if (character >= '0' && character <= '9') {
                    (dot ? fraction : integer) += character;
                    digits = true;
                } else if (character == '.' && !dot) {
                    dot = true;
                } else {
                    return {};
                }
            }
            if (!digits) {
                return {};
            }
            if (exponentAt != std::string::npos) {
                // Decimal exponent (Python Decimal("1e3") == 1000), shifted without floating
                // point; an extreme exponent stays text.
                std::string_view exponentText{text};
                exponentText.remove_prefix(exponentAt + 1);
                const bool negativeExponent = exponentText.starts_with('-');
                if (negativeExponent || exponentText.starts_with('+')) {
                    exponentText.remove_prefix(1);
                }
                if (exponentText.empty() || exponentText.size() > 3 ||
                    !std::ranges::all_of(exponentText,
                                         [](const char c) { return c >= '0' && c <= '9'; })) {
                    return {};
                }
                int exponent = 0;
                for (const char c : exponentText) {
                    exponent = exponent * 10 + (c - '0');
                }
                if (exponent > maximumExponent) {
                    return {};
                }
                const auto all = integer + fraction;
                const auto point = static_cast<long long>(integer.size()) +
                                   (negativeExponent ? -exponent : exponent);
                if (point <= 0) {
                    integer.clear();
                    fraction = std::string(static_cast<std::size_t>(-point), '0') + all;
                } else if (static_cast<std::size_t>(point) >= all.size()) {
                    integer = all + std::string(static_cast<std::size_t>(point) - all.size(), '0');
                    fraction.clear();
                } else {
                    integer = all.substr(0, static_cast<std::size_t>(point));
                    fraction = all.substr(static_cast<std::size_t>(point));
                }
            }
            integer.erase(0, std::min(integer.find_first_not_of('0'), integer.size()));
            if (integer.empty()) {
                integer = "0";
            }
            while (!fraction.empty() && fraction.back() == '0') {
                fraction.pop_back();
            }
            const bool zero = integer == "0" && fraction.empty();
            return (negative && !zero ? "-" : "") + integer +
                   (fraction.empty() ? "" : "." + fraction);
        }

        std::map<std::string, std::string> canonicalRow(const SsaImportPolicy::Values& values) {
            std::map<std::string, std::string> canonical;
            for (const auto& [key, value] : values) {
                const auto text = trimWhitespace(value);
                if (key == "id" || key == "valores_originais" || text.empty()) {
                    continue;
                }
                if (auto number = canonicalNumber(text); !number.empty()) {
                    canonical[key] = std::move(number);
                } else if (auto date = SsaImportPolicy::normalizeSnapshotTimestamp(text);
                           !date.empty()) {
                    canonical[key] = std::move(date);
                } else {
                    canonical[key] = isCodedField(key) ? lowercase(text) : text;
                }
            }
            return canonical;
        }

        // json.dumps(sort_keys=True, ensure_ascii=True, separators=(",", ":")).
        void appendJsonString(std::string& out, const std::string& text,
                              const bool ensureAscii = true) {
            static constexpr std::string_view kHex = "0123456789abcdef";
            const auto escape = [&out](const std::uint32_t codePoint) {
                out += "\\u";
                for (int shift = 12; shift >= 0; shift -= 4) {
                    out += kHex[(codePoint >> shift) & 0xFU];
                }
            };
            out += '"';
            for (std::size_t index = 0; index < text.size();) {
                const auto byte = static_cast<unsigned char>(text[index]);
                if (byte < 0x80U) {
                    switch (byte) {
                    case '"':
                        out += "\\\"";
                        break;
                    case '\\':
                        out += "\\\\";
                        break;
                    case '\n':
                        out += "\\n";
                        break;
                    case '\r':
                        out += "\\r";
                        break;
                    case '\t':
                        out += "\\t";
                        break;
                    case '\b':
                        out += "\\b";
                        break;
                    case '\f':
                        out += "\\f";
                        break;
                    default:
                        if (byte < 0x20U || (ensureAscii && byte == 0x7FU)) {
                            escape(byte);
                        } else {
                            out += static_cast<char>(byte);
                        }
                    }
                    ++index;
                    continue;
                }
                if (!ensureAscii) {
                    out += text[index++];
                    continue;
                }
                const std::size_t length = byte >= 0xF0U ? 4 : byte >= 0xE0U ? 3 : 2;
                std::uint32_t codePoint = byte & (length == 4   ? 0x07U
                                                  : length == 3 ? 0x0FU
                                                                : 0x1FU);
                for (std::size_t offset = 1; offset < length && index + offset < text.size();
                     ++offset) {
                    codePoint = (codePoint << 6) |
                                (static_cast<unsigned char>(text[index + offset]) & 0x3FU);
                }
                if (codePoint > 0xFFFFU) {
                    codePoint -= 0x10000U;
                    escape(0xD800U | (codePoint >> 10));
                    escape(0xDC00U | (codePoint & 0x3FFU));
                } else {
                    escape(codePoint);
                }
                index += length;
            }
            out += '"';
        }

        std::string canonicalJson(const std::map<std::string, std::string>& row) {
            std::string json = "{";
            for (const auto& [key, value] : row) {
                if (json.size() > 1) {
                    json += ',';
                }
                appendJsonString(json, key);
                json += ':';
                appendJsonString(json, value);
            }
            return json + "}";
        }

        // More non-empty fields wins; then the larger canonical serialization.
        bool contentBeats(const std::map<std::string, std::string>& candidate,
                          const std::map<std::string, std::string>& holder) {
            if (candidate.size() != holder.size()) {
                return candidate.size() > holder.size();
            }
            return canonicalJson(candidate) > canonicalJson(holder);
        }

        bool isDateField(const std::string_view key) {
            static constexpr std::array<std::string_view, 8> dateFields{
                "data_planilha",       "data_criacao_arquivo",
                "data_arquivo_origem", "prazo_limite",
                "data_limite",         "data_inicio_programada",
                "data_programacao",    "data_inicio_reprogramada",
            };
            return std::ranges::find(dateFields, key) != dateFields.end() ||
                   key == "data_reprogramacao";
        }

        std::optional<int> parsePart(const std::string_view value);

        bool isValidWeek(const std::string& value) {
            const auto normalized = trimWhitespace(value);
            const auto yearWeek = parseIsoYearWeek(normalized);
            return yearWeek.has_value() && *yearWeek >= 198001 && *yearWeek <= 205053;
        }

        std::string lowercase(std::string value) {
            std::ranges::transform(value, value.begin(), ascii::toLower);
            return value;
        }

        std::optional<int> parsePart(const std::string_view value) {
            int parsed = 0;
            const auto [end, error] =
                std::from_chars(value.data(), value.data() + value.size(), parsed);
            if (error != std::errc{} || end != value.data() + value.size()) {
                return std::nullopt;
            }
            return parsed;
        }

        struct SnapshotTimestamp {
            int year = 0;
            int month = 0;
            int day = 0;
            int hour = 0;
            int minute = 0;
            int second = 0;
            bool operator==(const SnapshotTimestamp&) const = default;
        };

        bool validTimestamp(const SnapshotTimestamp& timestamp) {
            return timestamp.hour >= 0 && timestamp.hour < 24 && timestamp.minute >= 0 &&
                   timestamp.minute < 60 && timestamp.second >= 0 && timestamp.second < 60 &&
                   std::chrono::year_month_day{
                       std::chrono::year{timestamp.year},
                       std::chrono::month{static_cast<unsigned>(timestamp.month)},
                       std::chrono::day{static_cast<unsigned>(timestamp.day)}}
                       .ok();
        }

        using FieldSlice = std::pair<std::size_t, std::size_t>;

        std::optional<SnapshotTimestamp> parseFields(const std::string_view text,
                                                     const std::array<FieldSlice, 6>& fields,
                                                     const bool dayFirst) {
            std::array<int, 6> values{};
            for (std::size_t index = 0; index < fields.size(); ++index) {
                const auto [offset, length] = fields[index];
                if (length == 0) {
                    continue;
                }
                if (offset + length > text.size()) {
                    return std::nullopt;
                }
                const auto value = parsePart(text.substr(offset, length));
                if (!value) {
                    return std::nullopt;
                }
                values[index] = *value;
            }
            SnapshotTimestamp timestamp;
            if (dayFirst) {
                timestamp.day = values[0];
                timestamp.month = values[1];
                timestamp.year = values[2];
            } else {
                timestamp.year = values[0];
                timestamp.month = values[1];
                timestamp.day = values[2];
            }
            timestamp.hour = values[3];
            timestamp.minute = values[4];
            timestamp.second = values[5];
            return validTimestamp(timestamp) ? std::optional{timestamp} : std::nullopt;
        }

        std::optional<SnapshotTimestamp> parseExactTimestamp(const std::string_view text) {
            static constexpr std::array<FieldSlice, 6> dateTimeFields{
                FieldSlice{0, 4},  FieldSlice{5, 2},  FieldSlice{8, 2},
                FieldSlice{11, 2}, FieldSlice{14, 2}, FieldSlice{17, 2}};
            static constexpr std::array<FieldSlice, 6> dayFirstDateTimeFields{
                FieldSlice{0, 2},  FieldSlice{3, 2},  FieldSlice{6, 4},
                FieldSlice{11, 2}, FieldSlice{14, 2}, FieldSlice{17, 2}};
            static constexpr std::array<FieldSlice, 6> monthFirstDateTimeFields{
                FieldSlice{3, 2},  FieldSlice{0, 2},  FieldSlice{6, 4},
                FieldSlice{11, 2}, FieldSlice{14, 2}, FieldSlice{17, 2}};
            static constexpr std::array<FieldSlice, 6> dayFirstMinuteFields{
                FieldSlice{0, 2},  FieldSlice{3, 2},  FieldSlice{6, 4},
                FieldSlice{11, 2}, FieldSlice{14, 2}, FieldSlice{0, 0}};
            static constexpr std::array<FieldSlice, 6> monthFirstMinuteFields{
                FieldSlice{3, 2},  FieldSlice{0, 2},  FieldSlice{6, 4},
                FieldSlice{11, 2}, FieldSlice{14, 2}, FieldSlice{0, 0}};
            static constexpr std::array<FieldSlice, 6> dateFields{
                FieldSlice{0, 4}, FieldSlice{5, 2}, FieldSlice{8, 2},
                FieldSlice{0, 0}, FieldSlice{0, 0}, FieldSlice{0, 0}};
            static constexpr std::array<FieldSlice, 6> dayFirstDateFields{
                FieldSlice{0, 2}, FieldSlice{3, 2}, FieldSlice{6, 4},
                FieldSlice{0, 0}, FieldSlice{0, 0}, FieldSlice{0, 0}};
            static constexpr std::array<FieldSlice, 6> monthFirstDateFields{
                FieldSlice{3, 2}, FieldSlice{0, 2}, FieldSlice{6, 4},
                FieldSlice{0, 0}, FieldSlice{0, 0}, FieldSlice{0, 0}};

            if (text.size() == 19 && text[4] == '-' && text[7] == '-' &&
                (text[10] == 'T' || text[10] == ' ') && text[13] == ':' && text[16] == ':') {
                return parseFields(text, dateTimeFields, false);
            }
            if (text.size() == 19 && text[2] == '/' && text[5] == '/' && text[10] == ' ' &&
                text[13] == ':' && text[16] == ':') {
                if (const auto dayFirst = parseFields(text, dayFirstDateTimeFields, true)) {
                    return dayFirst;
                }
                return parseFields(text, monthFirstDateTimeFields, true);
            }
            if (text.size() == 16 && text[2] == '/' && text[5] == '/' && text[10] == ' ' &&
                text[13] == ':') {
                if (const auto dayFirst = parseFields(text, dayFirstMinuteFields, true)) {
                    return dayFirst;
                }
                return parseFields(text, monthFirstMinuteFields, true);
            }
            if (text.size() != 10) {
                return std::nullopt;
            }
            if (text[4] == '-' && text[7] == '-') {
                return parseFields(text, dateFields, false);
            }
            if ((text[2] == '-' && text[5] == '-') || (text[2] == '/' && text[5] == '/')) {
                if (const auto dayFirst = parseFields(text, dayFirstDateFields, true)) {
                    return dayFirst;
                }
                if (text[2] == '/') {
                    return parseFields(text, monthFirstDateFields, true);
                }
            }
            return std::nullopt;
        }

        std::optional<SnapshotTimestamp> parseFilenameTimestamp(const std::string& value) {
            // Python searches the first match of each pattern, in this order. An invalid
            // datetime advances to the next pattern, not the next match of the same pattern.
            static const std::array<std::regex, 3> patterns{
                std::regex{R"((\d{2})-(\d{2})-(\d{4})[_\- ](\d{2})(\d{2})(AM|PM))",
                           std::regex::icase},
                std::regex{R"((\d{2})-(\d{2})-(\d{4})[ _](\d{1,2}):(\d{2})[ _]?(AM|PM))",
                           std::regex::icase},
                std::regex{R"((\d{4})[-_/](\d{2})[-_/](\d{2})[ T](\d{1,2})[.:](\d{2}))",
                           std::regex::icase}};
            for (std::size_t index = 0; index < patterns.size(); ++index) {
                std::smatch match;
                if (!std::regex_search(value, match, patterns[index])) {
                    continue;
                }
                const bool dayFirst = index < 2;
                SnapshotTimestamp timestamp{*parsePart(match[dayFirst ? 3 : 1].str()),
                                            *parsePart(match[2].str()),
                                            *parsePart(match[dayFirst ? 1 : 3].str()),
                                            *parsePart(match[4].str()),
                                            *parsePart(match[5].str()),
                                            0};
                if (dayFirst) {
                    const auto marker = uppercase(match[6].str());
                    if (marker == "PM" && timestamp.hour != 12) {
                        timestamp.hour += 12;
                    } else if (marker == "AM" && timestamp.hour == 12) {
                        timestamp.hour = 0;
                    }
                }
                if (timestamp.year >= 1 && validTimestamp(timestamp)) {
                    return timestamp;
                }
            }
            return std::nullopt;
        }
        std::optional<SnapshotTimestamp> filenameTimestamp(const std::string& value) {
            struct Memo {
                std::string filename;
                std::optional<SnapshotTimestamp> timestamp;
            };
            thread_local std::optional<Memo> memo;
            if (!memo || memo->filename != value) {
                memo = Memo{value, parseFilenameTimestamp(value)};
            }
            return memo->timestamp;
        }
        std::string timestampKey(const SnapshotTimestamp& timestamp) {
            std::array<char, 15> buffer{};
            std::snprintf(buffer.data(), buffer.size(), "%04d%02d%02d%02d%02d%02d", timestamp.year,
                          timestamp.month, timestamp.day, timestamp.hour, timestamp.minute,
                          timestamp.second);
            return buffer.data();
        }

        std::optional<std::string> snapshotKeyForField(const std::string& value) {
            if (const auto timestamp = parseExactTimestamp(value)) {
                return timestampKey(*timestamp);
            }
            return std::nullopt;
        }

        std::optional<std::string> snapshotKeyForFilename(const std::string& value) {
            if (const auto timestamp = filenameTimestamp(value)) {
                return timestampKey(*timestamp);
            }
            return std::nullopt;
        }

        // Folds UTF-8 Latin-1 letters (U+00C0..U+00FF, two bytes 0xC3 xx) to their ASCII
        // base: SAM exports the same text with and without Portuguese accents.
        std::string withoutAccents(const std::string_view text) {
            static constexpr std::string_view kBase =
                "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";
            std::string folded;
            folded.reserve(text.size());
            for (std::size_t index = 0; index < text.size(); ++index) {
                const auto lead = static_cast<unsigned char>(text[index]);
                const auto next =
                    index + 1 < text.size() ? static_cast<unsigned char>(text[index + 1]) : 0U;
                if (lead == 0xC3U && next >= 0x80U && next <= 0xBFU) {
                    folded += kBase[next - 0x80U];
                    ++index;
                } else {
                    folded += static_cast<char>(lead);
                }
            }
            return folded;
        }

        bool hasNonAscii(const std::string_view text) {
            return std::ranges::any_of(text, [](const char character) {
                return static_cast<unsigned char>(character) > 0x7FU;
            });
        }

        // Python file date: the date in the filename, else the modification time, else the
        // creation time (a staged copy carries a fresh one, so it comes last).
        std::optional<std::string> fileDateKey(const SsaImportPolicy::Values& values) {
            if (const auto filename = valueFor(values, "arquivo_origem"); !filename.empty()) {
                if (auto key = snapshotKeyForFilename(filename)) {
                    return key;
                }
            }
            for (const auto key : {"data_arquivo_origem", "data_criacao_arquivo"}) {
                if (auto snapshot = snapshotKeyForField(valueFor(values, key))) {
                    return snapshot;
                }
            }
            return std::nullopt;
        }

        // Python precedence tuple (data_planilha, file date): the sheet date decides; the file
        // date breaks a tie in merge(). The registration date is the last fallback for a row
        // with no other date and never breaks a tie.
        std::optional<std::string> snapshotKey(const SsaImportPolicy::Values& values) {
            if (auto sheet = snapshotKeyForField(valueFor(values, "data_planilha"))) {
                return sheet;
            }
            if (auto file = fileDateKey(values)) {
                return file;
            }
            return snapshotKeyForField(valueFor(values, "data_cadastro"));
        }

        // Tie-break of an equal snapshot: the file date. The separator sorts before any
        // digit, so a missing file date sorts before a present one: the order is total and
        // the result never depends on row order. Rows still equal are resolved by content.
        std::string snapshotTieKey(const SsaImportPolicy::Values& values) {
            return " " + fileDateKey(values).value_or("");
        }

        bool isIndicatorField(const std::string_view key) {
            static constexpr std::array<std::string_view, 40> indicators{
                "prazo_limite",
                "status_execucao_prazo",
                "tempo_disponivel",
                "data_limite",
                "tempo_excedido",
                "desde",
                "desde_1",
                "desde_2",
                "ate",
                "ate_1",
                "ate_2",
                "tempo_total",
                "total_tempo_tpe_planejado",
                "total_tempo_tex_planejado",
                "total_tempo_tpo_planejado",
                "total_horas_programadas",
                "total_tempo_tpe_executada",
                "total_tempo_tex_executada",
                "total_tempo_tpo_executada",
                "semana_executada",
                "num_reprogramacoes",
                "total_de_reprogramacoes",
                "execucao_parcial",
                "parciais",
                "situacao_da_parcial",
                "anomalia",
                "registros_espera",
                "situacao_espera",
                "num_reprobaciones",
                "numero_desvios",
                "situacao_de_desvio",
                "justificativa",
                "data_inicio_programada",
                "data_programacao",
                "data_reprogramacao",
                "semana_programada",
                "responsavel_programacao",
                "responsavel_execucao",
                "execucao_simples",
                "descricao_execucao"};
            return std::ranges::find(indicators, key) != indicators.end() ||
                   key == "data_inicio_reprogramada" || key == "situacao_reprogramacao" ||
                   key == "executado" || key == "concluido";
        }

        bool isTransientField(const std::string_view key) {
            return key == "data_criacao_arquivo";
        }

        bool differsInPersistedValues(const SsaImportPolicy::Values& left,
                                      const SsaImportPolicy::Values& right,
                                      const bool ignoreMetadata = false) {
            const auto ignored = [ignoreMetadata](const std::string_view key) {
                return key == "valores_originais" || isTransientField(key) ||
                       (ignoreMetadata && isMetadataField(key));
            };
            const auto differs = [&ignored](const SsaImportPolicy::Values& values,
                                            const SsaImportPolicy::Values& other) {
                return std::ranges::any_of(values, [&](const auto& entry) {
                    return !ignored(entry.first) &&
                           !SsaImportPolicy::sameValue(entry.first, valueFor(other, entry.first),
                                                       trimWhitespace(entry.second));
                });
            };
            return differs(left, right) || differs(right, left);
        }

    } // namespace

    // Python parity of value equality: dates compare as canonical timestamps
    // ("01/01/2026" == "2026-01-01 00:00:00"), numbers as exact canonical decimals
    // ("1.0" == "1", no floating point), coded fields without case.
    SsaImportPolicy::StoredChange SsaImportPolicy::classifyChange(const Values& previous,
                                                                  const Values& current) {
        if (!differsInPersistedValues(current, previous)) {
            return StoredChange::Unchanged;
        }
        return differsInPersistedValues(current, previous, true) ? StoredChange::Updated
                                                                 : StoredChange::Verified;
    }

    bool SsaImportPolicy::sameValue(const std::string_view key, const std::string& left,
                                    const std::string& right) {
        if (left == right) {
            return true;
        }
        if (left.empty() || right.empty()) {
            return false;
        }
        if (isCodedField(key) && uppercase(left) == uppercase(right)) {
            return true;
        }
        // Numeric spelling ("1.0" == "1", "1e3" == "1000") but never a code with leading
        // zeros or an explicit sign: "007" and "7" stay different texts.
        const auto plainNumber = [](const std::string& text) {
            const auto digits =
                text.starts_with('-') ? std::string_view{text}.substr(1) : std::string_view{text};
            const bool leadingZero = digits.size() > 1 && digits[0] == '0' && digits[1] != '.';
            return !text.starts_with('+') && !leadingZero;
        };
        if (const auto number = canonicalNumber(left); !number.empty() && plainNumber(left) &&
                                                       plainNumber(right) &&
                                                       number == canonicalNumber(right)) {
            return true;
        }
        if (SsaImportPolicy::isUpsertDateColumn(key)) {
            // A legacy value that is not a date falls through to the plain comparison.
            if (const auto date = SsaImportPolicy::normalizeUpsertDate(left); !date.empty()) {
                return date == SsaImportPolicy::normalizeUpsertDate(right);
            }
        }
        if (isDateField(key)) {
            const auto date = SsaImportPolicy::normalizeSnapshotTimestamp(left);
            return !date.empty() && date == SsaImportPolicy::normalizeSnapshotTimestamp(right);
        }
        return false;
    }

    SsaImportPolicy::OriginalValues SsaImportPolicy::originalValues(const Values& row) {
        const auto json = valueFor(row, "valores_originais");
        OriginalValues originals;
        if (json.empty()) {
            return originals;
        }
        std::size_t position = 0;
        const auto skipSpace = [&] {
            while (position < json.size() &&
                   std::string_view{" \t\r\n"}.find(json[position]) != std::string_view::npos) {
                ++position;
            }
        };
        const auto expect = [&](const char expected) {
            skipSpace();
            if (position == json.size() || json[position++] != expected) {
                throw std::invalid_argument("invalid valores_originais JSON");
            }
        };
        const auto readString = [&]() {
            expect('"');
            std::string decoded;
            const auto hexCode = [&]() {
                unsigned code = 0;
                for (int digit = 0; digit < 4; ++digit) {
                    if (position == json.size()) {
                        throw std::invalid_argument("truncated original JSON escape");
                    }
                    const auto c = json[position++];
                    const auto value = c >= '0' && c <= '9'   ? c - '0'
                                       : c >= 'a' && c <= 'f' ? c - 'a' + 10
                                       : c >= 'A' && c <= 'F' ? c - 'A' + 10
                                                              : -1;
                    if (value < 0) {
                        throw std::invalid_argument("invalid original JSON escape");
                    }
                    code = code * 16 + static_cast<unsigned>(value);
                }
                return code;
            };
            while (position < json.size()) {
                const auto c = json[position++];
                if (c == '"') {
                    return decoded;
                }
                if (static_cast<unsigned char>(c) < 0x20U) {
                    throw std::invalid_argument("unescaped original JSON control character");
                }
                if (c != '\\') {
                    decoded += c;
                    continue;
                }
                if (position == json.size()) {
                    break;
                }
                const auto escaped = json[position++];
                switch (escaped) {
                case '"':
                case '\\':
                case '/':
                    decoded += escaped;
                    break;
                case 'b':
                    decoded += '\b';
                    break;
                case 'f':
                    decoded += '\f';
                    break;
                case 'n':
                    decoded += '\n';
                    break;
                case 'r':
                    decoded += '\r';
                    break;
                case 't':
                    decoded += '\t';
                    break;
                case 'u': {
                    auto code = hexCode();
                    if (code >= 0xD800U && code <= 0xDBFFU) {
                        if (json.compare(position, 2, "\\u") != 0) {
                            throw std::invalid_argument("unpaired original JSON surrogate");
                        }
                        position += 2;
                        const auto low = hexCode();
                        if (low < 0xDC00U || low > 0xDFFFU) {
                            throw std::invalid_argument("invalid original JSON surrogate");
                        }
                        code = 0x10000U + ((code - 0xD800U) << 10) + low - 0xDC00U;
                    } else if (code >= 0xDC00U && code <= 0xDFFFU) {
                        throw std::invalid_argument("unpaired original JSON surrogate");
                    }
                    if (code < 0x80U) {
                        decoded += static_cast<char>(code);
                    } else {
                        if (code >= 0x10000U) {
                            decoded += static_cast<char>(0xF0U | (code >> 18));
                            decoded += static_cast<char>(0x80U | ((code >> 12) & 0x3FU));
                        } else if (code >= 0x800U) {
                            decoded += static_cast<char>(0xE0U | (code >> 12));
                        } else {
                            decoded += static_cast<char>(0xC0U | (code >> 6));
                        }
                        if (code >= 0x800U) {
                            decoded += static_cast<char>(0x80U | ((code >> 6) & 0x3FU));
                        }
                        decoded += static_cast<char>(0x80U | (code & 0x3FU));
                    }
                    break;
                }
                default:
                    throw std::invalid_argument("invalid original JSON escape");
                }
            }
            throw std::invalid_argument("unterminated original JSON string");
        };
        expect('{');
        skipSpace();
        if (position < json.size() && json[position] != '}') {
            for (;;) {
                const auto key = readString();
                expect(':');
                skipSpace();
                std::string scalar;
                if (position < json.size() && json[position] == '"') {
                    appendJsonString(scalar, readString(), false);
                } else {
                    const auto begin = position;
                    while (position < json.size() && json[position] != ',' &&
                           json[position] != '}') {
                        ++position;
                    }
                    scalar = trimWhitespace(json.substr(begin, position - begin));
                    static const std::regex number{
                        R"(-?(0|[1-9][0-9]*)(\.[0-9]+)?([eE][+-]?[0-9]+)?)"};
                    if (scalar != "null" && scalar != "true" && scalar != "false" &&
                        !std::regex_match(scalar, number)) {
                        throw std::invalid_argument("original JSON value must be a finite scalar");
                    }
                }
                originals[key] = std::move(scalar);
                skipSpace();
                if (position == json.size() || json[position] != ',') {
                    break;
                }
                ++position;
            }
        }
        expect('}');
        skipSpace();
        if (position != json.size()) {
            throw std::invalid_argument("trailing original JSON content");
        }
        return originals;
    }

    void SsaImportPolicy::setOriginalValues(Values& row, const OriginalValues& originals) {
        if (originals.empty()) {
            row.erase("valores_originais");
            return;
        }
        std::string json = "{";
        for (const auto& [key, scalar] : originals) {
            if (json.size() > 1) {
                json += ',';
            }
            appendJsonString(json, key, false);
            json += ':';
            json += scalar;
        }
        row["valores_originais"] = json + '}';
    }

    bool SsaImportPolicy::numericOriginalEquals(const std::string& raw, const std::string& stored) {
        // Binary64 subnormals use exponents down to -324 in Python's str(float).
        const auto number = canonicalNumber(trimWhitespace(raw), 324);
        return !number.empty() && number == canonicalNumber(trimWhitespace(stored), 324);
    }

    std::string SsaImportPolicy::normalizeNumber(const std::string& value) {
        auto text = trimWhitespace(value);
        if (text.ends_with(".0")) {
            text.resize(text.size() - 2);
        }
        text.erase(std::remove_if(text.begin(), text.end(), ascii::isSpace), text.end());
        if (text.size() == 10 && text[4] == '-') {
            text.erase(4, 1);
        }
        if (text.size() != 9 || !std::ranges::all_of(text, ascii::isDigit)) {
            return {};
        }
        return text;
    }

    namespace {

        // Byte length of the Python whitespace character (str.isspace) at the start of text, or 0.
        std::size_t pythonSpaceLength(const std::string_view text) {
            const auto byte = static_cast<unsigned char>(text.front());
            if ((byte >= 0x09 && byte <= 0x0D) || (byte >= 0x1C && byte <= 0x20)) {
                return 1;
            }
            for (const std::string_view space :
                 {"\xC2\x85", "\xC2\xA0", "\xE1\x9A\x80", "\xE2\x80\xA8", "\xE2\x80\xA9",
                  "\xE2\x80\xAF", "\xE2\x81\x9F", "\xE3\x80\x80"}) {
                if (text.starts_with(space)) {
                    return space.size();
                }
            }
            // U+2000..U+200A
            const bool enSpaces = text.size() >= 3 && text[0] == '\xE2' && text[1] == '\x80' &&
                                  static_cast<unsigned char>(text[2]) <= 0x8A &&
                                  static_cast<unsigned char>(text[2]) >= 0x80;
            return enSpaces ? 3 : 0;
        }

    } // namespace

    std::string_view SsaImportPolicy::stripPythonWhitespace(const std::string_view value) {
        std::size_t begin = 0;
        while (begin < value.size()) {
            const auto length = pythonSpaceLength(value.substr(begin));
            if (length == 0) {
                break;
            }
            begin += length;
        }
        std::size_t end = begin;
        for (std::size_t index = begin; index < value.size();) {
            const auto length = pythonSpaceLength(value.substr(index));
            index += length == 0 ? 1 : length;
            if (length == 0) {
                end = index;
            }
        }
        return value.substr(begin, end - begin);
    }

    std::string SsaImportPolicy::normalizeStrictNumber(const std::string_view value) {
        auto text = stripPythonWhitespace(value);
        // strip_canonical_decimal_artifact: "202512345.0" (digits, '.', zeros only) keeps the
        // digits.
        if (const auto dot = text.find('.');
            dot != std::string_view::npos && dot > 0 && dot + 1 < text.size() &&
            std::ranges::all_of(text.substr(0, dot), ascii::isDigit) &&
            text.find_first_not_of('0', dot + 1) == std::string_view::npos) {
            text = text.substr(0, dot);
        }
        std::string digits;
        bool hadDash = false;
        for (std::size_t index = 0; index < text.size();) {
            if (ascii::isDigit(text[index])) {
                digits.push_back(text[index++]);
            } else if (text[index] == '-') {
                hadDash = true;
                ++index;
            } else if (const auto length = pythonSpaceLength(text.substr(index)); length != 0) {
                index += length;
            } else {
                return {};
            }
        }
        if (digits.size() != 9) {
            return {};
        }
        const auto year = std::stoi(digits.substr(0, 4));
        if (year < 1980 || year > 2050) {
            return {};
        }
        if (hadDash && digits.find_first_not_of(digits[4], 4) == std::string::npos) {
            return {};
        }
        return digits;
    }

    std::optional<std::string> SsaImportPolicy::normalizeIntegerCount(const std::string& value) {
        const auto text = trimWhitespace(value);
        long long parsed = 0;
        if (parseInteger(text, parsed)) {
            return std::to_string(parsed);
        }
        const auto folded = lowercase(text);
        if (folded == "inf" || folded == "+inf" || folded == "-inf" || folded == "infinity" ||
            folded == "+infinity" || folded == "-infinity") {
            return std::nullopt;
        }
        // Parse decimal text exactly: floating point rounds int64 boundaries and fractions.
        static const std::regex numeric{
            R"(^([+-]?)([0-9]*)(?:\.([0-9]*))?(?:[eE]([+-]?[0-9]+))?$)"};
        std::smatch match;
        if (!std::regex_match(text, match, numeric) ||
            (match[2].length() == 0 && match[3].length() == 0)) {
            return std::string{};
        }
        auto digits = match[2].str() + match[3].str();
        const auto first = digits.find_first_not_of('0');
        if (first == std::string::npos) {
            return std::string{"0"};
        }
        digits.erase(0, first);
        long long exponent = 0;
        if (match[4].matched) {
            auto power = match[4].str();
            if (power.front() == '+') {
                power.erase(0, 1);
            }
            if (!parseInteger(power, exponent)) {
                return std::nullopt;
            }
        }
        // Bound the exponent before subtraction, resizing or appending.
        const auto fraction = static_cast<long long>(match[3].length());
        if (exponent > fraction + 19 || exponent < -static_cast<long long>(digits.size())) {
            return std::nullopt;
        }
        const auto shift = exponent - fraction;
        if (shift < 0) {
            const auto removed = static_cast<std::size_t>(-shift);
            if (removed >= digits.size() ||
                digits.find_first_not_of('0', digits.size() - removed) != std::string::npos) {
                return std::nullopt;
            }
            digits.resize(digits.size() - removed);
        } else {
            if (digits.size() + static_cast<std::size_t>(shift) > 19) {
                return std::nullopt;
            }
            digits.append(static_cast<std::size_t>(shift), '0');
        }
        if (match[1] == "-") {
            digits.insert(digits.begin(), '-');
        }
        if (!parseInteger(digits, parsed)) {
            return std::nullopt;
        }
        return std::to_string(parsed);
    }

    SsaImportPolicy::ImportedRowIssue
    SsaImportPolicy::normalizeImportedCounts(Values& row, const bool hasReprogrammingColumn) {
        for (const auto* key :
             {"total_de_reprogramacoes", "numero_desvios", "num_reprogramacoes"}) {
            const auto entry = row.find(key);
            if (entry == row.end()) {
                continue;
            }
            auto count = normalizeIntegerCount(entry->second);
            if (!count) {
                return ImportedRowIssue::InvalidInteger;
            }
            if (count->empty()) {
                row.erase(entry);
            } else {
                entry->second = std::move(*count);
            }
        }
        if (hasReprogrammingColumn && !row.contains("num_reprogramacoes")) {
            if (const auto total = row.find("total_de_reprogramacoes"); total != row.end()) {
                row.emplace("num_reprogramacoes", total->second);
            }
        }
        return ImportedRowIssue::None;
    }

    std::string SsaImportPolicy::normalizeDateText(const std::string& value) {
        // Storage form: ISO input is kept as written, legacy dd/mm/yyyy becomes ISO. Equality
        // of two dates is decided by sameValue(), which compares canonical timestamps.
        const auto text = trimWhitespace(value);
        const auto normalized = normalizeSnapshotTimestamp(text);
        if (normalized.empty()) {
            return {};
        }
        const bool hasIsoDatePrefix = text.size() >= 10 && text[4] == '-' && text[7] == '-';
        const bool isIsoDate = text.size() == 10;
        const bool isIsoDateTime = text.size() == 19 && (text[10] == ' ' || text[10] == 'T');
        return hasIsoDatePrefix && (isIsoDate || isIsoDateTime) ? text : normalized;
    }

    std::string SsaImportPolicy::normalizeExceededTime(const std::string& value) {
        const auto original = trimWhitespace(value);
        std::string_view remaining{original};
        std::array<unsigned long long, 5> totals{}; // Years, months, days, hours, minutes.
        constexpr auto maximum = std::numeric_limits<unsigned long long>::max();
        const auto skipWhitespace = [](std::string_view text) {
            while (!text.empty()) {
                const auto size = whitespace_detail::leadingSpace(text);
                if (size == 0) {
                    break;
                }
                text.remove_prefix(size);
            }
            return text;
        };
        while (!remaining.empty()) {
            remaining = skipWhitespace(remaining);
            if (remaining.empty()) {
                break;
            }
            if (remaining.front() == ',' || remaining.front() == ':') {
                remaining.remove_prefix(1);
                continue;
            }
            if (!ascii::isDigit(remaining.front())) {
                return original;
            }
            unsigned long long amount = 0;
            while (!remaining.empty() && ascii::isDigit(remaining.front())) {
                const auto digit = static_cast<unsigned int>(remaining.front() - '0');
                if (amount > (maximum - digit) / 10) {
                    return original;
                }
                amount = amount * 10 + digit;
                remaining.remove_prefix(1);
            }
            remaining = skipWhitespace(remaining);
            if (remaining.empty()) {
                return original;
            }
            const auto unit = ascii::toLower(remaining.front());
            remaining.remove_prefix(1);
            std::size_t component = 0;
            bool bareMinute = false;
            switch (unit) {
            case 'a':
                component = 0;
                break;
            case 'd':
                component = 2;
                break;
            case 'h':
                component = 3;
                break;
            case 'm':
                component = 4;
                bareMinute = true;
                if (!remaining.empty()) {
                    const auto suffix = ascii::toLower(remaining.front());
                    if (suffix == 'i' || suffix == 'o') {
                        component = suffix == 'o' ? 1 : 4;
                        bareMinute = false;
                        remaining.remove_prefix(1);
                    }
                }
                break;
            default:
                return original;
            }
            // The boundary is checked before the optional whitespace/comma capture.
            if (!remaining.empty() && !ascii::isDigit(remaining.front()) &&
                remaining.front() != ',' && remaining.front() != ':' &&
                whitespace_detail::leadingSpace(remaining) == 0) {
                return original;
            }
            remaining = skipWhitespace(remaining);
            if (!remaining.empty() && remaining.front() == ',') {
                if (bareMinute) {
                    component = 1;
                }
                remaining.remove_prefix(1);
            }
            if (amount > maximum - totals[component]) {
                return original;
            }
            totals[component] += amount;
        }
        std::string result{"P"};
        constexpr std::array<char, 5> units{'Y', 'M', 'D', 'H', 'M'};
        for (std::size_t index = 0; index < totals.size(); ++index) {
            if (index == 3 && (totals[3] != 0 || totals[4] != 0)) {
                result += 'T';
            }
            if (totals[index] != 0) {
                result += std::to_string(totals[index]);
                result += units[index];
            }
        }
        return result == "P" ? original : result;
    }

    bool SsaImportPolicy::isUpsertDateColumn(const std::string_view key) {
        static constexpr std::array<std::string_view, 16> columns{"data_cadastro",
                                                                  "prazo_limite",
                                                                  "data_limite",
                                                                  "desde",
                                                                  "desde_1",
                                                                  "desde_2",
                                                                  "ate",
                                                                  "ate_1",
                                                                  "ate_2",
                                                                  "data_inicio_programada",
                                                                  "data_programacao",
                                                                  "data_inicio_reprogramada",
                                                                  "data_reprogramacao",
                                                                  "instalacao_estimada",
                                                                  "executado",
                                                                  "concluido"};
        return std::ranges::find(columns, key) != columns.end();
    }

    std::string SsaImportPolicy::normalizeUpsertDate(const std::string& value) {
        auto text = trimWhitespace(value);
        // Drop fractional seconds only when the entire suffix is a fraction, never junk.
        if (text.size() > 20 && text[19] == '.' &&
            std::ranges::all_of(std::string_view{text}.substr(20),
                                [](const char ch) { return ch >= '0' && ch <= '9'; })) {
            text.resize(19);
        }
        return normalizeSnapshotTimestamp(text);
    }

    std::string SsaImportPolicy::normalizeDateValue(const ColumnType type,
                                                    const std::string& value) {
        return type == ColumnType::DateTimeText ? normalizeSnapshotTimestamp(value)
                                                : normalizeDateText(value);
    }

    std::string SsaImportPolicy::normalizeSnapshotTimestamp(const std::string& value) {
        const auto timestamp = parseExactTimestamp(trimWhitespace(value));
        if (!timestamp) {
            return {};
        }
        std::array<char, 20> buffer{};
        std::snprintf(buffer.data(), buffer.size(), "%04d-%02d-%02d %02d:%02d:%02d",
                      timestamp->year, timestamp->month, timestamp->day, timestamp->hour,
                      timestamp->minute, timestamp->second);
        return buffer.data();
    }

    std::string SsaImportPolicy::normalizeFilenameTimestamp(const std::string& filename) {
        const auto timestamp = filenameTimestamp(filename);
        if (!timestamp) {
            return {};
        }
        std::array<char, 20> buffer{};
        std::snprintf(buffer.data(), buffer.size(), "%04d-%02d-%02d %02d:%02d:%02d",
                      timestamp->year, timestamp->month, timestamp->day, timestamp->hour,
                      timestamp->minute, timestamp->second);
        return buffer.data();
    }

    bool SsaImportPolicy::isTerminalStatus(const std::string& status) {
        return isTerminalStatusValue(status);
    }

    std::string SsaImportPolicy::precedenceKey(const Values& row) {
        const auto snapshot = snapshotKey(row);
        return snapshot ? *snapshot + snapshotTieKey(row) : std::string{};
    }

    SsaImportPolicy::ContentKey SsaImportPolicy::contentKey(const Values& row) {
        const auto canonical = canonicalRow(row);
        return {canonical.size(), canonicalJson(canonical)};
    }

    bool SsaImportPolicy::isOpenAfterTerminal(const Values& open, const Values& terminal) {
        if (isTerminalStatus(valueFor(open, "situacao")) ||
            !isTerminalStatus(valueFor(terminal, "situacao"))) {
            return false;
        }
        const auto openKey = precedenceKey(open);
        const auto terminalKey = precedenceKey(terminal);
        return !openKey.empty() && !terminalKey.empty() && openKey > terminalKey;
    }

    SsaImportPolicy::SourceProfile
    SsaImportPolicy::classifySourceProfile(const std::string& filename) {
        const auto normalized = lowercase(filename);
        if (normalized.find("executad") != std::string::npos) {
            return SourceProfile::Executadas;
        }
        if (normalized.find("derivad") != std::string::npos ||
            normalized.find("relacion") != std::string::npos) {
            return SourceProfile::DerivadasRelacionadas;
        }
        if (normalized.find("desvio") != std::string::npos) {
            return SourceProfile::Desvios;
        }
        return SourceProfile::Geral;
    }

    SsaImportPolicy::RowValidationIssue SsaImportPolicy::validateRow(const Values& row) {
        if (normalizeNumber(valueFor(row, "numero_ssa")).empty()) {
            return RowValidationIssue::InvalidNumber;
        }
        if (valueFor(row, "descricao_ssa").empty()) {
            return RowValidationIssue::MissingDescription;
        }
        const auto date = valueFor(row, "data_cadastro");
        const auto issueWeek = valueFor(row, "semana_cadastro");
        if (!issueWeek.empty() && !isValidWeek(issueWeek)) {
            return RowValidationIssue::MissingWeek;
        }
        if (date.empty()) {
            if (!isDateExemptStatus(valueFor(row, "situacao"))) {
                return RowValidationIssue::MissingDate;
            }
            if (issueWeek.empty()) {
                return RowValidationIssue::MissingWeek;
            }
        } else if (!parseExactTimestamp(date)) {
            return RowValidationIssue::InvalidDate;
        }
        for (const auto& [key, value] : row) {
            if (isDateField(key) && !valueFor(row, key).empty() && !parseExactTimestamp(value)) {
                return RowValidationIssue::InvalidDate;
            }
        }
        return RowValidationIssue::None;
    }

    void SsaImportPolicy::dropNullValues(Values& row) {
        for (auto entry = row.begin(); entry != row.end();) {
            auto& value = entry->second;
            value = trimWhitespace(value);
            // Python null sentinels; none is longer than four characters.
            const auto folded = value.size() <= 4 ? lowercase(value) : std::string{"x"};
            if (folded.empty() || folded == "<na>" || folded == "none" || folded == "nan" ||
                folded == "null" || folded == "n/a" || folded == "-") {
                entry = row.erase(entry);
            } else {
                ++entry;
            }
        }
    }

    SsaImportPolicy::ImportedRowIssue SsaImportPolicy::normalizeImportedRow(Values& row) {
        dropNullValues(row);
        auto number = normalizeNumber(valueFor(row, kSsaNumberColumnKey));
        if (number.empty()) {
            return ImportedRowIssue::InvalidNumber;
        }
        row[std::string{kSsaNumberColumnKey}] = std::move(number);
        if (const auto issue = normalizeImportedCounts(row, false);
            issue != ImportedRowIssue::None) {
            return issue;
        }
        // As the Python storage: an invalid derivada_de (normalize_strict) drops only that edge,
        // and an invalid related SSA keeps its text; neither rejects the row.
        if (const auto parent = row.find("derivada_de"); parent != row.end()) {
            if (auto reference = normalizeStrictNumber(parent->second); reference.empty()) {
                row.erase(parent);
            } else {
                parent->second = std::move(reference);
            }
        }
        for (auto& [key, value] : row) {
            if (key.starts_with("numero_ssa_relacionada_")) {
                if (auto reference = normalizeNumber(value); !reference.empty()) {
                    value = std::move(reference);
                }
            }
        }
        long long parsed = 0;
        for (const auto& [key, value] : row) {
            const auto* column = ColumnCatalog::find(key);
            if (column != nullptr && column->type == ColumnType::Integer && !value.empty() &&
                !parseInteger(value, parsed)) {
                return ImportedRowIssue::InvalidInteger;
            }
        }
        return ImportedRowIssue::None;
    }

    bool SsaImportPolicy::parseInteger(const std::string_view value, long long& parsed) {
        const auto* end = value.data() + value.size();
        const auto [ptr, ec] = std::from_chars(value.data(), end, parsed);
        return ec == std::errc{} && ptr == end;
    }

    bool SsaImportPolicy::isValidRow(const Values& row) {
        return validateRow(row) == RowValidationIssue::None;
    }

    SsaImportPolicy::MergeResult SsaImportPolicy::merge(const Values& existing,
                                                        const Values& incoming) {
        if (existing.empty()) {
            return {incoming, !incoming.empty()};
        }
        auto existingSnapshot = snapshotKey(existing);
        auto incomingSnapshot = snapshotKey(incoming);
        if (existingSnapshot && incomingSnapshot && *existingSnapshot == *incomingSnapshot) {
            *existingSnapshot += snapshotTieKey(existing);
            *incomingSnapshot += snapshotTieKey(incoming);
        }
        const bool existingTerminal = isTerminalStatus(valueFor(existing, "situacao"));
        const bool incomingTerminal = isTerminalStatus(valueFor(incoming, "situacao"));
        const bool openAfterTerminal =
            isOpenAfterTerminal(incoming, existing) || isOpenAfterTerminal(existing, incoming);
        // Python parity: a row without a report date never wins over a dated one, except a
        // terminal row over an open one; a dated row (or a tie without dates) updates an
        // undated one. Never a conflict.
        if (!incomingSnapshot && existingSnapshot) {
            if (!incomingTerminal || existingTerminal) {
                return {existing, false};
            }
            incomingSnapshot = ""; // sorts before any date: the older-terminal path below
        }
        if (!existingSnapshot) {
            existingSnapshot = "";
            incomingSnapshot = incomingSnapshot.value_or("0");
        }
        // A terminal row (STE/SCA) never reopens and wins whole over any open row, whatever the
        // dates, so the result does not depend on read order. An equal snapshot still runs
        // the content check below: two sources describing the same instant must agree.
        if (existingTerminal && *incomingSnapshot != *existingSnapshot) {
            return {.values = existing, .openAfterTerminal = openAfterTerminal};
        }
        const bool terminalPromotion = incomingTerminal && !existingTerminal;
        if (*incomingSnapshot < *existingSnapshot && !terminalPromotion) {
            return {existing, false};
        }

        auto merged = existing;
        const bool equalSnapshot = *incomingSnapshot == *existingSnapshot;
        bool incomingWins = !equalSnapshot;
        bool repeatDiscarded = false;
        std::string firstDifference;
        if (equalSnapshot) {
            // Python parity: rows of equal precedence are resolved by content, never rejected.
            // The winner's values overwrite; the loser only fills empty fields. `situacao`
            // changes only by terminal promotion, which also makes the incoming row win.
            const auto existingContent = canonicalRow(existing);
            const auto incomingContent = canonicalRow(incoming);
            const bool identical = existingContent == incomingContent;
            incomingWins =
                !identical && (terminalPromotion || contentBeats(incomingContent, existingContent));
            for (const auto& [key, value] : incoming) {
                if (key == "valores_originais") {
                    continue;
                }
                const auto normalized = trimWhitespace(value);
                if (normalized.empty()) {
                    continue;
                }
                const auto current = valueFor(existing, key);
                if (current.empty()) {
                    merged[key] = normalized;
                    continue;
                }
                if (sameValue(key, normalized, current)) {
                    continue; // equal after canonical comparison: keep the stored spelling
                }
                if (key == "situacao") {
                    // The winning row carries its state; a terminal promotion always wins.
                    if (terminalPromotion || incomingWins) {
                        merged[key] = normalized;
                    }
                    continue;
                }
                if (!isMetadataField(key) && (firstDifference.empty() || key < firstDifference)) {
                    firstDifference = key; // smallest key: stable across hash-map order
                }
                if (incomingWins) {
                    merged[key] = normalized;
                }
            }
            // Journal every repeat whose business fields differ, whichever row won.
            repeatDiscarded = !identical && !firstDifference.empty();
        } else {
            for (const auto& [key, value] : incoming) {
                if (key == "valores_originais") {
                    continue;
                }
                const auto normalized = trimWhitespace(value);
                if (normalized.empty()) {
                    continue;
                }
                if (sameValue(key, normalized, valueFor(existing, key))) {
                    continue; // same value in another spelling: keep the stored one
                }
                merged[key] = normalized;
            }
        }
        if (existingTerminal) {
            // Frozen, but a differing repeat of the same instant is still journaled.
            return {existing, false, false, std::move(firstDifference), repeatDiscarded};
        }
        const bool changed = differsInPersistedValues(merged, existing);
        if (changed) {
            const auto existingOriginals = originalValues(existing);
            const auto incomingOriginals = originalValues(incoming);
            OriginalValues originals;
            // Sources in precedence/content order; the newest matching field owns its original.
            const std::array sources = incomingWins
                                           ? std::array{std::pair{&incoming, &incomingOriginals},
                                                        std::pair{&existing, &existingOriginals}}
                                           : std::array{std::pair{&existing, &existingOriginals},
                                                        std::pair{&incoming, &incomingOriginals}};
            auto keys = existingOriginals;
            keys.insert(incomingOriginals.begin(), incomingOriginals.end());
            for (const auto& [key, ignored] : keys) {
                if (!merged.contains(key) && !ColumnCatalog::contains(key)) {
                    continue;
                }
                const auto finalValue = valueFor(merged, key);
                for (const auto& [source, raw] : sources) {
                    if (!source->contains(key) && !ColumnCatalog::contains(key)) {
                        continue;
                    }
                    const auto original = raw->find(key);
                    const auto sourceValue = valueFor(*source, key);
                    const bool matches = finalValue.empty()
                                             ? sourceValue.empty() && original != raw->end()
                                             : sameValue(key, finalValue, sourceValue);
                    if (matches) {
                        if (original != raw->end()) {
                            originals.emplace(*original);
                        }
                        break;
                    }
                }
            }
            setOriginalValues(merged, originals);
        }
        return {merged,
                changed,
                false,
                std::move(firstDifference),
                repeatDiscarded,
                changed && !differsInPersistedValues(merged, existing, true),
                openAfterTerminal};
    }

    std::string SsaImportPolicy::describeConflict(const Values& existing, const Values& incoming,
                                                  const MergeResult& result) {
        constexpr std::size_t kMaxValueLength = 60;
        const auto quoted = [](const Values& values, const std::string_view key,
                               const bool clip = true) {
            auto value = valueFor(values, key);
            if (clip && value.size() > kMaxValueLength) {
                value.resize(kMaxValueLength);
                value += "...";
            }
            return "\"" + value + "\"";
        };
        const std::string field = result.openAfterTerminal ? "situacao" : result.conflictField;
        auto text = std::string{result.openAfterTerminal ? "Import open row newer than terminal: "
                                : result.conflict ? "Import conflict: "
                                                  : "Import repeated SSA, resolved by content: "} +
                    "ssa=" + valueFor(incoming, "numero_ssa") + " field=" + field +
                    " existing=" + quoted(existing, field) +
                    " incoming=" + quoted(incoming, field) +
                    " existing_file=" + quoted(existing, "arquivo_origem", false) +
                    " incoming_file=" + quoted(incoming, "arquivo_origem", false);
        if (result.openAfterTerminal) {
            text += " existing_date=" + quoted(existing, "data_planilha", false) +
                    " incoming_date=" + quoted(incoming, "data_planilha", false);
        }
        return text;
    }

} // namespace ssa::domain
