// Implementation of Utf8ConsoleOutput with the console code page calls of Windows.

#include "platform/Utf8ConsoleOutput.h"

#ifdef _WIN32
#include <windows.h>
#endif

namespace ssa::platform {

    Utf8ConsoleOutput::Utf8ConsoleOutput() {
#ifdef _WIN32
        // 0: the process has no console (a GUI start, a test runner); nothing to change.
        previousCodePage_ = GetConsoleOutputCP();
        changed_ = previousCodePage_ != 0 && SetConsoleOutputCP(CP_UTF8) != 0;
#endif
    }

    Utf8ConsoleOutput::~Utf8ConsoleOutput() {
#ifdef _WIN32
        if (changed_) {
            SetConsoleOutputCP(previousCodePage_);
        }
#endif
    }

    bool Utf8ConsoleOutput::refused() const noexcept {
        return previousCodePage_ != 0 && !changed_;
    }

} // namespace ssa::platform
