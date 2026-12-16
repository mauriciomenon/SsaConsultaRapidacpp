// Path checks shared by the import: safe file names, lowercase extension and the reason an
// input directory is rejected. Also the diagnostic text the import steps join.

#pragma once

#include <filesystem>
#include <string>
#include <string_view>

namespace ssa::infra::importing {

    [[nodiscard]] bool isSafeImportFilename(const std::filesystem::path& filename);
    // ASCII-lowercased extension in UTF-8 (path::string() would use the ANSI code page on
    // Windows and throw for characters outside it).
    [[nodiscard]] std::string lowercaseExtension(const std::filesystem::path& path);
    [[nodiscard]] std::string inputDirectoryRejectionReason(const std::filesystem::path& directory,
                                                            std::string& diagnostic);
    // Appends one diagnostic, "; " between entries; the whole text stops at 4096 bytes.
    void appendDiagnostic(std::string& destination, std::string_view diagnostic);

} // namespace ssa::infra::importing
