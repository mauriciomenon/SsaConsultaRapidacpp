// XlsxPackage: an .xlsx file captured in memory and opened as a zip archive, giving its XML
// entries as text or in chunks; XlsxFormatError marks content that is not a usable workbook.

#pragma once

#include "infra/import/SourceFileCapture.h"

#include <filesystem>
#include <functional>
#include <memory>
#include <stdexcept>
#include <stop_token>
#include <string>
#include <string_view>

namespace ssa::infra::importing {

    // The workbook content is not a usable XLSX (not a zip, damaged XML, a missing part, a
    // value or size past the supported limits). I/O, cancellation and deferral keep their own
    // types, so a rescan can set such a workbook aside and go on (P99).
    class XlsxFormatError final : public std::runtime_error {
      public:
        using std::runtime_error::runtime_error;
    };

    class XlsxPackage final {
      public:
        using EntryChunkConsumer = std::function<void(std::string_view)>;

        explicit XlsxPackage(const std::filesystem::path& path,
                             const std::stop_token& stopToken = {},
                             const std::function<void()>& afterFirstChunkRead = {});
        ~XlsxPackage();
        [[nodiscard]] const SourceFileSnapshot& sourceSnapshot() const;
        // SHA-256 (hex) of the captured bytes that every entry is read from.
        [[nodiscard]] const std::string& contentSha256() const;

        XlsxPackage(const XlsxPackage&) = delete;
        XlsxPackage& operator=(const XlsxPackage&) = delete;
        XlsxPackage(XlsxPackage&&) = delete;
        XlsxPackage& operator=(XlsxPackage&&) = delete;

        [[nodiscard]] std::string textEntry(const std::string& entryName, bool required,
                                            const std::stop_token& stopToken = {});
        void streamTextEntry(const std::string& entryName, bool required,
                             const EntryChunkConsumer& consume,
                             const std::stop_token& stopToken = {});

      private:
        class Storage;
        std::unique_ptr<Storage> storage_;
    };

} // namespace ssa::infra::importing
