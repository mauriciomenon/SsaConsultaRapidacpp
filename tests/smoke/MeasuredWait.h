// Waits of the GUI tests that follow the speed the test runner measured (owner 2026-12-14: a limit
// comes from the measured speed, never from a larger fixed number).
// scripts/lazy_scripts/test-windows.ps1 exports SSA_TEST_SPEED_PERCENT (100 = factor 1) to every
// test it starts; without it, or with a value out of the runner's range, the base applies, as in
// cmake/SsaSlowTestTimeouts.cmake.in.
#pragma once

#include <QtGlobal>

namespace ssa::tests {

    // The base of a window exposure wait: the default of QTest::qWaitForWindowExposed, which 14
    // of these waits already used. A wait of 1000 ms failed on the Windows CI (P194, 2026-12-17)
    // and passed on rerun.
    inline constexpr int kWindowExposeBaseMs = 5000;

    [[nodiscard]] inline int measuredWaitMs(const int baseMs) {
        constexpr int kPercentScale = 100;
        constexpr int kMaxPercent = 300; // the ceiling of the runner (scripts/lib/host_load.ps1)
        int percent = qEnvironmentVariableIntValue("SSA_TEST_SPEED_PERCENT");
        if (percent < kPercentScale || percent > kMaxPercent) {
            percent = kPercentScale;
        }
        // Rounded up, so the wait is never below base x factor.
        return (baseMs * percent + kPercentScale - 1) / kPercentScale;
    }

    [[nodiscard]] inline int windowExposeWaitMs() {
        return measuredWaitMs(kWindowExposeBaseMs);
    }

} // namespace ssa::tests
