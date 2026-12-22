/*
 * Copyright (c) 2026 Prunable Witness Nodes project
 * MIT License
 *
 * State MMR (Merkle Mountain Range) for Prunable Witness Nodes (Phase 4, §4.2).
 *
 * Secondary MMR over leaves sorted by (space, type, instance), providing
 * inclusion and adjacent-neighbour exclusion proofs. Published alongside
 * the MuHash digest at annual pins only (§4.2).
 */

#pragma once

#include <cstdint>
#include <vector>
#include <string>

#include <fc/crypto/sha256.hpp>
#include <fc/crypto/ripemd160.hpp>

namespace graphene { namespace chain { namespace cse {

/// A leaf in the state MMR: sorted by (space, type, instance).
struct state_mmr_leaf {
   uint8_t   space;
   uint8_t   type;
   uint64_t  instance;
   fc::sha256 leaf_hash;   // CSE-1 leaf hash of the object

   bool operator<(const state_mmr_leaf& o) const {
      if (space != o.space) return space < o.space;
      if (type != o.type) return type < o.type;
      return instance < o.instance;
   }
};

/// An inclusion proof: sibling hashes along the path to the leaf.
struct state_mmr_inclusion_proof {
   uint64_t           leaf_index;
   std::vector<fc::sha256> siblings;
   std::vector<uint64_t>   peak_indices;
};

/// An exclusion proof: proves a leaf is absent by showing its adjacent
/// neighbours in sorted order (the leaves immediately before and after).
struct state_mmr_exclusion_proof {
   state_mmr_leaf     before_leaf;
   state_mmr_leaf     after_leaf;
   state_mmr_inclusion_proof before_proof;
   state_mmr_inclusion_proof after_proof;
};

/// Merkle Mountain Range over state leaves.
/// Append-only: leaves are added in sorted (space, type, instance) order.
class state_mmr {
    public:
        state_mmr() = default;

        /// Add a leaf to the MMR. Returns the leaf index.
        uint64_t push_leaf(const state_mmr_leaf& leaf);

        /// Compute the MMR root hash.
        fc::sha256 root() const;

        /// Number of leaves.
        uint64_t leaf_count() const { return _leaves.size(); }

        /// Generate an inclusion proof for leaf at index.
        state_mmr_inclusion_proof inclusion_proof(uint64_t leaf_index) const;

        /// Verify an inclusion proof against the root.
        bool verify_inclusion(const state_mmr_inclusion_proof& proof,
                              const fc::sha256& leaf_hash,
                              const fc::sha256& root) const;

    private:
        std::vector<state_mmr_leaf> _leaves;
        std::vector<fc::sha256>     _peaks;   // peak hashes of the forest

        static fc::sha256 hash_pair(const fc::sha256& a, const fc::sha256& b);
        static uint64_t peak_size(uint64_t size);
};

}}} // namespace graphene::chain::cse
