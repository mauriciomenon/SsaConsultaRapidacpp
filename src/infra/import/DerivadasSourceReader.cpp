// Implementation of DerivadasSourceReader: header matching, edge validation and the visual
// layout reading of derivadas workbooks.

#include "infra/import/DerivadasSourceReader.h"

#include "domain/SsaImportPolicy.h"
#include "infra/import/ImportPathValidation.h"
#include "infra/import/SourceFileCapture.h"
#include "infra/import/SpreadsheetTable.h"
#include "infra/import/XlsxWorkbookReader.h"

#include "qt/FilesystemPath.h"

#include <QDebug>
#include <QString>

#include <algorithm>
#include <array>
#include <fstream>
#include <map>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <string_view>
#include <system_error>
#include <utility>

namespace ssa::infra::importing {

    namespace {

        namespace derivation = domain::derivation;
        using Rows = std::vector<std::vector<std::string>>;

        // Python SHEET_*_ALIASES, already normalized, in priority order.
        constexpr std::array<std::string_view, 5> kParentAliases{"parent", "ssamae", "ssapai",
                                                                 "numerossamae", "numeromae"};
        constexpr std::array<std::string_view, 6> kChildAliases{
            "child", "ssafilha", "ssaderivada", "numerossafilha", "numerofilha", "numerossa"};
        constexpr std::array<std::string_view, 6> kLabelAliases{
            "relacao", "tiporelacao", "relation", "label", "descricaorelacao", "relationrawlabel"};
        // Python SPECIAL_SHEET_HEADER_ROW_INDEX: the visual layout has a title row first.
        constexpr std::size_t kVisualHeaderRow = 1;

        void throwIfCanceled(const std::stop_token& stopToken) {
            if (stopToken.stop_requested()) {
                throw std::system_error(std::make_error_code(std::errc::operation_canceled));
            }
        }

        // Python _normalize_sheet_column_name: strip, casefold, NFKD without combining marks,
        // letters and digits only.
        std::string normalizedHeader(const std::string& value) {
            const auto stripped = domain::SsaImportPolicy::stripPythonWhitespace(value);
            const auto decomposed =
                QString::fromUtf8(stripped.data(), static_cast<qsizetype>(stripped.size()))
                    .toCaseFolded()
                    .normalized(QString::NormalizationForm_KD);
            QString normalized;
            normalized.reserve(decomposed.size());
            for (const auto character : decomposed) {
                if (character.combiningClass() == 0 && character.isLetterOrNumber()) {
                    normalized.append(character);
                }
            }
            return normalized.toUtf8().toStdString();
        }

        // Python _clean_relation_label. Only an empty label is null (P16): "nan" or "None" typed
        // in the sheet are the user's text, not a missing value.
        std::optional<std::string> relationLabel(const std::string& value) {
            const auto text = domain::SsaImportPolicy::stripPythonWhitespace(value);
            if (text.empty()) {
                return std::nullopt;
            }
            return std::string{text};
        }

        std::string cell(const std::vector<std::string>& row, const std::size_t index) {
            return index < row.size() ? row[index] : std::string{};
        }

        // pandas drops the trailing rows without any value of a sheet.
        std::span<const std::vector<std::string>> withoutTrailingEmptyRows(const Rows& rows) {
            auto end = rows.size();
            while (end > 0 && std::ranges::all_of(rows[end - 1], &std::string::empty)) {
                --end;
            }
            return std::span{rows}.first(end);
        }

        // Python _resolve_sheet_column_name: the exact name, then the normalized name, then the
        // first alias present (the first column wins a normalized name).
        std::optional<std::size_t> resolveColumn(const std::vector<std::string>& header,
                                                 const std::string_view requested,
                                                 const std::span<const std::string_view> aliases) {
            if (const auto exact = std::ranges::find(header, requested); exact != header.end()) {
                return static_cast<std::size_t>(exact - header.begin());
            }
            std::map<std::string, std::size_t, std::less<>> byName;
            for (std::size_t index = 0; index < header.size(); ++index) {
                if (auto key = normalizedHeader(header[index]); !key.empty()) {
                    byName.try_emplace(std::move(key), index);
                }
            }
            if (const auto found = byName.find(normalizedHeader(std::string{requested}));
                found != byName.end()) {
                return found->second;
            }
            for (const auto alias : aliases) {
                if (const auto found = byName.find(alias); found != byName.end()) {
                    return found->second;
                }
            }
            return std::nullopt;
        }

