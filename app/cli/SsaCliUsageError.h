// Exception that tells a command line the user has to fix from a failure while running.
#pragma once

#include <stdexcept>

namespace ssa::app::cli {

    // A command line the user has to fix. The CLI exits with 2 for it and with 1 for a failure
    // while running (owner decision 2026-11-25).
    class SsaCliUsageError final : public std::invalid_argument {
      public:
        using std::invalid_argument::invalid_argument;
    };

} // namespace ssa::app::cli
