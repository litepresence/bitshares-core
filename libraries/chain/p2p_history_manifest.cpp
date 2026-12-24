#include <graphene/chain/p2p_history_manifest.hpp>
#include <fc/crypto/sha256.hpp>

namespace graphene { namespace chain {

chunk_manifest generate_manifest( const chunk_package& pkg,
                                  const fc::sha256& chain_id )
{
   chunk_manifest m;
   m.version = 1;
   m.chain_id = chain_id;
   m.chunk_index = pkg.chunk_index;
   m.start_height = pkg.start_height;
   m.end_height = pkg.end_height;
   m.start_block_id = pkg.start_block_id;
   m.end_block_id = pkg.end_block_id;
   m.block_count = pkg.block_count;
   m.chunk_hash = pkg.chunk_hash;
   m.segments = pkg.segments;
   return m;
}

bool verify_manifest( database& db, const chunk_manifest& manifest )
{
   if( manifest.segments.empty() )
      return false;

   fc::sha256::encoder chunk_enc;
   uint32_t expected_index = 0;
   uint32_t total_blocks = 0;

   for( const auto& seg : manifest.segments )
   {
      // segment indices must be contiguous starting at 0
      if( seg.segment_index != expected_index )
         return false;
      ++expected_index;

      auto bytes = segment_bytes( db, seg );
      if( !bytes )
         return false; // segment unavailable or gap in block log

      // per-segment integrity
      {
         fc::sha256::encoder seg_enc;
         seg_enc.write( bytes->data(), bytes->size() );
         if( seg_enc.result() != seg.segment_hash )
            return false;
      }

      chunk_enc.write( bytes->data(), bytes->size() );
      total_blocks += seg.block_count;
   }

   if( chunk_enc.result() != manifest.chunk_hash )
      return false;

   if( total_blocks != manifest.block_count )
      return false;

   return true;
}

} }
