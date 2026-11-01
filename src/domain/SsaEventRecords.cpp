#include "domain/SsaEventRecords.h"

#include "domain/AsciiText.h"
#include "domain/SsaImportPolicy.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace ssa::domain {

    namespace {

        // Python extractor present(): text that is not a null spelling.
        bool isPresent(const std::string_view text) {
            std::string folded{text};
            std::ranges::transform(folded, folded.begin(), ascii::toLower);
            return folded != "" && folded != "<na>" && folded != "none" && folded != "nan" &&
                   folded != "null";
        }

        // shortcut: ASCII letters only, while Python [^\W\d_] is any Unicode letter; every
        // report label has an ASCII letter. Decode UTF-8 here if a non-Latin label shows up.
        bool isTextual(const std::string_view text) {
            return std::ranges::any_of(text, ascii::isAlpha);
        }

        // Python _SEQUENCE_MARKER_RE "stem #N" with N == 1, on stripped text: the stem has at
        // least two characters and is separated from '#' by whitespace.
        bool isFirstSequenceLabel(const std::string_view text) {
            if (text.size() < 2 || text.back() != '1' || ascii::isDigit(text[text.size() - 2])) {
                return false;
            }
            auto head = SsaImportPolicy::stripPythonWhitespace(text.substr(0, text.size() - 1));
            if (head.empty() || head.back() != '#') {
                return false;
            }
            head.remove_suffix(1);
            const auto stem = SsaImportPolicy::stripPythonWhitespace(head);
            const auto characters = std::ranges::count_if(stem, [](const char byte) {
                return (static_cast<unsigned char>(byte) & 0xC0U) != 0x80U;
            });
            return stem.size() != head.size() && characters >= 2;
        }

        // pd.to_numeric(errors="coerce").astype("Int64").astype("string") of one SSA number.
        std::optional<std::string> parentNumber(const std::string_view text) {
            double value = 0;
            const auto* end = text.data() + text.size();
            const auto [parsed, error] = std::from_chars(text.data(), end, value);
            if (error != std::errc{} || parsed != end || std::isnan(value)) {
                return std::nullopt;
            }
            if (std::abs(value) >= 0x1p63 || value != std::trunc(value)) {
                throw std::invalid_argument("hierarchical report SSA number is not an integer: " +
                                            std::string{text});
            }
            return std::to_string(static_cast<long long>(value));
        }

        void appendUnicodeEscape(std::string& out, const unsigned int unit) {
            static constexpr std::string_view hex = "0123456789abcdef";
            out += "\\u";
            for (int shift = 12; shift >= 0; shift -= 4) {
                out += hex[(unit >> static_cast<unsigned int>(shift)) & 0xFU];
            }
        }

        long long snapshotDigits(const std::string_view value) {
            long long digits = 0;
            for (const char character : value) {
                if (ascii::isDigit(character)) {
                    digits = (digits * 10) + (character - '0');
                }
            }
            return digits;
        }

        bool isStrictSnapshot(const std::string_view value) {
            static constexpr std::string_view pattern = "dddd-dd-ddTdd:dd:dd";
            return value.size() == pattern.size() &&
                   std::ranges::equal(value, pattern, [](const char actual, const char wanted) {
                       return wanted == 'd' ? ascii::isDigit(actual) : actual == wanted;
                   });
        }

    } // namespace

    void SsaEventCapture::addRow(const std::string_view sheet, const long long sourceRow,
                                 Texts texts) {
        std::erase_if(texts, [](const auto& entry) { return !isPresent(entry.second); });
        if (sheet != sheet_) {
            closeGroup();
            sheet_ = sheet;
            parent_.reset();
        }
        const auto number = texts.find("numero_ssa");
        if (number != texts.end() || texts.contains("descricao_ssa")) {
            // An identity row opens a group; its children are the rows without identity.
            closeGroup();
            parent_ = number == texts.end() ? std::nullopt : parentNumber(number->second);
        }
        if (parent_) {
            texts.erase("descricao_ssa");
            texts.erase("numero_ssa");
            group_.push_back({sourceRow, std::move(texts)});
        }
    }

    void SsaEventCapture::closeGroup() {
        for (const auto marker : kSsaEventMarkerColumns) {
            bool firstParent = false;
            bool textualParent = false;
            bool textualChild = false;
            for (std::size_t index = 0; index < group_.size(); ++index) {
                const auto label = group_[index].texts.find(marker);
                if (label == group_[index].texts.end()) {
                    continue;
                }
                const bool textual = isTextual(label->second);
                if (index == 0) {
                    firstParent = isFirstSequenceLabel(label->second);
                    textualParent = textual;
                } else {
                    textualChild = textualChild || textual;
                }
            }
            if (!firstParent && !(textualParent && textualChild)) {
                continue;
            }
            long long order = 0;
            for (std::size_t index = 0; index < group_.size(); ++index) {
                const auto& row = group_[index];
                if (!row.texts.contains(marker)) {
                    continue;
                }
                if (index > 0) {
                    auto& keys = childKeys_[marker];
                    for (const auto& [key, text] : row.texts) {
                        keys.emplace(key);
                    }
                }
                events_.push_back({marker, *parent_, ++order, sheet_, row.sourceRow, row.texts});
            }
        }
        group_.clear();
    }

    std::vector<SsaEventRecord> SsaEventCapture::finish(const SsaEventFile& file) {
        closeGroup();
        std::vector<SsaEventRecord> records;
        records.reserve(events_.size());
        for (auto& event : events_) {
            const auto& label = event.texts.find(event.recordType)->second;
            const auto childKeys = childKeys_.find(event.recordType);
            std::map<std::string, std::optional<std::string>> payload;
            if (childKeys == childKeys_.end()) {
                payload.emplace(event.recordType, label);
            } else {
                for (const auto& key : childKeys->second) {
                    const auto text = event.texts.find(key);
                    payload.emplace(key, text == event.texts.end()
                                             ? std::nullopt
                                             : std::optional<std::string>{text->second});
                }
            }
            records.push_back(
                {.numeroSsa = std::move(event.numeroSsa),
                 .recordType = std::string{event.recordType},
                 .recordOrder = event.recordOrder,
                 .recordLabel = label,
                 .payloadJson = pythonJsonObject(payload),
                 .arquivoOrigem = file.arquivoOrigem,
                 .dataPlanilha = file.dataPlanilha,
                 .dataArquivoOrigem = file.dataArquivoOrigem,
                 .sourceSheet = std::string{SsaImportPolicy::stripPythonWhitespace(event.sheet)},
                 .sourceRow = event.sourceRow});
        }
        *this = {};
        return records;
    }

    void appendPythonJsonString(std::string& out, const std::string_view text) {
        out += '"';
        for (std::size_t index = 0; index < text.size();) {
            const auto lead = static_cast<unsigned char>(text[index]);
            const std::size_t length = lead < 0x80U ? 1 : lead < 0xE0U ? 2 : lead < 0xF0U ? 3 : 4;
            unsigned int point = length == 1   ? lead
                                 : length == 2 ? lead & 0x1FU
                                 : length == 3 ? lead & 0x0FU
                                               : lead & 0x07U;
            for (std::size_t next = 1; next < length && index + next < text.size(); ++next) {
                point = (point << 6U) | (static_cast<unsigned char>(text[index + next]) & 0x3FU);
            }
            index += length;
            switch (point) {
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
                if (point >= 0x20U && point < 0x7FU) {
                    out += static_cast<char>(point);
                } else if (point > 0xFFFFU) {
                    point -= 0x10000U;
                    appendUnicodeEscape(out, 0xD800U | (point >> 10U));
                    appendUnicodeEscape(out, 0xDC00U | (point & 0x3FFU));
                } else {
                    appendUnicodeEscape(out, point);
                }
            }
        }
        out += '"';
    }

    std::string pythonJsonObject(const std::map<std::string, std::optional<std::string>>& entries) {
        std::string json = "{";
        for (const auto& [key, value] : entries) {
            if (json.size() > 1) {
                json += ',';
            }
            appendPythonJsonString(json, key);
            json += ':';
            if (value) {
                appendPythonJsonString(json, *value);
            } else {
                json += "null";
            }
        }
        json += '}';
        return json;
    }

    bool SsaEventRecordSet::KeyLess::operator()(const SsaEventRecord& left,
                                                const SsaEventRecord& right) const {
        return std::tie(left.numeroSsa, left.recordType, left.recordOrder, left.payloadJson) <
               std::tie(right.numeroSsa, right.recordType, right.recordOrder, right.payloadJson);
    }

    bool SsaEventRecordSet::ranksBefore(const SsaEventRecord& left, const SsaEventRecord& right) {
        const auto leftSnapshot = -snapshotDigits(left.dataPlanilha);
        const auto rightSnapshot = -snapshotDigits(right.dataPlanilha);
        return std::tie(leftSnapshot, left.arquivoOrigem, left.sourceSheet, left.sourceRow,
                        left.recordLabel, left.dataArquivoOrigem) <
               std::tie(rightSnapshot, right.arquivoOrigem, right.sourceSheet, right.sourceRow,
                        right.recordLabel, right.dataArquivoOrigem);
    }

    void SsaEventRecordSet::add(SsaEventRecord record) {
        const auto number = SsaImportPolicy::normalizeStrictNumber(record.numeroSsa);
        if (number.empty() ||
            (!record.dataPlanilha.empty() && !isStrictSnapshot(record.dataPlanilha))) {
            if (error_.empty()) {
                error_ = "invalid hierarchical event numero_ssa=" + record.numeroSsa +
                         " data_planilha=" + record.dataPlanilha + " file=" + record.arquivoOrigem +
                         " row=" + std::to_string(record.sourceRow);
            }
            return;
        }
        record.numeroSsa = number;
        const auto found = records_.find(record);
        if (found == records_.end()) {
            records_.insert(std::move(record));
        } else if (ranksBefore(record, *found)) {
            records_.insert(records_.erase(found), std::move(record));
        }
    }

} // namespace ssa::domain
