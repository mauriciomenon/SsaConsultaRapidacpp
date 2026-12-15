// Utf8ConsoleOutput: while it lives, the Windows console of this process shows UTF-8 text (P178:
// the CLI writes accented data and messages; a console left on code page 850 garbles them). The
// console gets its previous code page back when it ends. No console, or not Windows: no change.
#pragma once

namespace ssa::platform {

    class Utf8ConsoleOutput final {
      public:
        Utf8ConsoleOutput();
        ~Utf8ConsoleOutput();
        Utf8ConsoleOutput(const Utf8ConsoleOutput&) = delete;
        Utf8ConsoleOutput& operator=(const Utf8ConsoleOutput&) = delete;

        // True when a console was there and refused UTF-8: accented text may show wrong.
        [[nodiscard]] bool refused() const noexcept;

      private:
        unsigned previousCodePage_{0};
        bool changed_{false};
    };

} // namespace ssa::platform
