// OperationError: exception that crosses the ports with a user-safe message, a diagnostic text and
// the native result code of the failing call.
#pragma once

#include <stdexcept>
#include <string>
#include <utility>

namespace ssa::ports {

    class OperationError final : public std::runtime_error {
      public:
        // `nativeCode` is the result code of the failing call (SQLite's, for the database);
        // 0 when the error has none, so callers that need to tell causes apart need not parse
        // the diagnostic text.
        OperationError(const char* safeMessage, std::string diagnostic, const int nativeCode = 0)
            : std::runtime_error(safeMessage), diagnostic_(std::move(diagnostic)),
              nativeCode_(nativeCode) {}

        [[nodiscard]] const std::string& diagnostic() const noexcept {
            return diagnostic_;
        }

        [[nodiscard]] int nativeCode() const noexcept {
            return nativeCode_;
        }

      private:
        std::string diagnostic_;
        int nativeCode_;
    };

} // namespace ssa::ports
