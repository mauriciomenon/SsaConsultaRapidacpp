// Parses and validates the browse options; an invalid value is a usage error.
#include "SsaCliRequestMapper.h"

#include "SsaCliUsageError.h"
#include "domain/ColumnCatalog.h"
#include "domain/SsaTypes.h"

#include <QStringList>

#include <stdexcept>

namespace ssa::app::cli {

    namespace {

        int optionInt(const QCommandLineParser& parser, const QString& name, const int fallback) {
            if (!parser.isSet(name)) {
                return fallback;
            }
            bool ok = false;
            const int value = parser.value(name).toInt(&ok);
            if (!ok) {
                throw SsaCliUsageError("invalid integer option: " + name.toStdString());
            }
            return value;
        }

    } // namespace

    std::vector<std::string>
    SsaCliRequestMapper::requestedColumns(const QCommandLineParser& parser) {
        std::vector<std::string> columns;
        if (!parser.isSet("columns")) {
            return columns;
        }
        for (const auto& part : parser.value("columns").split(',', Qt::SkipEmptyParts)) {
            const auto key = part.trimmed().toStdString();
            if (key.empty()) {
                continue;
            }
            // agy audit 2026-11-30, item 16 (AI reviewer), fixed by Claude under the owner's
            // go-ahead of 2026-11-30: a column the catalog does not know is a command line to fix
            // (2).
            if (!domain::ColumnCatalog::contains(key)) {
                throw SsaCliUsageError("unknown column: " + key);
            }
            columns.push_back(key);
        }
        return columns;
    }

    domain::SsaPageRequest
    SsaCliRequestMapper::pageRequest(const QCommandLineParser& parser,
                                     const std::vector<std::string>& outputColumns) {
        domain::SsaPageRequest request;
        const int pageNumber = optionInt(parser, "page", 1);
        // P114: "--page 0" used to show page 1 without a word.
        if (pageNumber < 1) {
            throw SsaCliUsageError("--page must be at least 1");
        }
        request.pageIndex = static_cast<std::size_t>(pageNumber - 1);
        const int pageSize = optionInt(parser, "page-size", domain::kDefaultPageSize);
        if (pageSize < 1) {
            throw SsaCliUsageError("--page-size must be at least 1");
        }
        request.pageSize = static_cast<std::size_t>(pageSize);
        request.searchText = parser.value("search").toStdString();
        request.visibleColumns = outputColumns;
        request.excludeScaSesSte = !parser.isSet("include-sca-ses-ste");
        if (parser.isSet("asc") && parser.isSet("desc")) {
            throw SsaCliUsageError("--asc and --desc cannot be used together");
        }
        if (!parser.isSet("sort") && (parser.isSet("asc") || parser.isSet("desc"))) {
            throw SsaCliUsageError("--asc and --desc require --sort");
        }
        if (parser.isSet("sort")) {
            request.sort.columnKey = parser.value("sort").toStdString();
            // Same rule as SsaBrowseService: an empty key means no sort.
            if (!request.sort.columnKey.empty() &&
                !domain::ColumnCatalog::contains(request.sort.columnKey)) {
                throw SsaCliUsageError("unknown sort column: " + request.sort.columnKey);
            }
            request.sort.ascending = !parser.isSet("desc");
            request.sort.statusLast =
                domain::shouldApplyStatusLastTieBreaker(request.sort.columnKey);
        }
        return request;
    }

} // namespace ssa::app::cli
