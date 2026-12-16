#pragma once

// FNV-1a, 64 bits. Stored fingerprints depend on these constants and on the bytes each caller
// feeds (SsaFieldRanks::rowHash, the analytics projection of infra): never change either.
// One copy since the PR #19 review (cubic): the two callers had their own loops.

#include <cstdint>

namespace ssa::domain {

    struct Fnv1a final {
        static constexpr std::uint64_t kOffsetBasis = 14695981039346656037ULL;
        static constexpr std::uint64_t kPrime = 1099511628211ULL;

        std::uint64_t hash{kOffsetBasis};

        void byte(const unsigned char value) noexcept {
            hash ^= value;
            hash *= kPrime;
        }

        // A length goes in as 8 bytes, most significant first.
        void length(const std::uint64_t size) noexcept {
            for (int shift = 56; shift >= 0; shift -= 8) {
                byte(static_cast<unsigned char>(size >> shift));
            }
        }
    };

} // namespace ssa::domain
