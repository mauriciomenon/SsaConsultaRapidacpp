// Catch2 tests of the JSON preference and filter preset stores: schema, limits, safe writes.
#include "domain/ColumnCatalog.h"
#include "infra/preferences/JsonFilterPresetStore.h"
#include "infra/preferences/JsonLinesSamSavedFilesStore.h"
#include "infra/preferences/JsonPersistenceSupport.h"
#include "infra/preferences/JsonUserPreferencesStore.h"
#include "qt/FilesystemPath.h"

#include <catch2/catch_test_macros.hpp>

#include <QFile>
#include <QIODevice>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLockFile>
#include <QSaveFile>
#include <QStringList>
#include <QTemporaryDir>

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <stop_token>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace {

    constexpr qsizetype kOneMebibyte = qsizetype{1024} * 1024;

    class ShortWriteDevice final : public QIODevice {
      public:
        explicit ShortWriteDevice(const qint64 firstWriteBytes)
            : firstWriteBytes_(firstWriteBytes) {}

      protected:
        qint64 readData(char*, qint64) override {
            return -1;
        }

        qint64 writeData(const char*, const qint64 maximumSize) override {
            if (!wroteOnce_) {
                wroteOnce_ = true;
                return std::min(firstWriteBytes_, maximumSize);
            }
            setErrorString("simulated short write failure");
            return -1;
        }

      private:
        qint64 firstWriteBytes_ = 0;
        bool wroteOnce_ = false;
    };

    void writeBytes(const std::filesystem::path& path, const QByteArray& payload) {
        QFile file(QString::fromStdString(path.string()));
        REQUIRE(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
        REQUIRE(file.write(payload) == payload.size());
        file.close();
    }

    void writeObject(const std::filesystem::path& path, const QJsonObject& object) {
        writeBytes(path, QJsonDocument(object).toJson(QJsonDocument::Compact));
    }

    QByteArray readBytes(const std::filesystem::path& path) {
        QFile file(QString::fromStdString(path.string()));
        REQUIRE(file.open(QIODevice::ReadOnly));
        return file.readAll();
    }

} // namespace

TEST_CASE("P126 SAM saved files history appends one JSON line per file and keeps the old ones") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto file = ssa::qt::toFileSystemPath(directory.filePath("sam_saved_files.jsonl"));
    ssa::infra::preferences::JsonLinesSamSavedFilesStore store{file};

    store.append({"2026-11-29T22:00:00", "download", "https://sam.example/a.pdf", "C:\\D\\a.pdf"});
    store.append({"2026-11-29T22:01:00", "pdf", "https://sam.example/p", "C:\\D\\p.pdf"});

    QFile saved{ssa::qt::toQString(file)};
    REQUIRE(saved.open(QIODevice::ReadOnly));
    const auto lines = saved.readAll().split('\n');
    REQUIRE(lines.size() == 3); // two records and the empty text after the last newline
    CHECK(lines[2].isEmpty());
    const auto first = QJsonDocument::fromJson(lines[0]).object();
    CHECK(first.value("saved_at").toString() == "2026-11-29T22:00:00");
    CHECK(first.value("kind").toString() == "download");
    CHECK(first.value("source_url").toString() == "https://sam.example/a.pdf");
    CHECK(first.value("file_path").toString() == "C:\\D\\a.pdf");
    CHECK(QJsonDocument::fromJson(lines[1]).object().value("kind").toString() == "pdf");

    // A folder that does not exist is an error, never a silently lost record.
    ssa::infra::preferences::JsonLinesSamSavedFilesStore missing{file.parent_path() / "no" /
                                                                 "x.jsonl"};
    CHECK_THROWS_AS(missing.append({"t", "pdf", "u", "p"}), std::runtime_error);
}

TEST_CASE("P132 SAM saved files history keeps every line when two writers append at once") {
    // Two app windows are two processes writing the same list. On Windows QFile seeks to the end
    // when it opens, so two appends at once could write over each other; two stores on two
    // threads stand in for the two processes.
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto file = ssa::qt::toFileSystemPath(directory.filePath("sam_saved_files.jsonl"));
    // One writer finishes its whole batch before the other gets in (QLockFile retries at 100 ms,
    // 200 ms, 400 ms...), so a batch must stay far below the 3 s lock wait: 300 took longer on a
    // slow CI runner and one append timed out (PR 13). Without the lock 50 still lose lines.
    constexpr int kPerWriter = 50;
    std::atomic_int failures{0};
    const auto write = [&file, &failures](const std::string& kind) {
        ssa::infra::preferences::JsonLinesSamSavedFilesStore store{file};
        for (int index = 0; index < kPerWriter; ++index) {
            try {
                store.append({"2026-12-01T00:00:00", kind,
                              "https://sam.example/" + std::to_string(index), "C:\\D\\f.pdf"});
            } catch (const std::exception&) {
                ++failures;
            }
        }
    };
    {
        const std::jthread first{write, std::string{"a"}};
        const std::jthread second{write, std::string{"b"}};
    }

    CHECK(failures == 0);
    const auto lines = readBytes(file).split('\n');
    REQUIRE(lines.size() == 2 * kPerWriter + 1);
    const auto whole = std::count_if(lines.begin(), std::prev(lines.end()), [](const auto& line) {
        return QJsonDocument::fromJson(line).isObject();
    });
    CHECK(whole == 2 * kPerWriter);
}

TEST_CASE("lot E details panel options default when missing and round trip") {
    // Owner 2026-12-01: relations diagram shown at start, above the tabs, list (not compact).
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);
    const auto defaults = store.load();
    CHECK(defaults.detailsRelationsShown);
    CHECK_FALSE(defaults.detailsRelationsBelow);
    CHECK_FALSE(defaults.detailsCompactFields);

    ssa::ports::UserPreferencesSnapshot snapshot;
    snapshot.detailsRelationsShown = false;
    snapshot.detailsRelationsBelow = true;
    snapshot.detailsCompactFields = true;
    store.save(snapshot);
    const auto loaded = store.load();
    CHECK_FALSE(loaded.detailsRelationsShown);
    CHECK(loaded.detailsRelationsBelow);
    CHECK(loaded.detailsCompactFields);
}

TEST_CASE("json preferences store saves user preference snapshot") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());

    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);

    ssa::ports::UserPreferencesSnapshot snapshot;
    snapshot.pageSize = 50;
    snapshot.theme = "tokyo-night";
    snapshot.density = "compact";
    snapshot.detailsVisible = false;
    snapshot.detailsPanelWidth = 520;
    snapshot.sortColumnKey = "situacao";
    snapshot.sortAscending = true;
    snapshot.visibleColumns = {"numero_ssa", "situacao"};
    snapshot.columnWidths = {{"numero_ssa", 140}};
    snapshot.savedFilters = {ssa::ports::SavedFilterSnapshot{
        .name = "braba",
        .filters =
            ssa::ports::FilterPreferencesSnapshot{.searchText = "svp", .quickSector = "MEG2"}}};
    snapshot.filters.searchText = "isolamento";
    snapshot.filters.quickSector = "IEE3";
    snapshot.filters.excludeScaSesSte = false;
    snapshot.filters.columnFilters = {{"situacao", "=ADM"}};
    snapshot.filters.advancedTextFilters = {{"setor_executor", "=MEG2"}, {"situacao", "=APV"}};
    snapshot.filters.advancedWeekColumnKey = "semana_executada";
    snapshot.filters.advancedYear = "2025";
    snapshot.filters.advancedWeek = "3";
    snapshot.filters.issueYear = "2026";
    snapshot.filters.executionYear = "2027";
    snapshot.filters.reprogrammingMode = "lte";
    snapshot.filters.reprogrammingValues = "1,3,5";
    snapshot.filters.issueWeekStart = "202601";
    snapshot.filters.issueWeekEnd = "202620";
    snapshot.filters.executionWeekStart = "202701";
    snapshot.filters.executionWeekEnd = "202720";
    snapshot.filters.derivationMode = "closed";
    snapshot.filters.onlyReprogrammed = false;
    snapshot.samRefresh.enabled = true;
    snapshot.samRefresh.autoRefreshEnabled = true;
    snapshot.samRefresh.intervalMinutes = 45;
    snapshot.samRefresh.scrapReportRoot = "/opt/scrap_report";
    snapshot.samRefresh.caFile = "/opt/certs/itaipu.pem";
    snapshot.samRefresh.baseUrl = "https://apps.example.test/SAM/rest";
    snapshot.samRefresh.executorSectors = "IEE3,MEL4";
    snapshot.samRefresh.scope = "consulta";

    store.save(snapshot);
    const auto loaded = store.load();

    REQUIRE(loaded.pageSize == 50);
    REQUIRE(loaded.theme == "tokyo-night");
    REQUIRE(loaded.density == "compact");
    REQUIRE_FALSE(loaded.detailsVisible);
    REQUIRE(loaded.detailsPanelWidth == 520);
    REQUIRE(loaded.sortColumnKey == "situacao");
    REQUIRE(loaded.sortAscending);
    REQUIRE(loaded.visibleColumns == std::vector<std::string>{"numero_ssa", "situacao"});
    REQUIRE(loaded.columnWidths.at("numero_ssa") == 140);
    REQUIRE(loaded.savedFilters.size() == 1);
    REQUIRE(loaded.savedFilters.front().name == "braba");
    REQUIRE(loaded.savedFilters.front().filters.searchText == "svp");
    REQUIRE(loaded.savedFilters.front().filters.quickSector == "MEG2");
    REQUIRE(loaded.filters.searchText == "isolamento");
    REQUIRE(loaded.filters.quickSector == "IEE3");
    REQUIRE_FALSE(loaded.filters.excludeScaSesSte);
    REQUIRE(loaded.filters.columnFilters.at("situacao") == "=ADM");
    REQUIRE(loaded.filters.advancedTextFilters.at("setor_executor") == "=MEG2");
    REQUIRE(loaded.filters.advancedTextFilters.at("situacao") == "=APV");
    REQUIRE(loaded.filters.advancedWeekColumnKey == "semana_executada");
    REQUIRE(loaded.filters.advancedYear == "2025");
    REQUIRE(loaded.filters.advancedWeek == "3");
    REQUIRE(loaded.filters.issueYear == "2026");
    REQUIRE(loaded.filters.executionYear == "2027");
    REQUIRE(loaded.filters.reprogrammingMode == "lte");
    REQUIRE(loaded.filters.reprogrammingValues == "1,3,5");
    REQUIRE(loaded.filters.issueWeekStart == "202601");
    REQUIRE(loaded.filters.issueWeekEnd == "202620");
    REQUIRE(loaded.filters.executionWeekStart == "202701");
    REQUIRE(loaded.filters.executionWeekEnd == "202720");
    REQUIRE(loaded.filters.derivationMode == "closed");
    REQUIRE_FALSE(loaded.filters.onlyReprogrammed);
    REQUIRE(loaded.samRefresh.enabled);
    REQUIRE(loaded.samRefresh.autoRefreshEnabled);
    REQUIRE(loaded.samRefresh.intervalMinutes == 45);
    REQUIRE(loaded.samRefresh.scrapReportRoot == "/opt/scrap_report");
    REQUIRE(loaded.samRefresh.caFile == "/opt/certs/itaipu.pem");
    REQUIRE(loaded.samRefresh.baseUrl == "https://apps.example.test/SAM/rest");
    REQUIRE(loaded.samRefresh.executorSectors == "IEE3,MEL4");
    REQUIRE(loaded.samRefresh.scope == "consulta");
}

TEST_CASE("json preferences preserve unicode file paths") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());

    const auto path = ssa::qt::toFileSystemPath(
        directory.filePath(QString::fromUtf8("preferencias-acao-\xE6\xBC\xA2.json")));
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);
    ssa::ports::UserPreferencesSnapshot snapshot;
    snapshot.theme = "gruvbox";

    store.save(snapshot);

    REQUIRE(std::filesystem::is_regular_file(path));
    REQUIRE(store.load().theme == "gruvbox");
}

