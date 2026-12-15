/* SPDX-License-Identifier: MIT */
#include "firmware_loader.h"
#include <fstream>

namespace mt76 {

static std::string read_ascii(const uint8_t* ptr, size_t max_len) {
  std::string s;
  for (size_t i = 0; i < max_len && ptr[i] != '\0'; ++i) {
    if (ptr[i] >= 0x20 && ptr[i] < 0x7F) s.push_back(static_cast<char>(ptr[i]));
  }
  return s;
}

FirmwareHeaderInfo parse_patch_header(const std::vector<uint8_t>& blob) {
  FirmwareHeaderInfo info;
  // MediaTek Connac2/Connac3 patch_mcu_hdr is >= 64 bytes with ASCII build_date at offset 0 (16 bytes)
  if (blob.size() < 64) return info;
  info.valid = true;
  info.build_date = read_ascii(blob.data(), 16);
  info.eco_ver = read_ascii(blob.data() + 16, 4);
  info.payload_size = static_cast<uint32_t>(blob.size() - 64);
  return info;
}

FirmwareHeaderInfo parse_ram_trailer(const std::vector<uint8_t>& blob) {
  FirmwareHeaderInfo info;
  // MediaTek RAM_CODE images include a 36-byte trailer at the end of the image
  if (blob.size() < 36) return info;
  const uint8_t* trailer = blob.data() + (blob.size() - 36);
  info.valid = true;
  info.build_date = read_ascii(trailer + 16, 15);
  info.eco_ver = read_ascii(trailer + 4, 4);
  info.payload_size = static_cast<uint32_t>(blob.size() - 36);
  return info;
}

bool load_binary_file(const std::string& path, std::vector<uint8_t>& out) {
  std::ifstream f(path, std::ios::binary | std::ios::ate);
  if (!f.is_open()) return false;
  const auto sz = f.tellg();
  if (sz <= 0) return false;
  out.resize(static_cast<size_t>(sz));
  f.seekg(0, std::ios::beg);
  return f.read(reinterpret_cast<char*>(out.data()), sz).good();
}

} // namespace mt76
