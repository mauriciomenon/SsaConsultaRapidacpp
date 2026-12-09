// RotatingLogWriter: thread-safe log file writer, one record per line, that rotates the file by
// size and keeps a limited number of rotated files.
// Synchronous on the calling thread, the GUI thread included, on purpose (Claude triage
// 2026-12-04, GUI-thread sweep item 11; no written owner source, audit G1/G2 2026-12-08): each
// line is on disk when the call returns, so the last lines before a crash are kept; a queue to a
// worker would lose them.

#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <mutex>
#include <string_view>

namespace ssa::platform {

    class RotatingLogWriter final {
      public:
        RotatingLogWriter(std::filesystem::path filePath, std::uintmax_t maximumFileBytes,
                          std::size_t maximumFiles);

        void append(std::string_view line);

      private:
        [[nodiscard]] std::filesystem::path rotatedPath(std::size_t index) const;
        void rotate();

        std::filesystem::path filePath_;
        std::uintmax_t maximumFileBytes_;
        std::size_t maximumFiles_;
        std::mutex mutex_;
    };

} // namespace ssa::platform
