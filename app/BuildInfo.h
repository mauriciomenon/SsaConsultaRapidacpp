// Text that identifies this build (version, commit, compiler, Qt and SQLite) for --version and
// the About dialog.
#pragma once

#include <QString>

namespace ssa::app {

    [[nodiscard]] QString buildCompilerDescription();
    [[nodiscard]] QString buildInformation();

} // namespace ssa::app
