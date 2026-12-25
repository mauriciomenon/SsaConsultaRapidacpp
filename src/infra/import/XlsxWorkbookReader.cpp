// Implementation of XlsxWorkbookReader: XML parsing of the workbook parts and conversion of
// cell values, dates and durations to text.

#include "infra/import/XlsxWorkbookReader.h"

#include "infra/import/XlsxPackage.h"

#include <QByteArray>
#include <QDate>
#include <QDateTime>
#include <QDir>
#include <QString>
#include <QTime>
#include <QXmlStreamReader>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_set>
#include <utility>
#include <vector>

namespace ssa::infra::importing {

    namespace {

        constexpr std::size_t kMaxWorksheetRows = 250'015;
        constexpr std::size_t kMaxWorksheetCells = 5'000'000;
        constexpr std::size_t kMaxWorksheets = 256;
        constexpr std::size_t kMaxSharedStrings = 1'000'000;
        constexpr int kMaxImportedColumns = 512;
        // P69: decoded text of one worksheet, shared strings expanded. The largest real SAM
        // export (2.1 million cells, all shared strings) decodes to 56 million characters; a
        // short shared string repeated in every cell could otherwise reach 5 million x 32 KiB.
        constexpr std::size_t kMaxWorksheetDecodedBytes = 512ULL * 1024ULL * 1024ULL;
        constexpr int kSpreadsheetColumnBase = 26;
        constexpr qsizetype kDefaultSharedStringReserve = 256;

        void throwIfImportCanceled(const std::stop_token& stopToken) {
            if (stopToken.stop_requested()) {
                throw std::system_error(std::make_error_code(std::errc::operation_canceled),
                                        "xlsx read canceled");
            }
        }

        QByteArray xmlBytes(const std::string& xml) {
            return QByteArray::fromRawData(xml.data(), static_cast<qsizetype>(xml.size()));
        }

        std::string toStdString(const QStringView value) {
            return value.toString().toStdString();
        }

        std::optional<int> columnIndexFromCellRef(const QStringView ref) {
            int index = 0;
            bool hasLetters = false;
            for (const auto character : ref) {
                if (!character.isLetter()) {
                    break;
                }
                hasLetters = true;
                index = (index * kSpreadsheetColumnBase) +
                        (character.toUpper().unicode() - QChar{'A'}.unicode() + 1);
                if (index > kMaxImportedColumns) {
                    return std::nullopt;
                }
            }
            if (!hasLetters || index <= 0) {
                return std::nullopt;
            }
            return index - 1;
        }

        std::size_t absoluteColumnSlotsFromDimensionRef(const QStringView ref) {
            const auto separator = ref.indexOf(':');
            const auto lastCell =
                separator >= 0 && separator + 1 < ref.size() ? ref.sliced(separator + 1) : ref;
            const auto columnIndex = columnIndexFromCellRef(lastCell);
            return columnIndex ? static_cast<std::size_t>(*columnIndex + 1) : 0;
        }

        std::optional<std::size_t> rowIndexFromRowRef(const QStringView ref) {
            if (ref.empty()) {
                return std::nullopt;
            }
            bool parsed = false;
            const auto row = ref.toULongLong(&parsed);
            if (!parsed || row == 0 || row > kMaxWorksheetRows) {
                throw XlsxFormatError("xlsx row index out of supported range");
            }
            return static_cast<std::size_t>(row - 1);
        }

        class XmlReadBudget final {
          public:
            explicit XmlReadBudget(std::stop_token stopToken) : stopToken_(std::move(stopToken)) {}

            void record(const QXmlStreamReader& reader) {
                constexpr std::size_t kMaxXmlTokens = 20'000'000;
                constexpr int kMaxXmlDepth = 64;
                throwIfImportCanceled(stopToken_);
                ++tokenCount_;
                if (reader.isStartElement()) {
                    ++depth_;
                } else if (reader.isEndElement() && depth_ > 0) {
                    --depth_;
                }
                if (tokenCount_ > kMaxXmlTokens || depth_ > kMaxXmlDepth) {
                    throw XlsxFormatError("xlsx XML payload too complex");
                }
            }

          private:
            std::stop_token stopToken_;
            std::size_t tokenCount_ = 0;
            int depth_ = 0;
        };

        class XmlTextBudget final {
          public:
            void record(const qsizetype characterCount) {
                constexpr qsizetype kMaxXmlTextCharacters = 134'217'728;
                totalCharacters_ += characterCount;
                if (totalCharacters_ > kMaxXmlTextCharacters) {
                    throw XlsxFormatError("xlsx text payload too large");
                }
            }

          private:
            qsizetype totalCharacters_ = 0;
        };

        void recordXmlToken(const QXmlStreamReader& reader, XmlReadBudget& budget) {
            budget.record(reader);
        }

        void appendCharacters(QString& output, const QStringView text, XmlTextBudget& textBudget) {
            constexpr qsizetype kMaxCellTextLength = 32768;
            if (output.size() + text.size() > kMaxCellTextLength) {
                throw XlsxFormatError("xlsx cell text too large");
            }
            textBudget.record(text.size());
            output += text;
        }

