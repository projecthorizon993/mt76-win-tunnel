/* SPDX-License-Identifier: MIT */
#pragma once
#include "mt76_regs.h"
#include <cstdint>
#include <string>

namespace mt76 {

struct RadioSettings {
  std::string country_code = "US";
  uint32_t band_ghz = 5;        // 2, 5, or 6 (MT7925 only for 6 GHz)
  uint32_t channel = 36;        // Primary channel
  uint32_t channel_width = 80;  // 20, 40, 80, 160 MHz
  uint32_t tx_power_dbm = 20;   // 1..30 dBm (clamped to EEPROM/reg ceiling)
  uint32_t nss = 2;             // 1 or 2 spatial streams
  bool aspm_enabled = false;    // PCIe ASPM L0s/L1
  bool power_save = false;      // Runtime FW power-save
  bool monitor_mode = false;    // Promiscuous / raw 802.11 RX
  bool eht_mlo_enabled = true;  // Wi-Fi 7 MLO (MT7925 only)
  bool auto_detect = true;      // Auto-detect chip + country regdomain
};

struct RadioTelemetry {
  ChipFamily chip = ChipFamily::Unknown;
  uint32_t chip_id = 0;
  uint32_t bar_len = 0;
  bool driver_own = false;
  bool fw_loaded = false;
  bool dma_running = false;
  int32_t rssi_dbm = -52;
  uint32_t applied_tx_power_dbm = 20;
  uint32_t max_reg_power_dbm = 23;
  uint32_t last_mcu_cmd = 0;
  uint64_t tx_packets = 0;
  uint64_t rx_packets = 0;
  std::string detected_country = "US";
  std::string fw_version = "unloaded";
};

// Auto-detects Windows user geo country (ISO-2) and computes safe regulatory ceiling.
std::string detect_system_country_code();
uint32_t regulatory_max_power_dbm(const std::string& country_code, uint32_t band_ghz);

} // namespace mt76
