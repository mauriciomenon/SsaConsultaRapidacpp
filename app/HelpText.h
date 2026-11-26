// Help text of the application, as shown by the help dialog.
#pragma once

#include <QString>

namespace ssa::app {

    // User help: the resources/help/*.txt files compiled into the binary, in file name order.
    [[nodiscard]] QString helpText();

} // namespace ssa::app