TEST_CASE("json preferences exclude originals from saved visible and query columns") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);
    for (const auto& visible :
         {QJsonArray{"valores_originais", "numero_ssa"}, QJsonArray{"valores_originais"}}) {
        writeObject(
            path,
            QJsonObject{{"schema_version", 14},
                        {"visible_columns", visible},
                        {"sort_column_key", "valores_originais"},
                        {"advanced_week_column_key", "valores_originais"},
                        {"column_widths", QJsonObject{{"valores_originais", 200}}},
                        {"column_filters", QJsonObject{{"valores_originais", "secret"}}},
                        {"advanced_text_filters", QJsonObject{{"valores_originais", "secret"}}}});
        const auto snapshot = store.load();
        REQUIRE(snapshot.visibleColumns == (visible.size() == 1
                                                ? ssa::domain::ColumnCatalog::defaultVisibleKeys()
                                                : std::vector<std::string>{"numero_ssa"}));
        REQUIRE(snapshot.sortColumnKey != "valores_originais");
        REQUIRE(snapshot.filters.advancedWeekColumnKey != "valores_originais");
        REQUIRE_FALSE(snapshot.columnWidths.contains("valores_originais"));
        REQUIRE_FALSE(snapshot.filters.columnFilters.contains("valores_originais"));
        REQUIRE_FALSE(snapshot.filters.advancedTextFilters.contains("valores_originais"));
    }
}

TEST_CASE("schema 12 preferences migrate to disabled SAM refresh defaults") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());

    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    writeObject(path, QJsonObject{{"schema_version", 12}});
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);

    const auto loaded = store.load();

    REQUIRE_FALSE(loaded.samRefresh.enabled);
    REQUIRE_FALSE(loaded.samRefresh.autoRefreshEnabled);
    REQUIRE(loaded.samRefresh.intervalMinutes == 30);
    REQUIRE(loaded.samRefresh.baseUrl == "https://apps.itaipu.gov.br/SAM_SMA_API/rest/SSA_API");
    REQUIRE(loaded.samRefresh.scope == "consulta");
    REQUIRE(loaded.schemaVersion == 14);
    REQUIRE(loaded.importExecution.rowsPerChunk ==
            ssa::ports::ImportExecutionPreferencesSnapshot::kDefaultRowsPerChunk);
    REQUIRE(loaded.importExecution.sqliteBusyWaitMs ==
            ssa::ports::ImportExecutionPreferencesSnapshot::kDefaultSqliteBusyWaitMs);
}

// P114 (owner 2026-11-25): a value of the wrong type became the default in silence.
TEST_CASE("json preferences name the keys whose value had the wrong type") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    writeObject(path, QJsonObject{{"schema_version", 14}, {"page_size", "abc"}, {"theme", 5}});
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);

    const auto loaded = store.load();

    REQUIRE(loaded.pageSize == ssa::domain::kDefaultPageSize);
    REQUIRE(loaded.theme == "ssa-dark");
    REQUIRE(loaded.ignoredKeys == std::vector<std::string>{"page_size", "theme"});
    REQUIRE(ssa::infra::preferences::JsonUserPreferencesStore(path).load().ignoredKeys.size() == 2);
}

// P114 (owner 2026-11-25): two windows saving the same file used to keep only the last one.
TEST_CASE("json preferences of two windows keep each other's changes") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    ssa::infra::preferences::JsonUserPreferencesStore(path).save({});
    const ssa::infra::preferences::JsonUserPreferencesStore first(path);
    const ssa::infra::preferences::JsonUserPreferencesStore second(path);
    auto firstSnapshot = first.load();
    auto secondSnapshot = second.load();

    firstSnapshot.pageSize = 100;
    first.save(firstSnapshot);
    secondSnapshot.sortAscending = true;
    second.save(secondSnapshot);

    const auto loaded = ssa::infra::preferences::JsonUserPreferencesStore(path).load();
    REQUIRE(loaded.pageSize == 100);
    REQUIRE(loaded.sortAscending);
    REQUIRE(loaded.ignoredKeys.empty());
}

// Owner 2026-11-30: object values merge one level deeper (column widths, column filters, saved
// filters, SAM refresh), so different entries changed by two windows both survive.
TEST_CASE("json preferences of two windows keep each other's entries of the same object key") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    ssa::ports::UserPreferencesSnapshot initial;
    initial.savedFilters.push_back({"antigo", {}});
    ssa::infra::preferences::JsonUserPreferencesStore(path).save(initial);
    const ssa::infra::preferences::JsonUserPreferencesStore first(path);
    const ssa::infra::preferences::JsonUserPreferencesStore second(path);
    auto firstSnapshot = first.load();
    auto secondSnapshot = second.load();

    firstSnapshot.columnWidths["numero_ssa"] = 140;
    firstSnapshot.filters.columnFilters["situacao"] = "=ADM";
    firstSnapshot.savedFilters.push_back({"primeira", {}});
    firstSnapshot.samRefresh.executorSectors = "IEE3,MEL4";
    first.save(firstSnapshot);
    secondSnapshot.columnWidths["situacao"] = 70;
    secondSnapshot.filters.columnFilters["setor_executor"] = "=MEG2";
    secondSnapshot.savedFilters.push_back({"segunda", {}});
    secondSnapshot.savedFilters.erase(secondSnapshot.savedFilters.begin()); // removes "antigo"
    secondSnapshot.samRefresh.intervalMinutes = 45;
    second.save(secondSnapshot);

    const auto loaded = ssa::infra::preferences::JsonUserPreferencesStore(path).load();
    REQUIRE(loaded.columnWidths ==
            std::map<std::string, int>{{"numero_ssa", 140}, {"situacao", 70}});
    REQUIRE(loaded.filters.columnFilters ==
            std::map<std::string, std::string>{{"setor_executor", "=MEG2"}, {"situacao", "=ADM"}});
    REQUIRE(loaded.savedFilters.size() == 2);
    REQUIRE(loaded.savedFilters.at(0).name == "primeira");
    REQUIRE(loaded.savedFilters.at(1).name == "segunda");
    REQUIRE(loaded.samRefresh.executorSectors == "IEE3,MEL4");
    REQUIRE(loaded.samRefresh.intervalMinutes == 45);
    REQUIRE(loaded.ignoredKeys.empty());
}

// Owner 2026-11-30: a window opened before the file existed used to overwrite the file another
// window wrote meanwhile with its whole snapshot.
TEST_CASE("json preferences of a window opened without a file keep the keys another window saved") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const ssa::infra::preferences::JsonUserPreferencesStore first(path);
    const ssa::infra::preferences::JsonUserPreferencesStore second(path);
    auto firstSnapshot = first.load();
    auto secondSnapshot = second.load();
    REQUIRE_FALSE(std::filesystem::exists(path));

    secondSnapshot.theme = "gruvbox";
    secondSnapshot.columnWidths["situacao"] = 70;
    second.save(secondSnapshot);
    firstSnapshot.pageSize = 100;
    first.save(firstSnapshot);

    const auto loaded = ssa::infra::preferences::JsonUserPreferencesStore(path).load();
    REQUIRE(loaded.theme == "gruvbox");
    REQUIRE(loaded.columnWidths.at("situacao") == 70);
    REQUIRE(loaded.pageSize == 100);
}

// 2026-11-30: the baseline stays what this window wrote (not the merged file): a window that
// still shows its own theme must not write it back over the one another window chose, on any
// later save. With the merged file as baseline the second save below brought "dark" back.
TEST_CASE("json preferences later saves of one window keep a value another window changed") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    ssa::ports::UserPreferencesSnapshot initial;
    initial.theme = "dark";
    ssa::infra::preferences::JsonUserPreferencesStore(path).save(initial);
    const ssa::infra::preferences::JsonUserPreferencesStore first(path);
    const ssa::infra::preferences::JsonUserPreferencesStore second(path);
    auto firstSnapshot = first.load();
    auto secondSnapshot = second.load();

    secondSnapshot.theme = "light";
    second.save(secondSnapshot);
    firstSnapshot.density = "comfortable";
    first.save(firstSnapshot);
    firstSnapshot.pageSize = 100;
    first.save(firstSnapshot);

    const auto loaded = ssa::infra::preferences::JsonUserPreferencesStore(path).load();
    REQUIRE(loaded.theme == "light");
    REQUIRE(loaded.density == "comfortable");
    REQUIRE(loaded.pageSize == 100);
}

// Owner 2026-11-30: a file that cannot be read again at save time is reported, never replaced.
TEST_CASE("json preferences save refuses to overwrite a file that became unreadable") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);
    store.save({});
    auto snapshot = store.load();
    const QByteArray broken{"{\"schema_version\": 14, \"theme\": "};
    writeBytes(path, broken);

    snapshot.pageSize = 100;
    REQUIRE_THROWS_AS(store.save(snapshot), std::runtime_error);
    REQUIRE(readBytes(path) == broken);
}

// Owner 2026-11-30: the save waits for the lock file another window holds and reports a timeout.
TEST_CASE("json preferences save reports a lock file held by another window") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);
    store.save({});
    const auto saved = readBytes(path);
    QLockFile otherWindow(directory.filePath("prefs.json.lock"));
    REQUIRE(otherWindow.tryLock(0));

    ssa::ports::UserPreferencesSnapshot snapshot;
    snapshot.pageSize = 100;
    try {
        store.save(snapshot);
        FAIL("a held lock file must fail the save");
    } catch (const std::runtime_error& error) {
        REQUIRE(std::string{error.what()}.find(
                    "Arquivo de prefer\xC3\xAAncias em uso por outra janela") != std::string::npos);
    }
    REQUIRE(readBytes(path) == saved);
    otherWindow.unlock();
    REQUIRE_NOTHROW(store.save(snapshot));
}

// Audit 2026-11-30, item 15; fixed under the owner's go-ahead of
// 2026-11-30: the wrong-type warning also names the entries of object keys and a fraction where an
// integer is expected; both fell back to the default in silence.
TEST_CASE("json preferences name nested keys and fractions that fell back to the default") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    writeObject(path, QJsonObject{{"schema_version", 14},
                                  {"page_size", 12.5},
                                  {"sam_refresh", QJsonObject{{"interval_minutes", "x"}}}});

    const auto loaded = ssa::infra::preferences::JsonUserPreferencesStore(path).load();

    REQUIRE(loaded.pageSize == ssa::domain::kDefaultPageSize);
    REQUIRE(loaded.samRefresh.intervalMinutes == 30);
    REQUIRE(loaded.ignoredKeys ==
            std::vector<std::string>{"page_size", "sam_refresh.interval_minutes"});
}

// Owner 2026-12-18 ("as colunas que foram adicionadas recentemente possuem valores padrao
// absurdos"): a saved width equal to the default the column had before 0.9.114 is read as never
// set, so the column takes its new measured default; a width the user set and the widths of the 15
// first columns stay.
TEST_CASE("json preferences read an old default column width as not set") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    writeObject(path, QJsonObject{{"schema_version", 14},
                                  {"column_widths",
                                   QJsonObject{{"desde", 120}, {"ate", 200}, {"numero_ssa", 98}}}});

    const auto loaded = ssa::infra::preferences::JsonUserPreferencesStore(path).load();

    REQUIRE_FALSE(loaded.columnWidths.contains("desde"));
    REQUIRE(loaded.columnWidths.at("ate") == 200);
    REQUIRE(loaded.columnWidths.at("numero_ssa") == 98);
}

