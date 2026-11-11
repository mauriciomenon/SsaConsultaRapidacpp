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

        // Python extractor present(): only empty text is absent.
        bool isPresent(const std::string_view text) {
            return !SsaImportPolicy::stripPythonWhitespace(text).empty();
        }

        // Python _HIERARCHICAL_SEQUENCE_RE "stem #N", on stripped text: the stem has at
        // least two characters and is separated from '#' by whitespace.
        std::pair<std::string, std::string_view> sequenceLabel(const std::string_view text) {
            const auto digits = text.find_last_not_of("0123456789");
            if (digits == std::string_view::npos || digits + 1 == text.size() ||
                text[digits + 1] == '0') {
                return {};
            }
            const auto order = text.substr(digits + 1);
            auto head = SsaImportPolicy::stripPythonWhitespace(text.substr(0, digits + 1));
            if (head.empty() || head.back() != '#') {
                return {};
            }
            head.remove_suffix(1);
            const auto stem = SsaImportPolicy::stripPythonWhitespace(head);
            const auto characters = std::ranges::count_if(stem, [](const char byte) {
                return (static_cast<unsigned char>(byte) & 0xC0U) != 0x80U;
            });
            if (stem.size() == head.size() || characters < 2 ||
                stem.find('\n') != std::string_view::npos) {
                return {};
            }
            return {std::string{stem}, order};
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
                                 Texts texts, Texts foldedTexts,
                                 std::set<std::string, std::less<>> textualKeys) {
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
            // ASCII letter test for domain-only callers; the mapper supplies Unicode metadata.
            // Only marker columns read it; the ASCII fold waits for a group with children.
            for (const auto marker : kSsaEventMarkerColumns) {
                const auto text = texts.find(marker);
                if (text != texts.end() && std::ranges::any_of(text->second, ascii::isAlpha)) {
                    textualKeys.emplace(marker);
                }
            }
            group_.push_back(
                {sourceRow, std::move(texts), std::move(foldedTexts), std::move(textualKeys)});
        }
    }

    void SsaEventCapture::closeGroup() {
        if (group_.empty()) {
            return;
        }
        std::map<std::string, std::vector<bool>> masks;
        std::vector<bool> knownChildren(group_.size(), false);
        for (const auto marker : kSsaEventMarkerColumns) {
            bool firstParent = false;
            bool textualParent = false;
            bool textualChild = false;
            for (std::size_t index = 0; index < group_.size(); ++index) {
                const auto label = group_[index].texts.find(marker);
                if (label == group_[index].texts.end()) {
                    continue;
                }
                const bool textual = group_[index].textualKeys.contains(marker);
                if (index == 0) {
                    firstParent = sequenceLabel(label->second).second == "1";
                    textualParent = textual;
                } else {
                    textualChild = textualChild || textual;
                }
            }
            if (!firstParent && !(textualParent && textualChild)) {
                continue;
            }
            auto& mask = masks[std::string{marker}];
            mask.resize(group_.size());
            for (std::size_t index = 0; index < group_.size(); ++index) {
                mask[index] = group_[index].texts.contains(marker);
                if (index > 0) {
                    knownChildren[index] = knownChildren[index] || mask[index];
                }
            }
        }
        // Structural markers: a #1 parent and a remaining #2 child with the same
        // casefolded stem. A second owner or a related unnumbered tail is ambiguous.
        // A group without children has no #2 child, so only marker events can come from it.
        const bool hasChildren = group_.size() > 1;
        for (std::size_t index = 0; hasChildren && index < group_.size(); ++index) {
            auto& row = group_[index];
            for (const auto& [key, text] : row.texts) {
                if (!row.foldedTexts.contains(key)) {
                    auto folded = text;
                    std::ranges::transform(folded, folded.begin(), ascii::toLower);
                    row.foldedTexts.emplace(key, std::move(folded));
                }
            }
        }
        std::string owner;
        const Texts noChildLabels;
        for (const auto& [key, label] : hasChildren ? group_.front().foldedTexts : noChildLabels) {
            if (std::ranges::find(kSsaEventMarkerColumns, key) != kSsaEventMarkerColumns.end()) {
                continue;
            }
            const auto [stem, order] = sequenceLabel(label);
            if (order != "1") {
                continue;
            }
            bool qualified = false;
            for (std::size_t index = 1; index < group_.size(); ++index) {
                const auto child = group_[index].foldedTexts.find(key);
                if (!knownChildren[index] && child != group_[index].foldedTexts.end()) {
                    const auto sequence = sequenceLabel(child->second);
                    qualified = qualified || (sequence.first == stem && sequence.second == "2");
                }
            }
            if (!qualified) {
                continue;
            }
            if (!owner.empty()) {
                std::string message{"AMBIGUOUS_HIERARCHICAL_MARKERS: "};
                message.append(owner).append(", ").append(key);
                throw std::invalid_argument(message);
            }
            owner = key;
            auto& mask = masks[key];
            mask.resize(group_.size());
            for (std::size_t index = 0; index < group_.size(); ++index) {
                const auto value = group_[index].foldedTexts.find(key);
                if (value == group_[index].foldedTexts.end()) {
                    continue;
                }
                const auto sequence = sequenceLabel(value->second);
                mask[index] = sequence.first == stem && !sequence.second.empty();
                if (!mask[index] &&
                    (value->second == stem || value->second.starts_with(stem + ' '))) {
                    throw std::invalid_argument("AMBIGUOUS_HIERARCHICAL_TAIL: " + key);
                }
            }
        }
        for (const auto& [marker, mask] : masks) {
            long long order = 0;
            for (std::size_t index = 0; index < group_.size(); ++index) {
                const auto& row = group_[index];
                if (!mask[index]) {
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
