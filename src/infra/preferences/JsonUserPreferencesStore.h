// JsonUserPreferencesStore: ports::IUserPreferencesStore over the preferences JSON file; a save
// replaces only the keys this instance changed, so two open windows keep each other's changes.
// Contract: docs/contracts/preferences-schema.md.

#pragma once

#include "ports/IUserPreferencesStore.h"

#include <QJsonObject>

#include <filesystem>
#include <mutex>

namespace ssa::infra::preferences {

    class JsonUserPreferencesStore final : public ports::IUserPreferencesStore {
      public:
        explicit JsonUserPreferencesStore(std::filesystem::path path);

        [[nodiscard]] ports::UserPreferencesSnapshot
        load(std::stop_token stopToken = {}) const override;
        [[nodiscard]] std::optional<ports::SetAsidePreferencesFile>
        setAsideUnreadable() const override;
        void save(const ports::UserPreferencesSnapshot& snapshot,
                  std::stop_token stopToken = {}) const override;

      private:
        std::filesystem::path path_;
        // P114 (owner 2026-11-25): what this instance last read or wrote. A save replaces only
        // the keys that changed since then, so two open windows keep each other's changes.
        mutable std::mutex baselineMutex_;
        mutable QJsonObject baseline_;
    };

} // namespace ssa::infra::preferences
