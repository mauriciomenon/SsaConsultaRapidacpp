// Port for the history of the files the SAM tabs save (downloads, attachments, pages printed to
// PDF), kept so the SAM reports can be generated automatically later.
#pragma once

#include <string>

namespace ssa::ports {

    struct SamSavedFile {
        std::string savedAt;   // ISO 8601 local time
        std::string kind;      // "download" or "pdf"
        std::string sourceUrl; // the file or page address on the SAM
        std::string filePath;  // where it was saved
    };

    class ISamSavedFilesPort {
      public:
        virtual ~ISamSavedFilesPort() = default;

        // Throws std::runtime_error when the history cannot be written.
        virtual void append(const SamSavedFile& file) = 0;
    };

} // namespace ssa::ports
