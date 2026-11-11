#include "infra/sqlite/SqliteConnection.h"
#include "infra/sqlite/SqliteImportRegistry.h"
#include "infra/sqlite/SqliteSsaSourceValueWriter.h"

#include <QTemporaryDir>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
#include <string>
#include <tuple>
#include <vector>

namespace {
    using ssa::domain::SsaSourceOccurrence;
    using ssa::domain::SsaSourceValueKey;
    using ssa::domain::SsaSourceValueSet;
    using ssa::infra::sqlite::SqliteConnection;
    using ssa::infra::sqlite::SqliteOpenMode;
    using ssa::infra::sqlite::SqliteStatement;

    SsaSourceValueKey week(const std::string& value) {
        return {.numeroSsa = "202607918",
                .columnKey = "semana_executada",
                .sourceHeader = "Semana Executada",
                .headerContext = "",
                .headerOccurrence = 1,
                .value = value};
    }

    // One accepted file: its sheet and the values read from it.
    SsaSourceValueSet file(const std::string& sha, const std::string& name,
                           const std::string& timestamp, const std::string& value, long long row) {
        SsaSourceValueSet set;
        set.addFile({.fileSha256 = sha,
                     .sheet = "Sheet1",
                     .fileName = name,
                     .fileTimestamp = timestamp,
                     .headers = {"Numero da SSA", "Semana Executada"}});
        set.add(week(value), {.timestamp = timestamp, .file = sha, .sheet = "Sheet1", .row = row});
        return set;
    }

    const std::vector<SsaSourceValueSet>& files() {
        static const std::vector<SsaSourceValueSet> sets{
            file("aa", "SSAs Executadas_08-06-2026_1032AM.xlsx", "2026-06-08 10:32:00", "202623",
                 181),
            file("bb", "SSAs Executadas_11-06-2026_0929AM.xlsx", "2026-06-11 09:29:00", "202623",
                 194),
            file("bb", "SSAs Executadas_11-06-2026_0929AM__1.xlsx", "2026-06-11 09:29:00", "202623",
                 194),
            file("cc", "Consulta SSA - 01-07-2026_0900AM.xlsx", "2026-07-01 09:00:00", "", 3204),
        };
        return sets;
    }

    std::vector<std::string> dump(sqlite3* db) {
        std::vector<std::string> rows;
        for (const auto* sql : {"SELECT * FROM ssa_source_files ORDER BY 1, 2, 3",
                                "SELECT * FROM ssa_source_values ORDER BY 1, 2, 3, 4, 5, 6"}) {
            SqliteStatement select(db, sql);
            while (select.step()) {
                std::string row;
                for (int column = 0; column < select.columnCount(); ++column) {
                    row += select.columnText(column) + "|";
                }
                rows.push_back(row);
            }
        }
        return rows;
    }

    std::vector<std::string> writeInOrder(const std::vector<std::size_t>& order) {
        const QTemporaryDir directory;
        REQUIRE(directory.isValid());
        const SqliteConnection db(std::filesystem::path{directory.path().toStdString()} /
                                      "s.sqlite",
                                  SqliteOpenMode::ReadWriteCreate);
        for (const auto index : order) {
            ssa::infra::sqlite::persistSsaSourceValues(db.handle(), files()[index], {}, nullptr);
        }
        return dump(db.handle());
    }
} // namespace

TEST_CASE("Stored source values replace a whole occurrence, never field by field",
          "[infra][source-values]") {
    const QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const SqliteConnection db(std::filesystem::path{directory.path().toStdString()} / "s.sqlite",
                              SqliteOpenMode::ReadWriteCreate);
    // The earliest occurrence has the largest file, sheet and row: a per-field MIN/MAX would
    // store an occurrence ("2026-06-01", "aa", "A", 1) that no file ever had.
    for (const auto& [timestamp, file, sheet, row] :
         {std::tuple{"2026-06-01 08:00:00", "zz", "Z", 900LL},
          std::tuple{"2026-06-02 08:00:00", "aa", "A", 1LL}}) {
        SsaSourceValueSet set;
        set.add(week("202623"), {.timestamp = timestamp, .file = file, .sheet = sheet, .row = row});
        ssa::infra::sqlite::persistSsaSourceValues(db.handle(), set, {}, nullptr);
    }
    SqliteStatement select(db.handle(), "SELECT first_timestamp, first_file, first_sheet, "
                                        "first_row, last_timestamp, last_file, last_sheet, "
                                        "last_row FROM ssa_source_values");
    REQUIRE(select.step());
    std::string stored;
    for (int column = 0; column < select.columnCount(); ++column) {
        stored += select.columnText(column) + "|";
    }
    REQUIRE(stored == "2026-06-01 08:00:00|zz|Z|900|2026-06-02 08:00:00|aa|A|1|");
}