        // One file's edges: invalid rows and self-loops are skipped, a repeated pair keeps
        // its first row.
        class FileEdges final {
          public:
            // `where` names the row; a dropped edge is kept as text for the warning log.
            void add(const std::string& parentValue, const std::string& childValue,
                     std::optional<std::string> label, const std::string& where) {
                auto parent = domain::SsaImportPolicy::normalizeStrictNumber(parentValue);
                auto child = domain::SsaImportPolicy::normalizeStrictNumber(childValue);
                const char* reason = parent.empty()    ? "pai invalido"
                                     : child.empty()   ? "filho invalido"
                                     : parent == child ? "aponta para si"
                                                       : nullptr;
                if (reason != nullptr) {
                    dropped_.push_back(where + ": pai='" + parentValue + "' filho='" + childValue +
                                       "' (" + reason + ")");
                    return;
                }
                if (!seen_.emplace(parent, child).second) {
                    return;
                }
                edges_.push_back(
                    {std::move(parent), std::move(child), std::string{derivation::kSourceSheet},
                     derivation::kSourceFlagSheet, derivation::kRelationSheet, std::move(label)});
            }

            void moveInto(DerivadasSourceResult& result) {
                result.edges = std::move(edges_);
                result.droppedEdges = std::move(dropped_);
            }

          private:
            std::set<std::pair<std::string, std::string>> seen_;
            std::vector<derivation::SourceEdge> edges_;
            std::vector<std::string> dropped_;
        };

        std::string rowLabel(const SpreadsheetTable& table, const std::size_t index) {
            auto label =
                "linha " + std::to_string(table.firstRowNumber + static_cast<long long>(index));
            return table.sheetName.empty() ? label : "aba " + table.sheetName + " " + label;
        }

        // Python collect_sheet_edges, standard path: header row 0 of every sheet.
        DerivadasSourceResult readStandardSheets(const std::vector<SpreadsheetTable>& tables,
                                                 const std::stop_token& stopToken) {
            DerivadasSourceResult result{DerivadasSourceStatus::Succeeded};
            FileEdges edges;
            for (const auto& table : tables) {
                throwIfCanceled(stopToken);
                const auto rows = withoutTrailingEmptyRows(table.rows);
                if (rows.size() <= 1) {
                    continue;
                }
                const auto& header = rows.front();
                const auto parent = resolveColumn(header, "parent_ssa", kParentAliases);
                const auto child = resolveColumn(header, "child_ssa", kChildAliases);
                if (!parent || !child) {
                    result.missingColumns = true;
                    continue;
                }
                const auto label = resolveColumn(header, "relation_label", kLabelAliases);
                for (std::size_t index = 1; index < rows.size(); ++index) {
                    throwIfCanceled(stopToken);
                    const auto& row = rows[index];
                    edges.add(cell(row, *parent), cell(row, *child),
                              label ? relationLabel(cell(row, *label)) : std::nullopt,
                              rowLabel(table, index));
                }
            }
            edges.moveInto(result);
            result.parseEvidence = !result.edges.empty();
            return result;
        }

        struct VisualGroup {
            std::size_t child = 0;
            std::size_t relation = 0;
            std::size_t parent = 0;
        };

