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
        // Keeps the roots as given: the program makes its policy on the GUI thread, before the
        // window shows, and a network folder that does not answer would hold it there. validate
        // resolves them in this order and stops at the one that holds the path, so a root that may
        // be on the network goes last.
        explicit OpenPathPolicy(std::vector<std::filesystem::path> allowedRoots);

        // Performs filesystem canonicalization and status reads, which wait for a network folder
        // that does not answer: never on the GUI thread (P200; until 2026-12-24 the open command
        // called it there).
        // On success `resolved`, when given, receives the path that was checked: the opener opens
        // that value and never resolves the request a second time (review of pull request 13).
        [[nodiscard]] ports::ExternalCommandResult
        validate(const std::filesystem::path& rawPath,
                 std::filesystem::path* resolved = nullptr) const;

      private:
        [[nodiscard]] static std::optional<std::filesystem::path>
        canonicalizePath(const std::filesystem::path& path);

        // The root resolved, when it is an absolute folder below a drive or a share.
        [[nodiscard]] static std::optional<std::filesystem::path>
        canonicalAllowedRoot(const std::filesystem::path& root);

        std::vector<std::filesystem::path> allowedRoots_;
    };

} // namespace ssa::platform