TEST_CASE("json preferences store rejects missing invalid and future schemas") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());

    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);

    SECTION("missing") {
        writeObject(path, QJsonObject{{"theme", "ssa-dark"}});
        REQUIRE_THROWS(store.load());
    }
    SECTION("invalid type") {
        writeObject(path, QJsonObject{{"schema_version", "12"}});
        REQUIRE_THROWS(store.load());
    }
    SECTION("invalid value") {
        writeObject(path, QJsonObject{{"schema_version", 0}});
        REQUIRE_THROWS(store.load());
    }
    SECTION("future") {
        writeObject(path, QJsonObject{{"schema_version", 15}});
        REQUIRE_THROWS(store.load());
    }
}

TEST_CASE("oversized json replacement preserves the previous file") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());

    SECTION("user preferences") {
        const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
        const QByteArray original{R"JSON({"schema_version":12,"theme":"gruvbox"})JSON"};
        writeBytes(path, original);
        const ssa::infra::preferences::JsonUserPreferencesStore store(path);
        ssa::ports::UserPreferencesSnapshot snapshot;
        const std::string boundaryExpression(ssa::ports::kMaxFilterExpressionLength, 'x');
        for (int index = 0; index < 200; ++index) {
            ssa::ports::SavedFilterSnapshot saved;
            saved.name = "filter-" + std::to_string(index);
            saved.filters.searchText = boundaryExpression;
            saved.filters.quickSector = boundaryExpression;
            snapshot.savedFilters.push_back(std::move(saved));
        }

        try {
            store.save(snapshot);
            FAIL("oversized preferences payload must be rejected");
        } catch (const std::runtime_error& error) {
            REQUIRE(std::string{error.what()}.find("size limit") != std::string::npos);
        }
        REQUIRE(readBytes(path) == original);
    }
    SECTION("filter preset") {
        const auto path = std::filesystem::path{directory.path().toStdString()} / "preset.json";
        const QByteArray original{R"JSON({"schema_version":1,"quick_sector":"IEE3"})JSON"};
        writeBytes(path, original);
        const ssa::infra::preferences::JsonFilterPresetStore store;
        ssa::ports::FilterPresetSnapshot snapshot;
        snapshot.filters.searchText.assign(static_cast<std::size_t>(kOneMebibyte), 'x');

        REQUIRE_THROWS(store.save(path, snapshot));
        REQUIRE(readBytes(path) == original);
    }
}

TEST_CASE("json persistence rejects a short write before commit") {
    ShortWriteDevice output(3);
    REQUIRE(output.open(QIODevice::WriteOnly));

    REQUIRE_THROWS(ssa::infra::preferences::json_persistence::writeFully(
        output, QByteArray{"payload"}, "preferences file", std::filesystem::path{"prefs.json"}));
}

TEST_CASE("json persistence reports commit failure and preserves the previous file") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());

    const auto root = std::filesystem::path{directory.path().toStdString()};
    const auto targetDirectory = root / "target";
    std::filesystem::create_directories(targetDirectory);
    const auto path = targetDirectory / "prefs.json";
    const QByteArray original{R"JSON({"schema_version":12,"theme":"gruvbox"})JSON"};
    writeBytes(path, original);

    QSaveFile output(QString::fromStdString(path.string()));
    output.setDirectWriteFallback(false);
    REQUIRE(output.open(QIODevice::WriteOnly));
    ssa::infra::preferences::json_persistence::writeFully(
        output, QByteArray{R"JSON({"schema_version":12,"theme":"grayscalepy"})JSON"},
        "preferences file", path);
    output.cancelWriting();

    REQUIRE_THROWS(
        ssa::infra::preferences::json_persistence::commitOrThrow(output, "preferences file", path));
    REQUIRE(readBytes(path) == original);
}

TEST_CASE("json stores preserve committed files when canceled before publication") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto root = std::filesystem::path{directory.path().toStdString()};
    std::stop_source stopSource;
    stopSource.request_stop();

    SECTION("user preferences") {
        const auto path = root / "prefs.json";
        const QByteArray original{R"JSON({"schema_version":13,"theme":"gruvbox"})JSON"};
        writeBytes(path, original);
        const ssa::infra::preferences::JsonUserPreferencesStore store(path);
        ssa::ports::UserPreferencesSnapshot snapshot;
        snapshot.theme = "ssa-dark";

        REQUIRE_THROWS_AS(store.save(snapshot, stopSource.get_token()), std::system_error);
        REQUIRE(readBytes(path) == original);
    }

    SECTION("filter preset") {
        const auto path = root / "preset.json";
        const QByteArray original{R"JSON({"schema_version":1,"quick_sector":"IEE3"})JSON"};
        writeBytes(path, original);
        const ssa::infra::preferences::JsonFilterPresetStore store;
        ssa::ports::FilterPresetSnapshot snapshot;
        snapshot.filters.quickSector = "MEL4";

        REQUIRE_THROWS_AS(store.save(path, snapshot, stopSource.get_token()), std::system_error);
        REQUIRE(readBytes(path) == original);
    }
}

TEST_CASE("json preferences store roundtrips every supported theme through two save cycles") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());

    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);
    std::size_t pythonThemeCount = 0;

    for (const auto theme : ssa::ports::kThemeValues) {
        if (!theme.ends_with("py")) {
            continue;
        }
        ++pythonThemeCount;
        ssa::ports::UserPreferencesSnapshot first;
        first.theme = theme;
        first.pageSize = 25;
        store.save(first);

        auto second = store.load();
        REQUIRE(second.schemaVersion == ssa::ports::kCurrentUserPreferencesSchemaVersion);
        REQUIRE(second.theme == theme);
        REQUIRE(second.pageSize == 25);

        second.pageSize = 50;
        store.save(second);
        const auto third = store.load();
        REQUIRE(third.schemaVersion == ssa::ports::kCurrentUserPreferencesSchemaVersion);
        REQUIRE(third.theme == theme);
        REQUIRE(third.pageSize == 50);
    }

    REQUIRE(pythonThemeCount == 13);
}

TEST_CASE("json preferences store enforces saved filter count and name limits") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());

    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);

    SECTION("more than 200 filters on save") {
        ssa::ports::UserPreferencesSnapshot snapshot;
        for (int index = 0; index < 201; ++index) {
            snapshot.savedFilters.push_back({"filter-" + std::to_string(index), {}});
        }
        REQUIRE_THROWS(store.save(snapshot));
    }
    SECTION("more than 200 filters on load") {
        QJsonArray filters;
        for (int index = 0; index < 201; ++index) {
            filters.append(
                QJsonObject{{"name", QString("filter-%1").arg(index)}, {"filters", QJsonObject{}}});
        }
        writeObject(path, QJsonObject{{"schema_version", 12}, {"saved_filters", filters}});
        REQUIRE_THROWS(store.load());
    }
    SECTION("name longer than 128 characters on save") {
        ssa::ports::UserPreferencesSnapshot snapshot;
        snapshot.savedFilters.push_back({std::string(129, 'n'), {}});
        REQUIRE_THROWS(store.save(snapshot));
    }
    SECTION("name longer than 128 characters on load") {
        const QJsonArray filters{
            QJsonObject{{"name", QString(129, 'n')}, {"filters", QJsonObject{}}}};
        writeObject(path, QJsonObject{{"schema_version", 12}, {"saved_filters", filters}});
        REQUIRE_THROWS(store.load());
    }
}

TEST_CASE("json preference codecs count expression limits as unicode characters") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());

    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);
    const QString expression(4096, QChar{0x00E9});
    ssa::ports::UserPreferencesSnapshot snapshot;
    snapshot.filters.advancedTextFilters = {{"situacao", expression.toStdString()}};

    REQUIRE_NOTHROW(store.save(snapshot));
    REQUIRE(store.load().filters.advancedTextFilters.at("situacao") == expression.toStdString());
}

TEST_CASE("json preferences store preserves existing valid manual theme") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());

    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    QFile file(QString::fromStdString(path.string()));
    REQUIRE(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write(R"JSON({"schema_version":4,"theme":"gruvbox"})JSON");
    file.close();

    const ssa::infra::preferences::JsonUserPreferencesStore store(path);
    const auto loaded = store.load();

    REQUIRE(loaded.schemaVersion == ssa::ports::kCurrentUserPreferencesSchemaVersion);
    REQUIRE(loaded.theme == "gruvbox");
}

TEST_CASE("json preferences store keeps default columns when saved list is invalid") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());

    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    QFile file(QString::fromStdString(path.string()));
    REQUIRE(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write(R"JSON({"schema_version":12,"visible_columns":[1,false,null]})JSON");
    file.close();

    const ssa::infra::preferences::JsonUserPreferencesStore store(path);
    const auto loaded = store.load();

    REQUIRE(loaded.visibleColumns == ssa::domain::ColumnCatalog::defaultVisibleKeys());
}

TEST_CASE("json preferences without a details field order load unchanged with the default") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);
    const auto defaults = ssa::domain::ColumnCatalog::defaultDetailsFieldKeys();

    // A file written before the key existed: everything else loads as saved.
    writeObject(path, QJsonObject{{"schema_version", 14},
                                  {"theme", "gruvbox"},
                                  {"details_panel_width", 520},
                                  {"visible_columns", QJsonArray{"numero_ssa", "situacao"}}});
    const auto older = store.load();
    REQUIRE(older.detailsFieldOrder == defaults);
    REQUIRE(older.theme == "gruvbox");
    REQUIRE(older.detailsPanelWidth == 520);
    REQUIRE(older.visibleColumns == std::vector<std::string>{"numero_ssa", "situacao"});

    // A value that is not a list of keys never discards the rest of the preferences.
    for (const QJsonValue& invalid : {QJsonValue{"numero_ssa"}, QJsonValue{7},
                                      QJsonValue{QJsonArray{1, false, QJsonValue{}}}}) {
        writeObject(path, QJsonObject{{"schema_version", 14},
                                      {"theme", "gruvbox"},
                                      {"details_field_order", invalid}});
        const auto loaded = store.load();
        REQUIRE(loaded.detailsFieldOrder == defaults);
        REQUIRE(loaded.theme == "gruvbox");
    }

    // A snapshot that never set the order writes the default list.
    store.save(ssa::ports::UserPreferencesSnapshot{});
    REQUIRE(store.load().detailsFieldOrder == defaults);
}

TEST_CASE("json preferences store round-trips and reconciles the details field order") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);
    const auto defaults = ssa::domain::ColumnCatalog::defaultDetailsFieldKeys();

    auto reordered = defaults;
    std::swap(reordered.at(0), reordered.at(1));
    reordered.insert(reordered.begin() + 2, "anomalia");
    ssa::ports::UserPreferencesSnapshot snapshot;
    snapshot.detailsFieldOrder = reordered;
    store.save(snapshot);
    REQUIRE(store.load().detailsFieldOrder == reordered);
    const auto saved = QJsonDocument::fromJson(readBytes(path)).object();
    REQUIRE(saved.value("details_field_order").toArray().size() ==
            static_cast<qsizetype>(reordered.size()));
    REQUIRE(saved.value("details_field_order").toArray().at(0).toString() == "situacao");

    // A removed field is dropped and the fields missing from the saved list are appended in
    // default order; the positions the user saved are kept.
    writeObject(path, QJsonObject{{"schema_version", 14},
                                  {"details_field_order",
                                   QJsonArray{"parciais", "removed_field", "numero_ssa"}}});
    const auto loaded = store.load().detailsFieldOrder;
    REQUIRE(loaded.size() == defaults.size());
    REQUIRE(loaded.at(0) == "parciais");
    REQUIRE(loaded.at(1) == "numero_ssa");
    REQUIRE(loaded.at(2) == "situacao");
    REQUIRE(std::ranges::find(loaded, "removed_field") == loaded.end());
    REQUIRE(loaded.back() == "arquivo_origem");
}

