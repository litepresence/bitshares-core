/*
 * Copyright (c) 2026 Prunable Witness Nodes project
 * MIT License
 *
 * MMR root computation and state anchor emission (Phase 1 & 4).
 */

#include <graphene/chain/database.hpp>
#include <graphene/chain/anchor_object.hpp>
#include <graphene/chain/cse_field_table.hpp>
#include <graphene/chain/hardfork.hpp>

namespace graphene { namespace chain {

// MMR root over canonical state at annual pins (§4.2).
// Builds MMR from CSE-1 state objects at annual pins.
// Returns zero hash if not at annual pin.
static fc::sha256 compute_state_mmr_root(database& db) {
   // Check if annual pin using head_block_time()
   const auto& dgpo = db.get_dynamic_global_properties();
   fc::time_point_sec next_maint = dgpo.next_maintenance_time;
   fc::time_point_sec head_time = db.head_block_time();

   // Annual pin: check if the maintenance boundary crosses a year boundary
   uint32_t head_year = head_time.sec_since_epoch() / (365 * 24 * 60 * 60);
   uint32_t maint_year = next_maint.sec_since_epoch() / (365 * 24 * 60 * 60);
   bool is_annual_pin = (maint_year > head_year);

   if (!is_annual_pin) {
      return fc::sha256();
   }

   // TODO: Implement full MMR construction by iterating over all object indexes
   // This requires database index access for each object type
   // For now, return zero until full object iteration is implemented
   return fc::sha256();
}

// Compute H(anchor_record_v1) for anchor chaining (§4.3, P1-8).
// Domain-separated hash of the serialized anchor record.
fc::sha256 anchor_record_hash(const protocol::anchor_record_v1& record) {
   fc::sha256::encoder enc;
   enc.write("BTS/ANCHOR/1", 12);
   enc.write((const char*)&record.cse_version, 1);
   enc.write((const char*)&record.anchor_version, 1);
   enc.write((const char*)&record.anchor_height, 4);
   enc.write((const char*)&record.anchor_block_id, sizeof(fc::ripemd160));
   enc.write(record.state_muhash.data(), record.state_muhash.data_size());
   enc.write(record.state_mmr_root.data(), record.state_mmr_root.data_size());
   enc.write((const char*)&record.object_count, 8);
   enc.write(record.prev_anchor_hash.data(), record.prev_anchor_hash.data_size());
   enc.write((const char*)&record.attestation_height, 4);
   return enc.result();
}

// Build a single authoritative anchor_record_v1 from chain state (§4.3).
// Used by both block production (db_block.cpp) and maintenance (emit_state_anchor).
protocol::anchor_record_v1 make_anchor_record(database& db) {
   protocol::anchor_record_v1 record;
   record.cse_version = 1;
   record.anchor_version = 1;
   record.anchor_height = db.head_block_num();
   record.anchor_block_id = fc::ripemd160( db.head_block_id() );
   record.state_muhash = fc::sha256(); // zero until CSE-1 object encoders produce a real digest
   record.state_mmr_root = compute_state_mmr_root(db);
   record.object_count = 0; // will be populated when object encoders are wired
   record.attestation_height = 0; // set when 2/3 attestations collected

   // Chain to the previous anchor (§4.3, P1-8).
   const auto& anchor_idx = db.get_index_type< anchor_index >();
   if ( !anchor_idx.indices().empty() ) {
      auto itr = anchor_idx.indices().rbegin();
      record.prev_anchor_hash = anchor_record_hash(itr->anchor_record);
   } else {
      record.prev_anchor_hash = fc::sha256();
   }

   return record;
}

void database::emit_state_anchor()
{
   // Only emit after Phase 1 hardfork
   FC_ASSERT( HARDFORK_ANCHOR_PASSED( head_block_time() ),
              "State anchor emission requires Phase 1 hardfork" );

   // Build the anchor record using the shared builder (§4.3, P1-7).
   // This ensures block production and maintenance produce identical records.
   protocol::anchor_record_v1 record = make_anchor_record(*this);

   // Snapshot the active witness schedule at anchor_height for the 2/3
   // attestation threshold check (§5.1, P1-6).
   const auto& wits = get_index_type< witness_index >().indices();
   flat_set<witness_id_type> active_witnesses;
   for ( const auto& w : wits )
      active_witnesses.insert( w.get_id() );

   // Challenge window: anchor is provisional for ANCHOR_CHALLENGE_WINDOW
   // blocks after creation (§5.2, P1-3).
   uint32_t challenge_end = head_block_num() + ANCHOR_CHALLENGE_WINDOW;

   // Create the anchor object (§4.3)
   create< state_anchor_object >( [&]( state_anchor_object& a ) {
      a.anchor_record = record;
      a.attesting_witnesses.clear();
      a.active_witnesses = active_witnesses;
      a.is_final = false;
      a.is_pinned = false;
      a.challenge_window_end = challenge_end;
      a.creation_height = head_block_num();
   });
}

void database::perform_chain_maintenance( const signed_block& next_block ) {
   // Placeholder - full implementation requires object encoders for all types
   // and full pruning logic
   (void)next_block;
}

}} // namespace graphene::chain