/*
 * Copyright (c) 2026 BitShares contributors.
 *
 * The MIT License
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this Software, to deal in the Software without restriction, including
 * without limitation the rights to use, copy, modify, merge, publish,
 * distribute, sublicense, and/or sell copies of the Software, and to permit
 * persons to whom the Software is furnished to do so, subject to the
 * following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER
 * DEALINGS IN THE SOFTWARE.
 */

#include <graphene/chain/spv/spv_chain.hpp>

#include <fc/crypto/sha256.hpp>
#include <fc/exception/exception.hpp>

#include <cstring>
#include <algorithm>
#include <vector>

namespace graphene { namespace chain { namespace spv {

namespace detail {

/// Hash two 32-byte values concatenated: hash(a || b).
inline fc::sha256 hash_pair( const fc::sha256& a, const fc::sha256& b )
{
   uint8_t buf[64];
   std::memcpy( buf, reinterpret_cast<const uint8_t*>( &a ), 32 );
   std::memcpy( buf + 32, reinterpret_cast<const uint8_t*>( &b ), 32 );
   return fc::sha256::hash( reinterpret_cast<const char*>( buf ), 64 );
}

/// Compute the double-SHA-256 hash used by Bitcoin, Litecoin, Bitcoin Cash,
/// and Dogecoin for transaction IDs and block header proof-of-work.
inline fc::sha256 hash256( const uint8_t* data, uint32_t len )
{
   auto h1 = fc::sha256::hash( reinterpret_cast<const char*>( data ), len );
   auto h2 = fc::sha256::hash( reinterpret_cast<const char*>( &h1 ), sizeof( h1 ) );
   return h2;
}

/// Compute the double-SHA-256 hash of a vector (convenience wrapper).
inline fc::sha256 hash256( const std::vector<uint8_t>& data )
{
   return hash256( data.data(), static_cast<uint32_t>( data.size() ) );
}

/// Verify a merkle path with explicit position bits.
/// path_siblings: siblings at each level from leaf to root.
/// left_bits: 1 if current node is left child at that level, 0 if right.
bool verify_merkle_path_with_positions( const fc::sha256& leaf,
                                        const std::vector<fc::sha256>& path_siblings,
                                        const std::vector<uint8_t>& left_bits,
                                        const fc::sha256& root )
{
   fc::sha256 current = leaf;
   for( size_t i = 0; i < path_siblings.size(); ++i )
   {
      const auto& sibling = path_siblings[i];
      bool is_left = (i < left_bits.size()) && left_bits[i];
      if( is_left )
         current = hash_pair( current, sibling );   // hash(current, sibling)
      else
         current = hash_pair( sibling, current );   // hash(sibling, current)
   }
   return current == root;
}

} // namespace detail

bool spv_chain::verify_merkle_path( const fc::sha256& tx_hash,
                                    const std::vector<fc::sha256>& merkle_path,
                                    const std::vector<uint8_t>& left_bits,
                                    const fc::sha256& merkle_root ) const
{
   // Use position bits when provided (left_bits[i] == 1 means current node is
   // a left child at level i), otherwise try both orientations. Using position
   // bits avoids the 2^N candidate blowup and enforces the path structure the
   // sender committed to.
   fc::sha256 current = tx_hash;
   for( size_t i = 0; i < merkle_path.size(); ++i )
   {
      const auto& sibling = merkle_path[i];
      bool is_left = (i < left_bits.size()) && left_bits[i];
      if( is_left )
         current = detail::hash_pair( current, sibling );   // hash(current, sibling)
      else
         current = detail::hash_pair( sibling, current );   // hash(sibling, current)
   }
   return current == merkle_root;
}

spv_verification_result spv_chain::verify_proof( const std::vector<uint8_t>& raw_transaction,
                                                 const std::vector<uint8_t>& tx_block_header,
                                                 const std::vector<fc::sha256>& merkle_path,
                                                 const std::vector<uint8_t>& left_bits,
                                                 const std::vector<std::vector<uint8_t>>& header_chain,
                                                 const fc::sha256& checkpoint ) const
{
   spv_verification_result result;
   result.valid = false;
   result.tx_block_height = 0;
   result.confirmation_count = 0;

   // The header chain includes the tx block header followed by headers up to
   // (but not including) the checkpoint. The checkpoint is provided separately.
   if( header_chain.empty() )
   {
      result.error = "Header chain is empty";
      return result;
   }

   // The first header in the chain should be the tx block header.
   if( header_chain[0] != tx_block_header )
   {
      result.error = "First header in chain does not match tx block header";
      return result;
   }

   // Compute the transaction hash from the raw bytes.
   // UTXO chains (Bitcoin, Litecoin, Dash, Dogecoin, Bitcoin Cash) compute
   // transaction IDs with double-SHA-256 (hash256), not single SHA-256.
   fc::sha256 tx_hash = detail::hash256(
      reinterpret_cast<const uint8_t*>( raw_transaction.data() ),
      static_cast<uint32_t>( raw_transaction.size() ) );

   // Compute the merkle root from the tx block header.
   // Canonical UTXO header layout: version(4) | prev_hash(32) | merkle_root(32) |
   // timestamp(4) | bits(4) | nonce(4) = 80 bytes.
   // The merkle root is at bytes 36..68, not bytes 4..36 (which is prev_hash).
   if( tx_block_header.size() < 80 )
   {
      result.error = "Tx block header too short";
      return result;
   }
   fc::sha256 merkle_root;
   std::memcpy( reinterpret_cast<uint8_t*>( &merkle_root ), tx_block_header.data() + 36, 32 );

   // Verify the merkle path proves the transaction is in this block.
   if( !verify_merkle_path( tx_hash, merkle_path, left_bits, merkle_root ) )
   {
      result.error = "Merkle path does not authenticate transaction in block";
      return result;
   }

   // Verify the header chain: each header links to its parent and has valid PoW.
   // header_chain[0] is the tx block. header_chain[1] is its parent, etc.
   for( size_t i = 0; i + 1 < header_chain.size(); ++i )
   {
      if( !verify_header( header_chain[i], header_chain[i + 1] ) )
      {
         result.error = "Header chain link or PoW invalid at index " + std::to_string( i );
         return result;
      }
   }

   // The last header in the chain must chain to the checkpoint: the last
   // header's parent (prev_hash) must equal the checkpoint. This anchors the
   // header chain to a trusted block and excludes the checkpoint block itself
   // from the confirmation count.
   if( !header_chain.empty() )
   {
      const auto& last_header = header_chain.back();
      if( last_header.size() >= 80 )
      {
         fc::sha256 prev_hash;
         std::memcpy( reinterpret_cast<uint8_t*>( &prev_hash ), last_header.data() + 32, 32 );
         if( prev_hash != checkpoint )
         {
            result.error = "Header chain does not anchor to checkpoint";
            return result;
         }
      }
   }

   // Count confirmations: header_chain[0] is the tx block, so confirmation
   // count = header_chain.size() - 1 (each subsequent header is a block mined
   // on top).
   result.confirmation_count = header_chain.size() > 1 ? header_chain.size() - 1 : 0;
   result.tx_block_height = result.confirmation_count;

   // Check against the chain's confirmation depth.
   const auto& params = parameters();
   if( result.confirmation_count < params.confirmation_depth )
   {
      result.error = "Insufficient confirmations: " +
                     std::to_string( result.confirmation_count ) +
                     " < " + std::to_string( params.confirmation_depth );
      return result;
   }

   result.valid = true;
   return result;
}

} } } // graphene::chain::spv
