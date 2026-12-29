// Implementation of the import path checks.

#include "infra/import/ImportPathValidation.h"

#include "domain/AsciiText.h"
#include "domain/Utf8Text.h"
#include "qt/FilesystemPath.h"

#include <algorithm>
#include <string_view>
#include <system_error>

namespace ssa::infra::importing {

    void appendDiagnostic(std::string& destination, const std::string_view diagnostic) {
        constexpr std::size_t kMaxDiagnosticBytes = 4'096;
        if (diagnostic.empty() || destination.size() >= kMaxDiagnosticBytes) {
            return;
        }
        if (!destination.empty()) {
            destination += "; ";
        }
        // The separator can reach the limit (4095 + 2 bytes): cut there instead of letting the
        // subtraction below wrap and append the whole diagnostic (PR #19 review).
        if (destination.size() >= kMaxDiagnosticBytes) {
            destination.resize(kMaxDiagnosticBytes);
            return;
        }
        destination.append(diagnostic.substr(
            0, domain::utf8PrefixLength(diagnostic, kMaxDiagnosticBytes - destination.size())));
    }

    std::string lowercaseExtension(const std::filesystem::path& path) {
        auto extension = qt::toUtf8(path.extension());
        std::ranges::transform(extension, extension.begin(), domain::ascii::toLower);
        return extension;
    }

    bool isSafeImportFilename(const std::filesystem::path& filename) {
        return !filename.empty() && filename == filename.filename() && filename != "." &&
               filename != "..";
    }

    std::string inputDirectoryRejectionReason(const std::filesystem::path& directory,
                                              std::string& diagnostic) {
        std::error_code error;
        const auto status = std::filesystem::symlink_status(directory, error);
        if (error == std::errc::no_such_file_or_directory) {
            return {};
        }
        if (error) {
            appendDiagnostic(diagnostic, "cannot inspect input directory: " + error.message());
            return "input_directory_status_unavailable";
        }
        if (std::filesystem::is_symlink(status)) {
            return "input_directory_symlink";
        }
        if (std::filesystem::exists(status) && !std::filesystem::is_directory(status)) {
            return "input_directory_not_directory";
        }
        return {};
    }

} // namespace ssa::infra::importing
