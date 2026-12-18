// Implementation of SsaSpreadsheetMapper: header row detection, cell conversion per column and
// the row checks that feed the import warnings.

#include "infra/import/SsaSpreadsheetMapper.h"

#include "domain/AsciiText.h"

#include "domain/ColumnCatalog.h"
#include "domain/SamOrganizationalUnits.h"
#include "domain/SsaImportPolicy.h"
#include "domain/WhitespaceTrim.h"
#include "infra/import/SsaSpreadsheetHeaderCatalog.h"
#include "ports/OperationError.h"
#include "qt/FilesystemPath.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QString>
#include <QtEndian>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <iterator>
#include <map>
#include <optional>
#include <span>
#include <stop_token>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <unordered_set>
#include <utility>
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
                    domain::ColumnCatalog::isComputedColumn(key)) {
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

        // Python TextParser keeps literal text; only empty cells are null. The xlsx reader
        // keeps an integral float as int, then str().strip().
        std::optional<std::string> pandasText(const RawCell& cell) {
            if (cell.kind == RawCell::Kind::Missing ||
                domain::SsaImportPolicy::stripPythonWhitespace(cell.value).empty()) {
                return std::nullopt;
            }
            if (cell.kind == RawCell::Kind::Number &&
                cell.value.find_first_of(".eE") != std::string::npos) {
                // The reader already validated this number.
                // A value parseDouble does not read keeps its text instead of becoming "0".
                double value = 0;
                if (domain::SsaImportPolicy::parseDouble(cell.value, value) &&
                    value == std::trunc(value)) {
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
                    const auto incomingPreferred = incomingKind == SnapshotHeaderKind::Emission ||
                                                   (incomingKind == SnapshotHeaderKind::Issue &&
                                                    existingKind == SnapshotHeaderKind::Other);
                    if (incomingPreferred) {
                        mapped.columns[owner->second] = {index, destination};
                    }
                    continue;
                }
                mapped.columns.emplace_back(index, destination);
            }
            return mapped;
        }

        std::string valueFor(const SsaImportRow& row, const std::string& key) {
            return rowValue(row, key);
        }

        bool hasRequiredColumns(const HeaderColumnMap& mapped) {
            const auto hasColumn = [&](const std::string_view key) {
                return std::ranges::any_of(
                    mapped.columns, [key](const auto& column) { return column.second == key; });
            };
            return std::ranges::all_of(domain::ColumnCatalog::requiredSchemaColumns(), hasColumn);
        }

        std::string pythonRepr(const RawCell& cell) {
            const std::string_view value =
                cell.kind == RawCell::Kind::Missing ? std::string_view{} : cell.value;
            constexpr std::size_t kLogValueBytes = 256;
            auto length = (std::min)(value.size(), kLogValueBytes);
            // Bound diagnostic work without splitting a UTF-8 code point or changing stored data.
            while (length > 0 && length < value.size() &&
                   (static_cast<unsigned char>(value[length]) & 0xC0) == 0x80) {
                --length;
            }
            const auto text = QString::fromUtf8(value.substr(0, length));
            const auto quote = text.contains('\'') && !text.contains('"') ? '"' : '\'';
            QString result{QChar{quote}};
            for (const auto character : text) {
                if (character == '\\' || character == quote) {
                    result += '\\';
                    result += character;
                } else if (character == '\n') {
                    result += "\\n";
                } else if (character == '\r') {
                    result += "\\r";
                } else if (character == '\t') {
                    result += "\\t";
                } else if (character.unicode() < 32 ||
                           (character.unicode() >= 127 && character.unicode() < 160)) {
                    result += QStringLiteral("\\x%1").arg(
                        static_cast<unsigned int>(character.unicode()), 2, 16, QChar{'0'});
                } else {
                    result += character;
                }
            }
            result += quote;
            if (length < value.size()) {
                result += " [truncated]";
            }
            return result.toStdString();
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

        // How a header position is identified in ssa_source_values. A repeated text ("Desde",
        // "Ate") carries the nearest preceding unique header as context and counts within it,
        // so "Desde" after "Tempo Excedido" is the same column in every report family.
        struct SourceColumn {
            std::string header;
            std::string context;
            long long occurrence = 0;
            // The app maps a repeated header by position (desde, desde_1...), whose meaning
            // changes by report family; its source value carries no app column (plan C6/F2).
            bool repeated = false;
        };

        std::vector<SourceColumn> sourceColumns(const std::vector<std::string>& header) {
            std::map<std::string, int, std::less<>> counts;
            for (const auto& text : header) {
                if (!domain::trimWhitespace(text).empty()) {
                    ++counts[text];
                }
            }
            std::vector<SourceColumn> columns(header.size());
            std::map<std::pair<std::string, std::string>, long long> seen;
            std::string lastUnique;
            for (std::size_t index = 0; index < header.size(); ++index) {
                const auto& text = header[index];
                if (domain::trimWhitespace(text).empty()) {
                    columns[index] = {{}, {}, static_cast<long long>(index) + 1};
                    continue;
                }
                const bool repeated = counts[text] > 1;
                auto context = repeated ? lastUnique : std::string{};
                const auto occurrence = ++seen[{text, context}];
                columns[index] = {text, std::move(context), occurrence, repeated};
                if (!repeated) {
                    lastUnique = text;
                }
            }
            return columns;
        }

        // The source key of each header position, resolved once per sheet: it depends only on
        // the header, and a sheet has millions of cells.
        std::vector<std::string> sourceKeys(const std::vector<SourceColumn>& columns,
                                            const std::vector<std::string>& appKeys) {
            std::vector<std::string> keys(columns.size());
            for (std::size_t index = 0; index < columns.size(); ++index) {
                const auto& column = columns[index];
                keys[index] = SsaSpreadsheetHeaderCatalog::sourceColumnKey(
                    column.header, column.context,
                    index < appKeys.size() && !column.repeated ? appKeys[index] : std::string{});
            }
            return keys;
        }

        // Length-prefixed, so ("a","bc") and ("ab","c") never collide.
        void addDigestField(QCryptographicHash& hash, const std::string_view text) {
            const auto size = qToLittleEndian(static_cast<quint64>(text.size()));
            hash.addData(QByteArrayView{reinterpret_cast<const char*>(&size), sizeof size});
            hash.addData(QByteArrayView{text.data(), static_cast<qsizetype>(text.size())});
        }

        // Identifies the header of a sheet inside every row fingerprint (P103).
        std::string headerDigest(const std::vector<std::string>& header) {
            QCryptographicHash hash(QCryptographicHash::Blake2b_160);
            for (const auto& text : header) {
                addDigestField(hash, text);
            }
            return hash.result().toStdString();
        }

        // Every header position of one accepted row (an empty cell is kept as ''). A cell
        // beyond the header or under an empty header has no column to be empty in: it is kept
        // by position only when it holds text (spaces included). The row fingerprint digests
        // the header and exactly the cells kept here, with their positions.
        void captureSourceRow(domain::SsaSourceValueSet& values,
                              const std::vector<SourceColumn>& columns,
                              const std::vector<std::string>& columnKeys,
                              const std::string& sheetHeaderDigest,
                              const std::vector<std::string>& cells, const std::string& number,
                              const domain::SsaSourceOccurrence& at) {
            QCryptographicHash fingerprint(QCryptographicHash::Blake2b_160);
            addDigestField(fingerprint, sheetHeaderDigest);
            const SourceColumn noHeader;
            domain::SsaSourceRow row{.numeroSsa = number};
            const auto width = (std::max)(columns.size(), cells.size());
            for (std::size_t index = 0; index < width; ++index) {
                const auto& column = index < columns.size() ? columns[index] : noHeader;
                const bool labeled = !column.header.empty();
                const auto& value = index < cells.size() ? cells[index] : noHeader.header;
                if (!labeled && value.empty()) {
                    continue;
                }
                addDigestField(fingerprint, std::to_string(index));
                addDigestField(fingerprint, value);
                const auto& columnKey =
                    index < columnKeys.size() ? columnKeys[index] : noHeader.header;
                if (columnKey == "situacao") {
                    row.situacao = value;
                } else if (columnKey == "tempo_total_desde") {
                    row.tempoTotalDesde = value;
                }
                values.add({.numeroSsa = number,
                            .columnKey = columnKey,
                            .sourceHeader = column.header,
                            .headerContext = column.context,
                            .headerOccurrence =
                                labeled ? column.occurrence : static_cast<long long>(index) + 1,
                            .value = value},
                           at);
            }
            row.fingerprint = fingerprint.result().toHex().toStdString();
            values.addRow(at, std::move(row));
        }

        // The cell as it arrived: the raw scalar spelling when the reader kept it.
        std::vector<std::string> rawRowTexts(const SpreadsheetTable& table, const std::size_t row) {
            std::vector<std::string> texts = table.rows[row];
            if (row < table.rawRows.size()) {
                for (std::size_t index = 0; index < table.rawRows[row].size(); ++index) {
                    if (index >= texts.size()) {
                        texts.resize(index + 1);
                    }
                    texts[index] = table.rawRows[row][index].value;
                }
            }
            return texts;
        }

        void registerSourceSheet(domain::SsaSourceValueSet& values, const SpreadsheetTable& table,
                                 const std::vector<std::string>& header,
                                 const SsaSpreadsheetMapper::FileMetadata& metadata) {
            values.addFile({.fileSha256 = metadata.contentSha256,
                            .sheet = table.sheetName,
                            .fileName = metadata.sourceFilename,
                            .fileTimestamp = metadata.sourceTimestamp,
                            .headers = header});
        }

    } // namespace

    void SsaSpreadsheetMapper::captureSourceRows(const SpreadsheetTable& table,
                                                 const std::size_t headerIndex,
                                                 const std::size_t numberColumn,
                                                 const FileMetadata& metadata,
                                                 domain::SsaSourceValueSet& sourceValues) {
        if (headerIndex >= table.rows.size()) {
            return;
        }
        const auto& header = table.rows[headerIndex];
        registerSourceSheet(sourceValues, table, header, metadata);
        const auto columns = sourceColumns(header);
        const auto keys = sourceKeys(columns, {});
        const auto digest = headerDigest(header);
        for (std::size_t row = headerIndex + 1; row < table.rows.size(); ++row) {
            const auto number = domain::SsaImportPolicy::normalizeNumber(
                numberColumn < table.rows[row].size() ? table.rows[row][numberColumn] : "");
            if (number.empty()) {
                continue;
            }
            captureSourceRow(sourceValues, columns, keys, digest, rawRowTexts(table, row), number,
                             {.timestamp = metadata.sourceTimestamp,
                              .file = metadata.contentSha256,
                              .sheet = table.sheetName,
                              .row = table.firstRowNumber + static_cast<long long>(row)});
        }
    }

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
        return {sourceFilename,
                sourceTimestamp,
                sheetTimestamp,
                domain::SsaImportPolicy::normalizeSnapshotTimestamp(table.sourceCreatedTimestamp),
                normalizedFilename.find("todas as ssas") != std::string::npos,
                table.contentSha256};
    }

    SsaImportBatch SsaSpreadsheetMapper::map(SpreadsheetTable table, const FileMetadata& metadata,
                                             const std::stop_token& stopToken,
                                             const MappingCheckpoint& afterFirstRowMapped,
                                             domain::SsaEventCapture* events,
                                             domain::SsaSourceValueSet* sourceValues) {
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
            // No SSA number column at all is not an SSA export (generic headers such as
            // "descricao" matched by chance); a number column with others missing stays rejected.
            const bool hasSsaNumber =
                std::ranges::any_of(columnMap.columns, [](const auto& column) {
                    return column.second.starts_with("numero_ssa");
                });
            batch.mappingStatus = hasSsaNumber ? SpreadsheetMappingStatus::RequiredColumnsMissing
                                               : SpreadsheetMappingStatus::HeaderNotRecognized;
            batch.skippedRows =
                hasExternalHeader ? table.rows.size() : table.rows.size() - *headerIndex - 1;
            return batch;
        }
        batch.headerRow = header;
        batch.mappingStatus = SpreadsheetMappingStatus::Mapped;
        for (const auto& [index, key] : columnMap.columns) {
            batch.invalidFieldWarnings.emplace_back(key, std::vector<std::string>{});
        }
        const std::size_t firstDataRow = hasExternalHeader ? 0 : *headerIndex + 1;
        const bool hasReprogrammingColumn =
            std::ranges::any_of(columnMap.columns, [](const auto& column) {
                return column.second == "num_reprogramacoes";
            });
        const bool capturesEvents = events != nullptr;
        std::vector<SourceColumn> sourceHeaderColumns;
        std::vector<std::string> sourceColumnKeys;
        std::string sourceHeaderDigest;
        if (sourceValues != nullptr) {
            registerSourceSheet(*sourceValues, table, header, metadata);
            sourceHeaderColumns = sourceColumns(header);
            sourceHeaderDigest = headerDigest(header);
            sourceColumnKeys.resize(header.size());
            for (const auto& [columnIndex, columnKey] : columnMap.columns) {
                if (columnIndex < sourceColumnKeys.size()) {
                    sourceColumnKeys[columnIndex] = columnKey;
                }
            }
            sourceColumnKeys = sourceKeys(sourceHeaderColumns, sourceColumnKeys);
        }
        bool checkpointCalled = false;
        std::unordered_map<std::string, bool> knownSamSectors;
        for (std::size_t rowIndex = firstDataRow; rowIndex < table.rows.size(); ++rowIndex) {
            throwIfMappingCanceled(stopToken);
            // Copied before the mapped raw cells are moved out below.
            const auto sourceCells =
                sourceValues != nullptr ? rawRowTexts(table, rowIndex) : std::vector<std::string>{};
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
                domain::SsaEventCapture::Texts foldedTexts;
                std::set<std::string, std::less<>> textualKeys;
                // Python [^\W\d_] accepts letters and non-decimal Unicode numbers.
                static const QRegularExpression textual{QStringLiteral("[\\p{L}\\p{Nl}\\p{No}]")};
                for (const auto& [key, cell] : raw) {
                    if (auto text = pandasText(cell)) {
                        // P59: ASCII text gets the same fold (A-Z lower case) and the same
                        // letter test inside SsaEventCapture::addRow; only other text needs Qt.
                        const bool ascii = std::ranges::all_of(*text, [](const char byte) {
                            return static_cast<unsigned char>(byte) < 0x80U;
                        });
                        if (!ascii) {
                            const auto unicode = QString::fromStdString(*text);
                            foldedTexts.emplace(key, unicode.toCaseFolded().toStdString());
                            // Only marker columns read the letter test.
                            if (std::ranges::find(domain::kSsaEventMarkerColumns, key) !=
                                    domain::kSsaEventMarkerColumns.end() &&
                                textual.match(unicode).hasMatch()) {
                                textualKeys.emplace(key);
                            }
                        }
                        texts.emplace(key, std::move(*text));
                    }
                }
                events->addRow(table.sheetName,
                               table.firstRowNumber + static_cast<long long>(rowIndex),
                               std::move(texts), std::move(foldedTexts), std::move(textualKeys));
            }
            // Nulls are dropped before the conversions; row validation comes after them.
            domain::SsaImportPolicy::dropNullValues(row);
            // Owner decision P88 B: a malformed count is stored empty, never rejects the file.
            std::vector<std::string> invalidCountKeys;
            static_cast<void>(domain::SsaImportPolicy::normalizeImportedCounts(
                row, hasReprogrammingColumn, &invalidCountKeys));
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
                    value = domain::SsaImportPolicy::normalizeDateValue(column->type, value);
                } else if (columnKey.find("semana") != std::string::npos ||
                           (column != nullptr && column->type == domain::ColumnType::Integer)) {
                    value = domain::SsaImportPolicy::normalizeIntegerCount(value).value_or("");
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
            const auto location =
                "aba " + table.sheetName + " linha " +
                std::to_string(table.firstRowNumber + static_cast<long long>(rowIndex));
            // No SSA number and no description: a blank row counts as nothing; any other one
            // (a continuation such as Reprogramacao #2..N, even with only its label, which maps
            // to no value) is skipped.
            if (valueFor(row, "numero_ssa").empty() && valueFor(row, "descricao_ssa").empty()) {
                if (!row.empty() ||
                    std::ranges::any_of(table.rows[rowIndex], [](const std::string& cell) {
                        return !domain::trimWhitespace(cell).empty();
                    })) {
                    ++batch.skippedRows;
                    // Logged in every sheet, as the Python app does; the row is still skipped
                    // from ssa_table and an event sheet keeps capturing it (P31).
                    if (std::ranges::any_of(raw, [](const auto& entry) {
                            return entry.second.kind != RawCell::Kind::Missing &&
                                   !domain::SsaImportPolicy::stripPythonWhitespace(
                                        entry.second.value)
                                        .empty();
                        })) {
                        batch.skippedPayloadWarnings.push_back(
                            location + ": numero_ssa=" + pythonRepr(raw.at("numero_ssa")) +
                            " (numero invalido)");
                    }
                }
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
                ++batch.invalidNumberRows;
                batch.invalidNumberWarnings.push_back(
                    location + ": numero_ssa=" + pythonRepr(raw.at("numero_ssa")) +
                    " (numero invalido)");
                continue;
            }
            for (const auto* key : {"setor_emissor", "setor_executor"}) {
                auto sector = valueFor(row, key);
                std::ranges::transform(sector, sector.begin(), domain::ascii::toUpper);
                if (sector.size() != 4 || !domain::ascii::isAlpha(sector[0]) ||
                    !domain::ascii::isAlpha(sector[1]) || !domain::ascii::isAlpha(sector[2]) ||
                    !domain::ascii::isDigit(sector[3])) {
                    continue;
                }
                const auto [catalog, inserted] = knownSamSectors.try_emplace(sector);
                if (inserted) {
                    catalog->second = domain::samOrganizationalUnit(sector) != nullptr;
                    if (!catalog->second) {
                        batch.newSamSectors.push_back(sector);
                    }
                }
            }
            if (valueFor(row, "descricao_ssa").empty()) {
                ++batch.invalidDescriptionRows;
            }
            if (valueFor(row, "data_cadastro").empty()) {
                ++batch.invalidDateRows;
                const auto date = raw.find("data_cadastro");
                // Only a blank or missing cell is the expected absence (owner P184 "b"); a
                // malformed date the normalization emptied stays a warning of the file.
                const bool blankDate = date == raw.end() || !pandasText(date->second);
                auto state = domain::trimWhitespace(valueFor(row, "situacao"));
                std::ranges::transform(state, state.begin(), domain::ascii::toUpper);
                if (blankDate && std::ranges::find(domain::kStatesWithoutRegistrationDate, state) !=
                                     domain::kStatesWithoutRegistrationDate.end()) {
                    ++batch.expectedNoDateRows;
                }
                if (date != raw.end()) {
                    batch.missingDateWarnings.push_back(valueFor(row, "numero_ssa") + "=" +
                                                        pythonRepr(date->second));
                }
            }
            for (const auto& key : invalidCountKeys) {
                auto message = location;
                message += ' ';
                message += key;
                message += '=';
                message += pythonRepr(raw.at(key));
                batch.invalidCountWarnings.push_back(std::move(message));
            }
            if (!metadata.createdTimestamp.empty() &&
                valueFor(row, "data_criacao_arquivo").empty()) {
                row.emplace("data_criacao_arquivo", metadata.createdTimestamp);
            }
            for (auto& [key, warnings] : batch.invalidFieldWarnings) {
                if (key == "numero_ssa" || key == "data_cadastro" || key == "numero_desvios" ||
                    (key == "prazo_limite" && row.contains("status_execucao_prazo"))) {
                    continue;
                }
                const auto cell = raw.find(key);
                if (!row.contains(key) && cell != raw.end() &&
                    cell->second.kind != RawCell::Kind::Missing &&
                    !domain::SsaImportPolicy::stripPythonWhitespace(cell->second.value).empty()) {
                    auto message = location;
                    message += ' ';
                    message += key;
                    message += '=';
                    message += pythonRepr(cell->second);
                    warnings.push_back(std::move(message));
                }
            }
            // Values synthesized without a source column have a missing original.
            for (const auto& [key, value] : row) {
                raw.try_emplace(key);
            }
            retainOriginalValues(row, raw);
            if (sourceValues != nullptr) {
                captureSourceRow(*sourceValues, sourceHeaderColumns, sourceColumnKeys,
                                 sourceHeaderDigest, sourceCells, valueFor(row, "numero_ssa"),
                                 {.timestamp = metadata.sourceTimestamp,
                                  .file = metadata.contentSha256,
                                  .sheet = table.sheetName,
                                  .row = table.firstRowNumber + static_cast<long long>(rowIndex)});
            }
            batch.rows.push_back(std::move(row));
        }
        return batch;
    }

} // namespace ssa::infra::importing
