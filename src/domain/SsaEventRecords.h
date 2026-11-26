// Event records of an SSA (desvio, reprogramacao, parcial): their capture from sheet rows, the
// canonical JSON payload and the deduplicated record set the import persists. Domain layer.
#pragma once

#include <array>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace ssa::domain {

    // Python extractor _HIERARCHICAL_MARKER_COLUMNS: one record_type per marker column.
    inline constexpr std::array<std::string_view, 3> kSsaEventMarkerColumns{
        "numero_desvios", "num_reprogramacoes", "parciais"};

    // One row of ssa_event_records (desvio, reprogramacao and parcial events of a report).
    struct SsaEventRecord {
        std::string numeroSsa;
        std::string recordType;
        long long recordOrder = 0;
        std::string recordLabel;
        std::string payloadJson;
        std::string arquivoOrigem;
        std::string dataPlanilha;
        std::string dataArquivoOrigem;
        std::string sourceSheet;
        long long sourceRow = 0;
    };

    struct SsaEventFile {
        std::string arquivoOrigem;
        std::string dataPlanilha;
        std::string dataArquivoOrigem;
    };

    // Python _capture_hierarchical_records over one file. Rows are fed in sheet order with
    // the pandas string text (stripped) of each non-missing cell, keyed by canonical column.
    class SsaEventCapture final {
      public:
        using Texts = std::map<std::string, std::string, std::less<>>;

        // Throws std::invalid_argument for a non-integral numeric SSA number, as pandas
        // Int64 does for the whole file. addRow (when it opens a group) and finish also throw it
        // with AMBIGUOUS_HIERARCHICAL_MARKERS or AMBIGUOUS_HIERARCHICAL_TAIL when a closing group
        // is ambiguous; the capture must not be used after any of these throws.
        // The mapper supplies Unicode casefolded labels and textual keys; ASCII callers
        // need no extra metadata. Keep Unicode library dependencies outside the domain.
        void addRow(std::string_view sheet, long long sourceRow, Texts texts,
                    Texts foldedTexts = {}, std::set<std::string, std::less<>> textualKeys = {});
        [[nodiscard]] std::vector<SsaEventRecord> finish(const SsaEventFile& file);

      private:
        struct Row {
            long long sourceRow = 0;
            Texts texts;
            Texts foldedTexts;
            std::set<std::string, std::less<>> textualKeys;
        };
        struct Event {
            std::string recordType;
            std::string numeroSsa;
            long long recordOrder = 0;
            std::string sheet;
            long long sourceRow = 0;
            Texts texts;
        };

        void closeGroup();

        std::string sheet_;
        std::optional<std::string> parent_;
        std::vector<Row> group_;
        std::vector<Event> events_;
        // Columns present in a child event row of the file, per marker column.
        std::map<std::string, std::set<std::string, std::less<>>, std::less<>> childKeys_;
    };

    // Python json.dumps(sort_keys=True, ensure_ascii=True, separators=(",", ":")) of a flat
    // object of strings and nulls. The map keeps the keys in code point order.
    [[nodiscard]] std::string
    pythonJsonObject(const std::map<std::string, std::optional<std::string>>& entries);
    // One JSON string literal with the same ensure_ascii escaping.
    void appendPythonJsonString(std::string& out, std::string_view text);

    // Python _persist_ssa_event_records batch: records normalized and deduplicated by
    // (numero_ssa, record_type, record_order, payload_json), keeping the best event_rank.
    class SsaEventRecordSet final {
      public:
        struct KeyLess {
            bool operator()(const SsaEventRecord& left, const SsaEventRecord& right) const;
        };

        // An invalid record (Python raises ValueError) makes the whole round invalid.
        void add(SsaEventRecord record);
        [[nodiscard]] const std::string& error() const noexcept {
            return error_;
        }
        // Key order: the order Python inserts new rows.
        [[nodiscard]] const std::set<SsaEventRecord, KeyLess>& records() const noexcept {
            return records_;
        }
        // Python event_rank: newest data_planilha, then the smallest file, sheet, row, label.
        [[nodiscard]] static bool ranksBefore(const SsaEventRecord& left,
                                              const SsaEventRecord& right);

      private:
        std::set<SsaEventRecord, KeyLess> records_;
        std::string error_;
    };

} // namespace ssa::domain
