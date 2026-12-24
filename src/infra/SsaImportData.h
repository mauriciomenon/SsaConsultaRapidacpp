// Data carried through an SSA spreadsheet import: a mapped row, the batch read from one file,
// the rows resolved per SSA for the writer and the write summaries.

#pragma once

#include "domain/SsaFieldRanks.h"
#include "ports/IWorkflowPorts.h"

#include <algorithm>
#include <filesystem>
#include <map>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

namespace ssa::infra::importing {

    using SsaImportRow = std::unordered_map<std::string, std::string>;

    [[nodiscard]] inline std::string rowValue(const SsaImportRow& row, const std::string& key) {
        const auto found = row.find(key);
        return found == row.end() ? std::string{} : found->second;
    }

    [[nodiscard]] inline std::string rowValue(const SsaImportRow& row, const char* key) {
        const auto found = row.find(key);
        return found == row.end() ? std::string{} : found->second;
    }

    // Open rows dated after a terminal row of the same SSA, named in the import report. The
    // counter beside each list holds the real total; a list stops at ImportSummary::kMaxExamples.
    using OpenAfterTerminalExamples = std::vector<ports::ImportOpenAfterTerminal>;

    inline void addOpenAfterTerminal(OpenAfterTerminalExamples& examples,
                                     const OpenAfterTerminalExamples& more) {
        const auto room = ports::ImportSummary::kMaxExamples -
                          (std::min)(ports::ImportSummary::kMaxExamples, examples.size());
        examples.insert(examples.end(), more.begin(),
                        more.begin() + static_cast<std::ptrdiff_t>((std::min)(room, more.size())));
    }

    // `written` is the row the SSA ends the write with.
    inline void addOpenAfterTerminal(OpenAfterTerminalExamples& examples, const SsaImportRow& open,
                                     const SsaImportRow& terminal, const SsaImportRow& written) {
        if (examples.size() < ports::ImportSummary::kMaxExamples) {
            examples.push_back({.ssa = rowValue(open, "numero_ssa"),
                                .openSituation = rowValue(open, "situacao"),
                                .openFile = rowValue(open, "arquivo_origem"),
                                .terminalSituation = rowValue(terminal, "situacao"),
                                .terminalFile = rowValue(terminal, "arquivo_origem"),
                                .finalSituation = rowValue(written, "situacao")});
        }
    }

    // For a run written in several batches: every batch that brings a newer open row of an SSA
    // warns of it again, and the run counts and names the SSA once. `batchSsas` has every SSA
    // the write of the batch counted and `runSsas` the ones of the batches before it: the SSAs
    // `runSsas` already has leave the count and the list of `batch`, the others enter `runSsas`.
    // A batch that counts none changes nothing: when its summary was lost after its write (an
    // exception after the commit), a later batch still counts its SSAs.
    inline void dropRepeatedOpenAfterTerminal(ports::ImportSummary& batch,
                                              const std::vector<std::string>& batchSsas,
                                              std::unordered_set<std::string>& runSsas) {
        if (batch.openAfterTerminalRows == 0) {
            return;
        }
        std::erase_if(batch.openAfterTerminalExamples,
                      [&runSsas](const ports::ImportOpenAfterTerminal& example) {
                          return runSsas.contains(example.ssa);
                      });
        batch.openAfterTerminalRows = 0;
        for (const auto& ssa : batchSsas) {
            if (runSsas.insert(ssa).second) {
                ++batch.openAfterTerminalRows;
            }
        }
    }

    enum class SpreadsheetMappingStatus {
        HeaderNotRecognized,
        RequiredColumnsMissing,
        AmbiguousHeaders,
        Mapped
    };

    struct SsaImportBatch {
        std::filesystem::path sourcePath;
        std::vector<std::string> headerRow;
        std::vector<SsaImportRow> rows;
        std::vector<std::string> skippedPayloadWarnings;
        std::vector<std::string> invalidNumberWarnings;
        std::vector<std::string> missingDateWarnings;
        std::vector<std::string> newSamSectors;
        // Counts that were numbers but not 64-bit integers, stored empty (P88 B).
        std::vector<std::string> invalidCountWarnings;
        // Column order first, then worksheet/row order, including continuation chunks.
        std::vector<std::pair<std::string, std::vector<std::string>>> invalidFieldWarnings;
        std::size_t skippedRows{0};
        std::size_t invalidRows{0};
        std::size_t invalidNumberRows{0};
        std::size_t invalidDescriptionRows{0};
        std::size_t invalidDateRows{0};
        // Of invalidDateRows, the SSAs in SCC, ASE or ADI (owner 2026-12-17, P184 "b"): counted,
        // but not a warning of the file.
        std::size_t expectedNoDateRows{0};
        std::size_t mappedColumns{0};
        SpreadsheetMappingStatus mappingStatus{SpreadsheetMappingStatus::HeaderNotRecognized};
    };

    struct SsaImportWriteSummary {
        std::size_t files{0};
        std::size_t rowsWritten{0};
        std::size_t rowsInserted{0};
        std::size_t rowsUpdated{0};
        std::size_t rowsVerified{0};
        std::size_t rowsUnchanged{0};
        std::size_t skippedRows{0};
        std::size_t duplicateRows{0};
        std::size_t conflictRows{0};
        std::size_t invalidRows{0};
        std::size_t invalidNumberRows{0};
        std::size_t invalidDescriptionRows{0};
        std::size_t invalidDateRows{0};
        std::size_t openAfterTerminalRows{0};
        OpenAfterTerminalExamples openAfterTerminalExamples;
        // The number of every SSA counted in openAfterTerminalRows, listed above or not: a run
        // written in several batches counts an SSA once (dropRepeatedOpenAfterTerminal).
        std::vector<std::string> openAfterTerminalSsas;
        // Repeats of an SSA whose differing content was dropped (same precedence): data loss,
        // unlike a repeat folded into its group.
        std::size_t discardedRepeatRows{0};
    };

    struct SsaImportRowCounts {
        std::size_t rowsInserted{0};
        std::size_t rowsUpdated{0};
        std::size_t rowsVerified{0};
        std::size_t rowsUnchanged{0};
    };

    struct SsaImportBatchWriteSummary {
        // Row categories by the source that won each SSA (ResolvedSsaImportRows::sources).
        std::map<std::size_t, SsaImportRowCounts> bySource;
        std::size_t rowsWritten{0};
        std::size_t rowsInserted{0};
        std::size_t rowsUpdated{0};
        std::size_t rowsVerified{0};
        std::size_t rowsUnchanged{0};
        std::size_t duplicateRows{0};
        std::size_t conflictRows{0};
    };

    struct ResolvedSsaImportRows {
        std::vector<SsaImportRow> rows;
        // Aligned with rows: the source that won the SSA and the dating fields of its newest
        // open row (empty when none), compared with a terminal row stored in the database.
        std::vector<std::size_t> sources;
        std::vector<SsaImportRow> newestOpen;
        // Aligned with rows: dating fields of the oldest terminal row of each SSA in the run
        // (empty when none), compared with an open row stored in the database. The writer also
        // compares it with newestOpen: it warns of, counts and names an open row dated after a
        // terminal one, because only there the row each SSA ends with is known.
        std::vector<SsaImportRow> oldestTerminal;
        // Aligned with rows: the observation that owns each field of the row. Empty for a row
        // built without a resolver; the writer then takes the row as one observation.
        std::vector<domain::FieldOwners> fieldOwners;
        std::size_t duplicateRows{0};
        std::size_t conflictRows{0};
        std::size_t discardedRepeatRows{0};
    };

} // namespace ssa::infra::importing
