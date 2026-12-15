/* SPDX-License-Identifier: MIT */
#include "mt76_device.h"
#include <iostream>
#include <string>

namespace {

std::string chip_name(mt76::ChipFamily c) {
  switch (c) {
  case mt76::ChipFamily::MT7920:
    return "MT7920";
  case mt76::ChipFamily::MT7925:
    return "MT7925";
  default:
    return "Unknown";
  }
}

void print_status_json(const mt76::Mt76Device& dev) {
  const auto t = dev.telemetry();
  const auto s = dev.settings();
  std::cout << "{"
            << "\"chip\":\"" << chip_name(t.chip) << "\","
            << "\"chip_id\":" << t.chip_id << ","
            << "\"bar_len\":" << t.bar_len << ","
            << "\"driver_own\":" << (t.driver_own ? "true" : "false") << ","
            << "\"fw_loaded\":" << (t.fw_loaded ? "true" : "false") << ","
            << "\"dma_running\":" << (t.dma_running ? "true" : "false") << ","
            << "\"detected_country\":\"" << t.detected_country << "\","
            << "\"applied_tx_power_dbm\":" << t.applied_tx_power_dbm << ","
            << "\"max_reg_power_dbm\":" << t.max_reg_power_dbm << ","
            << "\"last_mcu_cmd\":" << t.last_mcu_cmd << ","
            << "\"tx_packets\":" << t.tx_packets << ","
            << "\"rx_packets\":" << t.rx_packets << ","
            << "\"country_code\":\"" << s.country_code << "\","
            << "\"band_ghz\":" << s.band_ghz << ","
            << "\"channel\":" << s.channel << ","
            << "\"channel_width\":" << s.channel_width << ","
            << "\"tx_power_dbm\":" << s.tx_power_dbm << ","
            << "\"nss\":" << s.nss << ","
            << "\"aspm_enabled\":" << (s.aspm_enabled ? "true" : "false") << ","
            << "\"power_save\":" << (s.power_save ? "true" : "false") << ","
            << "\"monitor_mode\":" << (s.monitor_mode ? "true" : "false") << ","
            << "\"eht_mlo_enabled\":" << (s.eht_mlo_enabled ? "true" : "false") << ","
            << "\"auto_detect\":" << (s.auto_detect ? "true" : "false")
            << "}\n"
            << std::flush;
}

} // namespace

int main(int argc, char** argv) {
  bool mock = false;
  bool probe_only = false;
  mt76::ChipFamily forced = mt76::ChipFamily::Unknown;

  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    if (arg == "--mock") mock = true;
    else if (arg == "--probe") probe_only = true;
    else if (arg == "--mt7920") forced = mt76::ChipFamily::MT7920;
    else if (arg == "--mt7925") forced = mt76::ChipFamily::MT7925;
  }

  std::string err;
  std::unique_ptr<mt76::IRegTransport> transport;
  if (mock) {
    const uint32_t chip_id = (forced == mt76::ChipFamily::MT7920) ? 0x7920u : 0x7925u;
    const uint32_t bar_len = (forced == mt76::ChipFamily::MT7920) ? 0x100000u : 0x200000u;
    transport = mt76::create_mock_transport(bar_len, chip_id);
  } else {
    transport = mt76::open_win_regproxy(&err);
    if (!transport) {
      std::cerr << "{\"error\":\"" << err << "\"}\n";
      return 1;
    }
  }

  mt76::Mt76Device dev(std::move(transport));
  if (!dev.init(forced, &err)) {
    std::cerr << "{\"error\":\"" << err << "\"}\n";
    return 1;
  }

  dev.auto_detect_and_apply(&err);
  if (probe_only) {
    print_status_json(dev);
    return 0;
  }

  dev.start_dma(&err);
  print_status_json(dev);

  std::string line;
  while (std::getline(std::cin, line)) {
    if (line == "quit" || line == "exit") break;
    if (line == "status") {
      print_status_json(dev);
    } else if (line == "autodetect") {
      dev.auto_detect_and_apply(&err);
      print_status_json(dev);
    } else if (line.rfind("set_power ", 0) == 0) {
      auto s = dev.settings();
      s.tx_power_dbm = static_cast<uint32_t>(std::stoul(line.substr(10)));
      if (!dev.apply_settings(s, &err)) {
        std::cout << "{\"error\":\"" << err << "\"}\n" << std::flush;
      } else {
        print_status_json(dev);
      }
    } else if (line.rfind("set_country ", 0) == 0) {
      auto s = dev.settings();
      s.country_code = line.substr(12, 2);
      dev.apply_settings(s, &err);
      print_status_json(dev);
    } else if (line.rfind("set_aspm ", 0) == 0) {
      auto s = dev.settings();
      s.aspm_enabled = (line.substr(9) == "1" || line.substr(9) == "true");
      dev.apply_settings(s, &err);
      print_status_json(dev);
    } else if (line.rfind("set_monitor ", 0) == 0) {
      auto s = dev.settings();
      s.monitor_mode = (line.substr(12) == "1" || line.substr(12) == "true");
      dev.apply_settings(s, &err);
      print_status_json(dev);
    }
  }

  dev.stop_dma();
  return 0;
}
