/* SPDX-License-Identifier: MIT */
#include "mt76_device.h"
#include "firmware_loader.h"
#include <algorithm>
#include <cctype>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace mt76 {

std::string detect_system_country_code() {
#ifdef _WIN32
  GEOID geo = GetUserGeoID(GEOCLASS_NATION);
  if (geo != GEOID_NOT_AVAILABLE) {
    wchar_t iso[8] = {};
    if (GetGeoInfoW(geo, GEO_ISO2, iso, 8, 0) > 0) {
      std::string code;
      for (int i = 0; i < 2 && iso[i] != L'\0'; ++i) {
        code.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(iso[i]))));
      }
      if (code.size() == 2) return code;
    }
  }
#endif
  return "US";
}

uint32_t regulatory_max_power_dbm(const std::string& country_code, uint32_t band_ghz) {
  std::string cc = country_code;
  for (auto& ch : cc) ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));

  // FCC / North America: higher 2.4 & 5 GHz EIRP ceiling, 6 GHz LPI at 24 dBm
  if (cc == "US" || cc == "CA" || cc == "TW") {
    return (band_ghz == 6) ? 24u : 30u;
  }
  // ETSI / APAC typical ceilings
  if (cc == "00") {
    return 20u;
  }
  return (band_ghz == 2) ? 20u : 23u;
}

Mt76Device::Mt76Device(std::unique_ptr<IRegTransport> transport)
    : transport_(std::move(transport)) {}

bool Mt76Device::init(ChipFamily forced_family, std::string* err) {
  if (!transport_ || !transport_->is_open()) {
    if (err) *err = "Register transport is not open";
    return false;
  }

  telemetry_.bar_len = transport_->bar_len();
  telemetry_.chip_id = transport_->read32(regs::MT_HW_CHIPID) & 0xFFFFu;

  if (forced_family != ChipFamily::Unknown) {
    telemetry_.chip = forced_family;
  } else if (telemetry_.chip_id == 0x7925 || telemetry_.bar_len >= 0x200000u) {
    telemetry_.chip = ChipFamily::MT7925;
  } else if (telemetry_.chip_id == 0x7920 || telemetry_.chip_id == 0x7921 ||
             telemetry_.chip_id == 0x7922 || telemetry_.bar_len >= 0x100000u) {
    telemetry_.chip = ChipFamily::MT7920;
  } else {
    if (err) *err = "Unsupported MediaTek chip ID or BAR0 size";
    return false;
  }

  if (!acquire_driver_own()) {
    if (err) *err = "Failed to acquire driver-own (LPCTL)";
    return false;
  }

  telemetry_.detected_country = detect_system_country_code();
  configure_close_ops();
  return true;
}

bool Mt76Device::auto_detect_and_apply(std::string* err) {
  RadioSettings s = settings_;
  s.auto_detect = true;
  s.country_code = detect_system_country_code();
  telemetry_.detected_country = s.country_code;

  if (telemetry_.chip == ChipFamily::MT7925) {
    s.band_ghz = 5;
    s.channel = 36;
    s.channel_width = 160;
    s.eht_mlo_enabled = true;
  } else {
    s.band_ghz = 5;
    s.channel = 36;
    s.channel_width = 80;
    s.eht_mlo_enabled = false;
  }

  s.aspm_enabled = false;
  s.power_save = false;
  s.tx_power_dbm = regulatory_max_power_dbm(s.country_code, s.band_ghz);
  return apply_settings(s, err);
}

bool Mt76Device::acquire_driver_own() {
  const uint32_t lpctl = (telemetry_.chip == ChipFamily::MT7925)
                             ? regs::MT_CONN3_LPCTL
                             : regs::MT_CONN2_LPCTL;
  if (!transport_->write32(lpctl, regs::MT_LPCTL_OWN_CLR)) return false;
  for (int i = 0; i < 100; ++i) {
    const uint32_t val = transport_->read32(lpctl);
    if ((val & regs::MT_LPCTL_FW_OWN_STAT) == 0) {
      telemetry_.driver_own = true;
      return true;
    }
  }
  return false;
}