TEST_CASE("Stored source values do not depend on file order or repetition",
          "[infra][source-values]") {
    std::vector<std::size_t> order{0, 1, 2, 3};
    const auto expected = writeInOrder(order);
    REQUIRE(expected ==
            std::vector<std::string>{
                "aa|Sheet1|2026-06-08 10:32:00|SSAs Executadas_08-06-2026_1032AM.xlsx|"
                "[\"Numero da SSA\",\"Semana Executada\"]|",
                "bb|Sheet1|2026-06-11 09:29:00|SSAs Executadas_11-06-2026_0929AM.xlsx|"
                "[\"Numero da SSA\",\"Semana Executada\"]|",
                "cc|Sheet1|2026-07-01 09:00:00|Consulta SSA - 01-07-2026_0900AM.xlsx|"
                "[\"Numero da SSA\",\"Semana Executada\"]|",
                "202607918|semana_executada|Semana Executada||1||2026-07-01 09:00:00|"
                "cc|Sheet1|3204|2026-07-01 09:00:00|cc|Sheet1|3204|",
                "202607918|semana_executada|Semana Executada||1|202623|"
                "2026-06-08 10:32:00|aa|Sheet1|181|2026-06-11 09:29:00|bb|Sheet1|194|"});
    while (std::ranges::next_permutation(order).found) {
        REQUIRE(writeInOrder(order) == expected);
    }
    REQUIRE(writeInOrder({3, 2, 1, 0, 0, 1, 2, 3}) == expected);
}

// Real case 202505410: AMP > SEE > AMP across daily reports. ssa_source_values keeps one span
// per value (AMP from the first to the last day), so only the observations keep the return.
TEST_CASE("Stored situacao observations keep a return to an earlier state in any file order",
          "[infra][source-values]") {
    const std::vector<std::tuple<std::string, std::string>> days{{"2026-06-02 08:58:00", "AMP"},
                                                                 {"2026-06-03 16:44:00", "SEE"},
                                                                 {"2026-06-11 12:42:00", "AMP"}};
    std::vector<std::size_t> order{0, 1, 2};
    do {
        const QTemporaryDir directory;
        REQUIRE(directory.isValid());
        const SqliteConnection db(std::filesystem::path{directory.path().toStdString()} /
                                      "s.sqlite",
                                  SqliteOpenMode::ReadWriteCreate);
        for (const auto index : order) {
            const auto& [timestamp, situacao] = days[index];
            SsaSourceValueSet set;
            set.add({.numeroSsa = "202505410",
                     .columnKey = "situacao",
                     .sourceHeader = "Situacao",
                     .headerContext = "",
                     .headerOccurrence = 1,
                     .value = situacao},
                    {.timestamp = timestamp,
                     .file = "f" + std::to_string(index),
                     .sheet = "S",
                     .row = 2});
            ssa::infra::sqlite::persistSsaSourceValues(db.handle(), set, {}, nullptr);
        }
        SqliteStatement history(db.handle(),
                                "SELECT observed_at, situacao FROM ssa_situacao_observations "
                                "WHERE numero_ssa='202505410' ORDER BY observed_at");
        std::string path;
        while (history.step()) {
            path += history.columnText(0) + " " + history.columnText(1) + "|";
        }
        REQUIRE(path == "2026-06-02 08:58:00 AMP|2026-06-03 16:44:00 SEE|2026-06-11 12:42:00 AMP|");
    } while (std::ranges::next_permutation(order).found);
}

