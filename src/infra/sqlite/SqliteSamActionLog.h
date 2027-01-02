// SqliteSamActionLog: ports::ISamActionLog in a small database of its own beside the main one
// (<stem>.sam.db).
#pragma once

#include "ports/ISamActionLog.h"

#include <filesystem>

namespace ssa::infra::sqlite {

    // A file of its own, as the analytics and the import databases: a write to the main database
    // makes the search index start over (SqliteSearchIndex), and a database reset would clear it.
    class SqliteSamActionLog final : public ports::ISamActionLog {
      public:
        explicit SqliteSamActionLog(const std::filesystem::path& databasePath);

        // <dir>/<stem>.sam.db for <dir>/<stem>.db.
        [[nodiscard]] static std::filesystem::path sidecarPath(const std::filesystem::path& dbPath);

        [[nodiscard]] std::optional<std::int64_t> start(ports::SamActionSource source,
                                                        ports::SamActionTime now,
                                                        ports::SamActionTime since,
                                                        const MayStart& mayStart) override;
        void finish(std::int64_t id, ports::SamActionTime now,
                    ports::SamActionOutcome outcome) override;

      private:
        std::filesystem::path file_;
    };

} // namespace ssa::infra::sqlite
