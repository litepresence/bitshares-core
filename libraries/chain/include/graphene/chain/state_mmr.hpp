/*
 * Copyright (c) 2026 Prunable Witness Nodes project
 * MIT License
 *
 * Merkle Mountain Range (MMR) implementation for Phase 4.
 * 
 * MMR over canonical leaves sorted by (space, type, instance).
 * Provides inclusion and adjacent-neighbour exclusion proofs.
 * Published alongside MuHash digest at annual pins only (§4.2).
 */

#pragma once

#include <cstdint>
#include <vector>
#include <string>
#include <algorithm>

#include <fc/crypto/sha256.hpp>

namespace graphene { namespace chain { namespace cse {

/// MMR leaf: hash of (space, type, instance, canonical_body)
struct mmr_leaf {
   uint8_t   space = 0;
   uint8_t   type = 0;
   uint64_t  instance = 0;
   fc::sha256 hash;  // leaf hash = SHA256(space || type || instance || canonical_body)
   
   bool operator<(const mmr_leaf& other) const {
      if (space != other.space) return space < other.space;
      if (type != other.type) return type < other.type;
      return instance < other.instance;
   }
};

/// MMR proof for inclusion
struct mmr_inclusion_proof {
   uint64_t leaf_index = 0;              // index of leaf in MMR
   std::vector<fc::sha256> siblings;     // sibling hashes along path to peak
   std::vector<uint64_t> peak_indices;   // indices of peaks used
};

/// MMR proof for exclusion (adjacent-neighbour)
struct mmr_exclusion_proof {
   mmr_leaf before_leaf;                 // leaf immediately before target
   mmr_leaf after_leaf;                  // leaf immediately after target
   mmr_inclusion_proof before_proof;     // proof for before_leaf
   mmr_inclusion_proof after_proof;      // proof for after_leaf
};

/// Merkle Mountain Range over canonical state leaves
/// 
/// Append-only: leaves are added in sorted (space, type, instance) order.
/// Supports inclusion and adjacent-neighbour exclusion proofs.
class state_mmr {
public:
   state_mmr() = default;
   
   /// Add a leaf to the MMR. Returns the leaf index.
   uint64_t push_leaf(const mmr_leaf& leaf);
   
   /// Compute the MMR root hash.
   fc::sha256 root() const;
   
   /// Number of leaves in the MMR.
   uint64_t leaf_count() const { return _leaves.size(); }
   
   /// Generate an inclusion proof for leaf at index.
   mmr_inclusion_proof inclusion_proof(uint64_t leaf_index) const;
   
   /// Generate an exclusion proof for a missing leaf.
   /// Returns proofs for the adjacent neighbours.
   mmr_exclusion_proof exclusion_proof(uint8_t space, uint8_t type, uint64_t instance) const;
   
   /// Verify an inclusion proof against the root.
   bool verify_inclusion(const mmr_inclusion_proof& proof,
                         const fc::sha256& leaf_hash,
                         const fc::sha256& root) const;
   
   /// Verify an exclusion proof against the root.
   bool verify_exclusion(const mmr_exclusion_proof& proof,
                         const fc::sha256& root) const;
   
   /// Get all leaves (for debugging/serialization)
   const std::vector<mmr_leaf>& leaves() const { return _leaves; }
   
   /// Serialize MMR for snapshot
   std::vector<char> serialize() const;
   
   /// Deserialize MMR from snapshot
   static state_mmr deserialize(const std::vector<char>& data);

private:
   std::vector<mmr_leaf> _leaves;
   std::vector<fc::sha256> _peaks;  // peak hashes of the forest
   
   static fc::sha256 hash_pair(const fc::sha256& a, const fc::sha256& b);
   static uint64_t peak_size(uint64_t size);
};

}}} // namespace graphene::chain::cse