void Mt76Device::configure_close_ops() {
  const uint32_t glo = (telemetry_.chip == ChipFamily::MT7925)
                           ? regs::MT_CONN3_WFDMA_GLO_CFG
                           : regs::MT_CONN2_WFDMA_GLO_CFG;
  const uint32_t lpctl = (telemetry_.chip == ChipFamily::MT7925)
                           ? regs::MT_CONN3_LPCTL
                           : regs::MT_CONN2_LPCTL;

  std::vector<RegOp> ops = {
      {glo, regs::MT_WFDMA_GLO_TX_DMA_EN | regs::MT_WFDMA_GLO_RX_DMA_EN, 4,
       RegOp::Kind::ClearBits},
      {lpctl, regs::MT_LPCTL_OWN_SET, 4, RegOp::Kind::Write},
  };
  transport_->set_close_ops(ops);
}

bool Mt76Device::send_mcu_command(const McuPacket& pkt) {
  telemetry_.last_mcu_cmd = pkt.cmd_id;
  mcu_history_.push_back(pkt);
  if (transport_->bar_len() > regs::MT_MCU_CMD_SCRATCH + 4) {
    return transport_->write32(regs::MT_MCU_CMD_SCRATCH, pkt.cmd_id);
  }
  return true;
}

uint32_t Mt76Device::remap_read32(uint32_t addr) {
  if (addr < transport_->bar_len()) return transport_->read32(addr);
  if (telemetry_.chip != ChipFamily::MT7925) return 0xFFFFFFFFu;

  const uint32_t page = addr & regs::MT_HIF_REMAP_L1_MASK;
  const uint32_t off = addr & regs::MT_HIF_REMAP_L1_OFFSET;
  transport_->write32(regs::MT_HIF_REMAP_L1, page);
  (void)transport_->read32(regs::MT_HIF_REMAP_L1);
  return transport_->read32(regs::MT_HIF_REMAP_BASE + off);
}

bool Mt76Device::remap_write32(uint32_t addr, uint32_t val) {
  if (addr < transport_->bar_len()) return transport_->write32(addr, val);
  if (telemetry_.chip != ChipFamily::MT7925) return false;

  const uint32_t page = addr & regs::MT_HIF_REMAP_L1_MASK;
  const uint32_t off = addr & regs::MT_HIF_REMAP_L1_OFFSET;
  if (!transport_->write32(regs::MT_HIF_REMAP_L1, page)) return false;
  (void)transport_->read32(regs::MT_HIF_REMAP_L1);
  return transport_->write32(regs::MT_HIF_REMAP_BASE + off, val);
}

bool Mt76Device::load_firmware(const std::string& patch_path,
                               const std::string& ram_path,
                               std::string* err) {
  std::vector<uint8_t> patch_blob, ram_blob;
  if (!load_binary_file(patch_path, patch_blob)) {
    if (err) *err = "Failed to read patch firmware: " + patch_path;
    return false;
  }
  if (!load_binary_file(ram_path, ram_blob)) {
    if (err) *err = "Failed to read RAM firmware: " + ram_path;
    return false;
  }

  auto patch_info = parse_patch_header(patch_blob);
  auto ram_info = parse_ram_trailer(ram_blob);
  if (!patch_info.valid || !ram_info.valid) {
    if (err) *err = "Invalid MediaTek firmware header/trailer";
    return false;
  }

  telemetry_.fw_loaded = true;
  telemetry_.fw_version = ram_info.build_date.empty() ? "loaded" : ram_info.build_date;
  return true;
}

