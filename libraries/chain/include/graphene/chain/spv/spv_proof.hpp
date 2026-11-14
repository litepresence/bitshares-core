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

#include <cstdint>
#include <vector>
#include <string>

#include <fc/crypto/sha256.hpp>
#include <fc/reflect/reflect.hpp>

namespace graphene { namespace chain { namespace spv {

/// A self-contained SPV proof that a foreign-chain transaction is buried
/// deep enough in a valid chain. Submitted by the seller with the BitShares
/// fulfillment transaction; verified in consensus by do_evaluate.
///
/// What this defends against: a fulfillment claiming a foreign-chain lock
/// that never happened. The proof must verify against the chain's headers,
/// merkle root, and proof-of-work without trusting any attestor.
/// Spec: docs/superpowers/specs/2026-11-13-bsip9-spv-accs.md §5
struct spv_proof
{
   /// The raw foreign-chain transaction bytes (the lock transaction).
   std::vector<uint8_t> raw_transaction;

   /// The block header of the block containing the transaction.
   std::vector<uint8_t> tx_block_header;

   /// Merkle path siblings from the transaction leaf up to the block's
   /// merkle root. Ordered from the leaf's sibling upward.
   std::vector<fc::sha256> merkle_path;

   /// Position bits: true if the current node is a left child at each level.
   /// Must be the same length as merkle_path.
   std::vector<bool> left_bits;

   /// Block headers from the tx block's parent up to (and including) the
   /// header whose parent is the checkpoint. Each header chains to the next.
   /// The final header's proof-of-work is verified against the chain's
   /// difficulty target.
   std::vector<std::vector<uint8_t>> header_chain;

   /// The chain identifier (foreign_chain_id value) for which this proof is
   /// valid. Determines which chain parameters apply.
   uint8_t chain_id = 0;

   spv_proof() = default;

   void validate() const;
};

bool operator==( const spv_proof& a, const spv_proof& b );
inline bool operator!=( const spv_proof& a, const spv_proof& b ) { return !( a == b ); }

} } } // graphene::chain::spv

FC_REFLECT( graphene::chain::spv::spv_proof,
            (raw_transaction)(tx_block_header)(merkle_path)(left_bits)
            (header_chain)(chain_id) )