        void readTextElementInto(QXmlStreamReader& reader, XmlReadBudget& budget,
                                 XmlTextBudget& textBudget, QString& output) {
            while (!reader.atEnd() && !reader.hasError()) {
                reader.readNext();
                if (reader.atEnd()) {
                    break;
                }
                recordXmlToken(reader, budget);
                if (reader.isCharacters()) {
                    appendCharacters(output, reader.text(), textBudget);
                } else if (reader.isEndElement() && reader.name() == "t") {
                    break;
                }
            }
        }

        bool isBuiltInDateFormat(const unsigned formatId) {
            return (formatId >= 14 && formatId <= 22) || (formatId >= 27 && formatId <= 36) ||
                   (formatId >= 45 && formatId <= 47) || (formatId >= 50 && formatId <= 58);
        }

        enum class NumberFormat { Number, Date, Duration };

        NumberFormat customNumberFormat(const QStringView formatCode) {
            bool quoted = false;
            auto format = NumberFormat::Number;
            for (qsizetype index = 0; index < formatCode.size(); ++index) {
                const auto character = formatCode[index];
                if (character == '\\') {
                    ++index;
                    continue;
                }
                if (character == '"') {
                    quoted = !quoted;
                    continue;
                }
                if (quoted) {
                    continue;
                }
                if (character == '_' || character == '*') {
                    ++index;
                    continue;
                }
                if (character == '[') {
                    const auto start = index + 1;
                    while (index < formatCode.size() && formatCode[index] != ']') {
                        ++index;
                    }
                    const auto token = formatCode.sliced(start, index - start).toString().toLower();
                    if (index < formatCode.size() &&
                        (token == "h" || token == "hh" || token == "m" || token == "mm" ||
                         token == "s" || token == "ss")) {
                        return NumberFormat::Duration;
                    }
                    continue;
                }
                const auto lower = character.toLower();
                if (lower == 'y' || lower == 'd' || lower == 'h' || lower == 'm' || lower == 's') {
                    format = NumberFormat::Date;
                }
            }
            return format;
        }

        std::vector<bool> parseDateStyles(const std::string& xml, const std::stop_token& stopToken,
                                          std::vector<bool>& durationStyles) {
            std::vector<unsigned> formatIds;
            std::unordered_set<unsigned> customDateFormats;
            std::unordered_set<unsigned> durationFormats{46}; // Built-in [h]:mm:ss.
            if (xml.empty()) {
                return {};
            }
            QXmlStreamReader reader(xmlBytes(xml));
            XmlReadBudget budget(stopToken);
            bool inCellFormats = false;
            while (!reader.atEnd()) {
                reader.readNext();
                recordXmlToken(reader, budget);
                if (reader.isStartElement() && reader.name() == "numFmt") {
                    bool parsed = false;
                    const auto formatId = reader.attributes().value("numFmtId").toUInt(&parsed);
                    if (parsed) {
                        const auto format =
                            customNumberFormat(reader.attributes().value("formatCode"));
                        if (format == NumberFormat::Duration) {
                            durationFormats.insert(formatId);
                        } else if (format == NumberFormat::Date) {
                            customDateFormats.insert(formatId);
                        }
                    }
                } else if (reader.isStartElement() && reader.name() == "cellXfs") {
                    inCellFormats = true;
                } else if (inCellFormats && reader.isStartElement() && reader.name() == "xf") {
                    bool parsed = false;
                    const auto formatId = reader.attributes().value("numFmtId").toUInt(&parsed);
                    formatIds.push_back(parsed ? formatId : 0);
                } else if (reader.isEndElement() && reader.name() == "cellXfs") {
                    inCellFormats = false;
                }
            }
            if (reader.hasError()) {
                throw XlsxFormatError("cannot parse xlsx styles");
            }
            std::vector<bool> dateStyles;
            dateStyles.reserve(formatIds.size());
            durationStyles.reserve(formatIds.size());
            for (const auto formatId : formatIds) {
                const bool duration = durationFormats.contains(formatId);
                durationStyles.push_back(duration);
                dateStyles.push_back(!duration && (isBuiltInDateFormat(formatId) ||
                                                   customDateFormats.contains(formatId)));
            }
            return dateStyles;
        }

        bool usesDate1904(const std::string& workbookXml, const std::stop_token& stopToken) {
            QXmlStreamReader reader(xmlBytes(workbookXml));
            XmlReadBudget budget(stopToken);
            while (!reader.atEnd()) {
                reader.readNext();
                recordXmlToken(reader, budget);
                if (reader.isStartElement() && reader.name() == "workbookPr") {
                    const auto value = reader.attributes().value("date1904").toString().toLower();
                    return value == "1" || value == "true";
                }
            }
            if (reader.hasError()) {
                throw XlsxFormatError("cannot parse xlsx workbook properties");
            }
            return false;
        }