        // Python _collect_special_visual_sheet_edges: per "Relacao" column of header row 1, the
        // child is the nearest "Numero da SSA" on the left and the parent the nearest on the
        // right. nullopt when no sheet has this layout.
        std::optional<DerivadasSourceResult>
        readVisualSheets(const std::vector<SpreadsheetTable>& tables,
                         const std::stop_token& stopToken) {
            DerivadasSourceResult result{DerivadasSourceStatus::Succeeded};
            FileEdges edges;
            bool detected = false;
            for (const auto& table : tables) {
                throwIfCanceled(stopToken);
                const auto rows = withoutTrailingEmptyRows(table.rows);
                if (rows.size() <= kVisualHeaderRow) {
                    continue;
                }
                std::vector<std::string> headers;
                std::ranges::transform(rows[kVisualHeaderRow], std::back_inserter(headers),
                                       normalizedHeader);
                std::vector<VisualGroup> groups;
                for (std::size_t relation = 0; relation < headers.size(); ++relation) {
                    if (headers[relation] != "relacao") {
                        continue;
                    }
                    const auto isNumber = [](const std::string& name) {
                        return name == "numerodassa";
                    };
                    const auto left = std::ranges::find_if(
                        headers.rbegin() + static_cast<std::ptrdiff_t>(headers.size() - relation),
                        headers.rend(), isNumber);
                    const auto right = std::ranges::find_if(
                        headers.begin() + static_cast<std::ptrdiff_t>(relation) + 1, headers.end(),
                        isNumber);
                    if (left == headers.rend() || right == headers.end()) {
                        result.missingColumns = true;
                        continue;
                    }
                    groups.push_back({static_cast<std::size_t>(headers.rend() - left) - 1, relation,
                                      static_cast<std::size_t>(right - headers.begin())});
                }
                if (groups.empty()) {
                    continue;
                }
                detected = true;
                for (std::size_t index = kVisualHeaderRow + 1; index < rows.size(); ++index) {
                    throwIfCanceled(stopToken);
                    const auto& row = rows[index];
                    for (const auto& group : groups) {
                        const auto parentValue = cell(row, group.parent);
                        auto label = relationLabel(cell(row, group.relation));
                        // Context rows carry only the child SSA: informational, not invalid.
                        if (!label &&
                            domain::SsaImportPolicy::normalizeStrictNumber(parentValue).empty()) {
                            continue;
                        }
                        edges.add(parentValue, cell(row, group.child), std::move(label),
                                  rowLabel(table, index));
                    }
                }
            }
            if (!detected) {
                return std::nullopt;
            }
            edges.moveInto(result);
            result.parseEvidence = true;
            return result;
        }

        DerivadasSourceResult parseTables(const std::vector<SpreadsheetTable>& tables,
                                          const bool visualLayoutAllowed,
                                          const std::stop_token& stopToken) {
            auto result = readStandardSheets(tables, stopToken);
            if (visualLayoutAllowed && result.edges.empty() && result.missingColumns) {
                if (auto visual = readVisualSheets(tables, stopToken)) {
                    return std::move(*visual);
                }
            }
            return result;
        }

        std::optional<std::vector<std::string>>
        parseDelimitedLine(const std::string& line, const char delimiter,
                           const std::stop_token& stopToken,
                           const std::function<void()>& afterFirstParsingChunk) {
            std::vector<std::string> fields;
            std::string field;
            bool quoted = false;
            for (std::size_t index = 0; index < line.size(); ++index) {
                if ((index & 4095U) == 0U) {
                    if (index == 4096U && afterFirstParsingChunk) {
                        afterFirstParsingChunk();
                    }
                    throwIfCanceled(stopToken);
                }
                const char ch = line[index];
                if (ch == '"') {
                    if (quoted && index + 1 < line.size() && line[index + 1] == '"') {
                        field.push_back('"');
                        ++index;
                    } else {
                        quoted = !quoted;
                    }
                    continue;
                }
                if (ch == delimiter && !quoted) {
                    fields.push_back(std::move(field));
                    field.clear();
                    continue;
                }
                field.push_back(ch);
            }
            if (quoted) {
                return std::nullopt;
            }
            fields.push_back(std::move(field));
            return fields;
        }

