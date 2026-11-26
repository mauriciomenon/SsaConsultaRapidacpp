// computeDetailsPanelGeometry: minimum, preferred and maximum width of the details panel for a
// window width and the width or window share the user asked for.
#pragma once

#include "ports/UserPreferenceDefaults.h"

#include <algorithm>

namespace ssa::presentation::details_layout {

    struct DetailsPanelGeometry {
        int minimumWidth;
        int preferredWidth;
        int maximumWidth;
    };

    // requestedWidth is the width the user chose (details_panel_width); a positive
    // requestedPercent (details_panel_width_percent) asks for that share of the window instead.
    // The preferred width is either bounded to the room the window gives.
    inline DetailsPanelGeometry computeDetailsPanelGeometry(const int viewportWidth,
                                                            const int requestedWidth,
                                                            const int requestedPercent) {
        const int normalizedViewport = viewportWidth > 0 ? viewportWidth : 1;

        const int maxByRatio = (normalizedViewport * ports::kMaxDetailsPanelWidthPercent) / 100;

        const int minimum = ports::kMinDetailsPanelWidth;
        const int maximum = std::max(minimum, std::min(ports::kMaxDetailsPanelWidth, maxByRatio));
        const int requested = requestedPercent > 0
                                  ? (normalizedViewport * requestedPercent + 50) / 100
                                  : requestedWidth;
        const int preferred = std::clamp(requested, minimum, maximum);

        return {minimum, preferred, maximum};
    }

} // namespace ssa::presentation::details_layout
