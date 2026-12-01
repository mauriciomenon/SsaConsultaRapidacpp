// SamSite: ports::ISamSitePort over the configured SAM address (P126).
#pragma once

#include "ports/ISamSitePort.h"

#include <QUrl>

namespace ssa::platform {

    class SamSite final : public ports::ISamSitePort {
      public:
        explicit SamSite(QUrl samBaseUrl);

        [[nodiscard]] std::string homeUrl() const override;
        [[nodiscard]] std::optional<std::string> ssaUrl(std::string_view ssaNumber) const override;
        [[nodiscard]] bool isSamPage(std::string_view url) const override;
        [[nodiscard]] bool canOpenFile(std::string_view filePath) const override;
        [[nodiscard]] std::string fileNameStem(std::string_view title) const override;

      private:
        QUrl samBaseUrl_;
    };

} // namespace ssa::platform
