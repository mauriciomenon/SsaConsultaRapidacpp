#pragma once

#include "ports/UserPreferenceDefaults.h"

#include <algorithm>

namespace ssa::presentation::details_layout {

    struct DetailsPanelGeometry {
        int minimumWidth;
        int preferredWidth;
        int maximumWidth;
    };

    // requestedWidth is the width the user chose (details_panel_width); the preferred width is
    // that width bounded to the room the window gives.
    inline DetailsPanelGeometry computeDetailsPanelGeometry(const int viewportWidth,
                                                            const int requestedWidth) {
        const int normalizedViewport = viewportWidth > 0 ? viewportWidth : 1;
        constexpr int kDetailsMaxRatioPercent = 50;

        const int maxByRatio = (normalizedViewport * kDetailsMaxRatioPercent) / 100;

        const int minimum = ports::kMinDetailsPanelWidth;
        const int maximum = std::max(minimum, std::min(ports::kMaxDetailsPanelWidth, maxByRatio));
        const int preferred = std::clamp(requestedWidth, minimum, maximum);

        return {minimum, preferred, maximum};
    }

} // namespace ssa::presentation::details_layout
