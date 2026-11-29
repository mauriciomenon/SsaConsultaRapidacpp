// Catch2 tests of the SQLite timeline port: observations of one SSA, entry times, bad payloads.
#include "infra/sqlite/SqliteConnection.h"
#include "infra/sqlite/SqliteSsaTimelinePort.h"
#include "qt/FilesystemPath.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_string.hpp>

#include <QTemporaryDir>

#include <filesystem>
#include <string>

namespace {

    void execute(const std::filesystem::path& path, const std::string& sql) {
        ssa::infra::sqlite::SqliteConnection db(
            path, ssa::infra::sqlite::SqliteOpenMode::ReadWriteCreate);
        ssa::infra::sqlite::executeSqlScript(db.handle(), sql);
    }

} // namespace

TEST_CASE("P102 sqlite timeline port reads the observations of one SSA") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = ssa::qt::toFileSystemPath(directory.path()) / "ssas.db";
    execute(path,
            "CREATE TABLE ssa_situacao_observations (numero_ssa TEXT, observed_at TEXT, "
            "situacao TEXT);"
            "CREATE TABLE ssa_event_records (id INTEGER PRIMARY KEY, numero_ssa TEXT, "
            "record_type TEXT, record_order INTEGER, record_label TEXT, payload_json TEXT, "
            "arquivo_origem TEXT, data_planilha TEXT, data_arquivo_origem TEXT, "
            "source_sheet TEXT, source_row INTEGER);"
            "INSERT INTO ssa_situacao_observations VALUES "
            "('202505410', '2026-07-10 14:09:00', 'SEE'), ('202500001', '2026-07-10 14:09:00', "
            "'APV');"
            "INSERT INTO ssa_event_records (numero_ssa, record_type, record_order, record_label, "
            "payload_json, arquivo_origem, data_planilha, data_arquivo_origem, source_sheet, "
            "source_row) VALUES ('202505410', 'parciais', 14, 'Parcial #14', "
            "'{\"desde\":\"09/07/2026 11:07:52\",\"ate_1\":null,\"total\":3}', 'a.xlsx', NULL, "
            "'2026-07-10T14:09:00', 'Sheet1', 2);");
    const ssa::infra::sqlite::SqliteSsaTimelinePort port(path);

    const auto data = port.timeline("202505410", {});

    REQUIRE(data.situations.size() == 1);
    CHECK(data.situations[0].situacao == "SEE");
    REQUIRE(data.events.size() == 1);
    const auto& event = data.events[0];
    CHECK(event.recordType == "parciais");
    CHECK(event.recordOrder == 14);
    CHECK(event.label == "Parcial #14");
    // A null cell is absent, a number keeps its text, a missing data_planilha falls back.
    CHECK(event.fields.size() == 2);
    CHECK(event.fields.at("desde") == "09/07/2026 11:07:52");
    CHECK(event.fields.at("total") == "3");
    CHECK(event.observedAt == "2026-07-10T14:09:00");
}

TEST_CASE("P114 sqlite timeline port reports a corrupt event payload instead of an empty event") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = ssa::qt::toFileSystemPath(directory.path()) / "ssas.db";
    execute(path, "CREATE TABLE ssa_event_records (numero_ssa TEXT, record_type TEXT, "
                  "record_order INTEGER, record_label TEXT, payload_json TEXT, "
                  "data_planilha TEXT, data_arquivo_origem TEXT);");
    const ssa::infra::sqlite::SqliteSsaTimelinePort port(path);

    for (const auto* payload : {"'{\"desde\":'", "'[1,2]'"}) {
        execute(path, std::string{"DELETE FROM ssa_event_records; INSERT INTO ssa_event_records "
                                  "VALUES ('202505410', 'parciais', 1, 'Parcial #1', "} +
                          payload + ", NULL, NULL);");
        CHECK_THROWS_WITH(port.timeline("202505410", {}),
                          "invalid payload_json in ssa_event_records for SSA 202505410");
    }
}

// P1: entered_at, when the table has it; NULL reads as no entry time. The test above keeps the
// three-column table of databases written before the column existed.
TEST_CASE("P1 sqlite timeline port reads the report entry time of each observation") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = ssa::qt::toFileSystemPath(directory.path()) / "ssas.db";
    execute(path, "CREATE TABLE ssa_situacao_observations (numero_ssa TEXT, observed_at TEXT, "
                  "situacao TEXT, entered_at TEXT);"
                  "INSERT INTO ssa_situacao_observations VALUES "
                  "('202610534', '2026-08-03 09:30:00', 'SEE', '2026-07-29 08:03:45'), "
                  "('202610534', '2026-07-27 09:00:00', 'SPG', NULL);");
    const ssa::infra::sqlite::SqliteSsaTimelinePort port(path);

    const auto data = port.timeline("202610534", {});

    REQUIRE(data.situations.size() == 2);
    CHECK(data.situations[0].situacao == "SPG");
    CHECK(data.situations[0].enteredAt.empty());
    CHECK(data.situations[1].enteredAt == "2026-07-29 08:03:45");
}

TEST_CASE("P102 sqlite timeline port returns nothing for a database never imported") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = ssa::qt::toFileSystemPath(directory.path()) / "ssas.db";
    execute(path, "CREATE TABLE ssa_table (numero_ssa TEXT)");
    const ssa::infra::sqlite::SqliteSsaTimelinePort port(path);

    const auto data = port.timeline("202505410", {});

    CHECK(data.situations.empty());
    CHECK(data.events.empty());
}