TEST_CASE("json preferences move the old default details order to the current default") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);
    const auto defaults = ssa::domain::ColumnCatalog::defaultDetailsFieldKeys();
    // Default order saved by 0.9.101 and earlier (written with every preference change).
    const QJsonArray oldDefault{"numero_ssa",
                                "situacao",
                                "localizacao_codigo",
                                "setor_emissor",
                                "setor_executor",
                                "qtd_derivadas",
                                "derivada_de",
                                "data_cadastro",
                                "semana_cadastro",
                                "descricao_ssa",
                                "grau_prioridade_emissao",
                                "grau_prioridade_planejamento",
                                "solicitante",
                                "responsavel_programacao",
                                "responsavel_execucao",
                                "descricao_localizacao",
                                "equipamento",
                                "servico_origem",
                                "sistema_origem",
                                "arquivo_origem",
                                "execucao_simples",
                                "semana_programada",
                                "semana_executada",
                                "status_execucao_prazo",
                                "num_reprogramacoes",
                                "total_de_reprogramacoes",
                                "execucao_parcial",
                                "justificativa",
                                "parciais"};
    writeObject(path, QJsonObject{{"schema_version", 14}, {"details_field_order", oldDefault}});
    REQUIRE(store.load().detailsFieldOrder == defaults);
    store.save(store.load());
    const auto saved = QJsonDocument::fromJson(readBytes(path)).object();
    REQUIRE(saved.value("details_field_order").toArray().last().toString() == "arquivo_origem");
    REQUIRE(store.load().detailsFieldOrder == defaults);

    // An order the user changed is kept, even when it differs from the old default by one move.
    auto custom = oldDefault;
    custom.replace(0, QStringLiteral("situacao"));
    custom.replace(1, QStringLiteral("numero_ssa"));
    writeObject(path, QJsonObject{{"schema_version", 14}, {"details_field_order", custom}});
    const auto loaded = store.load().detailsFieldOrder;
    REQUIRE(loaded.at(0) == "situacao");
    REQUIRE(loaded.at(19) == "arquivo_origem");
}

TEST_CASE("json preferences store bounds the details panel width and defaults it when absent") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);

    // A file without the key keeps the default width and everything else as saved.
    writeObject(path, QJsonObject{{"schema_version", 14}, {"theme", "gruvbox"}});
    const auto older = store.load();
    REQUIRE(older.detailsPanelWidth == 560);
    REQUIRE(older.theme == "gruvbox");

    for (const auto& [stored, expected] :
         {std::pair{10, 320}, std::pair{320, 320}, std::pair{700, 700}, std::pair{5000, 1200}}) {
        writeObject(path, QJsonObject{{"schema_version", 14},
                                      {"theme", "gruvbox"},
                                      {"details_panel_width", stored}});
        const auto loaded = store.load();
        REQUIRE(loaded.detailsPanelWidth == expected);
        REQUIRE(loaded.theme == "gruvbox");

        ssa::ports::UserPreferencesSnapshot snapshot;
        snapshot.detailsPanelWidth = stored;
        store.save(snapshot);
        REQUIRE(QJsonDocument::fromJson(readBytes(path))
                    .object()
                    .value("details_panel_width")
                    .toInt() == expected);
        REQUIRE(store.load().detailsPanelWidth == expected);
    }
}

TEST_CASE("json preferences store keeps the details width share optional and bounded") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);

    // A file written before the key existed keeps the fixed width it saved.
    writeObject(
        path,
        QJsonObject{{"schema_version", 14}, {"theme", "gruvbox"}, {"details_panel_width", 650}});
    const auto older = store.load();
    REQUIRE(older.detailsPanelWidthPercent == 0);
    REQUIRE(older.detailsPanelWidth == 650);
    REQUIRE(older.theme == "gruvbox");

    // Zero or less turns the share off; above the half-window ceiling it is bounded.
    for (const auto& [stored, expected] :
         {std::pair{-5, 0}, std::pair{0, 0}, std::pair{1, 1}, std::pair{35, 35}, std::pair{50, 50},
          std::pair{80, 50}}) {
        writeObject(path, QJsonObject{{"schema_version", 14},
                                      {"details_panel_width", 650},
                                      {"details_panel_width_percent", stored}});
        const auto loaded = store.load();
        REQUIRE(loaded.detailsPanelWidthPercent == expected);
        REQUIRE(loaded.detailsPanelWidth == 650);

        ssa::ports::UserPreferencesSnapshot snapshot;
        snapshot.detailsPanelWidth = 700;
        snapshot.detailsPanelWidthPercent = stored;
        store.save(snapshot);
        const auto saved = QJsonDocument::fromJson(readBytes(path)).object();
        REQUIRE(saved.value("details_panel_width_percent").toInt() == expected);
        REQUIRE(saved.value("details_panel_width").toInt() == 700);
        REQUIRE(saved.value("schema_version").toInt() == 14);
        REQUIRE(store.load().detailsPanelWidthPercent == expected);
    }
}

// Owner 2026-12-03: the dragged height of the bottom pane and "Mostrar filtros" of the Exibir menu.
TEST_CASE("json preferences keep the bottom pane height and the filters switch optional") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);

    // A file written before the keys existed: the pane follows the window, the filters show.
    writeObject(path, QJsonObject{{"schema_version", 14}, {"theme", "gruvbox"}});
    const auto older = store.load();
    REQUIRE(older.bottomPaneHeight == 0);
    REQUIRE(older.filtersVisible);
    REQUIRE(older.theme == "gruvbox");
    REQUIRE(older.ignoredKeys.empty());

    // Zero or less follows the window; a height stays between the two limits.
    for (const auto& [stored, expected] :
         {std::pair{-40, 0}, std::pair{0, 0}, std::pair{50, 200}, std::pair{200, 200},
          std::pair{431, 431}, std::pair{2000, 2000}, std::pair{9000, 2000}}) {
        writeObject(path, QJsonObject{{"schema_version", 14},
                                      {"bottom_pane_height", stored},
                                      {"filters_visible", false}});
        const auto loaded = store.load();
        REQUIRE(loaded.bottomPaneHeight == expected);
        REQUIRE_FALSE(loaded.filtersVisible);

        ssa::ports::UserPreferencesSnapshot snapshot;
        snapshot.bottomPaneHeight = stored;
        snapshot.filtersVisible = false;
        store.save(snapshot);
        const auto saved = QJsonDocument::fromJson(readBytes(path)).object();
        REQUIRE(saved.value("bottom_pane_height").toInt() == expected);
        REQUIRE_FALSE(saved.value("filters_visible").toBool(true));
        REQUIRE(saved.value("schema_version").toInt() == 14);
    }

    // A save only rewrites the keys that changed since the last load, so the loop above proves
    // the bounded cases. A first save, with no file read before, writes both keys.
    const auto freshPath = std::filesystem::path{directory.path().toStdString()} / "fresh.json";
    ssa::ports::UserPreferencesSnapshot dragged;
    dragged.bottomPaneHeight = 431;
    dragged.filtersVisible = false;
    ssa::infra::preferences::JsonUserPreferencesStore(freshPath).save(dragged);
    const auto fresh = QJsonDocument::fromJson(readBytes(freshPath)).object();
    REQUIRE(fresh.value("bottom_pane_height").toInt() == 431);
    REQUIRE(fresh.value("filters_visible").isBool());
    REQUIRE_FALSE(fresh.value("filters_visible").toBool(true));

    // A value of another type keeps the default and is named.
    writeObject(path, QJsonObject{{"schema_version", 14},
                                  {"bottom_pane_height", "alto"},
                                  {"filters_visible", 1}});
    const auto wrong = store.load();
    REQUIRE(wrong.bottomPaneHeight == 0);
    REQUIRE(wrong.filtersVisible);
    REQUIRE(wrong.ignoredKeys == std::vector<std::string>{"bottom_pane_height", "filters_visible"});
}

// Owner 2026-12-08 (items 17 and 19): the page mode, the zoom and the column width of the SAM
// browser, saved. Design recommendation, no owner answer on it: in a section of their own.
TEST_CASE("json preferences keep the sam browser options optional and inside their ranges") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);

    // A file written before the keys existed: the pages follow the theme, at 90% (owner 2026-12-09;
    // was 100%), and the SAM
    // column takes half of the window.
    writeObject(path, QJsonObject{{"schema_version", 14}, {"theme", "gruvbox"}});
    const auto older = store.load();
    REQUIRE(older.samPageMode == "theme");
    REQUIRE(older.samZoomPercent == 90);
    REQUIRE(older.samColumnPercent == 50);
    REQUIRE(older.ignoredKeys.empty());

    // A first save writes the three keys and their program defaults; a load reads them back.
    const auto freshPath = std::filesystem::path{directory.path().toStdString()} / "fresh.json";
    const ssa::infra::preferences::JsonUserPreferencesStore freshStore(freshPath);
    ssa::ports::UserPreferencesSnapshot chosen;
    chosen.samPageMode = "dark";
    chosen.samZoomPercent = 150;
    chosen.samColumnPercent = 65;
    freshStore.save(chosen);
    const auto fresh = QJsonDocument::fromJson(readBytes(freshPath)).object();
    REQUIRE(fresh.value("sam_page_mode").toString() == "dark");
    REQUIRE(fresh.value("sam_zoom_percent").toInt() == 150);
    REQUIRE(fresh.value("sam_column_percent").toInt() == 65);
    REQUIRE(fresh.value("schema_version").toInt() == 14);
    const auto programDefault =
        fresh.value("factory_defaults").toObject().value("sam_browser").toObject();
    REQUIRE(programDefault.keys() ==
            QStringList{"sam_column_percent", "sam_page_mode", "sam_zoom_percent"});
    REQUIRE(programDefault.value("sam_page_mode").toString() == "theme");
    REQUIRE(programDefault.value("sam_zoom_percent").toInt() == 90);
    REQUIRE(programDefault.value("sam_column_percent").toInt(-1) == 50);
    const auto back = freshStore.load();
    REQUIRE(back.samPageMode == "dark");
    REQUIRE(back.samZoomPercent == 150);
    REQUIRE(back.samColumnPercent == 65);

    // An unknown mode reads as the default; the zoom stays in the range of the web view; the
    // share of the SAM column in 30 to 70.
    writeObject(path, QJsonObject{{"schema_version", 14},
                                  {"sam_page_mode", "inverted"},
                                  {"sam_zoom_percent", 9000},
                                  {"sam_column_percent", 100}});
    const auto bounded = store.load();
    REQUIRE(bounded.samPageMode == "theme");
    REQUIRE(bounded.samZoomPercent == 500);
    REQUIRE(bounded.samColumnPercent == 70);

    // A value of another type keeps the default and is named.
    writeObject(path, QJsonObject{{"schema_version", 14},
                                  {"sam_page_mode", 1},
                                  {"sam_zoom_percent", "grande"},
                                  {"sam_column_percent", 1.5}});
    const auto wrong = store.load();
    REQUIRE(wrong.samPageMode == "theme");
    REQUIRE(wrong.samZoomPercent == 90);
    REQUIRE(wrong.samColumnPercent == 50);
    REQUIRE(wrong.ignoredKeys ==
            std::vector<std::string>{"sam_column_percent", "sam_page_mode", "sam_zoom_percent"});

    // The section copies its three values and nothing else.
    ssa::ports::UserPreferencesSnapshot target;
    target.theme = "nord";
    const auto* section = ssa::ports::findPreferenceSection("sam_browser");
    REQUIRE(section != nullptr);
    ssa::ports::copyPreferenceSection(*section, chosen, target);
    REQUIRE(target.samPageMode == "dark");
    REQUIRE(target.samZoomPercent == 150);
    REQUIRE(target.samColumnPercent == 65);
    REQUIRE(target.theme == "nord");
}

