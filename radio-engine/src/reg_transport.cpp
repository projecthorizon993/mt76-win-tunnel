/* SPDX-License-Identifier: MIT */
#include "reg_transport.h"
#include <cstring>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <winioctl.h>
#include <setupapi.h>
#include "regproxy_ioctl.h"
#endif

namespace mt76 {

uint32_t IRegTransport::read32(uint32_t offset) {
  std::vector<RegOp> ops = {{offset, 0, 4, RegOp::Kind::Read}};
  if (!execute_batch(ops)) return 0xFFFFFFFFu;
  return ops[0].value;
}

bool IRegTransport::write32(uint32_t offset, uint32_t value) {
  std::vector<RegOp> ops = {{offset, value, 4, RegOp::Kind::Write}};
  return execute_batch(ops);
}

bool IRegTransport::set_bits32(uint32_t offset, uint32_t mask) {
  std::vector<RegOp> ops = {{offset, mask, 4, RegOp::Kind::SetBits}};
  return execute_batch(ops);
}

bool IRegTransport::clear_bits32(uint32_t offset, uint32_t mask) {
  std::vector<RegOp> ops = {{offset, mask, 4, RegOp::Kind::ClearBits}};
  return execute_batch(ops);
}

namespace {

class MockRegTransport final : public IRegTransport {
public:
  MockRegTransport(uint32_t bar_len, uint32_t chip_id)
      : mem_(bar_len / 4, 0u), bar_len_(bar_len) {
    if (!mem_.empty()) mem_[0] = chip_id;
    // Simulate driver-own ready and MCU ready bits
    if (bar_len > 0x0D0010u) mem_[0x0D0010u / 4] = 0;
    if (bar_len > 0x070010u) mem_[0x070010u / 4] = 0;
    if (bar_len > 0x07C060u) mem_[0x07C060u / 4] = 1u;
  }

  bool is_open() const override { return true; }
  uint32_t bar_len() const override { return bar_len_; }

  bool execute_batch(std::vector<RegOp>& ops) override {
    for (auto& op : ops) {
      if (op.width != 4 || (op.offset & 3u) || op.offset + 4 > bar_len_) return false;
      uint32_t& cell = mem_[op.offset / 4];
      switch (op.kind) {
      case RegOp::Kind::Read:
        op.value = cell;
        break;
      case RegOp::Kind::Write:
        cell = op.value;
        break;
      case RegOp::Kind::SetBits:
        cell |= op.value;
        break;
      case RegOp::Kind::ClearBits:
        cell &= ~op.value;
        break;
      }
    }
    return true;
  }

  bool set_close_ops(const std::vector<RegOp>& ops) override {
    close_ops_ = ops;
    return true;
  }

private:
  std::vector<uint32_t> mem_;
  uint32_t bar_len_;
  std::vector<RegOp> close_ops_;
};

#ifdef _WIN32
class WinRegProxyTransport final : public IRegTransport {
public:
  WinRegProxyTransport(HANDLE handle, uint32_t bar_len)
      : handle_(handle), bar_len_(bar_len) {}

  ~WinRegProxyTransport() override {
    if (handle_ != INVALID_HANDLE_VALUE) {
      CloseHandle(handle_);
      handle_ = INVALID_HANDLE_VALUE;
    }
  }

  bool is_open() const override { return handle_ != INVALID_HANDLE_VALUE; }
  uint32_t bar_len() const override { return bar_len_; }

  bool execute_batch(std::vector<RegOp>& ops) override {
    if (ops.empty()) return true;
    if (ops.size() > REGPROXY_MAX_OPS) return false;

    std::vector<REGPROXY_OP> raw(ops.size());
    for (size_t i = 0; i < ops.size(); ++i) {
      raw[i].offset = ops[i].offset;
      raw[i].value = ops[i].value;
      raw[i].width = ops[i].width;
      raw[i].kind = static_cast<unsigned char>(ops[i].kind);
      raw[i].reserved = 0;
    }

    DWORD bytes = 0;
    const DWORD size = static_cast<DWORD>(raw.size() * sizeof(REGPROXY_OP));
    if (!DeviceIoControl(handle_, IOCTL_REGPROXY_BATCH, raw.data(), size,
                         raw.data(), size, &bytes, nullptr)) {
      return false;
    }
    for (size_t i = 0; i < ops.size(); ++i) {
      ops[i].value = raw[i].value;
    }
    return true;
  }

