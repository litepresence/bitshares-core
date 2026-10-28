#include <graphene/chain/oracle_substrate.hpp>
#include <graphene/chain/bond_object.hpp>
#include <graphene/chain/database.hpp>
#include <graphene/chain/vesting_balance_object.hpp>
#include <graphene/chain/asset_object.hpp>
#include <graphene/chain/reference_asset_object.hpp>
#include <graphene/chain/issuance_object.hpp>
#include <graphene/chain/vault_object.hpp>
#include <graphene/chain/seasoning_object.hpp>
#include <graphene/chain/types.hpp>
#include <graphene/protocol/h2_economics.hpp>

#include <boost/multiprecision/cpp_int.hpp>

using boost::multiprecision::uint256_t;

namespace graphene { namespace chain {

const guard_state_object* h2_find_guard( const database& d, oracle_id_type oid )
{
   const auto& idx = d.get_index_type<guard_state_index>().indices().get<by_guard_oracle>();
   const auto itr = idx.find( oid );
   return itr == idx.end() ? nullptr : &*itr;
}

bool h2_oracle_has_bonded_live_set( const database& d, const oracle_object& oracle,
                                    time_point_sec now )
{
   const auto& bond_idx = d.get_index_type<producer_bond_index>()
                             .indices().get<by_oracle_producer>();
   size_t scanned = 0;
   for( auto bitr = bond_idx.lower_bound( boost::make_tuple( oracle_id_type( oracle.id ) ) );
         bitr != bond_idx.end() && bitr->oracle == oracle.id; ++bitr )
   {
      if( ++scanned > GRAPHENE_ORACLE_MAX_PRODUCERS )
         break;
      if( bitr->slashed )
         continue;
      const auto pitr = oracle.options.producers.find( bitr->producer );
      if( pitr == oracle.options.producers.end() )
         continue;
      if( pitr->second.weight == 0 )
         continue;
      if( bitr->bond_amount <= share_type( 0 ) || now >= bitr->unlock_time )
         continue;
      const vesting_balance_object* vb = d.find( bitr->vesting_balance );
      if( vb == nullptr || vb->balance.asset_id != asset_id_type()
          || vb->balance.amount < bitr->bond_amount )
         continue;
      const auto sitr = oracle.submissions.find( bitr->producer );
      const auto fitr = oracle.foreign_submissions.find( bitr->producer );
      const bool price_live = ( sitr != oracle.submissions.end()
                                && oracle.is_submission_live( sitr->second.first, now ) );
      const bool foreign_live = ( fitr != oracle.foreign_submissions.end()
                                  && oracle.is_submission_live( fitr->second.first, now ) );
      if( !price_live && !foreign_live )
         continue;
      return true;
   }
   return false;
}

bool h2_oracle_has_any_bond( const database& d, const oracle_object& oracle )
{
   const auto& bond_idx = d.get_index_type<producer_bond_index>()
                            .indices().get<by_oracle_producer>();
   for( auto bitr = bond_idx.lower_bound( boost::make_tuple( oracle_id_type( oracle.id ) ) );
         bitr != bond_idx.end() && bitr->oracle == oracle.id; ++bitr )
   {
      if( bitr->slashed )
         continue;
      if( bitr->bond_amount <= share_type( 0 ) )
         continue;
      return true;
   }
   return false;
}

optional<reference_mapping> get_effective_reference_mapping( const database& d, asset_id_type asset )
{
   // The core asset's issuer is the null account, which cannot sign an update declaring a
   // mapping, so the protocol maps it 1:1 to the reference asset named "BTS" whenever that
   // reference exists. Before the committee creates it (or if it is ever removed, which
   // nothing in this stage permits while referenced), the core asset simply has no mapping
   // and consumers fail closed.
   if( asset == asset_id_type() )
   {
      const auto& idx = d.get_index_type<reference_asset_index>().indices().get<by_reference_symbol>();
      const auto itr = idx.find( GRAPHENE_REFERENCE_ASSET_BTS_SYMBOL );
      if( itr == idx.end() )
         return {};
      reference_mapping m;
      m.reference = itr->get_id();
      m.asset_amount = 1;
      m.reference_amount = 1;
      return m;
   }
   const asset_object* a = d.find( asset );
   if( nullptr == a )
      return {};
   if( a->is_market_issued() )
      return a->bitasset_data( d ).options.extensions.value.reference_asset_mapping;
   // The UIA mapping home (F4): a non-market-issued asset declares what it tracks in its
   // common options. This is what lets an MIA backed by a UIA, or a futures market
   // collateralized in one, bind an oracle. A market-issued asset must NOT set this (its
   // mapping lives in bitasset options); the asset evaluators refuse it there.
   return a->options.extensions.value.reference_asset_mapping;
}

bool is_price_oracle_binding_expired( const optional<price_oracle>& binding,
                                      uint32_t head_block_num )
{
   // Absent (legacy or unbound) means "no expiry", never expired: only an explicit
   // binding carries a height, and only the head block number moves past it. A zero
   // height (the struct default, refused at bind time) reads as expired -- fail closed,
   // never a silent live binding.
   return binding.valid() && head_block_num > binding->expiry_height;
}

bool is_smartcoin_binding_valid( const oracle_object& o, uint16_t series_idx,
                                 const reference_mapping& debt_mapping,
                                 const reference_mapping& backing_mapping )
{
   return series_idx < o.series.size()
          && o.base == debt_mapping.reference
          && o.quote == backing_mapping.reference;
}

bool is_futures_binding_valid( const oracle_object& o, uint16_t series_idx,
                               reference_asset_id_type underlying,
                               const reference_mapping& collateral_mapping )
{
   return series_idx < o.series.size()
          && o.base == underlying
          && o.quote == collateral_mapping.reference;
}

const seasoning_record_object* h2_find_seasoning( const database& d, asset_id_type pair )
{
   const auto& idx = d.get_index_type<seasoning_record_index>()
                         .indices().get<by_seasoning_pair>();
   const auto itr = idx.find( pair );
   return itr == idx.end() ? nullptr : &*itr;
}

bool h2_seasoning_complete( const database& d, asset_id_type pair )
{
   const seasoning_record_object* r = h2_find_seasoning( d, pair );
   if( r == nullptr )
      return false;
   // R11R2 fail-closed: an unbound pair names no bonded price series, so it
   // never reads complete no matter what the swept minimums say (pre-bind
   // sweeps are skipped outright, leaving the saturating genesis minimums in
   // place -- without this the skip would read open after 90 days).
   const auto& vault_idx = d.get_index_type<vault_index>().indices().get<by_vault_pair>();
   const auto vitr = vault_idx.find( pair );
   if( vitr == vault_idx.end() || !vitr->bound_oracle.valid() )
      return false;
   const auto now = d.head_block_time();
   return ( now >= r->window_start + GRAPHENE_H2_SEASONING_WINDOW_SEC )
       && r->min_vault_bps >= GRAPHENE_H2_SEASONING_VAULT_MIN_BPS
       && r->min_oracle_bps >= GRAPHENE_H2_SEASONING_ORACLE_MIN_BPS
       && r->verifier_set;
}

const reserve_object* h2_find_reserve( const database& d, asset_id_type pair )
{
   const auto& idx = d.get_index_type<reserve_index>().indices().get<by_reserve_pair>();
   const auto itr = idx.find( pair );
   return itr == idx.end() ? nullptr : &*itr;
}

/// Saturating share addition: pair-level totals can in principle exceed int64
/// while comparisons only need monotonicity. Checked share math (+=) still
/// throws on overflow at the object write; this helper is for read-side sums
/// only. External linkage: asset_evaluator.cpp projects pilot-cap restore face
/// through it.
share_type h2_issue_sat_add( share_type a, share_type b )
{
   if( a <= share_type( 0 ) )
      return b;
   if( b <= share_type( 0 ) )
      return a;
   const boost::multiprecision::uint256_t sum =
         boost::multiprecision::uint256_t( uint64_t( a.value ) )
       + boost::multiprecision::uint256_t( uint64_t( b.value ) );
   if( sum > boost::multiprecision::uint256_t( uint64_t( GRAPHENE_MAX_SHARE_SUPPLY ) ) )
      return share_type( GRAPHENE_MAX_SHARE_SUPPLY );
   return share_type( int64_t( uint64_t( sum ) ) );
}

share_type h2_issue_pilot_cap_face( uint8_t precision )
{
   uint256_t unit( 1 );
   for( uint8_t i = 0; i < precision; ++i )
      unit *= 10;
   const uint256_t cap =
         uint256_t( GRAPHENE_H2_ISSUE_PILOT_MAX_STABLE_FACE_USD ) * unit;
   if( cap > uint256_t( uint64_t( GRAPHENE_MAX_SHARE_SUPPLY ) ) )
      return share_type( GRAPHENE_MAX_SHARE_SUPPLY );
   return share_type( int64_t( uint64_t( cap ) ) );
}

share_type h2_issue_pending_restore_face( const database& d,
                                          const reserve_object& reserve,
                                          const time_point_sec& now )
{
   // PC-01 projection half. Same unvested predicate the revert loop applies,
   // evaluated at the SAME `now` a halt would read (head_block_time): an
   // entry that still stands here can only be closer to maturity by the time
   // a halt runs, so this sum can over-count what will actually be restored,
   // never under-count it. Bounded by GRAPHENE_H2_ISSUE_PENDING_VEST_CAP.
   share_type face( 0 );
   for( const h2_pending_vesting& p : reserve.pending_vestings )
   {
      const vesting_balance_object* vb = d.find( p.owner_vesting );
      if( vb == nullptr || !vb->policy.is_type<linear_vesting_policy>() )
         continue; // stood: matured/missing/non-linear, never rebooked
      const linear_vesting_policy& lin = vb->policy.get<linear_vesting_policy>();
      if( now < lin.begin_timestamp + lin.vesting_duration_seconds )
         face = h2_issue_sat_add( face, p.face_burned );
   }
   return face;
}

share_type h2_issue_queued_restore_face( const reserve_object& reserve )
{
   // PC-01 projection half for the terminal refund: every queue entry
   // refunds unconditionally on wind-down, so the whole queue is restore
   // face. Bounded by GRAPHENE_H2_ISSUE_EXIT_QUEUE_MAX_COUNT.
   share_type face( 0 );
   for( const h2_exit_request& q : reserve.exit_queue )
      face = h2_issue_sat_add( face, q.face );
   return face;
}

} } // graphene::chain
