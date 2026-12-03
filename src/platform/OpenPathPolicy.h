// OpenPathPolicy: accepts a path to open only when it is absolute, resolves inside one of the
// allowed roots and is a folder or a file isOpenableFile accepts.

#pragma once

#include "ports/IExternalCommandPort.h"

#include <cstddef>
#include <filesystem>
#include <optional>
#include <vector>

namespace ssa::platform {

    // Owner 2026-11-30: a file opens with its default application only when it is a document,
    // sheet, image, page or archive the SAM saves (pdf, xls, xlsx, docx, pptx, csv, txt, png,
    // jpg, jpeg, gif, bmp, tif, tiff, htm, html, mhtml, xml, json, zip; any case). Anything
    // else, a program or script above all, opens only as its folder. On Linux and macOS a file
    // with an execute permission is refused too, whatever its name. Reads the file status.
    [[nodiscard]] bool isOpenableFile(const std::filesystem::path& path);

    class OpenPathPolicy final {
      public:
        explicit OpenPathPolicy(std::vector<std::filesystem::path> allowedRoots);

        // Performs filesystem canonicalization and status reads. The open command calls it on
        // the GUI thread (DesktopExternalCommandPort requires that thread for QDesktopServices),
        // so it stays a few path checks (audit 2026-12-01, E3c: this said background before).
        // On success `resolved`, when given, receives the path that was checked: the opener opens
        // that value and never resolves the request a second time (review of pull request 13).
        [[nodiscard]] ports::ExternalCommandResult
        validate(const std::filesystem::path& rawPath,
                 std::filesystem::path* resolved = nullptr) const;

      private:
        [[nodiscard]] static std::optional<std::filesystem::path>
        canonicalizePath(const std::filesystem::path& path);

        std::vector<std::filesystem::path> canonicalAllowedRoots_;
        std::size_t rejectedAllowedRoots_{0};
    };

} // namespace ssa::platform