        // pandas read_csv: a UTF-8 BOM is not part of the header, blank lines are skipped and a
        // quoted cell may hold line breaks (an odd count of quotes leaves the record open).
        DerivadasSourceResult readDelimited(const std::filesystem::path& source,
                                            const char delimiter, const std::stop_token& stopToken,
                                            const std::function<void()>& afterFirstParsingChunk) {
            std::ifstream input(source, std::ios::binary);
            if (!input.is_open()) {
                return {DerivadasSourceStatus::Failed, {}, "cannot read derivadas source"};
            }
            // The rows are held in memory: the limit of one spreadsheet file holds here too.
            if (std::filesystem::file_size(source) > kMaxSourceFileBytes) {
                return {DerivadasSourceStatus::Rejected,
                        {},
                        "file_too_large max_bytes=" + std::to_string(kMaxSourceFileBytes)};
            }
            const DerivadasSourceResult malformed{DerivadasSourceStatus::Rejected,
                                                  {},
                                                  "derivadas source has malformed delimited data"};
            SpreadsheetTable table;
            table.sourcePath = source;
            std::string line;
            std::string record;
            bool recordOpen = false;
            while (std::getline(input, line)) {
                throwIfCanceled(stopToken);
                if (table.rows.empty() && record.empty() && line.starts_with("\xEF\xBB\xBF")) {
                    line.erase(0, 3);
                }
                if (!line.empty() && line.back() == '\r') {
                    line.pop_back();
                }
                if (line.empty() && !recordOpen) {
                    continue;
                }
                if (recordOpen) {
                    record.push_back('\n');
                }
                record += line;
                recordOpen = recordOpen != (std::ranges::count(line, '"') % 2 != 0);
                if (recordOpen) {
                    continue;
                }
                auto parsed =
                    parseDelimitedLine(record, delimiter, stopToken, afterFirstParsingChunk);
                record.clear();
                if (!parsed) {
                    return malformed;
                }
                table.rows.push_back(std::move(*parsed));
            }
            if (input.bad()) {
                return {DerivadasSourceStatus::Failed, {}, "cannot read derivadas source"};
            }
            if (recordOpen) {
                return malformed;
            }
            // pandas raises on a file without a header line.
            if (table.rows.empty()) {
                return {DerivadasSourceStatus::Rejected, {}, "derivadas source has no header"};
            }
            return parseTables({std::move(table)}, false, stopToken);
        }

    } // namespace

    void logDroppedEdges(const std::string& origin, const std::vector<std::string>& dropped) {
        if (dropped.empty()) {
            return;
        }
        std::string joined;
        for (const auto& entry : dropped) {
            joined += (joined.empty() ? "" : "; ") + entry;
        }
        qWarning().noquote() << "Derivadas:" << dropped.size() << "ligacao(oes) descartada(s) em"
                             << QString::fromStdString(origin) << ":"
                             << QString::fromStdString(joined);
    }

    bool DerivadasSourceReader::isDerivadasSheetFile(const std::string& fileName) {
        const auto stripped = domain::SsaImportPolicy::stripPythonWhitespace(fileName);
        const auto folded =
            QString::fromUtf8(stripped.data(), static_cast<qsizetype>(stripped.size()))
                .toCaseFolded();
        return folded.startsWith(u"ssas derivadas e relacionadas") && folded.endsWith(u".xlsx");
    }

    DerivadasSourceResult DerivadasSourceReader::read(const std::filesystem::path& source,
                                                      const std::stop_token& stopToken) {
        return read(source, stopToken, {});
    }

    DerivadasSourceResult
    DerivadasSourceReader::read(const std::filesystem::path& source,
                                const std::stop_token& stopToken,
                                const std::function<void()>& afterFirstParsingChunk) {
        try {
            throwIfCanceled(stopToken);
            std::error_code error;
            if (!std::filesystem::is_regular_file(source, error) || error) {
                return {
                    DerivadasSourceStatus::Rejected, {}, "derivadas source is not a regular file"};
            }
            const auto extension = lowercaseExtension(source);
            if (extension == ".csv" || extension == ".txt" || extension == ".tsv") {
                auto result = readDelimited(source, extension == ".tsv" ? '\t' : ',', stopToken,
                                            afterFirstParsingChunk);
                logDroppedEdges(qt::toUtf8(source.filename()), result.droppedEdges);
                return result;
            }
            if (extension == ".xlsx" || extension == ".xlsm") {
                auto result =
                    parseTables(XlsxWorkbookReader::readSheets(source, stopToken), true, stopToken);
                logDroppedEdges(qt::toUtf8(source.filename()), result.droppedEdges);
                return result;
            }
            return {
                DerivadasSourceStatus::Rejected, {}, "derivadas source format is not supported"};
        } catch (const std::system_error& error) {
            if (error.code() == std::make_error_code(std::errc::operation_canceled)) {
                return {DerivadasSourceStatus::Canceled, {}, "derivadas import canceled"};
            }
            return {
                DerivadasSourceStatus::Failed, {}, "cannot read derivadas source", error.what()};
        } catch (const std::exception& error) {
            return {
                DerivadasSourceStatus::Failed, {}, "cannot read derivadas source", error.what()};
        }
    }

} // namespace ssa::infra::importing
