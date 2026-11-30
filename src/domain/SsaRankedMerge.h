// SsaRankedMerge: merges an incoming import row into the stored row field by field, by the rank of
// the observation that owns each field. Domain rule; contract: docs/contracts/ssa-import.md.
#pragma once

#include "domain/SsaFieldRanks.h"
#include "domain/SsaImportPolicy.h"

namespace ssa::domain {

    // Slice 4 (F1) at the stored row: every field follows the observation of the highest rank
    // that has a value for it, so the stored row is the same whatever order or batches the
    // observations arrive in. A terminal (STE/SCA) row never reopens: only `situacao` and where
    // it came from (the state fields) are decided by the state rule; every other field keeps
    // receiving information. An empty value never erases.
    class SsaRankedMerge final {
      public:
        struct Result {
            SsaImportPolicy::MergeResult merge; // values and the flags of SsaImportPolicy::merge
            FieldOwners owners;                 // the owner of each field of merge.values
            // The owners or the stored original spellings differ from the stored row even
            // when no business value changed; the row must still be written.
            bool rankChanged = false;
        };

        // `existing` is the stored row without `campos_rank`; `incoming` the folded row of this
        // run. Each owners map covers the non-empty ranked fields of its row.
        [[nodiscard]] static Result merge(const SsaImportPolicy::Values& existing,
                                          const FieldOwners& existingOwners,
                                          const SsaImportPolicy::Values& incoming,
                                          const FieldOwners& incomingOwners);
    };

} // namespace ssa::domain
