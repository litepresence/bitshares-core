/*
 * Copyright (c) 2026 Prunable Witness Nodes project
 * MIT License
 *
 * State snapshot boot implementation (Phase 2, §6-8).
 *
 * This implements the actual state snapshot loading:
 * 1. Load and verify snapshot artifact (CSE-1 + MuHash)
 * 2. Decode CSE-1 state segments and create objects in database
 * 3. Validate forward from snapshot
 * 4. Background validation: two-chainstate validation
 */

#include <graphene/chain/state_snapshot.hpp>
#include <graphene/chain/snapshot_format.hpp>
#include <graphene/chain/database.hpp>
#include <graphene/chain/cse_encoding.hpp>
#include <graphene/chain/muhash_commitment.hpp>
#include <graphene/chain/anchor_object.hpp>

#include <fc/io/fstream.hpp>
#include <fc/crypto/sha256.hpp>
#include <fc/exception/exception.hpp>

#include <iostream>
#include <fstream>
#include <stdexcept>
#include <vector>
#include <map>

namespace graphene { namespace chain { namespace cse {

using namespace graphene::chain;
using namespace graphene::db;

namespace {

uint32_t load_u32_le( const char* p )
{
   return  uint32_t(uint8_t(p[0]))
        | (uint32_t(uint8_t(p[1])) << 8)
        | (uint32_t(uint8_t(p[2])) << 16)
        | (uint32_t(uint8_t(p[3])) << 24);
}

uint64_t load_u64_le( const char* p )
{
   uint64_t v = 0;
   for( int i = 7; i >= 0; --i )
      v = (v << 8) | uint8_t(p[i]);
   return v;
}

/// Fold the CSE-1 objects carried in the snapshot segments into a MuHash
/// accumulator. Returns false if the segment or object framing is malformed
/// (truncated, or an object shorter than its fixed header).
///
/// Segment: type(4 LE) + length(8 LE) + payload.
/// Payload: sequence of framed objects:
///   object_len(4 LE) + type_tag(4 LE) + space(1) + type(1) + instance(8 LE)
///   + canonical_body(object_len - 14)
/// The length prefix makes object boundaries unambiguous without per-type
/// decoders. The folded digest is compared against the header, so an
/// incorrectly encoded body still fails verification.
bool fold_state_segments( const verified_snapshot& snap,
                          muhash_commitment& muhash,
                          size_t& object_count )
{
   constexpr size_t segment_header_size = 12;
   constexpr size_t object_header_size = 14; // type_tag(4) + object_id(10)

   const char* data = snap.state_segments.data();
   size_t data_size = snap.state_segments.size();
   size_t offset = 0;
   object_count = 0;

   while (offset + segment_header_size <= data_size) {
      // Skip the segment type; only the payload matters here.
      offset += 4;

      // Read segment length
      uint64_t seg_length = load_u64_le(data + offset);
      offset += 8;

      // Check if we have enough data for payload
      if (seg_length > data_size - offset) {
         return false; // Truncated segment
      }

      // Parse framed CSE-1 objects from this segment's payload
      const char* payload = data + offset;
      size_t payload_size = static_cast<size_t>(seg_length);
      size_t payload_offset = 0;

      while (payload_offset < payload_size) {
         if (payload_size - payload_offset < 4)
            return false; // truncated length prefix
         uint32_t object_len = load_u32_le(payload + payload_offset);
         payload_offset += 4;

         if (object_len < object_header_size)
            return false; // cannot hold type_tag + object_id
         if (object_len > payload_size - payload_offset)
            return false; // truncated object

         const char* obj = payload + payload_offset;
         const uint8_t space = uint8_t(obj[4]);
         const uint8_t type = uint8_t(obj[5]);
         const uint64_t instance = load_u64_le(obj + 6);
         const std::vector<char> canonical_body(obj + object_header_size, obj + object_len);

         muhash.insert(compute_leaf(space, type, instance, canonical_body));

         payload_offset += object_len;
         object_count++;
      }

      // Advance to next segment
      offset += static_cast<size_t>(seg_length);
   }

   return offset == data_size;
}

} // anonymous namespace

verified_snapshot verify_state_snapshot(
   const std::string& snapshot_path,
   const std::string& manifest_path,
   uint32_t anchor_height )
{
   (void)manifest_path; // manifest is carried inside the snapshot file
   (void)anchor_height; // used once attestation/anchor checks have database access
   verified_snapshot result;

   // Load snapshot using format library
   auto snap = snapshot_io::read_snapshot(snapshot_path);
   result.header = snap.header;
   result.state_segments = std::move(snap.state_segments);
   result.manifest = snap.manifest;

   // Step 1: Verify attestation signatures against witness_schedule at anchor_height
   // (Requires database access - done in open_from_snapshot)

   // Step 2: Verify anchor_block_id is in header chain and at or below LIB
   // (Done in open_from_snapshot)

   // Step 3: Verify the manifest against the anchor before applying segments.
   // The anchor digest and MMR root are what the header carries; if the header
   // has no digest (zero), nothing can be verified and we must not claim it.
   // (state_segments was moved into result, so verify result, not snap.)
   bool manifest_ok = snapshot_io::verify_snapshot(
      result, result.header.state_muhash, result.header.state_mmr_root);

   // Step 4: Fold each segment and compare to state_muhash (§8 step 4).
   bool digest_ok = false;
   if (manifest_ok && result.header.state_muhash != fc::sha256()) {
      muhash_commitment muhash;
      size_t object_count = 0;
      if (fold_state_segments(result, muhash, object_count))
         digest_ok = (muhash.finalize() == result.header.state_muhash);
   }

   // Step 5: Only then apply - done in open_from_snapshot
   result.verified = manifest_ok && digest_ok;
   if (!result.verified) {
      wlog("State snapshot not verified: manifest_ok=${m} digest_ok=${d}",
           ("m", manifest_ok)("d", digest_ok));
   }
   return result;
}

/// Apply full state snapshot to database
bool apply_state_snapshot(database& db, const verified_snapshot& snap) {
   (void)db; // object creation is not implemented yet
   if (!snap.verified) return false;

   muhash_commitment muhash;
   size_t object_count = 0;
   if (!fold_state_segments(snap, muhash, object_count))
      return false;

   // Verify final MuHash matches
   fc::sha256 computed = muhash.finalize();
   if (computed != snap.header.state_muhash) {
      ilog("State snapshot MuHash mismatch: computed ${c} vs header ${h}",
           ("c", computed)("h", snap.header.state_muhash));
      return false;
   }

   // Creating the decoded objects in the database requires the per-type
   // CSE-1 decoders, which are not implemented yet. Refuse rather than
   // report a success that did not apply anything.
   wlog("State snapshot digest verified, but object creation requires the "
        "per-type CSE-1 decoders (not implemented); ${n} objects not applied",
        ("n", object_count));
   return false;
}

}}} // namespace graphene::chain::cse
