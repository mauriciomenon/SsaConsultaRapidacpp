// Port for the SAM site as the SAM tabs inside the app see it: the pages they open and the check
// that keeps them on the SAM site. Contract: docs/contracts/gui-behavior.md.
#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace ssa::ports {

    class ISamSitePort {
      public:
        virtual ~ISamSitePort() = default;

        [[nodiscard]] virtual std::string homeUrl() const = 0;
        // The public page of one SSA; nothing when the number is not a valid SSA number.
        [[nodiscard]] virtual std::optional<std::string>
        ssaUrl(std::string_view ssaNumber) const = 0;
        // A page of the SAM site: the scheme, host and port of the SAM address and no user name in
        // the address. The blank page a new view starts on counts as one.
        [[nodiscard]] virtual bool isSamPage(std::string_view url) const = 0;
        // A file the SAM tabs saved (UTF-8 path) that the program may open with its default
        // application; the same rule the OpenPath command applies. Reads the file status.
        [[nodiscard]] virtual bool canOpenFile(std::string_view filePath) const = 0;
    };

} // namespace ssa::ports