// Owner 2026-12-10 ("0,50 corresponde a metade ... deixar faixa entre 30% e 70%"): the SAM column
// is a share of the window, 30 to 70, half by default. A width in px saved before has no share to
// map to: it is not read and not named as a wrong value; the file keeps it as written, like every
// key this version does not write (JsonUserPreferencesStore.cpp, mergeChanges). Owner
// 2026-12-10 (P158 f, F2): the SAM refresh interval is 30 minutes by default; a saved interval
// is read as saved.
TEST_CASE("json preferences read the sam column share and not the former width") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);

    REQUIRE(ssa::ports::UserPreferencesSnapshot{}.samColumnPercent == 50);
    REQUIRE(ssa::ports::UserPreferencesSnapshot{}.samRefresh.intervalMinutes == 30);
    writeObject(path, QJsonObject{{"schema_version", 14},
                                  {"sam_column_width", 900},
                                  {"sam_refresh", QJsonObject{{"interval_minutes", 30'000}}}});
    const auto former = store.load();
    REQUIRE(former.samColumnPercent == 50);
    REQUIRE(former.samRefresh.intervalMinutes == 30'000);
    REQUIRE(former.ignoredKeys.empty());
    store.save(former);
    const auto saved = QJsonDocument::fromJson(readBytes(path)).object();
    REQUIRE(saved.value("sam_column_width").toInt() == 900);
    REQUIRE(saved.value("sam_column_percent").toInt() == 50);
    REQUIRE(saved.value("sam_refresh").toObject().value("interval_minutes").toInt() == 30'000);

    for (const auto& [written, read] :
         std::vector<std::pair<int, int>>{{10, 30}, {30, 30}, {55, 55}, {70, 70}, {90, 70}}) {
        writeObject(path, QJsonObject{{"schema_version", 14}, {"sam_column_percent", written}});
        REQUIRE(store.load().samColumnPercent == read);
    }
}

// Owner 2026-12-08 (items 18, 19): the choices of the Analises window are kept, each one in its
// range; a file without them, or with a value out of range, opens on the window defaults.
TEST_CASE("json preferences keep the analytics window choices in range") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);

    writeObject(path, QJsonObject{{"schema_version", 14}, {"theme", "gruvbox"}});
    const auto older = store.load();
    REQUIRE(older.analyticsOptions == ssa::ports::defaultAnalyticsOptions());
    REQUIRE(older.analyticsOptions.at("metric") == 1);
    REQUIRE(older.analyticsOptions.at("person_role") == 2);
    REQUIRE(older.analyticsOptions.at("breakdown_division") == 1);
    REQUIRE(older.ignoredKeys.empty());

    ssa::ports::UserPreferencesSnapshot chosen;
    chosen.analyticsOptions["metric"] = 8;
    chosen.analyticsOptions["custom_period"] = 3;
    chosen.analyticsOptions["chart_table"] = 1;
    store.save(chosen);
    const auto saved = QJsonDocument::fromJson(readBytes(path)).object();
    const auto written = saved.value("analytics_options").toObject();
    REQUIRE(written.size() == static_cast<qsizetype>(ssa::ports::kAnalyticsOptions.size()));
    REQUIRE(written.value("metric").toInt() == 8);
    REQUIRE(written.value("custom_period").toInt() == 3);
    REQUIRE(written.value("chart_table").toInt() == 1);
    REQUIRE(saved.value("factory_defaults")
                .toObject()
                .value("analytics")
                .toObject()
                .value("analytics_options")
                .toObject()
                .value("metric")
                .toInt() == 1);
    REQUIRE(store.load().analyticsOptions == chosen.analyticsOptions);

    // Out of range reads as the default; another type keeps the default and is named.
    writeObject(
        path,
        QJsonObject{{"schema_version", 14},
                    {"analytics_options",
                     QJsonObject{{"metric", 9}, {"legend", -1}, {"grain", 2}, {"tab", "custom"}}}});
    const auto bounded = store.load();
    REQUIRE(bounded.analyticsOptions.at("metric") == 1);
    REQUIRE(bounded.analyticsOptions.at("legend") == 0);
    REQUIRE(bounded.analyticsOptions.at("grain") == 2);
    REQUIRE(bounded.analyticsOptions.at("tab") == 0);
    REQUIRE(bounded.ignoredKeys == std::vector<std::string>{"analytics_options.tab"});

    // The section copies the choices and nothing else.
    ssa::ports::UserPreferencesSnapshot target;
    target.theme = "nord";
    const auto* section = ssa::ports::findPreferenceSection("analytics");
    REQUIRE(section != nullptr);
    ssa::ports::copyPreferenceSection(*section, chosen, target);
    REQUIRE(target.analyticsOptions == chosen.analyticsOptions);
    REQUIRE(target.theme == "nord");
}

// Owner 2026-12-09: a theme of the program is never overwritten; a theme of the user is saved
// apart, as the theme it starts from and the colors it changes.
TEST_CASE("json preferences keep the user themes and leave out the invalid ones") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);

    writeObject(path, QJsonObject{{"schema_version", 14}, {"theme", "gruvbox"}});
    REQUIRE(store.load().userThemes.empty());

    ssa::ports::UserPreferencesSnapshot chosen;
    chosen.userThemes["Meu escuro"] = {"catppuccin", {{"accent", "#112233"}, {"text", "#ffffff"}}};
    store.save(chosen);
    const auto written = QJsonDocument::fromJson(readBytes(path))
                             .object()
                             .value("user_themes")
                             .toObject()
                             .value("Meu escuro")
                             .toObject();
    REQUIRE(written.value("base").toString() == "catppuccin");
    REQUIRE(written.value("colors").toObject().value("accent").toString() == "#112233");
    REQUIRE(store.load().userThemes == chosen.userThemes);

    // A program theme name, a base "system" or unknown, a color that is not #rrggbb and an
    // unknown color key are left out; the rest of the theme stays.
    writeObject(
        path, QJsonObject{
                  {"schema_version", 14},
                  {"user_themes",
                   QJsonObject{
                       {"catppuccin", QJsonObject{{"base", "nord"}, {"colors", QJsonObject{}}}},
                       {"Sistema", QJsonObject{{"base", "system"}, {"colors", QJsonObject{}}}},
                       {"Outro", QJsonObject{{"base", "nada"}, {"colors", QJsonObject{}}}},
                       {"Claro meu", QJsonObject{{"base", "paper"},
                                                 {"colors", QJsonObject{{"accent", "red"},
                                                                        {"window", "#AABBCC"},
                                                                        {"glow", "#000000"}}}}}}}});
    const auto loaded = store.load();
    REQUIRE(loaded.userThemes.size() == 1);
    REQUIRE(loaded.userThemes.at("Claro meu").base == "paper");
    REQUIRE(loaded.userThemes.at("Claro meu").colors ==
            std::map<std::string, std::string>{{"window", "#AABBCC"}});
    // Owner 2026-12-13 ("nao valida deixa dar merda e depois apaga"): each theme left out,
    // whole or in part, is named, so the user is told (was: no key named).
    REQUIRE(loaded.ignoredKeys ==
            std::vector<std::string>{"user_themes.Claro meu", "user_themes.Outro",
                                     "user_themes.Sistema", "user_themes.catppuccin"});
}

// Owner 2026-12-13: a theme of the user this version cannot read stays in the file when another
// preference or another theme is saved; before, the next save deleted it.
TEST_CASE("json preferences keep in the file the user themes they cannot read") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);
    writeObject(
        path,
        QJsonObject{
            {"schema_version", 14},
            {"user_themes",
             QJsonObject{{"catppuccin", QJsonObject{{"base", "nord"}, {"colors", QJsonObject{}}}},
                         {"Meu", QJsonObject{{"base", "paper"},
                                             {"colors", QJsonObject{{"window", "#AABBCC"}}}}}}}});
    auto loaded = store.load();
    REQUIRE(loaded.userThemes.size() == 1);
    REQUIRE(loaded.ignoredKeys == std::vector<std::string>{"user_themes.catppuccin"});

    loaded.theme = "nord";
    loaded.userThemes["Novo"] = {"nord", {{"accent", "#112233"}}};
    store.save(loaded);
    const auto themes =
        QJsonDocument::fromJson(readBytes(path)).object().value("user_themes").toObject();
    REQUIRE(themes.value("catppuccin").toObject().value("base").toString() == "nord");
    REQUIRE(themes.contains("Meu"));
    REQUIRE(themes.contains("Novo"));
    // The theme the user deletes still leaves the file.
    loaded.userThemes.erase("Novo");
    store.save(loaded);
    const auto after =
        QJsonDocument::fromJson(readBytes(path)).object().value("user_themes").toObject();
    REQUIRE(after.contains("catppuccin"));
    REQUIRE(after.contains("Meu"));
    REQUIRE_FALSE(after.contains("Novo"));
}

// Owner 2026-12-20 (P157 (9)): a theme of the user read from the file and then renamed or
// deleted leaves the file under its old name (the merge with the file keeps only what it did
// not read).
TEST_CASE("P157 json preferences drop a renamed or deleted user theme read from the file") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);
    const QJsonObject theme{{"base", "paper"}, {"colors", QJsonObject{{"window", "#aabbcc"}}}};
    writeObject(path, QJsonObject{{"schema_version", 14},
                                  {"user_themes", QJsonObject{{"Meu", theme}, {"Outro", theme}}}});
    auto loaded = store.load();
    REQUIRE(loaded.userThemes.size() == 2);
    auto renamed = loaded.userThemes.extract("Meu");
    renamed.key() = "Meu novo";
    loaded.userThemes.insert(std::move(renamed));
    loaded.userThemes.erase("Outro");
    store.save(loaded);
    const auto themes =
        QJsonDocument::fromJson(readBytes(path)).object().value("user_themes").toObject();
    REQUIRE(themes.keys() == QStringList{"Meu novo"});
    REQUIRE(themes.value("Meu novo").toObject().value("base").toString() == "paper");
}

// PR #18 review: a theme read only in part, then edited by the user, keeps in the file the
// colors and keys this version did not read; before, the edit replaced the whole theme.
TEST_CASE("json preferences keep the unread colors of a user theme the user edits") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);
    writeObject(
        path,
        QJsonObject{
            {"schema_version", 14},
            {"user_themes",
             QJsonObject{{"Meu", QJsonObject{{"base", "paper"},
                                             {"font", "Mono"},
                                             {"colors", QJsonObject{{"window", "#AABBCC"},
                                                                    {"accent", "red"},
                                                                    {"glow", "#000000"}}}}}}}});
    auto loaded = store.load();
    REQUIRE(loaded.ignoredKeys == std::vector<std::string>{"user_themes.Meu"});

    loaded.userThemes["Meu"].colors["window"] = "#010203";
    loaded.userThemes["Meu"].colors["text"] = "#ffffff";
    store.save(loaded);
    const auto theme = QJsonDocument::fromJson(readBytes(path))
                           .object()
                           .value("user_themes")
                           .toObject()
                           .value("Meu")
                           .toObject();
    const auto colors = theme.value("colors").toObject();
    REQUIRE(colors.value("window").toString() == "#010203");
    REQUIRE(colors.value("text").toString() == "#ffffff");
    REQUIRE(colors.value("accent").toString() == "red");
    REQUIRE(colors.value("glow").toString() == "#000000");
    REQUIRE(theme.value("font").toString() == "Mono");

    // A color the user takes out still leaves the file.
    loaded.userThemes["Meu"].colors.erase("text");
    store.save(loaded);
    const auto after = QJsonDocument::fromJson(readBytes(path))
                           .object()
                           .value("user_themes")
                           .toObject()
                           .value("Meu")
                           .toObject()
                           .value("colors")
                           .toObject();
    REQUIRE_FALSE(after.contains("text"));
    REQUIRE(after.value("accent").toString() == "red");
}