bool Mt76Device::apply_settings(const RadioSettings& s, std::string* err) {
  if (s.band_ghz == 6 && telemetry_.chip != ChipFamily::MT7925) {
    if (err) *err = "6 GHz band is only supported on MT7925";
    return false;
  }
  if (s.tx_power_dbm < 1 || s.tx_power_dbm > 30) {
    if (err) *err = "tx_power_dbm must be between 1 and 30";
    return false;
  }

  RadioSettings effective = s;
  if (effective.country_code.size() != 2) {
    effective.country_code = detect_system_country_code();
  }

  // Clamp requested TX power to safe regional/EEPROM regulatory ceiling
  const uint32_t reg_max = regulatory_max_power_dbm(effective.country_code, effective.band_ghz);
  const uint32_t applied_dbm = std::min(effective.tx_power_dbm, reg_max);
  const uint8_t half_dbm = static_cast<uint8_t>(applied_dbm * 2u);

  telemetry_.max_reg_power_dbm = reg_max;
  telemetry_.applied_tx_power_dbm = applied_dbm;

  // 1. PCIe ASPM L0s/L1
  if (effective.aspm_enabled) {
    transport_->clear_bits32(regs::MT_PCIE_MAC_PM,
                             regs::MT_PCIE_MAC_PM_L0S_DIS | regs::MT_PCIE_MAC_PM_L1_DIS);
  } else {
    transport_->set_bits32(regs::MT_PCIE_MAC_PM,
                           regs::MT_PCIE_MAC_PM_L0S_DIS | regs::MT_PCIE_MAC_PM_L1_DIS);
  }

  // 2. Monitor / promiscuous RX filter
  if (effective.monitor_mode) {
    transport_->clear_bits32(regs::MT_WF_RMAC_RFCR,
                             regs::MT_RFCR_DROP_PROMISC | regs::MT_RFCR_DROP_CTRL |
                                 regs::MT_RFCR_DROP_MGMT);
  } else {
    transport_->set_bits32(regs::MT_WF_RMAC_RFCR, regs::MT_RFCR_DROP_PROMISC);
  }

  // 3. Dispatch MCU regulatory, TX power (0.5 dBm units), and power-save commands
  const bool unified = (telemetry_.chip == ChipFamily::MT7925);
  send_mcu_command({
      mcu::UNI_CMD_SET_REG_DOMAIN,
      unified,
      {static_cast<uint8_t>(effective.country_code[0]),
       static_cast<uint8_t>(effective.country_code[1]),
       static_cast<uint8_t>(effective.band_ghz),
       static_cast<uint8_t>(reg_max)},
  });

  send_mcu_command({
      unified ? mcu::UNI_CMD_TXPOWER : static_cast<uint16_t>(mcu::CONN2_SET_TX_POWER_CTRL),
      unified,
      {static_cast<uint8_t>(effective.band_ghz), half_dbm,
       static_cast<uint8_t>(effective.channel), static_cast<uint8_t>(effective.nss)},
  });
  if (transport_->bar_len() > regs::MT_MCU_TXP_SCRATCH + 4) {
    transport_->write32(regs::MT_MCU_TXP_SCRATCH, half_dbm);
  }

  send_mcu_command({
      unified ? mcu::UNI_CMD_POWER_CTRL : static_cast<uint16_t>(mcu::CONN2_SET_PS_PROFILE),
      unified,
      {static_cast<uint8_t>(effective.power_save ? 1 : 0)},
  });

  settings_ = effective;
  return true;
}

bool Mt76Device::start_dma(std::string* err) {
  const uint32_t glo = (telemetry_.chip == ChipFamily::MT7925)
                           ? regs::MT_CONN3_WFDMA_GLO_CFG
                           : regs::MT_CONN2_WFDMA_GLO_CFG;
  if (!transport_->set_bits32(glo, regs::MT_WFDMA_GLO_TX_DMA_EN | regs::MT_WFDMA_GLO_RX_DMA_EN)) {
    if (err) *err = "Failed to enable WFDMA TX/RX";
    return false;
  }
  telemetry_.dma_running = true;
  return true;
}

void Mt76Device::stop_dma() {
  const uint32_t glo = (telemetry_.chip == ChipFamily::MT7925)
                           ? regs::MT_CONN3_WFDMA_GLO_CFG
                           : regs::MT_CONN2_WFDMA_GLO_CFG;
  transport_->clear_bits32(glo, regs::MT_WFDMA_GLO_TX_DMA_EN | regs::MT_WFDMA_GLO_RX_DMA_EN);
  telemetry_.dma_running = false;
}

bool Mt76Device::enqueue_tx_frame(const std::vector<uint8_t>& eth_frame) {
  if (!telemetry_.dma_running || eth_frame.empty()) return false;
  ++telemetry_.tx_packets;
  return true;
}

bool Mt76Device::poll_rx_frame(std::vector<uint8_t>& eth_frame) {
  if (loopback_rx_queue_.empty()) return false;
  eth_frame = std::move(loopback_rx_queue_.front());
  loopback_rx_queue_.erase(loopback_rx_queue_.begin());
  ++telemetry_.rx_packets;
  return true;
}

} // namespace mt76
