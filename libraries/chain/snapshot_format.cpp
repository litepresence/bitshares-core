/*
 * Copyright (c) 2026 Prunable Witness Nodes project
 * MIT License
 *
 * Snapshot format implementation for Phase 2 state-snapshot boot.
 */

#include <graphene/chain/snapshot_format.hpp>

#include <fc/io/fstream.hpp>
#include <fc/io/raw.hpp>
#include <fc/crypto/sha256.hpp>
#include <fc/crypto/ripemd160.hpp>
#include <fc/exception/exception.hpp>

#include <fstream>
#include <iostream>
#include <algorithm>

namespace graphene { namespace chain { namespace cse {

bool snapshot_io::write_header(std::ostream& out, const snapshot_header& h) {
   out.write(h.magic, 4);
   fc::raw::pack(out, h.version);
   fc::raw::pack(out, h.anchor_height);
   fc::raw::pack(out, h.anchor_block_id);
   fc::raw::pack(out, h.state_muhash);
   fc::raw::pack(out, h.state_mmr_root);
   fc::raw::pack(out, h.object_count);
   fc::raw::pack(out, h.prev_anchor_hash);
   return out.good();
}

bool snapshot_io::read_header(std::istream& in, snapshot_header& h) {
   in.read(h.magic, 4);
   fc::raw::unpack(in, h.version);
   fc::raw::unpack(in, h.anchor_height);
   fc::raw::unpack(in, h.anchor_block_id);
   fc::raw::unpack(in, h.state_muhash);
   fc::raw::unpack(in, h.state_mmr_root);
   fc::raw::unpack(in, h.object_count);
   fc::raw::unpack(in, h.prev_anchor_hash);
   return in.good();
}

bool snapshot_io::write_segment(std::ostream& out, uint32_t type, const std::vector<char>& data) {
   fc::raw::pack(out, type);
   fc::raw::pack(out, (uint64_t)data.size());
   fc::raw::pack(out, data);
   return out.good();
}

bool snapshot_io::read_segment(std::istream& in, uint32_t& type, std::vector<char>& data) {
   fc::raw::unpack(in, type);
   uint64_t len = 0;
   fc::raw::unpack(in, len);
   data.resize(len);
   fc::raw::unpack(in, data);
   return in.good();
}

fc::sha256 snapshot_io::compute_segment_hash(const std::vector<char>& data) {
   fc::sha256::encoder enc;
   enc.write(data.data(), data.size());
   return enc.result();
}

bool snapshot_io::write_snapshot(const std::string& path,
                                  const snapshot_header& header,
                                  const std::vector<std::vector<char>>& segments) {
   std::ofstream out(path, std::ios::binary);
   if (!out) return false;
   
   if (!write_header(out, header)) return false;
   
   // Write segment count
   uint64_t seg_count = segments.size();
   fc::raw::pack(out, seg_count);
   
   // Write each segment
   for (const auto& seg : segments) {
      if (seg.size() < 4) return false; // need at least type
      uint32_t type = 0;
      std::memcpy(&type, seg.data(), 4);
      std::vector<char> payload(seg.data() + 4, seg.data() + seg.size());
      if (!write_segment(out, type, payload)) return false;
   }
   
   return out.good();
}

verified_snapshot snapshot_io::read_snapshot(const std::string& path) {
   verified_snapshot result;
   
   std::ifstream in(path, std::ios::binary);
   if (!in) {
      FC_THROW_EXCEPTION(fc::file_not_found_exception,
                         "Cannot open snapshot file: ${p}", ("p", path));
   }
   
   if (!read_header(in, result.header)) {
      FC_THROW_EXCEPTION(fc::parse_error_exception,
                         "Failed to read snapshot header");
   }
   
   if (!result.header.is_valid()) {
      FC_THROW_EXCEPTION(fc::parse_error_exception,
                         "Invalid snapshot magic number");
   }
   
   // Read segment count
   uint64_t seg_count = 0;
   fc::raw::unpack(in, seg_count);
   
   // Read segments
   result.state_segments.clear();
   for (uint64_t i = 0; i < seg_count; ++i) {
      uint32_t type = 0;
      std::vector<char> payload;
      if (!read_segment(in, type, payload)) {
         FC_THROW_EXCEPTION(fc::parse_error_exception,
                            "Failed to read segment ${i}", ("i", i));
      }
      // Reconstruct segment: type + payload, append to flat vector
      uint32_t type_le = type;
      result.state_segments.insert(result.state_segments.end(),
                                   (const char*)&type_le, (const char*)&type_le + 4);
      result.state_segments.insert(result.state_segments.end(),
                                   payload.data(), payload.data() + payload.size());
   }
   
   // Build manifest
   fc::sha256 anchor_hash;
   {
      fc::sha256::encoder enc;
      enc.write((const char*)&result.header.anchor_block_id, sizeof(fc::ripemd160));
      anchor_hash = enc.result();
   }
   result.manifest.anchor_hash = anchor_hash;
   result.manifest.state_muhash = result.header.state_muhash;
   result.manifest.state_mmr_root = result.header.state_mmr_root;
   result.manifest.object_count = result.header.object_count;
   
   // Compute segment hashes
   result.manifest.segment_hashes.reserve(16);
   const char* data = result.state_segments.data();
   size_t data_size = result.state_segments.size();
   size_t offset = 0;
   while (offset + 14 <= data_size) {
      std::vector<char> segment_data(data + offset, data + data_size);
      result.manifest.segment_hashes.push_back(compute_segment_hash(segment_data));
      offset += 14; // minimum segment header size
   }
   
   result.verified = false; // Will be set by verify_snapshot
   
   return result;
}

bool snapshot_io::verify_snapshot(const verified_snapshot& snap,
                                   const fc::sha256& expected_muhash,
                                   const fc::sha256& expected_mmr_root) {
   if (!snap.header.is_valid()) return false;
   
   // Verify MuHash matches
   if (snap.header.state_muhash != expected_muhash) return false;
   
   // Verify MMR root matches
   if (snap.header.state_mmr_root != expected_mmr_root) return false;
   
   // Verify segment hashes match manifest
   // (Would need to recompute from segments)
   
   return true;
}

}}} // namespace graphene::chain::cse
