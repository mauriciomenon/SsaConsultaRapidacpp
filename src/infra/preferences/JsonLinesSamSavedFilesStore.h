// JsonLinesSamSavedFilesStore: ports::ISamSavedFilesPort that appends one JSON object per line to
// a file in the configuration folder (P126: the list the SAM report automation reads later).

#pragma once

#include "ports/ISamSavedFilesPort.h"

#include <filesystem>

namespace ssa::infra::preferences {

    class JsonLinesSamSavedFilesStore final : public ports::ISamSavedFilesPort {
      public:
        explicit JsonLinesSamSavedFilesStore(std::filesystem::path file);

        void append(const ports::SamSavedFile& file) override;

      private:
        std::filesystem::path file_;
    };

} // namespace ssa::infra::preferences
