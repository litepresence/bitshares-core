/*
 * Copyright (c) 2026 Prunable Witness Nodes project
 * MIT License
 *
 * Pruning policy implementation (Phase 3, §7).
 */

#include <graphene/chain/pruning_policy.hpp>

#include <set>

namespace graphene { namespace chain { namespace cse {

bool pruning_policy::is_never_prune_type(uint8_t space, uint8_t type) {
    // CSE include-set types (§2.1) must never be pruned:
    // Protocol space (1.x.x): account, asset, force_settlement, committee_member,
    // witness, limit_order, call_order, proposal, withdraw_permission, vesting_balance,
    // worker, balance, htlc, custom_authority, ticket, liquidity_pool, samet_fund,
    // credit_offer, credit_deal
    if (space == 1) {
        switch (type) {
            case 2:  // account
            case 3:  // asset
            case 4:  // force_settlement
            case 5:  // committee_member
            case 6:  // witness
            case 7:  // limit_order
            case 8:  // call_order
            case 10: // proposal
            case 12: // withdraw_permission
            case 13: // vesting_balance
            case 14: // worker
            case 15: // balance
            case 16: // htlc
            case 17: // custom_authority
            case 18: // ticket
            case 19: // liquidity_pool
            case 20: // samet_fund
            case 21: // credit_offer
            case 22: // credit_deal
                return true;
            default:
                break;
        }
    }
    // Implementation space (2.x.x):
    // 2.0 global_property, 2.1 dynamic_global_property, 2.3 asset_dynamic_data,
    // 2.4 asset_bitasset_data, 2.5 account_balance, 2.6 account_statistics,
    // 2.8 block_summary, 2.10 blinded_balance, 2.11 chain_property,
    // 2.12 witness_schedule, 2.13 budget_record, 2.14 special_authority,
    // 2.15 buyback, 2.16 fba_accumulator, 2.17 collateral_bid, 2.18 credit_deal_summary,
    // 2.19 anchor
    if (space == 2) {
        switch (type) {
            case 0:  // global_property
            case 1:  // dynamic_global_property
            case 3:  // asset_dynamic_data
            case 4:  // asset_bitasset_data
            case 5:  // account_balance
            case 6:  // account_statistics
            case 8:  // block_summary (never prune inside TaPoS window)
            case 10: // blinded_balance
            case 11: // chain_property
            case 12: // witness_schedule
            case 13: // budget_record
            case 14: // special_authority
            case 15: // buyback
            case 16: // fba_accumulator
            case 17: // collateral_bid
            case 18: // credit_deal_summary
            case 19: // anchor (never prune anchor chain)
                return true;
            default:
                break;
        }
    }
    return false;
}

bool pruning_policy::never_prune(uint8_t space, uint8_t type) {
    return is_never_prune_type(space, type);
}

bool pruning_policy::may_prune(uint8_t space, uint8_t type) {
    // May prune (§7):
    //   block_log and undo strictly below the oldest trusted pin
    //   1.11.x (operation_history), 2.9.x (account_history), 2.7.x (transaction_history)
    //   below the retention horizon
    //   market and fill history below horizon
    if (space == 1 && type == 11) return true;  // operation_history
    if (space == 2 && type == 7) return true;   // transaction_history
    if (space == 2 && type == 9) return true;   // account_history
    return false;
}

bool pruning_policy::can_prune_below(uint32_t anchor_height, bool anchor_is_pinned) {
    // Invariant 4: never prune below an unpinned anchor
    if (!anchor_is_pinned) return false;
    return true;
}

std::set<graphene::db::object_id_type> compute_reference_closure(
    const std::set<graphene::db::object_id_type>& roots )
{
    // Compute the transitive closure of all objects reachable from roots.
    // This is used to assert invariant 3: never prune an object reachable
    // from a retained object.
    //
    // For Phase 3, this is a stub. Full implementation requires traversing
    // object references (e.g., account->statistics, asset->dynamic_data, etc.)
    // and asserting that no object in the closure is pruned.
    return roots;
}

}}} // namespace graphene::chain::cse
