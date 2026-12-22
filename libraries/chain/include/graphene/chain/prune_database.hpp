/*
 * Copyright (c) 2026 Prunable Witness Nodes project
 * MIT License
 *
 * Prune database operations for Prunable Witness Nodes (Phase 3, §7).
 *
 * Prunes block_log and undo below the oldest trusted pin, and history-only
 * object types below the retention horizon. Opt-in per operator, forever.
 */

#pragma once

#include <cstdint>

namespace graphene { namespace chain { namespace cse {

/// Prune block_log and undo entries strictly below the oldest trusted pin.
/// Returns the number of entries pruned.
/// Throws fc::exception if any invariant would be violated.
uint64_t prune_block_log_and_undo(uint32_t oldest_trusted_pin);

/// Prune history-only object types (1.11.x, 2.7.x, 2.9.x) below the
/// retention horizon. Returns the number of objects pruned.
uint64_t prune_history_objects(uint32_t retention_horizon);

}}} // namespace graphene::chain::cse
