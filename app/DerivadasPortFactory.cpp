// Implementation of makeDerivadasPort.
#include "DerivadasPortFactory.h"

#include "infra/import/LegacySpreadsheetConverter.h"
#include "platform/SupervisedProcessRunner.h"

namespace ssa::app {

    std::shared_ptr<infra::sqlite::SqliteDerivadasPort>
    makeDerivadasPort(const std::filesystem::path& databasePath,
                      const std::filesystem::path& inputFolder) {
        return std::make_shared<infra::sqlite::SqliteDerivadasPort>(
            databasePath,
            std::make_shared<infra::importing::LegacySpreadsheetConverter>(
                std::filesystem::path{}, std::make_shared<platform::SupervisedProcessRunner>()),
            inputFolder);
    }

} // namespace ssa::app
