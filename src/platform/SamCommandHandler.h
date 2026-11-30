// SamCommandHandler: opens the SAM home page, the SAM page of one SSA, or a page of the SAM tabs
// with the desktop URL handler (the system browser).

#pragma once

#include "ports/IExternalCommandPort.h"

#include <QUrl>

namespace ssa::platform {

    class SamCommandHandler final {
      public:
        explicit SamCommandHandler(QUrl samBaseUrl);

        [[nodiscard]] ports::ExternalCommandResult openHome() const;
        [[nodiscard]] ports::ExternalCommandResult openSsa(const std::string& ssaNumber) const;
        [[nodiscard]] static ports::ExternalCommandResult openWebPage(const std::string& url);

      private:
        QUrl samBaseUrl_;
    };

} // namespace ssa::platform