// PR #18 review: the ignored key of a theme goes to the startup notice and the log, so a control
// character in its name shows as '?' and a name over the limit is cut.
TEST_CASE("json preferences name an unread user theme without control characters or excess") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);
    const auto longName = QString(60, u'x');
    writeObject(path, QJsonObject{{"schema_version", 14},
                                  {"user_themes",
                                   QJsonObject{{"a\nb", QJsonObject{{"base", "nada"}}},
                                               {longName, QJsonObject{{"base", "paper"}}}}}});
    REQUIRE(
        store.load().ignoredKeys ==
        std::vector<std::string>{"user_themes.a?b", "user_themes." + std::string(40, 'x') + "..."});
}

TEST_CASE("json preferences without hidden advanced filter cards show every card") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);

    // A file written before the key existed: everything else loads as saved.
    writeObject(path, QJsonObject{{"schema_version", 14},
                                  {"theme", "gruvbox"},
                                  {"details_panel_width", 520},
                                  {"visible_columns", QJsonArray{"numero_ssa", "situacao"}}});
    const auto older = store.load();
    REQUIRE(older.advancedFilterHiddenCards.empty());
    REQUIRE(older.theme == "gruvbox");
    REQUIRE(older.detailsPanelWidth == 520);
    REQUIRE(older.visibleColumns == std::vector<std::string>{"numero_ssa", "situacao"});

    // A value that is not a list of keys never discards the rest of the preferences.
    for (const QJsonValue& invalid :
         {QJsonValue{"macro"}, QJsonValue{7}, QJsonValue{QJsonArray{1, false, QJsonValue{}}}}) {
        writeObject(path, QJsonObject{{"schema_version", 14},
                                      {"theme", "gruvbox"},
                                      {"advanced_filter_hidden_cards", invalid}});
        const auto loaded = store.load();
        REQUIRE(loaded.advancedFilterHiddenCards.empty());
        REQUIRE(loaded.theme == "gruvbox");
    }

    // A snapshot that never hid a card writes an empty list and the same schema version.
    store.save(ssa::ports::UserPreferencesSnapshot{});
    const auto saved = QJsonDocument::fromJson(readBytes(path)).object();
    REQUIRE(saved.value("advanced_filter_hidden_cards").isArray());
    REQUIRE(saved.value("advanced_filter_hidden_cards").toArray().isEmpty());
    REQUIRE(saved.value("schema_version").toInt() == 14);
    REQUIRE(store.load().advancedFilterHiddenCards.empty());
}

TEST_CASE("json preferences store round-trips the hidden advanced filter cards and drops "
          "unknown keys") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);

    // The cards are the advanced text filter columns followed by the five fixed cards.
    const auto cards = ssa::domain::ColumnCatalog::advancedFilterCardKeys();
    const auto textKeys = ssa::domain::ColumnCatalog::advancedFilterKeys();
    REQUIRE(cards.size() == textKeys.size() + 5);
    REQUIRE(std::ranges::equal(cards.first(textKeys.size()), textKeys));
    REQUIRE(std::ranges::equal(
        cards.last(5), std::vector<std::string_view>{"macro", "reprogramming", "week_emission",
                                                     "week_execution", "derivation"}));

    // Saved in card order, whatever the order given; unknown and repeated keys are not written.
    const std::vector<std::string> hidden{"anomalia", "macro", "week_execution"};
    ssa::ports::UserPreferencesSnapshot snapshot;
    snapshot.advancedFilterHiddenCards = {"week_execution", "numero_ssa", "macro",
                                          "anomalia",       "macro",      "removed_card"};
    store.save(snapshot);
    REQUIRE(store.load().advancedFilterHiddenCards == hidden);
    const auto saved = QJsonDocument::fromJson(readBytes(path)).object();
    REQUIRE(saved.value("advanced_filter_hidden_cards").toArray() ==
            QJsonArray{"anomalia", "macro", "week_execution"});

    // The same reconciliation on read: a hand-edited or newer file loses only the bad entries.
    writeObject(path, QJsonObject{{"schema_version", 14},
                                  {"advanced_filter_hidden_cards",
                                   QJsonArray{"derivation", "removed_card", 7, "situacao",
                                              "derivation", "Situacao"}}});
    REQUIRE(store.load().advancedFilterHiddenCards ==
            std::vector<std::string>{"situacao", "derivation"});
}

// Owner 2026-12-06: "Campos..." also on the per-column filters. Design choice 2026-12-06, not
// asked to the owner: the hidden lines are an optional key of schema 14, kept in the
// advanced_filters section.
TEST_CASE("json preferences store round-trips the hidden column filter lines") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);

    // A file without the key shows every line and keeps the rest.
    writeObject(path, QJsonObject{{"schema_version", 14}, {"theme", "gruvbox"}});
    const auto older = store.load();
    REQUIRE(older.columnFilterHiddenColumns.empty());
    REQUIRE(older.theme == "gruvbox");
    REQUIRE(older.ignoredKeys.empty());

    // Saved in line order (situacao first), unknown and repeated keys dropped.
    const auto& order = ssa::domain::ColumnCatalog::orderedFilterColumnKeys();
    REQUIRE(order.front() == "situacao");
    ssa::ports::UserPreferencesSnapshot snapshot;
    snapshot.columnFilterHiddenColumns = {"setor_executor", "removed_column", "situacao",
                                          "setor_executor", "id"};
    store.save(snapshot);
    const std::vector<std::string> hidden{"situacao", "setor_executor"};
    REQUIRE(store.load().columnFilterHiddenColumns == hidden);
    const auto saved = QJsonDocument::fromJson(readBytes(path)).object();
    REQUIRE(saved.value("column_filter_hidden_columns").toArray() ==
            QJsonArray{"situacao", "setor_executor"});
    REQUIRE(saved.value("schema_version").toInt() == 14);
    // P181 (3) 2026-12-18: the section also holds the two filter orders, [] for the default.
    REQUIRE(saved.value("factory_defaults").toObject().value("advanced_filters").toObject() ==
            QJsonObject{{"advanced_filter_hidden_cards", QJsonArray{}},
                        {"column_filter_hidden_columns", QJsonArray{}},
                        {"advanced_filter_card_order", QJsonArray{}},
                        {"column_filter_order", QJsonArray{}}});

    // A value that is not a list of keys reads as empty and names the key.
    writeObject(path, QJsonObject{{"schema_version", 14}, {"column_filter_hidden_columns", 7}});
    const auto wrong = store.load();
    REQUIRE(wrong.columnFilterHiddenColumns.empty());
    REQUIRE(wrong.ignoredKeys == std::vector<std::string>{"column_filter_hidden_columns"});

    // "Meu padrao" of the section carries the hidden lines with the hidden cards.
    ssa::ports::UserPreferencesSnapshot from;
    from.advancedFilterHiddenCards = {"macro"};
    from.columnFilterHiddenColumns = {"situacao"};
    ssa::ports::UserPreferencesSnapshot to;
    const auto* section = ssa::ports::findPreferenceSection("advanced_filters");
    REQUIRE(section != nullptr);
    ssa::ports::copyPreferenceSection(*section, from, to);
    REQUIRE(to.advancedFilterHiddenCards == std::vector<std::string>{"macro"});
    REQUIRE(to.columnFilterHiddenColumns == std::vector<std::string>{"situacao"});
}

// Owner 2026-12-09 (P181 (3)): the order of the advanced cards and of the per-column lines, chosen
// in Preferencias. Optional keys of schema 14; a default order is written as [].
TEST_CASE("json preferences store round-trips the filter orders and writes the default as empty") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);
    const auto cards = ssa::domain::ColumnCatalog::advancedFilterCardKeys();
    const auto& lines = ssa::domain::ColumnCatalog::orderedFilterColumnKeys();

    // A file without the keys loads the default orders and names no key.
    writeObject(path, QJsonObject{{"schema_version", 14}, {"theme", "gruvbox"}});
    const auto older = store.load();
    REQUIRE(std::ranges::equal(older.advancedFilterCardOrder, cards));
    REQUIRE(older.columnFilterOrder == lines);
    REQUIRE(older.ignoredKeys.empty());

    // The saved cards first, once each, then the others in default order; unknown keys dropped.
    ssa::ports::UserPreferencesSnapshot snapshot;
    snapshot.advancedFilterCardOrder = {"derivation", "removed_card", "macro", "derivation"};
    snapshot.columnFilterOrder = {"setor_executor", "id", "situacao"};
    store.save(snapshot);
    const auto loaded = store.load();
    REQUIRE(loaded.advancedFilterCardOrder.size() == cards.size());
    REQUIRE(loaded.advancedFilterCardOrder[0] == "derivation");
    REQUIRE(loaded.advancedFilterCardOrder[1] == "macro");
    REQUIRE(loaded.advancedFilterCardOrder[2] == cards.front());
    REQUIRE(loaded.columnFilterOrder.size() == lines.size());
    REQUIRE(loaded.columnFilterOrder[0] == "setor_executor");
    REQUIRE(loaded.columnFilterOrder[1] == "situacao");
    REQUIRE(std::ranges::find(loaded.columnFilterOrder, "id") == loaded.columnFilterOrder.end());

    // The default order, given in full, is written as [] so a later default reaches the user.
    snapshot.advancedFilterCardOrder.assign(cards.begin(), cards.end());
    snapshot.columnFilterOrder = lines;
    store.save(snapshot);
    const auto saved = QJsonDocument::fromJson(readBytes(path)).object();
    REQUIRE(saved.value("advanced_filter_card_order").toArray().isEmpty());
    REQUIRE(saved.value("column_filter_order").toArray().isEmpty());

    // A value that is not a list reads as the default order and names the key.
    writeObject(path, QJsonObject{{"schema_version", 14}, {"column_filter_order", "situacao"}});
    const auto wrong = store.load();
    REQUIRE(wrong.columnFilterOrder == lines);
    REQUIRE(wrong.ignoredKeys == std::vector<std::string>{"column_filter_order"});

    // "Meu padrao" and "Descartar" of the section carry the two orders.
    ssa::ports::UserPreferencesSnapshot from;
    from.advancedFilterCardOrder = {"macro"};
    from.columnFilterOrder = {"situacao"};
    ssa::ports::UserPreferencesSnapshot to;
    ssa::ports::copyPreferenceSection(*ssa::ports::findPreferenceSection("advanced_filters"), from,
                                      to);
    REQUIRE(to.advancedFilterCardOrder == std::vector<std::string>{"macro"});
    REQUIRE(to.columnFilterOrder == std::vector<std::string>{"situacao"});
}

TEST_CASE("json preferences store migrates legacy derived count visibility") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());

    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    QFile file(QString::fromStdString(path.string()));
    REQUIRE(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write(
        R"JSON({"schema_version":1,"visible_columns":["numero_ssa","setor_executor","situacao"]})JSON");
    file.close();

    const ssa::infra::preferences::JsonUserPreferencesStore store(path);
    const auto loaded = store.load();

    REQUIRE(loaded.schemaVersion == ssa::ports::kCurrentUserPreferencesSchemaVersion);
    REQUIRE(loaded.filters.quickSector == "IEE3");
    REQUIRE(loaded.visibleColumns ==
            std::vector<std::string>{"numero_ssa", "setor_executor", "qtd_derivadas", "situacao"});
}

