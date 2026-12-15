// SPDX-License-Identifier: MIT
// Lightweight local HTTP/JSON control server on 127.0.0.1:7925.

use std::io::{Read, Write};
use std::net::{TcpListener, TcpStream};
use std::sync::{Arc, Mutex};

#[derive(Clone)]
pub struct TunnelState {
    pub tunnel_up: bool,
    pub adapter_name: String,
    pub adapter_ip: String,
    pub chip: String,
    pub country_code: String,
    pub band_ghz: u32,
    pub channel: u32,
    pub channel_width: u32,
    pub tx_power_dbm: u32,
    pub nss: u32,
    pub aspm_enabled: bool,
    pub power_save: bool,
    pub monitor_mode: bool,
    pub eht_mlo_enabled: bool,
    pub tx_bytes: u64,
    pub rx_bytes: u64,
}

impl Default for TunnelState {
    fn default() -> Self {
        Self {
            tunnel_up: false,
            adapter_name: "mt76-tun".to_string(),
            adapter_ip: "10.76.0.2/24".to_string(),
            chip: "MT7925".to_string(),
            country_code: "US".to_string(),
            band_ghz: 5,
            channel: 36,
            channel_width: 80,
            tx_power_dbm: 20,
            nss: 2,
            aspm_enabled: false,
            power_save: false,
            monitor_mode: false,
            eht_mlo_enabled: true,
            tx_bytes: 0,
            rx_bytes: 0,
        }
    }
}

impl TunnelState {
    pub fn to_json(&self) -> String {
        format!(
            "{{\"tunnel_up\":{},\"adapter_name\":\"{}\",\"adapter_ip\":\"{}\",\"chip\":\"{}\",\"country_code\":\"{}\",\"band_ghz\":{},\"channel\":{},\"channel_width\":{},\"tx_power_dbm\":{},\"nss\":{},\"aspm_enabled\":{},\"power_save\":{},\"monitor_mode\":{},\"eht_mlo_enabled\":{},\"tx_bytes\":{},\"rx_bytes\":{}}}",
            self.tunnel_up,
            self.adapter_name,
            self.adapter_ip,
            self.chip,
            self.country_code,
            self.band_ghz,
            self.channel,
            self.channel_width,
            self.tx_power_dbm,
            self.nss,
            self.aspm_enabled,
            self.power_save,
            self.monitor_mode,
            self.eht_mlo_enabled,
            self.tx_bytes,
            self.rx_bytes
        )
    }
}

fn parse_u32_field(body: &str, key: &str) -> Option<u32> {
    let pat = format!("\"{key}\":");
    let idx = body.find(&pat)? + pat.len();
    let rest = body[idx..].trim_start();
    let end = rest
        .find(|c: char| !c.is_ascii_digit())
        .unwrap_or(rest.len());
    rest[..end].parse::<u32>().ok()
}

fn parse_bool_field(body: &str, key: &str) -> Option<bool> {
    let pat = format!("\"{key}\":");
    let idx = body.find(&pat)? + pat.len();
    let rest = body[idx..].trim_start();
    if rest.starts_with("true") {
        Some(true)
    } else if rest.starts_with("false") {
        Some(false)
    } else {
        None
    }
}

fn parse_str_field(body: &str, key: &str) -> Option<String> {
    let pat = format!("\"{key}\":\"");
    let idx = body.find(&pat)? + pat.len();
    let rest = &body[idx..];
    let end = rest.find('"')?;
    Some(rest[..end].to_string())
}

pub fn apply_json_patch(state: &mut TunnelState, body: &str) {
    if let Some(v) = parse_str_field(body, "country_code") {
        if v.len() == 2 {
            state.country_code = v.to_uppercase();
        }
    }
    if let Some(v) = parse_u32_field(body, "band_ghz") {
        if matches!(v, 2 | 5 | 6) {
            state.band_ghz = v;
        }
    }
    if let Some(v) = parse_u32_field(body, "channel") {
        state.channel = v;
    }
    if let Some(v) = parse_u32_field(body, "channel_width") {
        if matches!(v, 20 | 40 | 80 | 160) {
            state.channel_width = v;
        }
    }
    if let Some(v) = parse_u32_field(body, "tx_power_dbm") {
        state.tx_power_dbm = v.clamp(1, 30);
    }
    if let Some(v) = parse_u32_field(body, "nss") {
        state.nss = v.clamp(1, 2);
    }
    if let Some(v) = parse_bool_field(body, "aspm_enabled") {
        state.aspm_enabled = v;
    }
    if let Some(v) = parse_bool_field(body, "power_save") {
        state.power_save = v;
    }
    if let Some(v) = parse_bool_field(body, "monitor_mode") {
        state.monitor_mode = v;
    }
    if let Some(v) = parse_bool_field(body, "eht_mlo_enabled") {
        state.eht_mlo_enabled = v;
    }
}

fn handle_client(mut stream: TcpStream, state: &Arc<Mutex<TunnelState>>) {
    let mut buf = [0u8; 4096];
    let Ok(n) = stream.read(&mut buf) else {
        return;
    };
    let req = String::from_utf8_lossy(&buf[..n]);
    let first_line = req.lines().next().unwrap_or("");
    let body = req.split("\r\n\r\n").nth(1).unwrap_or("");

    let resp_json = {
        let mut st = state.lock().unwrap();
        if first_line.starts_with("POST /settings") {
            apply_json_patch(&mut st, body);
        } else if first_line.starts_with("POST /tunnel/start") {
            st.tunnel_up = true;
        } else if first_line.starts_with("POST /tunnel/stop") {
            st.tunnel_up = false;
        }
        st.to_json()
    };

    let http = format!(
        "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: {}\r\nConnection: close\r\n\r\n{}",
        resp_json.len(),
        resp_json
    );
    let _ = stream.write_all(http.as_bytes());
}

pub fn serve(addr: &str, state: Arc<Mutex<TunnelState>>) -> std::io::Result<()> {
    let listener = TcpListener::bind(addr)?;
    for stream in listener.incoming().flatten() {
        let st = Arc::clone(&state);
        std::thread::spawn(move || handle_client(stream, &st));
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn updates_settings_from_json() {
        let mut st = TunnelState::default();
        apply_json_patch(
            &mut st,
            r#"{"country_code":"de","band_ghz":6,"channel":37,"tx_power_dbm":24,"aspm_enabled":true}"#,
        );
        assert_eq!(st.country_code, "DE");
        assert_eq!(st.band_ghz, 6);
        assert_eq!(st.channel, 37);
        assert_eq!(st.tx_power_dbm, 24);
        assert!(st.aspm_enabled);
    }
}