// P103: a row equal to an earlier one of the same SSA is only a sighting; a changed row is a
// new version; a main database whose generation differs (replaced or restored) restarts it.
TEST_CASE("Import registry keeps row versions and sightings tied to the main database",
          "[infra][source-values][P103]") {
    using ssa::infra::sqlite::SqliteImportRegistry;
    const QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "ssas.db";
    REQUIRE(SqliteImportRegistry::sidecarPath(path).filename() == "ssas.import.db");
    const auto scalar = [](sqlite3* db, const char* sql) {
        SqliteStatement select(db, sql);
        REQUIRE(select.step());
        return select.columnText(0);
    };
    const auto day = [](const std::string& sha, const std::string& timestamp,
                        const std::string& fingerprint) {
        auto set = file(sha, sha + ".xlsx", timestamp, "202623", 2);
        set.addRow({.timestamp = timestamp, .file = sha, .sheet = "Sheet1", .row = 2},
                   {.numeroSsa = "202607918", .fingerprint = fingerprint});
        return set;
    };
    {
        const SqliteConnection db(path, SqliteOpenMode::ReadWriteCreate);
        SqliteImportRegistry::attach(db.handle(), nullptr);
        const auto generation = SqliteImportRegistry::prepare(db.handle(), false, nullptr);
        for (const auto& set :
             {day("aa", "2026-06-08 10:32:00", "f1"), day("bb", "2026-06-09 10:32:00", "f1"),
              day("cc", "2026-06-10 10:32:00", "f2")}) {
            SqliteImportRegistry::persist(db.handle(), set, generation, {}, nullptr);
        }
        REQUIRE(scalar(db.handle(), "SELECT COUNT(*) FROM import_db.import_files") == "3");
        REQUIRE(scalar(db.handle(), "SELECT group_concat(fingerprint, ',') FROM (SELECT "
                                    "fingerprint FROM import_db.import_row_versions "
                                    "ORDER BY version_id)") == "f1,f2");
        REQUIRE(scalar(db.handle(),
                       "SELECT group_concat(fingerprint, ',') FROM (SELECT v.fingerprint FROM "
                       "import_db.import_row_sightings AS s JOIN import_db.import_row_versions "
                       "AS v USING (version_id) JOIN import_db.import_files AS f "
                       "USING (file_id) ORDER BY f.file_timestamp)") == "f1,f1,f2");
        REQUIRE(scalar(db.handle(), "SELECT generation FROM main.ssa_import_link") == generation);
        REQUIRE(scalar(db.handle(), "SELECT generation FROM import_db.import_meta") == generation);
    }
    {
        // Same generation on both files: the next session keeps the registry.
        const SqliteConnection db(path, SqliteOpenMode::ReadWriteCreate);
        SqliteImportRegistry::attach(db.handle(), nullptr);
        static_cast<void>(SqliteImportRegistry::prepare(db.handle(), false, nullptr));
        REQUIRE(scalar(db.handle(), "SELECT COUNT(*) FROM import_db.import_row_sightings") == "3");
        // A restored main database carries an older generation.
        SqliteStatement restored(db.handle(),
                                 "UPDATE main.ssa_import_link SET generation = 'older'");
        restored.executeAndReset();
    }
    {
        const SqliteConnection db(path, SqliteOpenMode::ReadWriteCreate);
        SqliteImportRegistry::attach(db.handle(), nullptr);
        const auto generation = SqliteImportRegistry::prepare(db.handle(), false, nullptr);
        for (const auto* table :
             {"import_files", "import_row_versions", "import_row_sightings", "import_meta"}) {
            REQUIRE(scalar(db.handle(),
                           (std::string{"SELECT COUNT(*) FROM import_db."} + table).c_str()) ==
                    "0");
        }
        SqliteImportRegistry::persist(db.handle(), day("dd", "2026-06-11 10:32:00", "f3"),
                                      generation, {}, nullptr);
        REQUIRE(scalar(db.handle(), "SELECT COUNT(*) FROM import_db.import_row_versions") == "1");
    }
    {
        // A full rescan starts the registry over even when the generations match.
        const SqliteConnection db(path, SqliteOpenMode::ReadWriteCreate);
        SqliteImportRegistry::attach(db.handle(), nullptr);
        static_cast<void>(SqliteImportRegistry::prepare(db.handle(), true, nullptr));
        REQUIRE(scalar(db.handle(), "SELECT COUNT(*) FROM import_db.import_row_versions") == "0");
    }
}
