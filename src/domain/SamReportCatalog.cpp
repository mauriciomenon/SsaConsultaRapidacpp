// Implementation of SamReportCatalog: which report a downloaded file is and whether the import has
// a profile for it.
#include "domain/SamReportCatalog.h"

#include "domain/AsciiText.h"
#include "domain/SsaImportPolicy.h"

#include <algorithm>
#include <string>

namespace ssa::domain {

    bool hasImportProfile(const SamReport& report) {
        return SsaImportPolicy::classifySourceProfile(std::string{report.title}) !=
               SsaImportPolicy::SourceProfile::Geral;
    }

    const SamReport* samReportForFile(const std::string_view fileName) {
        // The SAM writes "<title>_<date>" or "<title> - <date>", and a title has no digit; a copy
        // adds " (n)" after the time.
        const auto beforeDate = fileName.substr(0, fileName.find_first_of("0123456789"));
        const auto title = beforeDate.substr(0, beforeDate.find_last_not_of(" -_") + 1);
        const auto found = std::ranges::find_if(kSamReports, [title](const SamReport& report) {
            return std::ranges::equal(report.title, title, {}, ascii::toLower, ascii::toLower);
        });
        return found == kSamReports.end() ? nullptr : &*found;
    }

} // namespace ssa::domain
