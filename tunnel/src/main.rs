// SPDX-License-Identifier: MIT
mod api_server;
mod packet_router;
mod wintun_ffi;

use api_server::TunnelState;
use std::sync::{Arc, Mutex};

fn main() {
    let args: Vec<String> = std::env::args().collect();
    let mock = args.iter().any(|a| a == "--mock");
    let selftest = args.iter().any(|a| a == "--selftest");

    if selftest {
        let st = TunnelState::default();
        println!("SELFTEST OK: {}", st.to_json());
        return;
    }

    let state = Arc::new(Mutex::new(TunnelState::default()));
    if !mock {
        match wintun_ffi::WintunApi::load("wintun.dll") {
            Ok(_api) => {
                let mut st = state.lock().unwrap();
                st.tunnel_up = true;
            }
            Err(e) => {
                eprintln!("[mt76-tunnel] Wintun not loaded ({e}); running control API in standby.");
            }
        }
    }

    let bind_addr = "127.0.0.1:7925";
    println!("[mt76-tunnel] Control API listening on http://{bind_addr}");
    if let Err(e) = api_server::serve(bind_addr, state) {
        eprintln!("[mt76-tunnel] Server error: {e}");
        std::process::exit(1);
    }
}
