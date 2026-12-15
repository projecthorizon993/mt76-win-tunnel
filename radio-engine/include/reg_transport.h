/* SPDX-License-Identifier: MIT */
#pragma once
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace mt76 {

struct RegOp {
  enum class Kind : uint8_t { Read = 0, Write = 1, SetBits = 2, ClearBits = 3 };
  uint32_t offset = 0;
  uint32_t value = 0;
  uint8_t width = 4;
  Kind kind = Kind::Read;
};

class IRegTransport {
public:
  virtual ~IRegTransport() = default;
  virtual bool is_open() const = 0;
  virtual uint32_t bar_len() const = 0;
  virtual bool execute_batch(std::vector<RegOp>& ops) = 0;
  virtual bool set_close_ops(const std::vector<RegOp>& ops) = 0;

  uint32_t read32(uint32_t offset);
  bool write32(uint32_t offset, uint32_t value);
  bool set_bits32(uint32_t offset, uint32_t mask);
  bool clear_bits32(uint32_t offset, uint32_t mask);
};

std::unique_ptr<IRegTransport> open_win_regproxy(std::string* err_out = nullptr);
std::unique_ptr<IRegTransport> create_mock_transport(uint32_t bar_len, uint32_t chip_id);

} // namespace mt76
