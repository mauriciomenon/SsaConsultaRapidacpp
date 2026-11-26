// SqliteDatabaseValidator: ports::IDatabaseValidator that checks a file is a usable SSA database
// (integrity check, table columns, schema version) before the app adopts it.
// Contract: docs/contracts/sqlite-schema.md.

#pragma once

#include "ports/IDatabaseSwitchPorts.h"

namespace ssa::infra::sqlite {

    class SqliteDatabaseValidator final : public ports::IDatabaseValidator {
      public:
        [[nodiscard]] ports::DatabaseValidationResult
        validate(const std::filesystem::path& path, std::stop_token stopToken = {}) const override;
    };

} // namespace ssa::infra::sqlite
