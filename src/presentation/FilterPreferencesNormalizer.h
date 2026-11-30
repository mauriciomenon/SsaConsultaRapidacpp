// Normalizes saved filter preferences to the canonical form the filter panel uses (quick sector
// folded into the executor filter, no duplicated column filter, coherent status exclusion).
#pragma once

#include "ports/IUserPreferencesStore.h"

#include <vector>

namespace ssa::presentation {

    void normalizeFilterPreferences(ports::FilterPreferencesSnapshot& filters);
    void normalizeSavedFilterPreferences(std::vector<ports::SavedFilterSnapshot>& filters);

} // namespace ssa::presentation
