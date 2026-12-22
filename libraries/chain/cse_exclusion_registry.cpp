/*
 * Copyright (c) 2026 Prunable Witness Nodes project
 * MIT License
 *
 * CSE-1 Exclusion Registry implementation (§2.3 rule 8).
 */

#include <graphene/chain/cse_exclusion_registry.hpp>

#include <algorithm>

namespace graphene { namespace chain { namespace cse {

namespace {

/// Pack space/type/instance into a u64 key. instance == 0 is the wildcard.
uint64_t pack_key(uint8_t space, uint8_t type, uint64_t instance) {
    return ((uint64_t)space << 56) | ((uint64_t)type << 48) | instance;
}

} // anonymous namespace

exclusion_registry::exclusion_registry() : _version(current_version) {

    // --- Whole-type exclusions (§2.1 "Excluded") ---
    // These types are not part of the CSE-1 include set at all. instance == 0
    // marks a wildcard over all instances; the field name is empty to signal
    // "exclude the entire type". Encoder must treat empty field as type-level
    // exclusion.

    // 1.0 null, 1.1 base, 1.9 custom, 1.11 operation_history (protocol space)
    _by_type[pack_key(1, 0, 0)].push_back("");      // null
    _by_type[pack_key(1, 1, 0)].push_back("");      // base
    _by_type[pack_key(1, 9, 0)].push_back("");      // custom (unused)
    _by_type[pack_key(1, 11, 0)].push_back("");     // operation_history

    // 2.2 reserved0, 2.7 transaction_history, 2.9 account_history (impl space)
    _by_type[pack_key(2, 2, 0)].push_back("");      // reserved0
    _by_type[pack_key(2, 7, 0)].push_back("");      // transaction_history
    _by_type[pack_key(2, 9, 0)].push_back("");      // account_history

    // --- Per-field exclusions for include-set types ---
    // Fields that are derivable, operator-local, or non-consensus. These must
    // be kept in sync with the C++ struct definitions and the BSIP spec.
    // Entries are added below as struct definitions are audited.

    // 1.15 balance: no non-consensus fields in base struct (all fields are
    // consensus state: owner, asset_type, balance).

    // 1.8 call_order: no non-consensus fields (collateral, debt, etc. are
    // consensus state).

    // NOTE: The full per-field list must be completed by auditing each
    // include-set object struct (see BSIP §2.1 include set). A field marked
    // here but not present in a struct is harmlessly ignored. A consensus
    // field accidentally omitted from this list IS included in the digest,
    // which is the safe direction (digest stays stable); a non-consensus
    // field NOT listed here WOULD be included and breaks cross-node agreement.
}

bool exclusion_registry::is_excluded(uint8_t space, uint8_t type,
                                     uint64_t instance,
                                     const std::string& field) const {
    // Type-level exclusion: empty field name means exclude the whole type.
    auto it = _by_type.find(pack_key(space, type, instance));
    if (it != _by_type.end()) {
        for (const auto& f : it->second) {
            if (f.empty()) return true;   // whole type excluded
            if (f == field) return true;  // specific field excluded
        }
    }
    // Wildcard over all instances of the type (instance == 0 key matches any
    // instance because we store instance==0 as the wildcard key).
    auto wit = _by_type.find(pack_key(space, type, 0));
    if (wit != _by_type.end() && instance != 0) {
        for (const auto& f : wit->second) {
            if (f.empty()) return true;
            if (f == field) return true;
        }
    }
    return false;
}

}}} // namespace graphene::chain::cse
