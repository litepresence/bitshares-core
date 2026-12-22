/*
 * Copyright (c) 2026 Prunable Witness Nodes project
 * MIT License
 *
 * Anchor evaluator implementations (§5 of BSIP).
 */

#include <graphene/chain/anchor_evaluator.hpp>
#include <graphene/chain/anchor_object.hpp>
#include <graphene/chain/database.hpp>
#include <graphene/chain/hardfork.hpp>
#include <graphene/chain/witness_object.hpp>
#include <graphene/chain/witness_schedule_object.hpp>

#include <fc/crypto/sha256.hpp>

namespace graphene { namespace chain {

void_result attest_anchor_evaluator::do_evaluate(
    const protocol::attest_anchor_operation& op )
{
   // Phase 1 hardfork gating
   FC_ASSERT( db().head_block_time() >= HARDFORK_ANCHOR_TIME,
              "Anchor attestations require the Phase 1 hardfork" );

   // The anchor must exist
   _anchor = &db().get< state_anchor_object >( op.anchor_id );
   FC_ASSERT( _anchor->id.space() == 2 && _anchor->id.type() == impl_anchor_object_type,
              "anchor_id must reference a state_anchor_object" );

   // The witness must exist
   const auto& witness_obj = db().get( op.witness );
   FC_ASSERT( witness_obj.id.space() == 1 && witness_obj.id.type() == witness_object_type,
              "witness must reference a witness_object" );

   // Get the active witness schedule at the anchor's height
   _schedule = &db().get_witness_schedule_object();

   // Witness must be in the active schedule
   bool found = false;
   for ( const auto& w : _schedule->current_shuffled_witnesses )
   {
      if ( w == witness_obj.id ) { found = true; break; }
   }
   FC_ASSERT( found, "Witness is not in the active schedule" );

   // Witness must not have already attested (compare by witness account id)
   FC_ASSERT( _anchor->attesting_witnesses.find( op.witness ) ==
                  _anchor->attesting_witnesses.end(),
              "Witness has already attested to this anchor" );

   return void_result{};
}

object_id_type attest_anchor_evaluator::do_apply(
    const protocol::attest_anchor_operation& op )
{
   // Add the witness to the attesting set
   db().modify( *_anchor, [&]( state_anchor_object& a ) {
      a.attesting_witnesses.insert( op.witness );
   });

   // Check if 2/3 of the active schedule has attested (§5.1)
   uint32_t total_witnesses = (uint32_t)_schedule->current_shuffled_witnesses.size();
   uint32_t attesting = (uint32_t)_anchor->attesting_witnesses.size();

   // 2/3 threshold: attesting * 3 >= total * 2
   if ( attesting * 3 >= total_witnesses * 2 && !_anchor->is_final )
   {
      db().modify( *_anchor, [&]( state_anchor_object& a ) {
         a.is_final = true;
         a.anchor_record.attestation_height = db().head_block_num();
      });
   }

   return op.anchor_id;
}

void_result dispute_anchor_evaluator::do_evaluate(
    const protocol::dispute_anchor_operation& op )
{
   // Phase 1 hardfork gating
   FC_ASSERT( db().head_block_time() >= HARDFORK_ANCHOR_TIME,
              "Anchor disputes require the Phase 1 hardfork" );

   // The anchor must exist
   _anchor = &db().get< state_anchor_object >( op.anchor_id );
   FC_ASSERT( _anchor->id.space() == 2 && _anchor->id.type() == impl_anchor_object_type,
              "anchor_id must reference a state_anchor_object" );

   // The disputed object must exist
   db().get_object( op.object_id );

   return void_result{};
}

object_id_type dispute_anchor_evaluator::do_apply(
    const protocol::dispute_anchor_operation& op )
{
   // Valid dispute before pinning voids the anchor; valid dispute after
   // pinning is a hard stop (§5.1).
   if ( _anchor->is_final )
   {
      // After pinning: valid dispute is a hard stop
      FC_ASSERT( false, "Valid dispute against a finalized anchor is a hard stop" );
   }

   // Before pinning: void the anchor by clearing attestations
   db().modify( *_anchor, [&]( state_anchor_object& a ) {
      a.attesting_witnesses.clear();
      a.is_final = false;
   });

   return op.anchor_id;
}

} } // graphene::chain

GRAPHENE_IMPLEMENT_EXTERNAL_SERIALIZATION( graphene::chain::state_anchor_object )
