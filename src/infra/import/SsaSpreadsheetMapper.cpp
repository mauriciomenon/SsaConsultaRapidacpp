#include "infra/import/SsaSpreadsheetMapper.h"

#include "domain/AsciiText.h"

#include "domain/ColumnCatalog.h"
#include "domain/SsaImportPolicy.h"
#include "domain/WhitespaceTrim.h"
#include "infra/import/SsaSpreadsheetHeaderCatalog.h"
#include "ports/OperationError.h"
#include "qt/FilesystemPath.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QString>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <iterator>
#include <optional>
#include <span>
#include <stop_token>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace ssa::infra::importing {

    namespace {

        std::optional<std::string> canonicalColumn(const std::string& header) {
            auto column = SsaSpreadsheetHeaderCatalog::canonicalColumnForHeader(header);
            return column == "valores_originais" ? std::nullopt : column;
        }

        void retainOriginalValues(SsaImportRow& row,
                                  const std::unordered_map<std::string, RawCell>& raw) {
            using Policy = domain::SsaImportPolicy;
            using Kind = RawCell::Kind;
            Policy::OriginalValues originals;
            for (const auto& [key, cell] : raw) {
                if (key == "id" || key == "arquivo_origem" || key == "data_arquivo_origem" ||
                    key == "data_planilha" || key == "data_criacao_arquivo" ||
                    key == "valores_originais" || key == "status_execucao_prazo" ||
                    domain::ColumnCatalog::isDerivedCountColumn(key)) {
                    continue;
                }
                auto saved = rowValue(row, key);
                // Compare the SQLite-bound representation, including INTEGER affinity.
                if (const auto* column = domain::ColumnCatalog::find(key);
                    column != nullptr && column->type == domain::ColumnType::Integer) {
                    long long integer = 0;
                    if (Policy::parseInteger(saved, integer)) {
                        saved = std::to_string(integer);
                    }
                } else if (key == "derivada_de") {
                    // The stored value: Python keeps derivada_de only under normalize_strict.
                    saved = Policy::normalizeStrictNumber(saved);
                }
                const bool missing = cell.kind == Kind::Missing;
                if (((missing || cell.value.empty()) && saved.empty()) ||
                    (!missing && cell.value == saved)) {
                    continue;
                }
                if (cell.kind == Kind::Number && Policy::numericOriginalEquals(cell.value, saved)) {
                    continue;
                }
                if ((cell.kind == Kind::Date && saved == cell.value + " 00:00:00") ||
                    (cell.kind == Kind::DateTime && saved == cell.value.substr(0, 19))) {
                    continue;
                }
                if (missing) {
                    originals[key] = "null";
                } else if (cell.kind == Kind::Number) {
                    originals[key] = cell.value;
                } else if (cell.kind == Kind::Boolean) {
                    originals[key] = cell.value == "True" ? "true" : "false";
                } else {
                    const auto json = QJsonDocument(QJsonArray{QString::fromStdString(cell.value)})
                                          .toJson(QJsonDocument::Compact);
                    originals[key] = json.mid(1, json.size() - 2).toStdString();
                }
            }
            Policy::setOriginalValues(row, originals);
        }

        // Python text of a cell in the extractor capture frame: TextParser turns its default NA
        // strings into NaN, the xlsx reader keeps an integral float as int, then str().strip().
        std::optional<std::string> pandasText(const RawCell& cell) {
            static constexpr std::array<std::string_view, 19> naValues{
                "",     "#N/A",   "#N/A N/A", "#NA",  "-1.#IND", "-1.#QNAN", "-NaN",
                "-nan", "1.#IND", "1.#QNAN",  "<NA>", "N/A",     "NA",       "NULL",
                "NaN",  "None",   "n/a",      "nan",  "null"};
            if (cell.kind == RawCell::Kind::Missing ||
                (cell.kind == RawCell::Kind::String &&
                 std::ranges::find(naValues, cell.value) != naValues.end())) {
                return std::nullopt;
            }
            if (cell.kind == RawCell::Kind::Number &&
                cell.value.find_first_of(".eE") != std::string::npos) {
                // The reader already validated this number.
                double value = 0;
                static_cast<void>(std::from_chars(cell.value.data(),
                                                  cell.value.data() + cell.value.size(), value));
                if (value == std::trunc(value)) {
                    std::array<char, 400> buffer{};
                    const auto written = std::to_chars(buffer.data(), buffer.data() + buffer.size(),
                                                       value + 0.0, std::chars_format::fixed, 0);
                    return std::string{buffer.data(), written.ptr};
                }
            }
            return std::string{domain::SsaImportPolicy::stripPythonWhitespace(cell.value)};
        }

        void throwIfMappingCanceled(const std::stop_token& stopToken) {
            if (stopToken.stop_requested()) {
                throw std::system_error(std::make_error_code(std::errc::operation_canceled),
                                        "spreadsheet mapping canceled");
            }
        }

        class HeaderColumnCache final {
          public:
            [[nodiscard]] std::optional<std::string> resolve(const std::string& header) {
                const auto found = cache_.find(header);
                if (found != cache_.end()) {
                    return found->second.empty() ? std::nullopt
                                                 : std::optional<std::string>{found->second};
                }
                const auto column = canonicalColumn(header);
                cache_.emplace(header, column.value_or(std::string{}));
                return column;
            }

          private:
            std::unordered_map<std::string, std::string> cache_;
        };

        enum class SnapshotHeaderKind {
            Other,
            Issue,
            Emission,
        };

        SnapshotHeaderKind snapshotHeaderKind(const std::string& header) {
            auto normalized = domain::trimWhitespace(header);
            std::ranges::transform(normalized, normalized.begin(), domain::ascii::toLower);
            std::ranges::replace(normalized, '_', ' ');
            if (normalized.find("emission") != std::string::npos ||
                normalized.find("emissao") != std::string::npos ||
                normalized.find("emitida") != std::string::npos) {
                return SnapshotHeaderKind::Emission;
            }
            if (normalized.find("issue") != std::string::npos ||
                normalized.find("cadastro") != std::string::npos) {
                return SnapshotHeaderKind::Issue;
            }
            return SnapshotHeaderKind::Other;
        }

        std::optional<std::size_t> headerRowIndex(const SpreadsheetTable& table,
                                                  HeaderColumnCache& cache,
                                                  const std::stop_token& stopToken) {
            std::size_t bestIndex = 0;
            std::size_t bestScore = 0;
            const auto limit = std::min<std::size_t>(table.rows.size(), 15);
            for (std::size_t rowIndex = 0; rowIndex < limit; ++rowIndex) {
                throwIfMappingCanceled(stopToken);
                std::unordered_set<std::string> mapped;
                for (const auto& cell : table.rows[rowIndex]) {
                    if (auto column = cache.resolve(cell)) {
                        mapped.insert(*column);
                    }
                }
                const bool hasIdentity =
                    mapped.contains("numero_ssa") || mapped.contains("descricao_ssa");
                if (hasIdentity && mapped.size() > bestScore) {
                    bestScore = mapped.size();
                    bestIndex = rowIndex;
                }
            }
            if (bestScore < 3) {
                return std::nullopt;
            }
            return bestIndex;
        }

        using HeaderColumns = std::vector<std::pair<std::size_t, std::string>>;

        struct HeaderColumnMap {
            HeaderColumns columns;
            std::optional<std::size_t> fallbackTimestampColumn;
            bool ambiguous = false;
        };

        std::span<const std::string_view> positionalFamily(const std::string_view canonical) {
            static constexpr std::array<std::string_view, 4> number{
                "numero_ssa", "numero_ssa_relacionada_1", "numero_ssa_relacionada_2",
                "numero_ssa_relacionada_3"};
            static constexpr std::array<std::string_view, 3> emitter{
                "setor_emissor", "setor_emissor_relacionado_1", "setor_emissor_relacionado_2"};
            static constexpr std::array<std::string_view, 3> executor{
                "setor_executor", "setor_executor_relacionado_1", "setor_executor_relacionado_2"};
            static constexpr std::array<std::string_view, 3> status{
                "situacao", "situacao_relacionada_1", "situacao_relacionada_2"};
            static constexpr std::array<std::string_view, 3> since{"desde", "desde_1", "desde_2"};
            static constexpr std::array<std::string_view, 3> until{"ate", "ate_1", "ate_2"};
            static constexpr std::array<std::string_view, 3> serial{"sn_retirado", "sn_instalado",
                                                                    "sn_extra"};
            if (canonical == "numero_ssa") {
                return number;
            }
            if (canonical == "setor_emissor") {
                return emitter;
            }
            if (canonical == "setor_executor") {
                return executor;
            }
            if (canonical == "situacao") {
                return status;
            }
            if (canonical == "desde") {
                return since;
            }
            if (canonical == "ate") {
                return until;
            }
            if (canonical == "sn") {
                return serial;
            }
            return {};
        }

        HeaderColumnMap columnMapFromHeader(const std::vector<std::string>& header,
                                            HeaderColumnCache& cache) {
            HeaderColumnMap mapped;
            std::unordered_set<std::string> seenCanonical;
            std::unordered_set<std::string> seenCanonicalHeader;
            std::unordered_map<std::string, std::size_t> repeatedHeaders;
            std::unordered_map<std::string, std::size_t> destinationIndexes;
            for (std::size_t index = 0; index < header.size(); ++index) {
                auto column = cache.resolve(header[index]);
                if (!column) {
                    continue;
                }
                auto destination = *column;
                const auto family = positionalFamily(*column);
                if (!family.empty()) {
                    const bool firstCanonical = seenCanonical.insert(*column).second;
                    const bool firstHeader =
                        seenCanonicalHeader.insert(*column + '\n' + header[index]).second;
                    if (*column == "sn" || firstCanonical || !firstHeader) {
                        const auto occurrence = repeatedHeaders[*column]++;
                        if (occurrence >= family.size()) {
                            mapped.ambiguous = true;
                            return mapped;
                        }
                        destination = family[occurrence];
                    } else {
                        destination = family.front();
                    }
                }
                const auto [owner, inserted] =
                    destinationIndexes.try_emplace(destination, mapped.columns.size());
                if (!inserted) {
                    if (destination != "data_cadastro") {
                        mapped.ambiguous = true;
                        return mapped;
                    }
                    const auto existingIndex = mapped.columns[owner->second].first;
                    const auto existingKind = snapshotHeaderKind(header[existingIndex]);
                    const auto incomingKind = snapshotHeaderKind(header[index]);
                    if (existingKind == incomingKind) {
                        mapped.ambiguous = true;
                        return mapped;
                    }
                    const auto recordFallback = [&](const std::size_t fallbackIndex) {
                        if (mapped.fallbackTimestampColumn &&
                            *mapped.fallbackTimestampColumn != fallbackIndex) {
                            mapped.ambiguous = true;
                            return false;
                        }
                        mapped.fallbackTimestampColumn = fallbackIndex;
                        return true;
                    };
                    const auto incomingPreferred = incomingKind == SnapshotHeaderKind::Emission ||
                                                   (incomingKind == SnapshotHeaderKind::Issue &&
                                                    existingKind == SnapshotHeaderKind::Other);
                    if (incomingPreferred) {
                        if (!recordFallback(existingIndex)) {
                            return mapped;
                        }
                        mapped.columns[owner->second] = {index, destination};
                    } else if (!recordFallback(index)) {
                        return mapped;
                    }
                    continue;
                }
                mapped.columns.emplace_back(index, destination);
            }
            // Python also fills a missing registration date from these report columns.
            if (!destinationIndexes.contains("data_cadastro")) {
                for (const auto* key :
                     {"desde", "desde_1", "data_inicio_programada", "data_programacao"}) {
                    const auto column = std::ranges::find_if(
                        mapped.columns, [key](const auto& entry) { return entry.second == key; });
                    if (column != mapped.columns.end()) {
                        mapped.fallbackTimestampColumn = column->first;
                        break;
                    }
                }
            }
            return mapped;
        }

        std::string valueFor(const SsaImportRow& row, const std::string& key) {
            return rowValue(row, key);
        }

        bool isLegacyIncompleteSummaryRow(const bool legacySummary, const SsaImportRow& row) {
            if (!legacySummary || !valueFor(row, "descricao_ssa").empty() ||
                !valueFor(row, "data_cadastro").empty() ||
                valueFor(row, "semana_cadastro").empty()) {
                return false;
            }
            const auto status = valueFor(row, "situacao");
            return status == "SCC" || status == "ADI" || status == "ASE";
        }

        bool hasRequiredColumns(const HeaderColumnMap& mapped) {
            const auto hasColumn = [&](const std::string_view key) {
                if (key == "data_cadastro" && mapped.fallbackTimestampColumn) {
                    return true;
                }
                return std::ranges::any_of(
                    mapped.columns, [key](const auto& column) { return column.second == key; });
            };
            return std::ranges::all_of(domain::ColumnCatalog::requiredSchemaColumns(), hasColumn);
        }

        bool isRelationCategoryHeader(const std::string& header) {
            const auto folded = SsaSpreadsheetHeaderCatalog::normalizedHeader(header);
            return folded == "categoria" || folded == "category";
        }

        // SAM "SSAs Legadas" report: its own layout with alphanumeric SSA numbers. It is a
        // known family that is not imported yet (RECOVERY_BACKLOG SAM-LEGACY-IMPORT).
        bool isSamLegacyReport(const std::vector<std::string>& header) {
            const auto hasHeader = [&header](const std::string_view wanted) {
                return std::ranges::any_of(header, [wanted](const std::string& cell) {
                    return SsaSpreadsheetHeaderCatalog::normalizedHeader(cell) == wanted;
                });
            };
            return hasHeader("hxh esperado") && hasHeader("descricao na emissao");
        }

        bool isSamApiReport(const std::vector<std::string>& header) {
            static constexpr std::array<std::string_view, 11> expected{
                "ssa_number",        "localization",   "description",     "issue_datetime",
                "emission_datetime", "emitter_sector", "executor_sector", "year_week",
                "situation_desc",    "process_status", "detail_present"};
            return header.size() == expected.size() &&
                   std::ranges::equal(header, expected,
                                      [](const std::string& actual, const std::string_view wanted) {
                                          return domain::trimWhitespace(actual) == wanted;
                                      });
        }

        bool isDerivationRelationReport(const HeaderColumns& columnByIndex,
                                        const std::vector<std::string>& header) {
            const auto hasColumn = [&](const std::string_view key) {
                return std::ranges::any_of(
                    columnByIndex, [key](const auto& column) { return column.second == key; });
            };
            const bool multiSsaRelation = hasColumn("relacao") && hasColumn("numero_ssa") &&
                                          hasColumn("numero_ssa_relacionada_1") &&
                                          hasColumn("numero_ssa_relacionada_2");
            const bool compactRelation =
                hasColumn("numero_ssa") && hasColumn("localizacao_codigo") &&
                hasColumn("setor_emissor") && hasColumn("setor_executor") &&
                hasColumn("situacao") && !hasColumn("descricao_ssa") &&
                !hasColumn("data_cadastro") &&
                std::ranges::any_of(header, isRelationCategoryHeader);
            return multiSsaRelation || compactRelation;
        }

    } // namespace

    SsaImportBatch SsaSpreadsheetMapper::map(SpreadsheetTable table,
                                             const std::stop_token& stopToken) {
        return map(std::move(table), stopToken, {});
    }

    SsaImportBatch SsaSpreadsheetMapper::map(SpreadsheetTable table,
                                             const std::stop_token& stopToken,
                                             const MappingCheckpoint& afterFirstRowMapped) {
        const auto metadata = fileMetadata(table);
        return map(std::move(table), metadata, stopToken, afterFirstRowMapped);
    }

    SsaSpreadsheetMapper::FileMetadata
    SsaSpreadsheetMapper::fileMetadata(const SpreadsheetTable& table) {
        const auto sourceFilename = table.originalFilename.empty()
                                        ? qt::toUtf8(table.sourcePath.filename())
                                        : table.originalFilename;
        auto sourceTimestamp = domain::SsaImportPolicy::normalizeFilenameTimestamp(sourceFilename);
        for (const auto* fallback :
             {&table.sourceModifiedTimestamp, &table.sourceCreatedTimestamp}) {
            if (sourceTimestamp.empty()) {
                sourceTimestamp =
                    domain::SsaImportPolicy::normalizeSnapshotTimestamp(fallback->substr(0, 19));
            }
        }
        auto sheetTimestamp = sourceTimestamp;
        if (!sheetTimestamp.empty()) {
            sheetTimestamp[10] = 'T';
        }
        auto normalizedFilename = sourceFilename;
        std::ranges::transform(normalizedFilename, normalizedFilename.begin(),
                               domain::ascii::toLower);
        return {sourceFilename, sourceTimestamp, sheetTimestamp,
                domain::SsaImportPolicy::normalizeSnapshotTimestamp(table.sourceCreatedTimestamp),
                normalizedFilename.find("todas as ssas") != std::string::npos};
    }

    SsaImportBatch SsaSpreadsheetMapper::map(SpreadsheetTable table, const FileMetadata& metadata,
                                             const std::stop_token& stopToken,
                                             const MappingCheckpoint& afterFirstRowMapped,
                                             domain::SsaEventCapture* events) {
        throwIfMappingCanceled(stopToken);
        SsaImportBatch batch;
        batch.sourcePath = table.sourcePath;
        HeaderColumnCache headerCache;
        const bool hasExternalHeader = !table.headerRow.empty();
        const auto headerIndex = hasExternalHeader ? std::optional<std::size_t>{0}
                                                   : headerRowIndex(table, headerCache, stopToken);
        if (!headerIndex) {
            batch.skippedRows = table.rows.size();
            return batch;
        }
        const auto& header = hasExternalHeader ? table.headerRow : table.rows[*headerIndex];
        if (isSamApiReport(header) || isSamLegacyReport(header)) {
            batch.mappingStatus = SpreadsheetMappingStatus::HeaderNotRecognized;
            batch.skippedRows =
                hasExternalHeader ? table.rows.size() : table.rows.size() - *headerIndex - 1;
            return batch;
        }
        const auto columnMap = columnMapFromHeader(header, headerCache);
        batch.mappedColumns = columnMap.columns.size();
        if (columnMap.ambiguous) {
            batch.mappingStatus = SpreadsheetMappingStatus::AmbiguousHeaders;
            batch.skippedRows =
                hasExternalHeader ? table.rows.size() : table.rows.size() - *headerIndex - 1;
            return batch;
        }
        if (isDerivationRelationReport(columnMap.columns, header)) {
            batch.mappingStatus = SpreadsheetMappingStatus::HeaderNotRecognized;
            batch.skippedRows =
                hasExternalHeader ? table.rows.size() : table.rows.size() - *headerIndex - 1;
            return batch;
        }
        if (!hasRequiredColumns(columnMap)) {
            batch.mappingStatus = SpreadsheetMappingStatus::RequiredColumnsMissing;
            batch.skippedRows =
                hasExternalHeader ? table.rows.size() : table.rows.size() - *headerIndex - 1;
            return batch;
        }
        batch.headerRow = header;
        batch.mappingStatus = SpreadsheetMappingStatus::Mapped;
        const std::size_t firstDataRow = hasExternalHeader ? 0 : *headerIndex + 1;
        const bool hasReprogrammingColumn =
            std::ranges::any_of(columnMap.columns, [](const auto& column) {
                return column.second == "num_reprogramacoes";
            });
        const bool capturesEvents =
            events != nullptr && std::ranges::any_of(columnMap.columns, [](const auto& column) {
                return std::ranges::find(domain::kSsaEventMarkerColumns, column.second) !=
                       domain::kSsaEventMarkerColumns.end();
            });
        bool checkpointCalled = false;
        for (std::size_t rowIndex = firstDataRow; rowIndex < table.rows.size(); ++rowIndex) {
            throwIfMappingCanceled(stopToken);
            SsaImportRow row;
            row.reserve(columnMap.columns.size() + 5);
            std::unordered_map<std::string, RawCell> raw;
            raw.reserve(columnMap.columns.size());
            for (const auto& [columnIndex, columnKey] : columnMap.columns) {
                RawCell cell{RawCell::Kind::String, {}};
                if (rowIndex < table.rawRows.size()) {
                    cell = columnIndex < table.rawRows[rowIndex].size()
                               ? std::move(table.rawRows[rowIndex][columnIndex])
                               : RawCell{RawCell::Kind::String, {}};
                } else if (columnIndex < table.rows[rowIndex].size()) {
                    cell = {RawCell::Kind::String, table.rows[rowIndex][columnIndex]};
                }
                raw.insert_or_assign(columnKey == "status_execucao_prazo" ? "prazo_limite"
                                                                          : columnKey,
                                     std::move(cell));
                if (columnIndex >= table.rows[rowIndex].size()) {
                    continue;
                }
                row.emplace(columnKey, table.rows[rowIndex][columnIndex]);
            }
            if (capturesEvents) {
                domain::SsaEventCapture::Texts texts;
                for (const auto& [key, cell] : raw) {
                    if (auto text = pandasText(cell)) {
                        texts.emplace(key, std::move(*text));
                    }
                }
                events->addRow(table.sheetName,
                               table.firstRowNumber + static_cast<long long>(rowIndex),
                               std::move(texts));
            }
            // Nulls are dropped before the conversions; row validation comes after them.
            domain::SsaImportPolicy::dropNullValues(row);
            if (domain::SsaImportPolicy::normalizeImportedCounts(row, hasReprogrammingColumn) ==
                domain::SsaImportPolicy::ImportedRowIssue::InvalidInteger) {
                throw ports::OperationError("Falha ao validar valor numerico importado",
                                            "InvalidInteger: invalid integer count in spreadsheet");
            }
            for (auto entry = row.begin(); entry != row.end();) {
                const auto& columnKey = entry->first;
                auto& value = entry->second;
                if (columnKey == "numero_ssa") {
                    const auto normalized = domain::SsaImportPolicy::normalizeNumber(value);
                    if (!normalized.empty() || value.empty()) {
                        value = normalized;
                    }
                } else if (columnKey.starts_with("numero_ssa_relacionada")) {
                    const auto normalized = domain::SsaImportPolicy::normalizeNumber(value);
                    if (!normalized.empty() || value.empty()) {
                        value = normalized;
                    }
                } else if (columnKey == "tempo_excedido") {
                    value = domain::SsaImportPolicy::normalizeExceededTime(value);
                } else if (domain::SsaImportPolicy::isUpsertDateColumn(columnKey)) {
                    // Preserve the existing prepared-date conversion; raw types are compared
                    // separately after every storage conversion has completed.
                    value = domain::SsaImportPolicy::normalizeUpsertDate(value);
                } else if (const auto* column = domain::ColumnCatalog::find(columnKey);
                           column != nullptr && domain::storesIsoDate(column->type)) {
                    const auto normalized =
                        domain::SsaImportPolicy::normalizeDateValue(column->type, value);
                    if (!normalized.empty() || value.empty()) {
                        value = normalized;
                    }
                } else if (long long integer = 0;
                           column != nullptr && column->type == domain::ColumnType::Integer &&
                           domain::SsaImportPolicy::parseInteger(value, integer)) {
                    // The stored integer, as Python prepares it ("001" -> 1): a replay of the
                    // same cell then compares equal. An invalid value is left to validation.
                    value = std::to_string(integer);
                }
                if (value.empty()) {
                    entry = row.erase(entry);
                } else {
                    ++entry;
                }
            }
            if (!checkpointCalled && afterFirstRowMapped) {
                checkpointCalled = true;
                afterFirstRowMapped();
                throwIfMappingCanceled(stopToken);
            }
            if (valueFor(row, "data_cadastro").empty() && columnMap.fallbackTimestampColumn) {
                const auto fallbackColumn = *columnMap.fallbackTimestampColumn;
                if (fallbackColumn < table.rows[rowIndex].size()) {
                    const auto fallback = domain::SsaImportPolicy::normalizeUpsertDate(
                        domain::trimWhitespace(table.rows[rowIndex][fallbackColumn]));
                    if (!fallback.empty()) {
                        row.emplace("data_cadastro", fallback);
                    }
                }
            }
            // Python parse_datetime_series_mixed: an empty data_cadastro takes the first
            // stored date among these columns, in this order.
            for (const auto* source :
                 {"desde", "desde_1", "data_inicio_programada", "data_programacao"}) {
                if (!valueFor(row, "data_cadastro").empty()) {
                    break;
                }
                if (const auto date = valueFor(row, source); !date.empty()) {
                    row.emplace("data_cadastro", date);
                }
            }
            // No SSA number and no description: a blank row counts as nothing; any other one
            // (a continuation such as Reprogramacao #2..N, even with only its label, which maps
            // to no value) is skipped.
            if (valueFor(row, "numero_ssa").empty() && valueFor(row, "descricao_ssa").empty()) {
                if (!row.empty() ||
                    std::ranges::any_of(table.rows[rowIndex], [](const std::string& cell) {
                        return !domain::trimWhitespace(cell).empty();
                    })) {
                    ++batch.skippedRows;
                }
                continue;
            }
            if (isLegacyIncompleteSummaryRow(metadata.legacySummary, row)) {
                ++batch.skippedRows;
                continue;
            }
            row["arquivo_origem"] = metadata.sourceFilename;
            row.erase("data_planilha");
            row.erase("data_arquivo_origem");
            if (!metadata.sourceTimestamp.empty()) {
                row.emplace("data_arquivo_origem", metadata.sourceTimestamp);
                row.emplace("data_planilha", metadata.sheetTimestamp);
            }
            const auto validation = domain::SsaImportPolicy::validateRow(row);
            if (validation != domain::SsaImportPolicy::RowValidationIssue::None) {
                ++batch.skippedRows;
                ++batch.invalidRows;
                switch (validation) {
                case domain::SsaImportPolicy::RowValidationIssue::InvalidNumber:
                    ++batch.invalidNumberRows;
                    break;
                case domain::SsaImportPolicy::RowValidationIssue::MissingDescription:
                    ++batch.invalidDescriptionRows;
                    break;
                case domain::SsaImportPolicy::RowValidationIssue::MissingDate:
                case domain::SsaImportPolicy::RowValidationIssue::MissingWeek:
                case domain::SsaImportPolicy::RowValidationIssue::InvalidDate:
                    ++batch.invalidDateRows;
                    break;
                case domain::SsaImportPolicy::RowValidationIssue::None:
                    break;
                }
                continue;
            }
            if (!metadata.createdTimestamp.empty() &&
                valueFor(row, "data_criacao_arquivo").empty()) {
                row.emplace("data_criacao_arquivo", metadata.createdTimestamp);
            }
            // Values synthesized without a source column have a missing original.
            for (const auto& [key, value] : row) {
                raw.try_emplace(key);
            }
            retainOriginalValues(row, raw);
            batch.rows.push_back(std::move(row));
        }
        return batch;
    }

} // namespace ssa::infra::importing
