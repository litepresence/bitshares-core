/*
 * Copyright (c) 2026 Prunable Witness Nodes project
 * MIT License
 *
 * State snapshot boot for Prunable Witness Nodes (Phase 2, §6-8).
 * 
 * Loads a signed state artifact + headers, verifies the digest against
 * state_muhash, then validates forward from the snapshot. Trust is placed
 * in the explicit operator pin, not implicit.
 */

#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include <fc/crypto/sha256.hpp>
#include <fc/crypto/ripemd160.hpp>

#include <graphene/chain/snapshot_format.hpp>

namespace graphene { namespace chain {

class database;

namespace cse {

using verified_snapshot = ::graphene::chain::cse::verified_snapshot;

/**
 * Verify a state snapshot against its anchor.
 *
 * Client order of operations (§8):
 *   1. Verify attestation signatures against witness_schedule at anchor_height.
 *   2. Verify anchor_block_id is in header chain and at or below LIB.
 *   3. Verify manifest against anchor before downloading any segment.
 *   4. Verify each segment against manifest, fold, compare to state_muhash.
 *   5. Only then apply.
 *
 * Returns a verified_snapshot on success. Throws fc::exception on failure.
 */
verified_snapshot verify_state_snapshot(
   const std::string& snapshot_path,
   const std::string& manifest_path,
   uint32_t anchor_height );

/// Apply verified snapshot to database
bool apply_state_snapshot(class database& db, const verified_snapshot& snap);

} } } // namespace graphene::chain::cse