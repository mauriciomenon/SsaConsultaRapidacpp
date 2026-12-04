// Port that captures the rows of a request into a frozen snapshot with its own browse and export
// ports. Contract: docs/contracts/frozen-search.md.
#pragma once

#include "ports/ISsaBrowsePort.h"
#include "ports/IWorkflowPorts.h"

#include <chrono>
#include <filesystem>

namespace ssa::ports {

    struct FrozenSearchSnapshot {
        std::shared_ptr<ISsaBrowsePort> browsePort;
        std::size_t rowCount{};
        std::uintmax_t fileBytes{};
        std::chrono::system_clock::time_point capturedAt;
        std::chrono::milliseconds captureDuration{};
        std::filesystem::path temporaryPath;
        std::shared_ptr<ISsaBrowsePort> detailsPort;
        // Writes the rows of the snapshot, never the live database (owner 2026-12-03).
        std::shared_ptr<IExportPort> exportPort;
        // Keeps the snapshot file: it is deleted where the last copy of this handle and of the
        // ports above is dropped. A closed tab drops it on a worker (owner 2026-12-04, P148 o7).
        std::shared_ptr<const void> files;
    };

    class IFrozenSearchPort {
      public:
        virtual ~IFrozenSearchPort() = default;
        [[nodiscard]] virtual FrozenSearchSnapshot
        capture(const domain::SsaPageRequest& request, std::stop_token stopToken = {}) const = 0;
    };

} // namespace ssa::ports
