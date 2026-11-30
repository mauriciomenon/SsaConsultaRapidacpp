// Source values of the import: each distinct spreadsheet value of an SSA with its first and last
// occurrence, plus the files and rows read, accumulated order-independently by SsaSourceValueSet.
#pragma once

#include <compare>
#include <map>
#include <string>
#include <tuple>
#include <vector>

namespace ssa::domain {

    // Where a value was read. Ordered by (timestamp, file, sheet, row): the file date of import
    // rule 8 (an empty one sorts first), then the content identity of the file (SHA-256).
    struct SsaSourceOccurrence {
        std::string timestamp;
        std::string file;
        std::string sheet;
        long long row = 0;

        auto operator<=>(const SsaSourceOccurrence&) const = default;
    };

    // One distinct value of one spreadsheet column of an SSA, exactly as it arrived.
    // headerContext tells repeated headers apart ("Desde" after "Tempo Excedido"); an empty
    // sourceHeader is a cell beyond the header, identified by its column position.
    struct SsaSourceValueKey {
        std::string numeroSsa;
        std::string columnKey;
        std::string sourceHeader;
        std::string headerContext;
        long long headerOccurrence = 0;
        std::string value;

        auto operator<=>(const SsaSourceValueKey&) const = default;
    };

    struct SsaSourceSpan {
        SsaSourceOccurrence first;
        SsaSourceOccurrence last;

        bool operator==(const SsaSourceSpan&) const = default;
    };

    // One sheet of one file content and file date; the same content and date under several
    // names keeps the smallest name. A different date of the same content is another entry.
    struct SsaSourceFile {
        std::string fileSha256;
        std::string sheet;
        std::string fileName;
        std::string fileTimestamp;
        std::vector<std::string> headers;

        bool operator==(const SsaSourceFile&) const = default;
    };

    // One accepted row (P103): its SSA and the digest of the header and every cell as they
    // arrived. Equal rows under the same header have the same fingerprint. P1: the situation
    // and the "Tempo Total / Desde" of this same row, as they arrived ('' when absent), so the
    // entry time is never paired with another row's situation.
    struct SsaSourceRow {
        std::string numeroSsa;
        std::string fingerprint;
        std::string situacao;
        std::string tempoTotalDesde;

        bool operator==(const SsaSourceRow&) const = default;
    };

    // Values read from accepted spreadsheets, one entry per distinct value with its first and
    // last occurrence. Only minima and maxima of a total order are kept, so the result does not
    // depend on the order, the grouping or the repetition of the inputs.
    class SsaSourceValueSet final {
      public:
        using FileKey = std::tuple<std::string, std::string, std::string>;

        void add(SsaSourceValueKey key, const SsaSourceOccurrence& at);
        void addFile(SsaSourceFile file);
        void addRow(const SsaSourceOccurrence& at, SsaSourceRow row);
        void merge(const SsaSourceValueSet& other);

        [[nodiscard]] const std::map<SsaSourceValueKey, SsaSourceSpan>& values() const;
        [[nodiscard]] const std::map<FileKey, SsaSourceFile>& files() const;
        [[nodiscard]] const std::map<SsaSourceOccurrence, SsaSourceRow>& rows() const;
        [[nodiscard]] bool empty() const;

      private:
        void addSpan(SsaSourceValueKey key, const SsaSourceSpan& span);

        std::map<SsaSourceValueKey, SsaSourceSpan> values_;
        std::map<FileKey, SsaSourceFile> files_;
        std::map<SsaSourceOccurrence, SsaSourceRow> rows_;
    };

} // namespace ssa::domain
