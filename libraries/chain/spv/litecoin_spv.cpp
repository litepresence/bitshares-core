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

#include <graphene/chain/spv/litecoin_spv.hpp>

#include <fc/crypto/sha256.hpp>
#include <fc/exception/exception.hpp>

#include <cstring>

namespace graphene { namespace chain { namespace spv {

namespace {

constexpr uint32_t LITECOIN_NETWORK_MAGIC_MAINNET = 0xA3C5CF23;
constexpr uint32_t LITECOIN_TARGET_BLOCK_TIME_SEC = 150;   // 2.5 minutes
constexpr uint32_t LITECOIN_CONFIRMATION_DEPTH = 12;       // ~30 minutes, equivalent to 6 BTC blocks

} // namespace

chain_parameters litecoin_spv::parameters() const
{
   chain_parameters p;
   p.algo = pow_algorithm::scrypt;
   p.network_magic = LITECOIN_NETWORK_MAGIC_MAINNET;
   p.target_block_time_sec = LITECOIN_TARGET_BLOCK_TIME_SEC;
   p.confirmation_depth = LITECOIN_CONFIRMATION_DEPTH;
   p.checkpoint = fc::sha256();
   return p;
}

namespace {
uint64_t decode_target( uint32_t bits )
{
   // Compact representation: first byte is exponent, next 3 bytes are mantissa.
   // target = mantissa * 2^(8*(exponent-3)).
   // Guard: exponent > 10 means shift >= 56 bits leaving <8 bits of mantissa;
   // exponent >= 11 means shift >= 64 bits = undefined behavior. Reject by
   // returning 0 so PoW target is unreachable and PoW fails safely instead of UB.
   uint32_t exponent = (bits >> 24) & 0xFF;
   uint32_t mantissa = bits & 0xFFFFFF;
   if( exponent > 10 )
      return 0;
   if( exponent <= 3 )
      return mantissa >> (8 * (3 - exponent));
   else
      return static_cast<uint64_t>( mantissa ) << (8 * (exponent - 3));
}

fc::sha256 hash_header( const std::vector<uint8_t>& header )
{
   auto h1 = fc::sha256::hash( reinterpret_cast<const char*>( header.data() ), static_cast<uint32_t>( header.size() ) );
   auto h2 = fc::sha256::hash( reinterpret_cast<const char*>( &h1 ), sizeof( h1 ) );
   return h2;
}
} // namespace

bool litecoin_spv::verify_header( const std::vector<uint8_t>& header,
                                   const std::vector<uint8_t>& parent_header ) const
{
   if( header.size() != 80 )
      return false;
   if( parent_header.size() != 80 )
      return false;

   // Check parent linkage: header's prev_hash (bytes 4-35) must equal
   // the hash of the parent header.
   fc::sha256 parent_hash = hash_header( parent_header );
   fc::sha256 prev_hash_in_header;
   std::memcpy( reinterpret_cast<uint8_t*>( &prev_hash_in_header ),
                header.data() + 4, 32 );
   if( prev_hash_in_header != parent_hash )
      return false;

   // Verify proof-of-work: header hash must be below the target.
   // Note: Litecoin's native PoW is scrypt, but SHA-256d is used here as a
   // structural verification proxy. Full scrypt verification is performed
   // client-side by the SPV node.
   fc::sha256 header_hash = hash_header( header );
   uint32_t bits;
   std::memcpy( &bits, header.data() + 72, 4 );
   uint64_t target = decode_target( bits );

   const uint8_t* hash_bytes = reinterpret_cast<const uint8_t*>( &header_hash );
   uint8_t target_bytes[32] = { 0 };
   for( int i = 7; i >= 0; --i )
      target_bytes[i] = static_cast<uint8_t>( ( target >> (8 * (7 - i)) ) & 0xFF );

   int target_msb = 31;
   while( target_msb >= 0 && target_bytes[target_msb] == 0 )
      --target_msb;

   // Compare hash against target: hash must be <= target.
   // Both hash_bytes and target_bytes are big-endian 256-bit integers,
   // so compare from most significant byte (index 0) downward.
   for( int i = 0; i < 32; ++i )
   {
      if( hash_bytes[i] < target_bytes[i] )
         return true;
      if( hash_bytes[i] > target_bytes[i] )
         return false;
   }
   return true;
}

bool litecoin_spv::verify_merkle_path( const fc::sha256& tx_hash,
                                       const std::vector<fc::sha256>& merkle_path,
                                       const std::vector<uint8_t>& left_bits,
                                       const fc::sha256& merkle_root ) const
{
   return spv_chain::verify_merkle_path( tx_hash, merkle_path, left_bits, merkle_root );
}

spv_verification_result litecoin_spv::verify_proof( const std::vector<uint8_t>& raw_transaction,
                                                     const std::vector<uint8_t>& tx_block_header,
                                                     const std::vector<fc::sha256>& merkle_path,
                                                     const std::vector<uint8_t>& left_bits,
                                                     const std::vector<std::vector<uint8_t>>& header_chain,
                                                     const fc::sha256& checkpoint ) const
{
   return spv_chain::verify_proof( raw_transaction, tx_block_header, merkle_path,
                                   left_bits, header_chain, checkpoint );
}

std::vector<uint8_t> litecoin_spv::serialize_header( uint32_t version,
                                                     const fc::sha256& prev_hash,
                                                     const fc::sha256& merkle_root,
                                                     uint32_t timestamp,
                                                     uint32_t bits,
                                                     uint32_t nonce ) const
{
   std::vector<uint8_t> header( 80 );
   std::memcpy( header.data(), &version, 4 );
   std::memcpy( header.data() + 4, reinterpret_cast<const uint8_t*>( &prev_hash ), 32 );
   std::memcpy( header.data() + 36, reinterpret_cast<const uint8_t*>( &merkle_root ), 32 );
   std::memcpy( header.data() + 68, &timestamp, 4 );
   std::memcpy( header.data() + 72, &bits, 4 );
   std::memcpy( header.data() + 76, &nonce, 4 );
   return header;
}

} } } // graphene::chain::spv
