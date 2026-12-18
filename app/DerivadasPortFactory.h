// The derivadas port as the desktop app and the CLI build it, in one place (the two composition
// roots had the same three objects written twice).
#pragma once

#include "infra/sqlite/SqliteDerivadasPort.h"

#include <filesystem>
#include <memory>

namespace ssa::app {

    // The legacy .xls converter runs LibreOffice through the supervised process runner;
    // inputFolder is docs_entrada, where each imported file is kept (P191 (1)).
    [[nodiscard]] std::shared_ptr<infra::sqlite::SqliteDerivadasPort>
    makeDerivadasPort(const std::filesystem::path& databasePath,
                      const std::filesystem::path& inputFolder);

} // namespace ssa::app
