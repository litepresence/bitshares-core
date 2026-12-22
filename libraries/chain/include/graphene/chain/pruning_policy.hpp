/*
 * Copyright (c) 2026 Prunable Witness Nodes project
 * MIT License
 *
 * Pruning policy implementation (Phase 3, §7).
 * 
 * Never prune:
 *   - CSE include-set objects (protocol 1.2-1.22, impl 2.0, 2.1, 2.3-2.6, 2.8, 2.10-2.18)
 *   - Allocation counters
 *   - block_summary inside TaPoS window
 *   - block_log and undo from oldest trusted pin to head + reorg margin
 *   - anchor chain itself
 * 
 * May prune:
 *   - block_log and undo strictly below oldest trusted pin
 *   - 1.11.x (operation_history), 2.7.x (transaction_history), 2.9.x (account_history)
 *   - market and fill history below retention horizon
 * 
 * Four invariants:
 * 1. Never renumber IDs
 * 2. Never null history pointers (most_recent_op, total_ops, removed_ops stay byte-identical)
 * 3. Never prune reachable object (reference closure)
 * 4. Never prune below unpinned anchor
 */

#pragma once

#include <cstdint>
#include <vector>
#include <set>
#include <map>

#include <graphene/protocol/object_id.hpp>
#include <fc/crypto/sha256.hpp>

namespace graphene { namespace chain { namespace cse {

/// Pruning policy: which object types may and may not be pruned (§7)
class pruning_policy {
public:
   /// Returns true if an object of (space, type) must NEVER be pruned.
   static bool never_prune(uint8_t space, uint8_t type);
   
   /// Returns true if an object of (space, type) MAY be pruned below
   /// the retention horizon.
   static bool may_prune(uint8_t space, uint8_t type);
   
   /// Returns true if pruning below the given anchor height is allowed.
   /// Pruning below an unpinned anchor is prohibited (invariant 4).
   static bool can_prune_below(uint32_t anchor_height, bool anchor_is_pinned);

   /// Get list of never-prune types
   static std::vector<std::pair<uint8_t, uint8_t>> get_never_prune_types();
   
   /// Get list of may-prune types
   static std::vector<std::pair<uint8_t, uint8_t>> get_may_prune_types();

private:
   /// Check if type is in never-prune set
   static bool is_never_prune_type(uint8_t space, uint8_t type);
};

/// The four pruning invariants (§7)
enum class pruning_invariant {
   never_renumber_ids,          // 1: object IDs never renumbered
   never_null_history_pointers, // 2: most_recent_op/total_ops/removed_ops stay byte-identical
   never_prune_reachable,       // 3: never prune object reachable from retained object
   never_prune_below_unpinned   // 4: never prune below unpinned anchor
};

/// Reference closure: compute all objects reachable from roots
/// Used to assert invariant 3 before pruning
std::set<graphene::db::object_id_type> compute_reference_closure(
    const std::set<graphene::db::object_id_type>& roots );

/// Prune database operations (Phase 3, §7)
/// 
/// Prune block_log and undo entries strictly below the oldest trusted pin.
/// Returns the number of entries pruned.
/// Throws fc::exception if any invariant would be violated.
uint64_t prune_block_log_and_undo(uint32_t oldest_trusted_pin);

/// Prune history-only object types (1.11.x, 2.7.x, 2.9.x) below the
/// retention horizon. Returns the number of objects pruned.
uint64_t prune_history_objects(uint32_t retention_horizon);

/// Prune market and fill history below horizon
uint64_t prune_market_history(uint32_t retention_horizon);

/// Compute reference closure for pruning safety
/// Returns set of all object IDs reachable from roots
std::set<graphene::db::object_id_type> compute_pruning_reference_closure(
   const std::set<graphene::db::object_id_type>& roots );

/// Check if pruning would violate any invariant
/// Returns empty string if safe, error message if violated
std::string check_pruning_invariants(uint32_t oldest_trusted_pin);

/// Verify pruning didn't corrupt state
/// Returns true if state is consistent after pruning
bool verify_post_prune_integrity();

} } } // namespace graphene::chain::cse
