/*
 * Copyright (c) 2026 Prunable Witness Nodes project
 * MIT License
 *
 * Pruning policy for Prunable Witness Nodes (Phase 3, §7).
 *
 * Defines what may and may not be pruned, the four pruning invariants,
 * and the reference closure check. Pruning is opt-in per operator, forever.
 */

#pragma once

#include <cstdint>
#include <vector>
#include <set>

#include <graphene/protocol/object_id.hpp>

namespace graphene { namespace chain { namespace cse {

/// Pruning policy: which object types may and may not be pruned (§7).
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

    private:
        /// Never-prune set: CSE include-set types + block_summary + anchor chain.
        static bool is_never_prune_type(uint8_t space, uint8_t type);
};

/// The four pruning invariants (§7):
enum class pruning_invariant {
    never_renumber_ids,          // 1: object IDs never renumbered
    never_null_history_pointers, // 2: most_recent_op/total_ops/removed_ops stay byte-identical
    never_prune_reachable,       // 3: never prune object reachable from retained object
    never_prune_below_unpinned   // 4: never prune below unpinned anchor
};

/// Reference closure: compute the set of all objects reachable from a set
/// of root objects. Used to assert invariant 3 before pruning.
std::set<graphene::db::object_id_type> compute_reference_closure(
    const std::set<graphene::db::object_id_type>& roots );

}}} // namespace graphene::chain::cse
