# mt76-win-tunnel

User-space Windows port of upstream Linux `mt76` for **MediaTek MT7920 (Connac2)** and **MT7925 (Connac3)**, paired with:

1. **UMDF 2.0 PCIe Register Proxy (`driver/regproxy`)** — Exposes PCIe BAR0 CSR registers safely to user space without requiring a custom KMDF/NDIS Wi-Fi miniport.
2. **User-Space `mt76` Radio & MCU Engine (`radio-engine`)** — C++20 engine implementing firmware header parsing/loading (`linux-firmware`), Connac2/Connac3 register maps, WFDMA ring setup, MCU command dispatch, and an exposed settings/telemetry JSON-RPC interface.
3. **Wintun Internet Tunnel & Control API (`tunnel`)** — Rust service creating a `wintun` virtual adapter (`mt76-tun`) to route IP traffic through the user-space radio engine and serving a local HTTP/JSON control API (`127.0.0.1:7925`).
4. **Settings & Telemetry UI (`ui`)** — .NET 8 Windows desktop app (`Mt76Control`) exposing advanced radio settings (TX power, country/regdomain, band/channel/width, PCIe ASPM, power-save, NSS, monitor mode) and tunnel status.

> **Note:** Built in the cloud via GitHub Actions (`windows-2025` runner with MSVC, WDK, CMake, Rust, and .NET 8). See `.github/workflows/ci.yml`.
