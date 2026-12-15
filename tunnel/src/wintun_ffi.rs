// SPDX-License-Identifier: MIT
// Minimal dynamic FFI loader for WireGuard's wintun.dll (no external crate deps).

use std::ffi::c_void;

pub type WintunAdapterHandle = *mut c_void;
pub type WintunSessionHandle = *mut c_void;

#[cfg(windows)]
#[link(name = "kernel32")]
extern "system" {
    fn LoadLibraryW(lpLibFileName: *const u16) -> *mut c_void;
    fn GetProcAddress(hModule: *mut c_void, lpProcName: *const u8) -> *mut c_void;
    fn FreeLibrary(hLibModule: *mut c_void) -> i32;
}

#[allow(dead_code)]
pub struct WintunApi {
    module: *mut c_void,
    pub create_adapter: unsafe extern "system" fn(*const u16, *const u16, *const u8) -> WintunAdapterHandle,
    pub close_adapter: unsafe extern "system" fn(WintunAdapterHandle),
    pub start_session: unsafe extern "system" fn(WintunAdapterHandle, u32) -> WintunSessionHandle,
    pub end_session: unsafe extern "system" fn(WintunSessionHandle),
    pub receive_packet: unsafe extern "system" fn(WintunSessionHandle, *mut u32) -> *mut u8,
    pub release_receive_packet: unsafe extern "system" fn(WintunSessionHandle, *const u8),
    pub allocate_send_packet: unsafe extern "system" fn(WintunSessionHandle, u32) -> *mut u8,
    pub send_packet: unsafe extern "system" fn(WintunSessionHandle, *const u8),
}

unsafe impl Send for WintunApi {}
unsafe impl Sync for WintunApi {}

impl WintunApi {
    #[cfg(windows)]
    pub fn load(dll_path: &str) -> Result<Self, String> {
        let wide: Vec<u16> = dll_path.encode_utf16().chain(std::iter::once(0)).collect();
        let module = unsafe { LoadLibraryW(wide.as_ptr()) };
        if module.is_null() {
            return Err(format!("Failed to load {dll_path} (place wintun.dll next to mt76-tunnel.exe)"));
        }

        macro_rules! load_sym {
            ($name:literal) => {{
                let ptr = unsafe { GetProcAddress(module, concat!($name, "\0").as_ptr()) };
                if ptr.is_null() {
                    unsafe { FreeLibrary(module) };
                    return Err(format!("Missing Wintun export: {}", $name));
                }
                unsafe { std::mem::transmute(ptr) }
            }};
        }

        Ok(Self {
            module,
            create_adapter: load_sym!("WintunCreateAdapter"),
            close_adapter: load_sym!("WintunCloseAdapter"),
            start_session: load_sym!("WintunStartSession"),
            end_session: load_sym!("WintunEndSession"),
            receive_packet: load_sym!("WintunReceivePacket"),
            release_receive_packet: load_sym!("WintunReleaseReceivePacket"),
            allocate_send_packet: load_sym!("WintunAllocateSendPacket"),
            send_packet: load_sym!("WintunSendPacket"),
        })
    }

    #[cfg(not(windows))]
    pub fn load(_dll_path: &str) -> Result<Self, String> {
        Err("Wintun is only supported on Windows".to_string())
    }
}

impl Drop for WintunApi {
    fn drop(&mut self) {
        #[cfg(windows)]
        if !self.module.is_null() {
            unsafe { FreeLibrary(self.module) };
        }
    }
}
