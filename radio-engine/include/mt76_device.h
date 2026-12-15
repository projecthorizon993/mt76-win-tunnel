/* SPDX-License-Identifier: MIT */
#pragma once
#include "mt76_regs.h"
#include "mt76_settings.h"
#include "reg_transport.h"
#include <memory>
#include <string>
#include <vector>

namespace mt76 {

class Mt76Device {
public:
  explicit Mt76Device(std::unique_ptr<IRegTransport> transport);

  bool init(ChipFamily forced_family = ChipFamily::Unknown, std::string* err = nullptr);
  bool load_firmware(const std::string& patch_path, const std::string& ram_path, std::string* err = nullptr);
  bool apply_settings(const RadioSettings& settings, std::string* err = nullptr);
  bool start_dma(std::string* err = nullptr);
  void stop_dma();

  // Data-plane bridge hooks (between Wintun and WFDMA TX/RX rings)
  bool enqueue_tx_frame(const std::vector<uint8_t>& eth_frame);
  bool poll_rx_frame(std::vector<uint8_t>& eth_frame);

  RadioSettings settings() const { return settings_; }
  RadioTelemetry telemetry() const { return telemetry_; }

private:
  bool acquire_driver_own();
  void configure_close_ops();
  uint32_t remap_read32(uint32_t addr);
  bool remap_write32(uint32_t addr, uint32_t val);

  std::unique_ptr<IRegTransport> transport_;
  RadioSettings settings_{};
  RadioTelemetry telemetry_{};
  std::vector<std::vector<uint8_t>> loopback_rx_queue_;
};

} // namespace mt76
