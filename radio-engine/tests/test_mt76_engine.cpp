/* SPDX-License-Identifier: MIT */
#include "firmware_loader.h"
#include "mt76_device.h"
#include "reg_transport.h"
#include <cassert>
#include <iostream>

int main() {
  // 1. Test MT7925 (Connac3, 2 MiB BAR0) + auto-detect + MCU TX power clamping
  {
    auto tr = mt76::create_mock_transport(0x200000u, 0x7925u);
    auto* raw = tr.get();
    mt76::Mt76Device dev(std::move(tr));
    std::string err;
    assert(dev.init(mt76::ChipFamily::Unknown, &err));
    assert(dev.telemetry().chip == mt76::ChipFamily::MT7925);
    assert(dev.telemetry().driver_own);
    assert(dev.auto_detect_and_apply(&err));
    assert(dev.telemetry().detected_country.size() == 2);
    assert(!dev.sent_mcu_packets().empty());

    mt76::RadioSettings s;
    s.country_code = "DE";
    s.band_ghz = 6;
    s.channel = 37;
    s.channel_width = 160;
    s.tx_power_dbm = 30; // Requested 30, clamped to ETSI 23 dBm
    s.aspm_enabled = false;
    s.monitor_mode = true;
    assert(dev.apply_settings(s, &err));
    assert(dev.telemetry().max_reg_power_dbm == 23);
    assert(dev.telemetry().applied_tx_power_dbm == 23);
    assert(raw->read32(mt76::regs::MT_MCU_TXP_SCRATCH) == 46u); // 23 * 2 (0.5 dBm units)

    const uint32_t pm = raw->read32(mt76::regs::MT_PCIE_MAC_PM);
    assert((pm & mt76::regs::MT_PCIE_MAC_PM_L0S_DIS) != 0);
    assert((pm & mt76::regs::MT_PCIE_MAC_PM_L1_DIS) != 0);

    assert(dev.start_dma(&err));
    assert(dev.telemetry().dma_running);
    dev.stop_dma();
    assert(!dev.telemetry().dma_running);
  }

  // 2. Test MT7920 (Connac2, 1 MiB BAR0) rejects 6 GHz and sends legacy MCU TXP
  {
    auto tr = mt76::create_mock_transport(0x100000u, 0x7920u);
    mt76::Mt76Device dev(std::move(tr));
    std::string err;
    assert(dev.init(mt76::ChipFamily::Unknown, &err));
    assert(dev.telemetry().chip == mt76::ChipFamily::MT7920);

    mt76::RadioSettings s;
    s.band_ghz = 6;
    assert(!dev.apply_settings(s, &err));
    s.country_code = "US";
    s.band_ghz = 5;
    s.tx_power_dbm = 28;
    assert(dev.apply_settings(s, &err));
    assert(dev.telemetry().applied_tx_power_dbm == 28);
  }

  // 3. Test firmware header parser
  {
    std::vector<uint8_t> fake_patch(128, 0);
    const char* date = "20261215120000a";
    std::copy(date, date + 15, fake_patch.begin());
    auto info = mt76::parse_patch_header(fake_patch);
    assert(info.valid);
    assert(info.build_date == "20261215120000a");
    assert(info.payload_size == 64);
  }

  std::cout << "All mt76_engine_tests passed.\n";
  return 0;
}