TEST_CASE("json preferences store migrates only legacy default table widths") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());

    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    QFile file(QString::fromStdString(path.string()));
    REQUIRE(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
    file.write(
        R"JSON({"schema_version":4,"column_widths":{"numero_ssa":110,"situacao":80,"localizacao_codigo":120,"setor_emissor":90,"setor_executor":91,"qtd_derivadas":72,"derivada_de":82,"data_cadastro":120,"semana_cadastro":95,"descricao_ssa":360,"solicitante":180,"responsavel_programacao":180,"responsavel_execucao":180,"semana_programada":95,"semana_executada":95}})JSON");
    file.close();

    const ssa::infra::preferences::JsonUserPreferencesStore store(path);
    const auto loaded = store.load();

    REQUIRE(loaded.schemaVersion == ssa::ports::kCurrentUserPreferencesSchemaVersion);
    REQUIRE(loaded.columnWidths.at("numero_ssa") == 98);
    REQUIRE(loaded.columnWidths.at("situacao") == 60);
    REQUIRE(loaded.columnWidths.at("localizacao_codigo") == 84);
    REQUIRE(loaded.columnWidths.at("setor_emissor") == 68);
    REQUIRE(loaded.columnWidths.at("setor_executor") == 91);
    REQUIRE(loaded.columnWidths.at("qtd_derivadas") == 66);
    REQUIRE(loaded.columnWidths.at("derivada_de") == 88);
    REQUIRE(loaded.columnWidths.at("data_cadastro") == 100);
    REQUIRE(loaded.columnWidths.at("semana_cadastro") == 84);
    REQUIRE(loaded.columnWidths.at("descricao_ssa") == 640);
    REQUIRE(loaded.columnWidths.at("solicitante") == 240);
    REQUIRE(loaded.columnWidths.at("responsavel_programacao") == 250);
    REQUIRE(loaded.columnWidths.at("responsavel_execucao") == 250);
    REQUIRE(loaded.columnWidths.at("semana_programada") == 86);
    REQUIRE(loaded.columnWidths.at("semana_executada") == 86);
}

TEST_CASE("P114 json preferences store sets an unreadable file aside and then loads defaults") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);
    REQUIRE_FALSE(store.setAsideUnreadable().has_value());
    const QByteArray broken{"{\"schema_version\": 14, \"theme\": "};
    {
        std::ofstream output(path, std::ios::binary);
        output.write(broken.constData(), broken.size());
    }
    REQUIRE_THROWS(store.load());

    const auto setAside = store.setAsideUnreadable();

    REQUIRE(setAside.has_value());
    CHECK(setAside->original == path);
    CHECK(setAside->keptAs.filename().string().starts_with("prefs.json.invalido-"));
    CHECK_FALSE(std::filesystem::exists(path));
    std::ifstream kept(setAside->keptAs, std::ios::binary);
    const std::string keptBytes{std::istreambuf_iterator<char>{kept}, {}};
    CHECK(keptBytes == broken.toStdString());
    CHECK(store.load().visibleColumns == ssa::domain::ColumnCatalog::defaultVisibleKeys());

    // A file from a newer version is not unreadable: it stays where it is.
    writeObject(path, QJsonObject{{"schema_version", 999}});
    REQUIRE_THROWS(store.load());
    CHECK_FALSE(store.setAsideUnreadable().has_value());
    CHECK(std::filesystem::exists(path));
}

TEST_CASE("json preferences store sets a file over the size limit aside") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);
    // Whole JSON of this version: only the size makes it unreadable.
    writeObject(path,
                QJsonObject{{"schema_version", ssa::ports::kCurrentUserPreferencesSchemaVersion},
                            {"pad", QString(kOneMebibyte, QLatin1Char{'x'})}});
    const auto writtenBytes = std::filesystem::file_size(path);
    REQUIRE_THROWS(store.load());

    const auto setAside = store.setAsideUnreadable();

    REQUIRE(setAside.has_value());
    CHECK_FALSE(std::filesystem::exists(path));
    CHECK(std::filesystem::file_size(setAside->keptAs) == writtenBytes);
    CHECK(store.load().visibleColumns == ssa::domain::ColumnCatalog::defaultVisibleKeys());
}

TEST_CASE("P114 json preferences drop impossible column widths and keep small ones") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);
    writeObject(path,
                QJsonObject{{"schema_version", ssa::ports::kCurrentUserPreferencesSchemaVersion},
                            {"column_widths", QJsonObject{{"numero_ssa", -1},
                                                          {"situacao", 60},
                                                          {"descricao_ssa", 99999},
                                                          {"solicitante", 0}}}});

    const auto loaded = store.load();

    REQUIRE(loaded.columnWidths.at("situacao") == 60);
    REQUIRE_FALSE(loaded.columnWidths.contains("numero_ssa"));
    REQUIRE_FALSE(loaded.columnWidths.contains("descricao_ssa"));
    REQUIRE_FALSE(loaded.columnWidths.contains("solicitante"));
}

TEST_CASE("json filter preset store saves only filter state") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());

    const auto path = std::filesystem::path{directory.path().toStdString()} / "preset.json";
    const ssa::infra::preferences::JsonFilterPresetStore store;

    ssa::ports::FilterPresetSnapshot snapshot;
    snapshot.filters.quickSector = "MEG2";
    snapshot.filters.excludeScaSesSte = false;
    snapshot.filters.columnFilters = {{"situacao", "=APV"}};
    snapshot.filters.advancedTextFilters = {{"setor_executor", "=MMU3"}};
    snapshot.filters.issueYear = "2026";
    snapshot.filters.onlyReprogrammed = true;

    store.save(path, snapshot);
    const auto loaded = store.load(path);

    REQUIRE(loaded.filters.quickSector == "MEG2");
    REQUIRE_FALSE(loaded.filters.excludeScaSesSte);
    REQUIRE(loaded.filters.columnFilters.at("situacao") == "=APV");
    REQUIRE(loaded.filters.advancedTextFilters.at("setor_executor") == "=MMU3");
    REQUIRE(loaded.filters.issueYear == "2026");
    REQUIRE(loaded.filters.onlyReprogrammed);
}

TEST_CASE("json filter preset store canonicalizes legacy reprogramming equals") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());

    const auto path = std::filesystem::path{directory.path().toStdString()} / "preset.json";
    writeObject(path, QJsonObject{{"schema_version", 1},
                                  {"reprogramming_equals", "4"},
                                  {"only_reprogrammed", true}});
    const ssa::infra::preferences::JsonFilterPresetStore store;

    const auto loaded = store.load(path);

    REQUIRE(loaded.filters.reprogrammingValues == "4");
    REQUIRE_FALSE(loaded.filters.onlyReprogrammed);
    store.save(path, loaded);
    REQUIRE_FALSE(
        QJsonDocument::fromJson(readBytes(path)).object().contains("reprogramming_equals"));

    // External review 2026-12-28 (preferences-schema.md): also beside an empty new field.
    writeObject(path, QJsonObject{{"schema_version", 1},
                                  {"reprogramming_values", ""},
                                  {"reprogramming_equals", "4"}});
    CHECK(store.load(path).filters.reprogrammingValues == "4");
}

// Owner 2026-12-03 (A32): the options file keeps the selected values, "meu padrao" and the
// program defaults. A file written before them loads as it did; the first save adds the program
// defaults (for reference only, never read back) and no "meu padrao".
TEST_CASE("A32 preferences without the new keys load as before and the first save adds the "
          "program defaults") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    writeObject(path, QJsonObject{{"schema_version", 14},
                                  {"theme", "gruvbox"},
                                  {"density", "comfortable"},
                                  {"page_size", 50}});
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);

    const auto loaded = store.load();
    REQUIRE(loaded.theme == "gruvbox");
    REQUIRE(loaded.density == "comfortable");
    REQUIRE(loaded.pageSize == 50);
    REQUIRE(loaded.fontSize == "normal");
    REQUIRE(loaded.mainLayout == "a");
    REQUIRE(loaded.detailsCompactFieldOrder ==
            ssa::domain::ColumnCatalog::defaultDetailsFieldKeys());
    REQUIRE(loaded.userDefaults.empty());
    REQUIRE(loaded.ignoredKeys.empty());

    store.save(loaded);
    auto saved = QJsonDocument::fromJson(readBytes(path)).object();
    REQUIRE_FALSE(saved.contains("user_defaults"));
    REQUIRE(saved.value("theme").toString() == "gruvbox");
    const auto factory = saved.value("factory_defaults").toObject();
    // "sam_browser" since 2026-12-08: the owner asked for the Navegador do SAM tab (item 17); its
    // own section of options is a design choice (X6 recommendation 5), not asked to the owner.
    // "analytics" since 2026-12-09: the Analises tab (owner item 18), a section as the SAM one.
    REQUIRE(factory.keys() == QStringList{"advanced_filters", "analytics", "appearance", "details",
                                          "import", "sam_browser", "table"});
    REQUIRE(factory.value("appearance").toObject() == QJsonObject{{"theme", "ssa-dark"},
                                                                  {"density", "compact"},
                                                                  {"font_size", "normal"},
                                                                  {"main_layout", "a"}});
    const auto table = factory.value("table").toObject();
    REQUIRE(table.value("page_size").toInt() == ssa::domain::kDefaultPageSize);
    REQUIRE(table.value("visible_columns").toArray().size() ==
            static_cast<qsizetype>(ssa::domain::ColumnCatalog::defaultVisibleKeys().size()));
    REQUIRE(factory.value("import")
                .toObject()
                .value("import_execution")
                .toObject()
                .value("rows_per_chunk")
                .toInt() == ssa::ports::ImportExecutionPreferencesSnapshot::kDefaultRowsPerChunk);

    // The program defaults are never read: a changed value there changes nothing.
    saved.insert("factory_defaults", QJsonObject{{"appearance", QJsonObject{{"theme", 5}}}});
    writeObject(path, saved);
    const auto reread = store.load();
    REQUIRE(reread.theme == "gruvbox");
    REQUIRE(reread.ignoredKeys.empty());
}

// Owner 2026-12-03 (A32): "meu padrao" is kept by section, read like the same keys at the top of
// the file, and a value of the wrong type inside it is named like any other.
TEST_CASE("A32 meu padrao round trips by section and names its wrong-typed keys") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);
    auto appearance = std::make_shared<ssa::ports::UserPreferencesSnapshot>();
    appearance->theme = "nord";
    appearance->fontSize = "large";
    appearance->mainLayout = "b";
    auto table = std::make_shared<ssa::ports::UserPreferencesSnapshot>();
    table->pageSize = 100;
    table->visibleColumns = {"numero_ssa", "situacao"};
    ssa::ports::UserPreferencesSnapshot snapshot;
    snapshot.userDefaults = {{"appearance", appearance}, {"table", table}};
    store.save(snapshot);

    const auto saved =
        QJsonDocument::fromJson(readBytes(path)).object().value("user_defaults").toObject();
    REQUIRE(saved.keys() == QStringList{"appearance", "table"});
    REQUIRE(saved.value("appearance").toObject() == QJsonObject{{"theme", "nord"},
                                                                {"density", "compact"},
                                                                {"font_size", "large"},
                                                                {"main_layout", "b"}});
    REQUIRE(saved.value("table").toObject().value("page_size").toInt() == 100);

    const auto loaded = store.load();
    REQUIRE(loaded.userDefaults.size() == 2);
    REQUIRE(loaded.userDefaults.at("appearance")->theme == "nord");
    REQUIRE(loaded.userDefaults.at("appearance")->fontSize == "large");
    REQUIRE(loaded.userDefaults.at("appearance")->mainLayout == "b");
    REQUIRE(loaded.userDefaults.at("table")->pageSize == 100);
    REQUIRE(loaded.userDefaults.at("table")->visibleColumns ==
            std::vector<std::string>{"numero_ssa", "situacao"});
    REQUIRE(loaded.theme == "ssa-dark");
    REQUIRE(loaded.ignoredKeys.empty());

    writeObject(
        path,
        QJsonObject{{"schema_version", 14},
                    {"user_defaults",
                     QJsonObject{{"appearance", QJsonObject{{"theme", 5}, {"density", "normal"}}},
                                 {"table", "x"}}}});
    const auto wrong = store.load();
    REQUIRE(wrong.ignoredKeys ==
            std::vector<std::string>{"user_defaults.appearance.theme", "user_defaults.table"});
    REQUIRE(wrong.userDefaults.at("appearance")->theme == "ssa-dark");
    REQUIRE(wrong.userDefaults.at("appearance")->density == "normal");
    REQUIRE_FALSE(wrong.userDefaults.contains("table"));
}

