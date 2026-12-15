/* SPDX-License-Identifier: MIT */
#pragma once
#include <cstdint>

namespace mt76 {

enum class ChipFamily {
  Unknown = 0,
  MT7920, // Connac2 (PCIe 14C3:7920, 1 MiB BAR0)
  MT7925, // Connac3 (PCIe 14C3:7925 / 14C3:0717, 2 MiB BAR0)
};

namespace regs {

// Chip identification & HIF remap
constexpr uint32_t MT_HW_CHIPID           = 0x0000;
constexpr uint32_t MT_HW_REV              = 0x0004;
constexpr uint32_t MT_HIF_REMAP_L1        = 0x155024;
constexpr uint32_t MT_HIF_REMAP_L1_MASK   = 0xFFFF0000u;
constexpr uint32_t MT_HIF_REMAP_L1_OFFSET = 0x0000FFFFu;
constexpr uint32_t MT_HIF_REMAP_BASE      = 0x180000u;

// Driver-own / firmware-own handshake (LPCTL)
constexpr uint32_t MT_CONN2_LPCTL         = 0x070010u;
constexpr uint32_t MT_CONN3_LPCTL         = 0x0D0010u;
constexpr uint32_t MT_LPCTL_OWN_SET       = (1u << 0);
constexpr uint32_t MT_LPCTL_OWN_CLR       = (1u << 1);
constexpr uint32_t MT_LPCTL_FW_OWN_STAT   = (1u << 2);

// WFDMA0 global config
constexpr uint32_t MT_CONN2_WFDMA_GLO_CFG = 0x0D4208u;
constexpr uint32_t MT_CONN3_WFDMA_GLO_CFG = 0x0D4208u;
constexpr uint32_t MT_WFDMA_GLO_TX_DMA_EN = (1u << 0);
constexpr uint32_t MT_WFDMA_GLO_RX_DMA_EN = (1u << 2);

// PCIe MAC power management & ASPM control
constexpr uint32_t MT_PCIE_MAC_PM         = 0x074014u;
constexpr uint32_t MT_PCIE_MAC_PM_L0S_DIS = (1u << 8);
constexpr uint32_t MT_PCIE_MAC_PM_L1_DIS  = (1u << 9);

// RX filter / monitor mode control (WF_RMAC)
constexpr uint32_t MT_WF_RMAC_RFCR        = 0x021400u;
constexpr uint32_t MT_RFCR_DROP_PROMISC   = (1u << 19);
constexpr uint32_t MT_RFCR_DROP_CTRL      = (1u << 14);
constexpr uint32_t MT_RFCR_DROP_MGMT      = (1u << 15);

// MCU firmware status & host-to-fw mailbox scratch
constexpr uint32_t MT_CONN_ON_MISC        = 0x07C060u;
constexpr uint32_t MT_MCU_READY_BIT       = (1u << 0);
constexpr uint32_t MT_MCU_CMD_SCRATCH     = 0x07C064u;
constexpr uint32_t MT_MCU_TXP_SCRATCH     = 0x07C068u;

} // namespace regs

// Connac2 / Connac3 MCU command IDs (aligned with upstream mt76)
namespace mcu {
constexpr uint16_t UNI_CMD_POWER_CTRL      = 0x0007;
constexpr uint16_t UNI_CMD_TXPOWER         = 0x002B;
constexpr uint16_t UNI_CMD_SET_REG_DOMAIN  = 0x0033;
constexpr uint8_t  CONN2_SET_TX_POWER_CTRL = 0x11;
constexpr uint8_t  CONN2_SET_PS_PROFILE    = 0x22;
} // namespace mcu

} // namespace mt76
