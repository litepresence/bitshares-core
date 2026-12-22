/*
 * Copyright (c) 2026 Prunable Witness Nodes project
 * MIT License
 *
 * Interval validity proof implementation (Phase 5, §10).
 * 
 * Uses STARK backend for proving/verification when available.
 * Falls back to stub if STARK backend not registered.
 */

#include <graphene/chain/interval_proof.hpp>
#include <graphene/chain/stark_backend.hpp>

#include <fc/exception/exception.hpp>

namespace graphene { namespace chain { namespace cse {

interval_proof_verification_result verify_interval_proof(
   const interval_validity_proof& proof )
{
   // Use STARK backend for verification if available
   auto result = verify_interval_proof_stark(proof);
   
   // If STARK backend not available, return stub result
   if (!result.valid && result.error_message.find("STARK") != std::string::npos) {
      interval_proof_verification_result result;
      result.valid = false;
      result.anchors_match = false;
      result.error_message =
          "STARK interval validity proofs not yet integrated (Phase 5 future work)";
      return result;
   }
   
   return result;
}

}}} // namespace graphene::chain::cse
