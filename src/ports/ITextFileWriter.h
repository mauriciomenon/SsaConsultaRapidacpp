// ITextFileWriter: writes a text file the user chose (a report, an export), whole or not at all.
#pragma once

#include <filesystem>
#include <string_view>

namespace ssa::ports {

    class ITextFileWriter {
      public:
        virtual ~ITextFileWriter() = default;

        // False when the path is blank or the file cannot be written; a failed write never
        // leaves a partial file.
        [[nodiscard]] virtual bool writeText(const std::filesystem::path& path,
                                             std::string_view utf8) const = 0;
    };

} // namespace ssa::ports
