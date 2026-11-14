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

#include <graphene/chain/spv/spv_proof.hpp>

#include <fc/exception/exception.hpp>

namespace graphene { namespace chain { namespace spv {

void spv_proof::validate() const
{
   FC_ASSERT( !raw_transaction.empty(), "SPV proof has no raw transaction" );
   FC_ASSERT( !tx_block_header.empty(), "SPV proof has no tx block header" );
   FC_ASSERT( tx_block_header.size() >= 80, "Tx block header must be at least 80 bytes" );
   FC_ASSERT( !header_chain.empty(), "SPV proof has no header chain" );
   FC_ASSERT( header_chain[0] == tx_block_header,
              "First header in chain must be the tx block header" );
   FC_ASSERT( merkle_path.size() == left_bits.size(),
              "Merkle path and left_bits must have equal length" );
   FC_ASSERT( chain_id <= 6, "SPV proof chain id out of range" );
}

bool operator==( const spv_proof& a, const spv_proof& b )
{
   return a.raw_transaction == b.raw_transaction &&
          a.tx_block_header == b.tx_block_header &&
          a.merkle_path == b.merkle_path &&
          a.left_bits == b.left_bits &&
          a.header_chain == b.header_chain &&
          a.chain_id == b.chain_id;
}

} } } // graphene::chain::spv