        std::string excelDateValue(const QString& rawValue, const bool date1904) {
            bool parsed = false;
            const double serial = rawValue.toDouble(&parsed);
            if (!parsed || !std::isfinite(serial) || serial < 0.0) {
                throw XlsxFormatError("invalid xlsx date serial");
            }
            // 2958465 is 9999-12-31, the last Excel day; larger values must not reach the cast.
            if (serial >= 2'958'466.0) {
                throw XlsxFormatError("xlsx date serial out of supported range");
            }
            auto wholeDays = static_cast<qint64>(std::floor(serial));
            auto seconds = static_cast<qint64>(
                std::llround((serial - static_cast<double>(wholeDays)) * 86'400.0));
            if (seconds == 86'400) {
                ++wholeDays;
                seconds = 0;
            }
            QDate baseDate = date1904 ? QDate{1904, 1, 1} : QDate{1899, 12, 31};
            if (!date1904 && wholeDays >= 60) {
                --wholeDays;
            }
            const auto date = baseDate.addDays(wholeDays);
            if (!date.isValid() || date.year() > 9999) {
                throw XlsxFormatError("xlsx date serial out of supported range");
            }
            const auto hours = seconds / 3'600;
            const auto minutes = (seconds % 3'600) / 60;
            const auto remainingSeconds = seconds % 60;
            return QStringLiteral("%1T%2:%3:%4")
                .arg(date.toString(QStringLiteral("yyyy-MM-dd")))
                .arg(hours, 2, 10, QChar{'0'})
                .arg(minutes, 2, 10, QChar{'0'})
                .arg(remainingSeconds, 2, 10, QChar{'0'})
                .toStdString();
        }

        std::string excelDurationValue(const QString& rawValue) {
            bool parsed = false;
            const double serial = rawValue.toDouble(&parsed);
            const double roundedSeconds = std::round(std::abs(serial) * 86'400.0);
            // The exclusive bound prevents an out-of-range integer conversion.
            if (!parsed || !std::isfinite(roundedSeconds) || roundedSeconds >= 0x1p63) {
                throw XlsxFormatError("invalid or out-of-range xlsx duration serial");
            }
            const auto seconds = static_cast<qint64>(roundedSeconds);
            return QStringLiteral("%1%2:%3:%4")
                .arg(serial < 0.0 && seconds != 0 ? "-" : "")
                .arg(seconds / 3'600)
                .arg((seconds % 3'600) / 60, 2, 10, QChar{'0'})
                .arg(seconds % 60, 2, 10, QChar{'0'})
                .toStdString();
        }

        std::string decodeCellValue(const QString& rawValue, const QStringView type,
                                    const std::vector<std::string>& sharedStrings,
                                    const bool dateStyle, const bool date1904) {
            if (rawValue.isEmpty()) {
                return {};
            }
            if (type == "s") {
                bool parsed = false;
                const auto index = rawValue.toInt(&parsed);
                if (parsed && index >= 0 &&
                    static_cast<std::size_t>(index) < sharedStrings.size()) {
                    return sharedStrings[static_cast<std::size_t>(index)];
                }
                throw XlsxFormatError("invalid xlsx shared string index");
            }
            if (dateStyle && (type.empty() || type == "n")) {
                return excelDateValue(rawValue, date1904);
            }
            return rawValue.toStdString();
        }

        RawCell originalCellValue(const QString& rawValue, const QStringView type,
                                  const std::string& decoded, const bool dateStyle,
                                  const bool date1904) {
            using Kind = RawCell::Kind;
            if (rawValue.isEmpty()) {
                return {Kind::String, {}};
            }
            if (type == "b") {
                return {Kind::Boolean, rawValue == "0" ? "False" : "True"};
            }
            if (type == "d" || (dateStyle && (type.empty() || type == "n"))) {
                QDate date;
                QTime time;
                Kind kind = Kind::DateTime;
                if (type == "d") {
                    if (rawValue.size() == 10) {
                        date = QDate::fromString(rawValue, Qt::ISODate);
                        kind = Kind::Date;
                    } else if (!rawValue.contains('T')) {
                        time = QTime::fromString(rawValue, Qt::ISODateWithMs);
                        kind = Kind::Time;
                    } else {
                        const auto datetime = QDateTime::fromString(rawValue, Qt::ISODateWithMs);
                        date = datetime.date();
                        time = datetime.time();
                    }
                } else {
                    // openpyxl rounds serial fractions to milliseconds, including midnight.
                    const double serial = rawValue.toDouble(); // validated by decodeCellValue
                    auto days = static_cast<qint64>(std::floor(serial));
                    const auto millis = static_cast<qint64>(
                        std::nearbyint((serial - static_cast<double>(days)) * 86'400'000.0));
                    if (serial < 1.0 && millis < 86'400'000) {
                        kind = Kind::Time;
                    }
                    if (!date1904 && serial > 0.0 && serial < 60.0) {
                        ++days;
                    }
                    date = (date1904 ? QDate{1904, 1, 1} : QDate{1899, 12, 30})
                               .addDays(days + millis / 86'400'000);
                    time = QTime::fromMSecsSinceStartOfDay(static_cast<int>(millis % 86'400'000));
                }
                if ((kind != Kind::Time && !date.isValid()) ||
                    (kind != Kind::Date && !time.isValid())) {
                    throw XlsxFormatError("invalid xlsx original date or time");
                }
                auto value = kind == Kind::Time ? QString{} : date.toString(Qt::ISODate);
                if (kind != Kind::Date) {
                    if (kind == Kind::DateTime) {
                        value += ' ';
                    }
                    value += time.toString(QStringLiteral("HH:mm:ss"));
                    if (time.msec() != 0) {
                        value += QStringLiteral(".%1").arg(time.msec() * 1000, 6, 10, QChar{'0'});
                    }
                }
                return {kind, value.toStdString()};
            }
            if (type.empty() || type == "n") {
                auto value = rawValue.toStdString();
                if (value.find_first_of(".eE") == std::string::npos) {
                    const auto digits = std::string_view{value}.substr(
                        value.front() == '+' || value.front() == '-' ? 1 : 0);
                    if (digits.empty() || !std::ranges::all_of(digits, [](const char character) {
                            return character >= '0' && character <= '9';
                        })) {
                        throw XlsxFormatError("invalid xlsx original number");
                    }
                    const auto first = value.find_first_not_of("+-0");
                    value = first == std::string::npos
                                ? "0"
                                : (value.front() == '-' ? "-" : "") + value.substr(first);
                } else {
                    bool parsed = false;
                    const double number = rawValue.toDouble(&parsed);
                    if (!parsed || !std::isfinite(number)) {
                        throw XlsxFormatError("invalid xlsx original number");
                    }
                    std::array<char, 64> buffer{};
                    const auto [end, error] =
                        std::to_chars(buffer.data(), buffer.data() + buffer.size(), number,
                                      std::chars_format::scientific);
                    if (error != std::errc{}) {
                        throw XlsxFormatError("cannot format xlsx original number");
                    }
                    value.assign(buffer.data(), end);
                    const auto exponentAt = value.find('e');
                    const auto exponent =
                        QString::fromStdString(value.substr(exponentAt + 1)).toInt();
                    // Python repr uses fixed notation for exponents -4 through 15.
                    if (exponent >= -4 && exponent < 16) {
                        const bool negative = value.front() == '-';
                        auto digits =
                            value.substr(negative ? 1 : 0, exponentAt - (negative ? 1 : 0));
                        std::erase(digits, '.');
                        const int point = exponent + 1;
                        if (point <= 0) {
                            value =
                                "0." + std::string(static_cast<std::size_t>(-point), '0') + digits;
                        } else if (static_cast<std::size_t>(point) >= digits.size()) {
                            value =
                                digits +
                                std::string(static_cast<std::size_t>(point) - digits.size(), '0') +
                                ".0";
                        } else {
                            digits.insert(static_cast<std::size_t>(point), 1, '.');
                            value = std::move(digits);
                        }
                        if (negative) {
                            value.insert(value.begin(), '-');
                        }
                    }
                }
                return {Kind::Number, std::move(value)};
            }
            return {Kind::String, decoded};
        }

        struct CellRawValue {
            QString text;
            bool hasFormula = false;
            bool hasCachedValue = false;
        };

        std::string normalizeWorksheetTarget(const std::string& target) {
            QString path = QString::fromStdString(target);
            if (path.startsWith('/')) {
                path.remove(0, 1);
            } else if (!path.startsWith("xl/")) {
                path = "xl/" + path;
            }
            path = QDir::cleanPath(path);
            if (path == "." || path.startsWith("../") || path.contains("/../")) {
                throw XlsxFormatError("unsafe xlsx worksheet target");
            }
            if (!path.startsWith("xl/worksheets/") || !path.endsWith(".xml")) {
                throw XlsxFormatError("unexpected xlsx worksheet target");
            }
            return path.toStdString();
        }

        bool isRelationshipIdAttribute(const QXmlStreamAttribute& attribute) {
            return attribute.qualifiedName() == "r:id" ||
                   (attribute.name() == "id" &&
                    attribute.namespaceUri() ==
                        QStringLiteral(
                            "http://schemas.openxmlformats.org/officeDocument/2006/relationships"));
        }

        class SheetRowsParser final {
          public:
            SheetRowsParser(const std::vector<std::string>& sharedStrings,
                            const std::vector<bool>& dateStyles,
                            const std::vector<bool>& durationStyles, const bool date1904,
                            const std::size_t rowsPerChunk,
                            const XlsxWorkbookReader::SheetChunkConsumer& consume,
                            SpreadsheetTable metadata, std::stop_token stopToken,
                            std::function<bool()> skipRestOfSheet = {})
                : sharedStrings_(sharedStrings), dateStyles_(dateStyles),
                  durationStyles_(durationStyles), date1904_(date1904), rowsPerChunk_(rowsPerChunk),
                  consume_(consume), skipRestOfSheet_(std::move(skipRestOfSheet)),
                  metadata_(std::move(metadata)), readBudget_(std::move(stopToken)) {
                if (rowsPerChunk_ == 0 || rowsPerChunk_ > kMaxWorksheetRows) {
                    throw std::invalid_argument("xlsx chunk row count is out of range");
                }
                pendingRows_.reserve(rowsPerChunk_);
            }

            void addData(const std::string_view data) {
                if (skipped_) {
                    return;
                }
                reader_.addData(QByteArray{data.data(), static_cast<qsizetype>(data.size())});
                parseAvailable();
            }

            void finish() {
                if (skipped_) {
                    return;
                }
                parseAvailable();
                if (!documentComplete_ || reader_.hasError()) {
                    throw XlsxFormatError("cannot parse xlsx worksheet");
                }
                flush(true);
            }

          private:
            void parseAvailable() {
                while (!skipped_ && !reader_.atEnd()) {
                    const auto token = reader_.readNext();
                    if (token == QXmlStreamReader::Invalid &&
                        reader_.error() == QXmlStreamReader::PrematureEndOfDocumentError) {
                        return;
                    }
                    recordXmlToken(reader_, readBudget_);
                    if (reader_.isStartElement() && reader_.name() == "dimension") {
                        handleDimension();
                    } else if (reader_.isStartElement() && reader_.name() == "row") {
                        startRow();
                    } else if (inRow_ && reader_.isStartElement() && reader_.name() == "c") {
                        startCell();
                    } else if (inCell_) {
                        handleCellToken();
                    } else if (reader_.isEndElement() && reader_.name() == "row") {
                        finishRow();
                    } else if (reader_.isEndDocument()) {
                        documentComplete_ = true;
                    }
                }
                if (reader_.hasError() &&
                    reader_.error() != QXmlStreamReader::PrematureEndOfDocumentError) {
                    throw XlsxFormatError("cannot parse xlsx worksheet");
                }
            }

            void handleDimension() {
                expectedColumns_ =
                    absoluteColumnSlotsFromDimensionRef(reader_.attributes().value("ref"));
                if (expectedColumns_ > 0) {
                    currentRow_.reserve(expectedColumns_);
                }
            }

            void startRow() {
                // A consumer that may leave the sheet is asked before this row is read (review of
                // pull request 25). Without one the full chunk still waits for the row, as the
                // P69 text cap test counts.
                if (skipRestOfSheet_ && pendingRows_.size() == rowsPerChunk_) {
                    flush(false);
                    if (skipped_) {
                        return;
                    }
                }
                currentRow_.clear();
                currentRawRow_.clear();
                if (expectedColumns_ > 0) {
                    currentRow_.reserve(expectedColumns_);
                }
                currentRowIndex_ = rowIndexFromRowRef(reader_.attributes().value("r"));
                nextColumnIndex_ = 0;
                inRow_ = true;
            }

            void startCell() {
                const auto attributes = reader_.attributes();
                cellRef_ = attributes.value("r").toString();
                cellType_ = attributes.value("t").toString();
                cellStyleIndex_ = attributes.value("s").toUInt(&cellStyleParsed_);
                cellValue_ = {};
                inCell_ = true;
                inCellValue_ = false;
            }

            void handleCellToken() {
                if (reader_.isStartElement() && reader_.name() == "f") {
                    cellValue_.hasFormula = true;
                } else if (reader_.isStartElement() &&
                           (reader_.name() == "v" || reader_.name() == "t")) {
                    cellValue_.hasCachedValue = true;
                    inCellValue_ = true;
                } else if (inCellValue_ && reader_.isCharacters()) {
                    appendCharacters(cellValue_.text, reader_.text(), textBudget_);
                } else if (reader_.isEndElement() &&
                           (reader_.name() == "v" || reader_.name() == "t")) {
                    inCellValue_ = false;
                } else if (reader_.isEndElement() && reader_.name() == "c") {
                    finishCell();
                }
            }

            void finishCell() {
                if (cellValue_.hasFormula && !cellValue_.hasCachedValue) {
                    throw XlsxFormatError("xlsx formula cell has no cached value");
                }
                const auto columnIndex = columnIndexFromCellRef(cellRef_);
                // A cell past the last imported column is skipped, with or without "r" (P69). A
                // valid reference past it (letters, as "SS1") also places the next cells without
                // "r" past it; a malformed reference only skips its own cell (Codex review).
                if (!columnIndex && !cellRef_.isEmpty() && cellRef_.front().isLetter()) {
                    nextColumnIndex_ = static_cast<std::size_t>(kMaxImportedColumns);
                }
                if (!columnIndex &&
                    (!cellRef_.isEmpty() ||
                     nextColumnIndex_ >= static_cast<std::size_t>(kMaxImportedColumns))) {
                    inCell_ = false;
                    return;
                }
                const auto resolvedColumn =
                    columnIndex ? static_cast<std::size_t>(*columnIndex) : nextColumnIndex_;
                currentRow_.resize(std::max<std::size_t>(currentRow_.size(), resolvedColumn + 1));
                const bool dateStyle = cellStyleParsed_ && cellStyleIndex_ < dateStyles_.size() &&
                                       dateStyles_[cellStyleIndex_];
                const bool durationStyle =
                    cellStyleParsed_ && cellStyleIndex_ < durationStyles_.size() &&
                    durationStyles_[cellStyleIndex_] && (cellType_.isEmpty() || cellType_ == "n") &&
                    !cellValue_.text.isEmpty();
                currentRow_[resolvedColumn] =
                    durationStyle ? excelDurationValue(cellValue_.text)
                                  : decodeCellValue(cellValue_.text, cellType_, sharedStrings_,
                                                    dateStyle, date1904_);
                decodedBytes_ += currentRow_[resolvedColumn].size();
                if (decodedBytes_ > kMaxWorksheetDecodedBytes) {
                    throw XlsxFormatError("xlsx worksheet expands to too much text");
                }
                currentRawRow_.resize(currentRow_.size(), RawCell{RawCell::Kind::String, {}});
                currentRawRow_[resolvedColumn] =
                    durationStyle
                        ? RawCell{RawCell::Kind::String, currentRow_[resolvedColumn]}
                        : originalCellValue(cellValue_.text, cellType_, currentRow_[resolvedColumn],
                                            dateStyle, date1904_);
                nextColumnIndex_ = resolvedColumn + 1;
                ++totalCells_;
                if (totalCells_ > kMaxWorksheetCells) {
                    throw XlsxFormatError("xlsx worksheet has too many cells");
                }
                inCell_ = false;
            }

            void finishRow() {
                const auto rowIndex = currentRowIndex_.value_or(nextRowIndex_);
                if (rowIndex < nextRowIndex_) {
                    throw XlsxFormatError("xlsx rows are not ordered");
                }
                while (!skipped_ && nextRowIndex_ < rowIndex) {
                    appendRow({});
                }
                appendRow(std::move(currentRow_), std::move(currentRawRow_));
                currentRow_ = {};
                currentRawRow_ = {};
                inRow_ = false;
                currentRowIndex_.reset();
            }

            void appendRow(std::vector<std::string> row, std::vector<RawCell> rawRow = {}) {
                if (pendingRows_.size() == rowsPerChunk_) {
                    flush(false);
                }
                if (skipped_) {
                    return;
                }
                pendingRows_.push_back(std::move(row));
                pendingRawRows_.push_back(std::move(rawRow));
                ++nextRowIndex_;
                if (nextRowIndex_ > kMaxWorksheetRows) {
                    throw XlsxFormatError("xlsx worksheet has too many rows");
                }
            }

            void flush(const bool lastInSheet) {
                if (pendingRows_.empty() && emittedChunk_) {
                    return;
                }
                auto chunk = metadata_;
                chunk.firstRowNumber =
                    static_cast<long long>(nextRowIndex_ - pendingRows_.size()) + 1;
                chunk.rows.swap(pendingRows_);
                chunk.rawRows.swap(pendingRawRows_);
                pendingRows_.reserve(rowsPerChunk_);
                consume_(std::move(chunk), !emittedChunk_, lastInSheet);
                emittedChunk_ = true;
                // The package still decompresses the rest of the sheet; only the XML parse stops.
                skipped_ = !lastInSheet && skipRestOfSheet_ && skipRestOfSheet_();
            }

            QXmlStreamReader reader_;
            const std::vector<std::string>& sharedStrings_;
            const std::vector<bool>& dateStyles_;
            const std::vector<bool>& durationStyles_;
            bool date1904_ = false;
            std::size_t rowsPerChunk_;
            const XlsxWorkbookReader::SheetChunkConsumer& consume_;
            std::function<bool()> skipRestOfSheet_;
            SpreadsheetTable metadata_;
            std::vector<std::vector<std::string>> pendingRows_;
            std::vector<std::string> currentRow_;
            std::vector<std::vector<RawCell>> pendingRawRows_;
            std::vector<RawCell> currentRawRow_;
            QString cellRef_;
            QString cellType_;
            CellRawValue cellValue_;
            bool inRow_ = false;
            bool inCell_ = false;
            bool inCellValue_ = false;
            bool cellStyleParsed_ = false;
            std::optional<std::size_t> currentRowIndex_ = std::nullopt;
            std::size_t nextColumnIndex_ = 0;
            std::size_t expectedColumns_ = 0;
            std::size_t totalCells_ = 0;
            std::size_t decodedBytes_ = 0;
            std::size_t nextRowIndex_ = 0;
            unsigned int cellStyleIndex_ = 0;
            bool emittedChunk_ = false;
            bool skipped_ = false;
            bool documentComplete_ = false;
            XmlReadBudget readBudget_;
            XmlTextBudget textBudget_;
        };

    } // namespace

    // The package of one workbook and the parts every sheet reads: the sheet list, the
    // relationships, the shared strings, the styles and the 1904 date flag. Each reader loads
    // them in its own order (readRelationships, readSharedParts), so a workbook with two faults,
    // or a cancel between two parts, ends with the same error as before they shared this.
    struct XlsxWorkbookReader::OpenedWorkbook {
        std::filesystem::path filePath;
        XlsxPackage package;
        std::string workbookXml;
        std::vector<WorkbookSheet> sheets;
        std::string relationships;
        std::vector<std::string> sharedStrings;
        std::vector<bool> durationStyles;
        std::vector<bool> dateStyles;
        bool date1904 = false;

        OpenedWorkbook(const std::filesystem::path& path, const std::stop_token& stopToken,
                       const std::function<void()>& afterFirstChunkRead)
            : filePath(path), package(path, stopToken, afterFirstChunkRead),
              workbookXml(package.textEntry("xl/workbook.xml", true, stopToken)),
              sheets(workbookSheets(workbookXml, stopToken)) {}

        void readRelationships(const std::stop_token& stopToken) {
            relationships = package.textEntry("xl/_rels/workbook.xml.rels", true, stopToken);
        }

        void readSharedParts(const std::stop_token& stopToken) {
            sharedStrings = parseSharedStrings(
                package.textEntry("xl/sharedStrings.xml", false, stopToken), stopToken);
            dateStyles = parseDateStyles(package.textEntry("xl/styles.xml", false, stopToken),
                                         stopToken, durationStyles);
            date1904 = usesDate1904(workbookXml, stopToken);
        }

        [[nodiscard]] std::string worksheetEntry(const WorkbookSheet& sheet,
                                                 const std::stop_token& stopToken) const {
            return worksheetEntryForRelationship({relationships, sheet.relationshipId}, stopToken);
        }

        // Source fields of a sheet table, without rows.
        [[nodiscard]] SpreadsheetTable sheetMetadata(const WorkbookSheet& sheet) const {
            SpreadsheetTable table;
            table.sourcePath = filePath;
            table.sourceModifiedTimestamp = package.sourceSnapshot().modifiedTimestamp();
            table.sourceCreatedTimestamp = package.sourceSnapshot().createdTimestamp();
            table.sheetName = sheet.name;
            table.contentSha256 = package.contentSha256();
            return table;
        }

        [[nodiscard]] SpreadsheetTable readTable(const WorkbookSheet& sheet,
                                                 const std::string& entry,
                                                 const std::stop_token& stopToken) {
            const auto sheetXml = package.textEntry(entry, true, stopToken);
            auto table = sheetMetadata(sheet);
            parseSheetRowChunks(
                sheetXml, sharedStrings, dateStyles, durationStyles, date1904, kMaxWorksheetRows,
                [&](SpreadsheetTable chunk, const bool, const bool) { table = std::move(chunk); },
                table, stopToken);
            return table;
        }
    };

    SpreadsheetTable
    XlsxWorkbookReader::readFirstSheet(const std::filesystem::path& filePath,
                                       const std::stop_token& stopToken,
                                       const std::function<void()>& afterFirstChunkRead) {
        throwIfImportCanceled(stopToken);
        OpenedWorkbook workbook(filePath, stopToken, afterFirstChunkRead);
        throwIfImportCanceled(stopToken);
        workbook.readRelationships(stopToken);
        const auto& sheet = workbook.sheets.front();
        const auto entry = workbook.worksheetEntry(sheet, stopToken);
        workbook.readSharedParts(stopToken);
        throwIfImportCanceled(stopToken);
        return workbook.readTable(sheet, entry, stopToken);
    }

    std::vector<SpreadsheetTable>
    XlsxWorkbookReader::readSheets(const std::filesystem::path& filePath,
                                   const std::stop_token& stopToken,
                                   const std::function<void()>& afterFirstChunkRead) {
        throwIfImportCanceled(stopToken);
        OpenedWorkbook workbook(filePath, stopToken, afterFirstChunkRead);
        workbook.readRelationships(stopToken);
        workbook.readSharedParts(stopToken);
        std::vector<SpreadsheetTable> tables;
        tables.reserve(workbook.sheets.size());
        for (const auto& sheet : workbook.sheets) {
            throwIfImportCanceled(stopToken);
            tables.push_back(
                workbook.readTable(sheet, workbook.worksheetEntry(sheet, stopToken), stopToken));
        }
        return tables;
    }

    void XlsxWorkbookReader::readSheetChunks(const std::filesystem::path& filePath,
                                             const std::size_t rowsPerChunk,
                                             const SheetChunkConsumer& consume,
                                             const std::stop_token& stopToken,
                                             const std::function<void()>& afterFirstChunkRead,
                                             const std::function<bool()>& skipRestOfSheet) {
        throwIfImportCanceled(stopToken);
        OpenedWorkbook workbook(filePath, stopToken, afterFirstChunkRead);
        workbook.readRelationships(stopToken);
        workbook.readSharedParts(stopToken);
        for (const auto& sheet : workbook.sheets) {
            throwIfImportCanceled(stopToken);
            const auto worksheetEntry = workbook.worksheetEntry(sheet, stopToken);
            SheetRowsParser parser{workbook.sharedStrings,
                                   workbook.dateStyles,
                                   workbook.durationStyles,
                                   workbook.date1904,
                                   rowsPerChunk,
                                   consume,
                                   workbook.sheetMetadata(sheet),
                                   stopToken,
                                   skipRestOfSheet};
            workbook.package.streamTextEntry(
                worksheetEntry, true, [&](const std::string_view chunk) { parser.addData(chunk); },
                stopToken);
            parser.finish();
        }
    }

    std::vector<std::string>
    XlsxWorkbookReader::parseSharedStrings(const std::string& xml,
                                           const std::stop_token& stopToken) {
        std::vector<std::string> values;
        if (xml.empty()) {
            return values;
        }
        QXmlStreamReader reader(xmlBytes(xml));
        QString current;
        current.reserve(kDefaultSharedStringReserve);
        bool inString = false;
        int phoneticDepth = 0;
        XmlReadBudget budget(stopToken);
        XmlTextBudget textBudget;
        while (!reader.atEnd()) {
            reader.readNext();
            recordXmlToken(reader, budget);
            if (reader.isStartElement() && reader.name() == "sst") {
                bool parsed = false;
                const auto count = reader.attributes().value("uniqueCount").toInt(&parsed);
                if (parsed && count > static_cast<int>(kMaxSharedStrings)) {
                    throw XlsxFormatError("xlsx shared strings exceed supported limit");
                }
                if (parsed && count > 0) {
                    values.reserve(static_cast<std::size_t>(count));
                }
            }
            if (reader.isStartElement() && reader.name() == "si") {
                current.clear();
                inString = true;
                phoneticDepth = 0;
            } else if (inString && reader.isStartElement() && reader.name() == "rPh") {
                ++phoneticDepth;
            } else if (inString && reader.isEndElement() && reader.name() == "rPh" &&
                       phoneticDepth > 0) {
                --phoneticDepth;
            } else if (inString && phoneticDepth > 0) {
                continue;
            } else if (inString && reader.isStartElement() && reader.name() == "t") {
                readTextElementInto(reader, budget, textBudget, current);
            } else if (reader.isEndElement() && reader.name() == "si") {
                if (values.size() >= kMaxSharedStrings) {
                    throw XlsxFormatError("xlsx shared strings exceed supported limit");
                }
                values.push_back(current.toStdString());
                inString = false;
            }
        }
        if (reader.hasError()) {
            throw XlsxFormatError("cannot parse xlsx shared strings");
        }
        return values;
    }

    std::vector<XlsxWorkbookReader::WorkbookSheet>
    XlsxWorkbookReader::workbookSheets(const std::string& xml, const std::stop_token& stopToken) {
        std::vector<WorkbookSheet> relationships;
        std::unordered_set<std::string> seenRelationships;
        QXmlStreamReader reader(xmlBytes(xml));
        while (!reader.atEnd()) {
            throwIfImportCanceled(stopToken);
            reader.readNext();
            if (!reader.isStartElement() || reader.name() != "sheet") {
                continue;
            }
            const auto attributes = reader.attributes();
            const auto relationship = std::ranges::find_if(attributes, isRelationshipIdAttribute);
            if (relationship == attributes.end()) {
                throw XlsxFormatError("xlsx worksheet has no relationship id");
            }
            auto identifier = toStdString(relationship->value());
            if (identifier.empty() || !seenRelationships.insert(identifier).second) {
                throw XlsxFormatError("xlsx worksheet relationship id is invalid or duplicated");
            }
            relationships.push_back({std::move(identifier), toStdString(attributes.value("name"))});
            if (relationships.size() > kMaxWorksheets) {
                throw XlsxFormatError("xlsx workbook has too many worksheets");
            }
        }
        if (reader.hasError()) {
            throw XlsxFormatError("cannot parse xlsx workbook sheets");
        }
        if (relationships.empty()) {
            throw XlsxFormatError("xlsx workbook has no sheet relationship");
        }
        return relationships;
    }

    std::string
    XlsxWorkbookReader::worksheetEntryForRelationship(const WorksheetRelationshipRequest& request,
                                                      const std::stop_token& stopToken) {
        QXmlStreamReader reader(xmlBytes(request.xml));
        while (!reader.atEnd()) {
            throwIfImportCanceled(stopToken);
            reader.readNext();
            if (!reader.isStartElement() || reader.name() != "Relationship") {
                continue;
            }
            std::string identifier;
            std::string target;
            for (const auto& attribute : reader.attributes()) {
                if (attribute.name() == "Id") {
                    identifier = toStdString(attribute.value());
                } else if (attribute.name() == "Target") {
                    target = toStdString(attribute.value());
                }
            }
            if (identifier == request.relationshipId && !target.empty()) {
                return normalizeWorksheetTarget(target);
            }
        }
        throw XlsxFormatError("xlsx worksheet relationship not found");
    }

    void XlsxWorkbookReader::parseSheetRowChunks(
        const std::string& xml, const std::vector<std::string>& sharedStrings,
        const std::vector<bool>& dateStyles, const std::vector<bool>& durationStyles,
        const bool date1904, const std::size_t rowsPerChunk, const SheetChunkConsumer& consume,
        const SpreadsheetTable& metadata, const std::stop_token& stopToken) {
        SheetRowsParser parser{sharedStrings, dateStyles, durationStyles, date1904,
                               rowsPerChunk,  consume,    metadata,       stopToken};
        parser.addData(xml);
        parser.finish();
    }

} // namespace ssa::infra::importing