// Owner 2026-12-03 (A25 and the main window split): both choices are kept, and a missing,
// unknown or wrong-typed value reads as the default; only the wrong type is named.
TEST_CASE("A25 font size and main layout round trip and read the default otherwise") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);
    ssa::ports::UserPreferencesSnapshot snapshot;
    snapshot.fontSize = "larger";
    snapshot.mainLayout = "today";
    store.save(snapshot);
    const auto saved = QJsonDocument::fromJson(readBytes(path)).object();
    REQUIRE(saved.value("font_size").toString() == "larger");
    REQUIRE(saved.value("main_layout").toString() == "today");
    const auto loaded = store.load();
    REQUIRE(loaded.fontSize == "larger");
    REQUIRE(loaded.mainLayout == "today");

    writeObject(path, QJsonObject{{"schema_version", 14}});
    const auto missing = store.load();
    REQUIRE(missing.fontSize == "normal");
    REQUIRE(missing.mainLayout == "a");

    writeObject(path,
                QJsonObject{{"schema_version", 14}, {"font_size", "huge"}, {"main_layout", "c"}});
    const auto unknown = store.load();
    REQUIRE(unknown.fontSize == "normal");
    REQUIRE(unknown.mainLayout == "a");
    REQUIRE(unknown.ignoredKeys.empty());

    writeObject(path, QJsonObject{{"schema_version", 14}, {"font_size", 3}, {"main_layout", true}});
    const auto wrong = store.load();
    REQUIRE(wrong.fontSize == "normal");
    REQUIRE(wrong.mainLayout == "a");
    REQUIRE(wrong.ignoredKeys == std::vector<std::string>{"font_size", "main_layout"});
}

// Owner 2026-12-20 (P157 (13)): the step above "larger" is kept like the others.
TEST_CASE("P157 largest font size is saved and read back") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);
    ssa::ports::UserPreferencesSnapshot snapshot;
    snapshot.fontSize = "largest";
    store.save(snapshot);
    REQUIRE(QJsonDocument::fromJson(readBytes(path)).object().value("font_size").toString() ==
            "largest");
    REQUIRE(store.load().fontSize == "largest");
}

// Owner 2026-12-03 (A26): the compact "Campos" grid has its own field order, reconciled like the
// standard one and independent of it.
TEST_CASE("A26 compact details field order is kept apart and reconciled like the standard one") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);
    const auto defaults = ssa::domain::ColumnCatalog::defaultDetailsFieldKeys();
    ssa::ports::UserPreferencesSnapshot snapshot;
    snapshot.detailsFieldOrder = {"situacao", "numero_ssa"};
    snapshot.detailsCompactFieldOrder = {"solicitante", "removed_field", "solicitante", "id"};
    store.save(snapshot);

    const auto loaded = store.load();
    REQUIRE(loaded.detailsFieldOrder ==
            ssa::domain::ColumnCatalog::normalizedDetailsFieldKeys({"situacao", "numero_ssa"}));
    REQUIRE(loaded.detailsCompactFieldOrder ==
            ssa::domain::ColumnCatalog::normalizedDetailsFieldKeys({"solicitante"}));
    REQUIRE(loaded.detailsFieldOrder.front() == "situacao");
    REQUIRE(loaded.detailsCompactFieldOrder.front() == "solicitante");

    writeObject(path, QJsonObject{{"schema_version", 14},
                                  {"details_field_order", QJsonArray{"parciais"}},
                                  {"details_compact_field_order", 7}});
    const auto wrong = store.load();
    REQUIRE(wrong.detailsCompactFieldOrder == defaults);
    REQUIRE(wrong.detailsFieldOrder.front() == "parciais");
    REQUIRE(wrong.ignoredKeys == std::vector<std::string>{"details_compact_field_order"});
}

// Owner 2026-12-08 (questionnaire 11 and 15): the columns of the compact fields (2 or 3; 0 lets
// the panel width choose) and the fields hidden in the standard list and in the compact one are
// optional keys of schema 14. Design choice 2026-12-08, not asked to the owner: kept in the
// details section and apart from the field order.
TEST_CASE("details compact columns and hidden fields round trip and read the default otherwise") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);

    // A file without the keys: automatic columns, every field shown, the rest kept.
    writeObject(path, QJsonObject{{"schema_version", 14}, {"theme", "gruvbox"}});
    const auto older = store.load();
    REQUIRE(older.detailsCompactColumns == 0);
    REQUIRE(older.detailsHiddenFields.empty());
    REQUIRE(older.detailsCompactHiddenFields.empty());
    REQUIRE(older.theme == "gruvbox");
    REQUIRE(older.ignoredKeys.empty());

    // Saved in catalog order (numero_ssa before situacao); unknown and repeated keys and the row
    // id are dropped. Each list keeps its own keys and neither changes the order of the fields.
    ssa::ports::UserPreferencesSnapshot snapshot;
    snapshot.detailsCompactColumns = 3;
    snapshot.detailsHiddenFields = {"situacao", "removed_field", "numero_ssa", "situacao", "id"};
    snapshot.detailsCompactHiddenFields = {"anomalia"};
    store.save(snapshot);
    const auto loaded = store.load();
    REQUIRE(loaded.detailsCompactColumns == 3);
    REQUIRE(loaded.detailsHiddenFields == std::vector<std::string>{"numero_ssa", "situacao"});
    REQUIRE(loaded.detailsCompactHiddenFields == std::vector<std::string>{"anomalia"});
    REQUIRE(loaded.detailsFieldOrder == ssa::domain::ColumnCatalog::defaultDetailsFieldKeys());
    REQUIRE(loaded.detailsCompactFieldOrder ==
            ssa::domain::ColumnCatalog::defaultDetailsFieldKeys());
    const auto saved = QJsonDocument::fromJson(readBytes(path)).object();
    REQUIRE(saved.value("details_compact_columns").toInt() == 3);
    REQUIRE(saved.value("details_hidden_fields").toArray() == QJsonArray{"numero_ssa", "situacao"});
    REQUIRE(saved.value("details_compact_hidden_fields").toArray() == QJsonArray{"anomalia"});
    REQUIRE(saved.value("schema_version").toInt() == 14);
    const auto factory = saved.value("factory_defaults").toObject().value("details").toObject();
    REQUIRE(factory.value("details_compact_columns").toInt(-1) == 0);
    REQUIRE(factory.value("details_hidden_fields") == QJsonValue{QJsonArray{}});
    REQUIRE(factory.value("details_compact_hidden_fields") == QJsonValue{QJsonArray{}});

    // Only 2 and 3 are columns: another number reads as automatic and is no error.
    for (const int stored : {1, 4, -2}) {
        writeObject(path, QJsonObject{{"schema_version", 14}, {"details_compact_columns", stored}});
        const auto other = store.load();
        REQUIRE(other.detailsCompactColumns == 0);
        REQUIRE(other.ignoredKeys.empty());
    }
    writeObject(path, QJsonObject{{"schema_version", 14}, {"details_compact_columns", 2}});
    REQUIRE(store.load().detailsCompactColumns == 2);

    // A value of another type reads as the default and names the key.
    writeObject(path, QJsonObject{{"schema_version", 14},
                                  {"details_compact_columns", "3"},
                                  {"details_hidden_fields", 7},
                                  {"details_compact_hidden_fields", true}});
    const auto wrong = store.load();
    REQUIRE(wrong.detailsCompactColumns == 0);
    REQUIRE(wrong.detailsHiddenFields.empty());
    REQUIRE(wrong.detailsCompactHiddenFields.empty());
    REQUIRE(wrong.ignoredKeys == std::vector<std::string>{"details_compact_columns",
                                                          "details_compact_hidden_fields",
                                                          "details_hidden_fields"});

    // "Meu padrao" and "Descartar" copy the details section: it carries the three.
    ssa::ports::UserPreferencesSnapshot from;
    from.detailsCompactColumns = 2;
    from.detailsHiddenFields = {"situacao"};
    from.detailsCompactHiddenFields = {"anomalia"};
    ssa::ports::UserPreferencesSnapshot to;
    const auto* section = ssa::ports::findPreferenceSection("details");
    REQUIRE(section != nullptr);
    ssa::ports::copyPreferenceSection(*section, from, to);
    REQUIRE(to.detailsCompactColumns == 2);
    REQUIRE(to.detailsHiddenFields == std::vector<std::string>{"situacao"});
    REQUIRE(to.detailsCompactHiddenFields == std::vector<std::string>{"anomalia"});
}

// Owner 2026-12-03 (A33): "restaurar tudo" first copies the options file beside it; the copy has
// the old content and the file itself is untouched. Without a file there is nothing to copy.
// Owner 2026-12-04 (P148 o1): without a file the copy is no error but nothing ("fails without one"
// before), so "Restaurar tudo" can apply the program defaults.
TEST_CASE("A33 backup copies the preferences file beside it and gives nothing without one") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path =
        std::filesystem::path{directory.path().toStdString()} / "ssa_cpp_preferences.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);
    REQUIRE_FALSE(store.backup().has_value());
    REQUIRE_FALSE(std::filesystem::exists(path));

    ssa::ports::UserPreferencesSnapshot snapshot;
    snapshot.theme = "nord";
    store.save(snapshot);
    const auto before = readBytes(path);

    const auto backup = store.backup();
    REQUIRE(backup.has_value());
    const auto& copy = *backup;
    REQUIRE(copy.parent_path() == path.parent_path());
    const auto name = copy.filename().string();
    REQUIRE(name.starts_with("ssa_cpp_preferences.backup-"));
    REQUIRE(name.ends_with(".json"));
    REQUIRE(name.size() ==
            std::string_view{"ssa_cpp_preferences.backup-yyyyMMdd-HHmmss.json"}.size());
    REQUIRE(readBytes(copy) == before);
    REQUIRE(readBytes(path) == before);
}

// Owner 2026-12-03 (A34): "recuperar de arquivo" reads another file through this version's codec,
// so a newer schema or a wrong type is caught before anything changes; this store's own file is
// not touched.
TEST_CASE("A34 another preferences file is read by this version without touching the store") {
    QTemporaryDir directory;
    REQUIRE(directory.isValid());
    const auto path = std::filesystem::path{directory.path().toStdString()} / "prefs.json";
    const auto other = std::filesystem::path{directory.path().toStdString()} / "outro.json";
    const ssa::infra::preferences::JsonUserPreferencesStore store(path);
    writeObject(other,
                QJsonObject{{"schema_version", 14},
                            {"theme", "gruvbox"},
                            {"font_size", "large"},
                            {"sam_refresh", QJsonObject{{"executor_sectors", "MEL4"}}},
                            {"user_defaults",
                             QJsonObject{{"details", QJsonObject{{"details_visible", false}}}}}});

    const auto read = store.loadFile(other);
    REQUIRE(read.theme == "gruvbox");
    REQUIRE(read.fontSize == "large");
    REQUIRE(read.samRefresh.executorSectors == "MEL4");
    REQUIRE_FALSE(read.userDefaults.at("details")->detailsVisible);
    REQUIRE(read.ignoredKeys.empty());
    REQUIRE_FALSE(std::filesystem::exists(path));

    writeObject(other, QJsonObject{{"schema_version", 14}, {"theme", 5}});
    REQUIRE(store.loadFile(other).ignoredKeys == std::vector<std::string>{"theme"});

    writeObject(other, QJsonObject{{"schema_version", 15}, {"theme", "gruvbox"}});
    try {
        static_cast<void>(store.loadFile(other));
        FAIL("a newer schema must be refused");
    } catch (const std::runtime_error& error) {
        REQUIRE(std::string{error.what()}.find("future schema_version") != std::string::npos);
    }
    REQUIRE_THROWS(
        store.loadFile(std::filesystem::path{directory.path().toStdString()} / "missing.json"));
}
