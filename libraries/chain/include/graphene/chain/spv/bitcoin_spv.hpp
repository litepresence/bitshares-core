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

#pragma once

#include <graphene/chain/spv/spv_chain.hpp>

namespace graphene { namespace chain { namespace spv {

/// Bitcoin SPV implementation: SHA-256d proof-of-work, ~10-minute blocks,
/// 6 confirmation depth for settlement finality.
///
/// What this defends against: a Bitcoin SPV proof that does not satisfy
/// Bitcoin's proof-of-work difficulty or header chain rules.
/// Spec: docs/superpowers/specs/2026-11-13-bsip9-spv-accs.md §2
class bitcoin_spv : public spv_chain
{
   public:
   chain_parameters parameters() const override;

   bool verify_header( const std::vector<uint8_t>& header,
                       const std::vector<uint8_t>& parent_header ) const override;

   bool verify_merkle_path( const fc::sha256& tx_hash,
                            const std::vector<fc::sha256>& merkle_path,
                            const std::vector<uint8_t>& left_bits,
                            const fc::sha256& merkle_root ) const override;

   spv_verification_result verify_proof( const std::vector<uint8_t>& raw_transaction,
                                         const std::vector<uint8_t>& tx_block_header,
                                         const std::vector<fc::sha256>& merkle_path,
                                         const std::vector<uint8_t>& left_bits,
                                         const std::vector<std::vector<uint8_t>>& header_chain,
                                         const fc::sha256& checkpoint ) const override;

   std::vector<uint8_t> serialize_header( uint32_t version,
                                          const fc::sha256& prev_hash,
                                          const fc::sha256& merkle_root,
                                          uint32_t timestamp,
                                          uint32_t bits,
                                          uint32_t nonce ) const override;

   private:
   /// Decode the compact difficulty target from the bits field.
   static uint64_t decode_target( uint32_t bits );

   /// Compute the double-SHA-256 hash of a Bitcoin block header.
   static fc::sha256 hash_header( const std::vector<uint8_t>& header );
};

} } } // graphene::chain::spv
