// Cancelable file copy of the import: copyFileAtomically writes a temporary file and publishes
// it at the destination, returning the snapshot of the source it read.

#pragma once

#include "infra/import/SourceFileCapture.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <stop_token>
#include <string>
#include <system_error>
#include <utility>

namespace ssa::infra::importing {

    enum class FileCopyStatus {
        Succeeded,
        Canceled,
        Deferred,
        CleanupFailed,
        Failed,
    };

    struct FileCopyResult {
        FileCopyStatus status = FileCopyStatus::Failed;
        std::string diagnostic;
        std::string reason;
        std::optional<SourceFileSnapshot> sourceSnapshot;

        [[nodiscard]] bool ok() const {
            return status == FileCopyStatus::Succeeded;
        }
    };

    using FileCopyFirstChunkWrittenHook = std::function<void()>;

    struct FileCopyRequest {
        FileCopyRequest(const std::filesystem::path& source,
                        const std::filesystem::path& destination,
                        FileCopyFirstChunkWrittenHook afterFirstChunkWritten = {})
            : source(source), destination(destination),
              afterFirstChunkWritten(std::move(afterFirstChunkWritten)) {}

        const std::filesystem::path& source;
        const std::filesystem::path& destination;
        FileCopyFirstChunkWrittenHook afterFirstChunkWritten{};
    };

    struct FileIdentitySnapshot {
        std::string value;
        std::uintmax_t size = 0;
    };

    [[nodiscard]] std::optional<FileIdentitySnapshot>
    inspectFileIdentity(const std::filesystem::path& path, std::error_code& error);

    [[nodiscard]] FileCopyResult copyFileAtomically(const FileCopyRequest& request,
                                                    std::stop_token stopToken = {});

} // namespace ssa::infra::importing
