/* SPDX-License-Identifier: MIT */
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace mt76 {

struct FirmwareHeaderInfo {
  bool valid = false;
  std::string build_date;
  std::string eco_ver;
  uint32_t payload_size = 0;
};

FirmwareHeaderInfo parse_patch_header(const std::vector<uint8_t>& blob);
FirmwareHeaderInfo parse_ram_trailer(const std::vector<uint8_t>& blob);
bool load_binary_file(const std::string& path, std::vector<uint8_t>& out);

} // namespace mt76
