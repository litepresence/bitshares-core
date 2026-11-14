/*
 * Copyright (c) 2026 BitS hares contributors.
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

#include <graphene/chain/spv/bitcoin_spv.hpp>

#include <fc/crypto/sha256.hpp>
#include <fc/exception/exception.hpp>

#include <cstring>

namespace graphene { namespace chain { namespace spv {

namespace {

constexpr uint32_t BITCOIN_NETWORK_MAGIC_MAINNET = 0xD9B4BEF9;
constexpr uint32_t BITCOIN_NETWORK_MAGIC_TESTNET = 0xDAB5BFFA;
constexpr uint32_t BITCOIN_TARGET_BLOCK_TIME_SEC = 600;   // 10 minutes
constexpr uint32_t BITCOIN_CONFIRMATION_DEPTH = 6;

// Bitcoin genesis block hash (block 0) as the default checkpoint.
// In production, this should be a more recent checkpoint set by the committee.
constexpr uint32_t BITCOIN_GENESIS_HASH_DATA[8] = {
   0x00000000, 0x00000000, 0x00000000, 0x00000000,
   0x00000000, 0x00000000, 0x00000000, 0x00000000,
};

} // namespace

chain_parameters bitcoin_spv::parameters() const
{
   chain_parameters p;
   p.algo = pow_algorithm::sha256d;
   p.network_magic = BITCOIN_NETWORK_MAGIC_MAINNET;
   p.target_block_time_sec = BITCOIN_TARGET_BLOCK_TIME_SEC;
   p.confirmation_depth = BITCOIN_CONFIRMATION_DEPTH;
   // Checkpoint: committee sets this at gateway declaration. Default is
   // all zeros (unset); a gateway declaration must set a real checkpoint.
   p.checkpoint = fc::sha256();
   return p;
}

uint64_t bitcoin_spv::decode_target( uint32_t bits )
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

fc::sha256 bitcoin_spv::hash_header( const std::vector<uint8_t>& header )
{
   // Bitcoin block hash is double SHA-256 of the 80-byte header.
   auto h1 = fc::sha256::hash( reinterpret_cast<const char*>( header.data() ),
                               static_cast<uint32_t>( header.size() ) );
   auto h2 = fc::sha256::hash( reinterpret_cast<const char*>( &h1 ), sizeof( h1 ) );
   return h2;
}

bool bitcoin_spv::verify_header( const std::vector<uint8_t>& header,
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
   fc::sha256 header_hash = hash_header( header );
   uint32_t bits;
   std::memcpy( &bits, header.data() + 72, 4 );
   uint64_t target = decode_target( bits );

   // Compare header_hash (as 256-bit integer) against target.
   // header_hash is stored as fc::sha256 which is big-endian by convention.
   // We compare byte-by-byte from most significant.
   const uint8_t* hash_bytes = reinterpret_cast<const uint8_t*>( &header_hash );
   // Target as 32-byte big-endian.
   uint8_t target_bytes[32] = { 0 };
   for( int i = 7; i >= 0; --i )
   {
      target_bytes[i] = static_cast<uint8_t>( ( target >> (8 * (7 - i)) ) & 0xFF );
   }
   // Find most significant non-zero byte of target.
   int target_msb = 31;
   while( target_msb >= 0 && target_bytes[target_msb] == 0 )
      --target_msb;

   // Compare hash against target: hash must be <= target.
   // Both hash_bytes and target_bytes are big-endian 256-bit integers,
   // so compare from most significant byte (index 0) downward.
   for( int i = 0; i < 32; ++i )
   {
      if( hash_bytes[i] < target_bytes[i] )
         return true;   // hash is below target: valid PoW
      if( hash_bytes[i] > target_bytes[i] )
         return false;  // hash is above target: invalid PoW
   }
   return true;  // hash equals target: valid (boundary case)
}

bool bitcoin_spv::verify_merkle_path( const fc::sha256& tx_hash,
                                      const std::vector<fc::sha256>& merkle_path,
                                      const std::vector<uint8_t>& left_bits,
                                      const fc::sha256& merkle_root ) const
{
   return spv_chain::verify_merkle_path( tx_hash, merkle_path, left_bits, merkle_root );
}

spv_verification_result bitcoin_spv::verify_proof( const std::vector<uint8_t>& raw_transaction,
                                                   const std::vector<uint8_t>& tx_block_header,
                                                   const std::vector<fc::sha256>& merkle_path,
                                                   const std::vector<uint8_t>& left_bits,
                                                   const std::vector<std::vector<uint8_t>>& header_chain,
                                                   const fc::sha256& checkpoint ) const
{
   // Delegate to the shared implementation, then add Bitcoin-specific checks.
   auto result = spv_chain::verify_proof( raw_transaction, tx_block_header, merkle_path,
                                          left_bits, header_chain, checkpoint );
   if( result.valid )
   {
      // Additional Bitcoin-specific validation could go here (e.g.,
      // checking transaction version, locktime, etc.)
   }
   return result;
}

std::vector<uint8_t> bitcoin_spv::serialize_header( uint32_t version,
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
