// JsonUserPreferencesStore: ports::IUserPreferencesStore over the preferences JSON file; a save
// replaces only the keys (and the entries of object keys) this instance changed, under a lock
// file, so two open windows keep each other's changes.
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
        [[nodiscard]] std::optional<std::filesystem::path> backup() const override;
        [[nodiscard]] ports::UserPreferencesSnapshot
        loadFile(const std::filesystem::path& path) const override;

      private:
        std::filesystem::path path_;
        // P114 (owner 2026-11-25): what this instance last read or wrote. A save replaces only
        // the keys that changed since then, so two open windows keep each other's changes.
        // After a save it is what this window wrote; defaults when there was no file at load, so
        // a file another window writes meanwhile is merged into, never overwritten. It is not
        // the merged file: that would make this window write its old values back over another
        // window's changes on a later save (2026-11-30).
        mutable std::mutex baselineMutex_;
        mutable QJsonObject baseline_;
    };

} // namespace ssa::infra::preferences
