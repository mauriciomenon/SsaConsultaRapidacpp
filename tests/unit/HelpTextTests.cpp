// Catch2 tests of the help text: help files in order, status codes, divisions and SAM sectors.
#include "HelpText.h"
#include "domain/ActivityAnalyticsTypes.h"
#include "domain/ColumnCatalog.h"
#include "domain/SamOrganizationalUnits.h"

#include <catch2/catch_test_macros.hpp>

#include <string>

namespace {

    bool hasLine(const std::string& text, const std::string& line) {
        return (text + '\n').find('\n' + line + '\n') != std::string::npos;
    }

} // namespace

TEST_CASE("help text loads every help file in order") {
    const auto text = ssa::app::helpText().toStdString();
    const auto overview = text.find("VISAO GERAL");
    const auto folders = text.find("PASTAS E ARQUIVOS");
    const auto import = text.find("COMO IMPORTAR");
    const auto search = text.find("BUSCA E FILTROS");
    const auto statuses = text.find("SITUACOES");
    const auto divisions = text.find("DIVISOES E SETORES");
    REQUIRE(overview == 0);
    CHECK(overview < folders);
    CHECK(folders < import);
    CHECK(import < search);
    CHECK(search < statuses);
    CHECK(statuses < divisions);
    CHECK(divisions != std::string::npos);
}

TEST_CASE("help text lists every status code with the catalog description") {
    const auto text = ssa::app::helpText().toStdString();
    for (const auto& status : ssa::domain::ColumnCatalog::statusShortcutCodes()) {
        INFO(status.code);
        CHECK(hasLine(text, std::string{status.code} + " - " + std::string{status.description}));
    }
}

TEST_CASE("help text lists every division and every SAM sector with its name") {
    const auto text = ssa::app::helpText().toStdString();
    for (const auto& division : ssa::domain::kDivisionPrefixes) {
        INFO(division.prefix);
        CHECK(hasLine(text, std::string{division.division} + " (setores " +
                                std::string{division.prefix} + ")"));
    }
    for (const auto& unit : ssa::domain::kSamOrganizationalUnits) {
        INFO(unit.code);
        CHECK(hasLine(text, "  " + std::string{unit.code} + " - " + std::string{unit.name}));
    }
}