  bool set_close_ops(const std::vector<RegOp>& ops) override {
    if (ops.size() > REGPROXY_MAX_CLOSE_OPS) return false;
    std::vector<REGPROXY_OP> raw(ops.size());
    for (size_t i = 0; i < ops.size(); ++i) {
      raw[i].offset = ops[i].offset;
      raw[i].value = ops[i].value;
      raw[i].width = ops[i].width;
      raw[i].kind = static_cast<unsigned char>(ops[i].kind);
      raw[i].reserved = 0;
    }
    DWORD bytes = 0;
    return DeviceIoControl(handle_, IOCTL_REGPROXY_SET_CLOSE_OPS,
                           raw.empty() ? nullptr : raw.data(),
                           static_cast<DWORD>(raw.size() * sizeof(REGPROXY_OP)),
                           nullptr, 0, &bytes, nullptr) != FALSE;
  }

private:
  HANDLE handle_;
  uint32_t bar_len_;
};
#endif

} // namespace

std::unique_ptr<IRegTransport> create_mock_transport(uint32_t bar_len, uint32_t chip_id) {
  return std::make_unique<MockRegTransport>(bar_len, chip_id);
}

std::unique_ptr<IRegTransport> open_win_regproxy(std::string* err_out) {
#ifdef _WIN32
  HDEVINFO devs = SetupDiGetClassDevsW(&GUID_DEVINTERFACE_MT76_REGPROXY, nullptr, nullptr,
                                       DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
  if (devs == INVALID_HANDLE_VALUE) {
    if (err_out) *err_out = "SetupDiGetClassDevsW failed";
    return nullptr;
  }

  SP_DEVICE_INTERFACE_DATA ifdata{};
  ifdata.cbSize = sizeof(ifdata);
  if (!SetupDiEnumDeviceInterfaces(devs, nullptr, &GUID_DEVINTERFACE_MT76_REGPROXY, 0, &ifdata)) {
    SetupDiDestroyDeviceInfoList(devs);
    if (err_out) *err_out = "No mt76_regproxy device interface found (is mt76_regproxy.inf bound?)";
    return nullptr;
  }

  DWORD needed = 0;
  SetupDiGetDeviceInterfaceDetailW(devs, &ifdata, nullptr, 0, &needed, nullptr);
  std::vector<uint8_t> buf(needed);
  auto* detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(buf.data());
  detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);

  if (!SetupDiGetDeviceInterfaceDetailW(devs, &ifdata, detail, needed, nullptr, nullptr)) {
    SetupDiDestroyDeviceInfoList(devs);
    if (err_out) *err_out = "SetupDiGetDeviceInterfaceDetailW failed";
    return nullptr;
  }

  HANDLE h = CreateFileW(detail->DevicePath, GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                         OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  SetupDiDestroyDeviceInfoList(devs);
  if (h == INVALID_HANDLE_VALUE) {
    if (err_out) *err_out = "CreateFileW on regproxy failed (requires Administrator/SYSTEM)";
    return nullptr;
  }

  REGPROXY_INFO info{};
  DWORD bytes = 0;
  if (!DeviceIoControl(h, IOCTL_REGPROXY_GET_INFO, nullptr, 0, &info, sizeof(info), &bytes, nullptr) ||
      info.version != REGPROXY_VERSION) {
    CloseHandle(h);
    if (err_out) *err_out = "IOCTL_REGPROXY_GET_INFO failed or version mismatch";
    return nullptr;
  }
  return std::make_unique<WinRegProxyTransport>(h, info.bar_len);
#else
  if (err_out) *err_out = "WinRegProxyTransport requires Windows";
  return nullptr;
#endif
}

} // namespace mt76
