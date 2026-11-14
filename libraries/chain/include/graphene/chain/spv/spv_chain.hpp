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
#include <array>
#include <string>
#include <optional>

#include <fc/time.hpp>
#include <fc/crypto/sha256.hpp>

namespace graphene { namespace chain { namespace spv {

/// Proof-of-work algorithm identifiers. Appended enum, never inserted.
enum class pow_algorithm : uint8_t
{
   sha256d = 0,  ///< Bitcoin, Bitcoin Cash (double SHA-256)
   scrypt  = 1,  ///< Litecoin, Dogecoin
   x11     = 2,  ///< Dash
};

/// Chain-specific SPV parameters. All SPV verification logic is chain-
/// agnostic; only the parameters and byte layouts differ per chain.
struct chain_parameters
{
   pow_algorithm  algo;
   /// Magic bytes identifying the chain's network (mainnet/testnet/etc).
   uint32_t       network_magic;
   /// Target block time in seconds.
   uint32_t       target_block_time_sec;
   /// Minimum confirmations required for a transaction to be considered
   /// final for ACCS settlement purposes.
   uint32_t       confirmation_depth;
   /// Genesis/header checkpoint hash. All SPV proofs must chain back to this
   /// header; it is the weak-subjectivity anchor for the foreign chain.
   fc::sha256     checkpoint;
};

/// Result of verifying an SPV proof.
struct spv_verification_result
{
   bool                  valid;
   /// The block height of the block containing the transaction, relative to
   /// the checkpoint (0 = the checkpoint block itself).
   uint32_t              tx_block_height;
   /// Number of confirmations (blocks mined on top of the tx block).
   uint32_t              confirmation_count;
   /// Human-readable error message when valid is false.
   std::string           error;
};

/// Abstract SPV chain interface. Pure C++, no BitShares consensus
/// dependence. Chain-specific implementations provide the parameters and
/// byte-layout details; the verification logic is shared.
///
/// What this defends against: a foreign-chain transaction proof that does
/// not actually prove inclusion in a valid block on the claimed chain.
/// Spec: docs/superpowers/specs/2026-11-13-bsip9-spv-accs.md §1
class spv_chain
{
   public:
   virtual ~spv_chain() = default;

   /// Return the chain-specific parameters.
   virtual chain_parameters parameters() const = 0;

   /// Verify that a block header links correctly to its parent and satisfies
   /// the chain's proof-of-work difficulty target. Returns false if the
   /// header is orphaned, has invalid PoW, or does not chain to the given
   /// parent.
   virtual bool verify_header( const std::vector<uint8_t>& header,
                               const std::vector<uint8_t>& parent_header ) const = 0;

   /// Verify a merkle path proves that the given transaction hash is included
   /// in the given merkle root. left_bits are position bits (1 if current node
   /// is left child at that level). Returns false if the path does not
   /// authenticate.
   virtual bool verify_merkle_path( const fc::sha256& tx_hash,
                                    const std::vector<fc::sha256>& merkle_path,
                                    const std::vector<uint8_t>& left_bits,
                                    const fc::sha256& merkle_root ) const = 0;

   /// Verify a complete SPV proof: header chain from tx block to checkpoint,
   /// merkle inclusion, proof-of-work, and confirmation depth. Returns the
   /// verification result. left_bits are position bits for the merkle path
   /// (1 if current node is left child at that level).
   virtual spv_verification_result verify_proof( const std::vector<uint8_t>& raw_transaction,
                                                 const std::vector<uint8_t>& tx_block_header,
                                                 const std::vector<fc::sha256>& merkle_path,
                                                 const std::vector<uint8_t>& left_bits,
                                                 const std::vector<std::vector<uint8_t>>& header_chain,
                                                 const fc::sha256& checkpoint ) const = 0;

   /// Serialize a block header to its canonical byte form for this chain.
   virtual std::vector<uint8_t> serialize_header( uint32_t version,
                                                  const fc::sha256& prev_hash,
                                                  const fc::sha256& merkle_root,
                                                  uint32_t timestamp,
                                                  uint32_t bits,
                                                  uint32_t nonce ) const = 0;
};

} } } // graphene::chain::spv
