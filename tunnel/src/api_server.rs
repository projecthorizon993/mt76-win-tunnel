// SPDX-License-Identifier: MIT
// Lightweight local HTTP/JSON control server on 127.0.0.1:7925.

use std::io::{Read, Write};
use std::net::{TcpListener, TcpStream};
use std::sync::{Arc, Mutex};

#[cfg(windows)]
extern "system" {
    fn GetUserGeoID(geo_class: i32) -> i32;
    fn GetGeoInfoW(location: i32, geo_type: i32, lp_geo_data: *mut u16, cch_data: i32, lang_id: u16) -> i32;
}

pub fn detect_system_country_code() -> String {
    #[cfg(windows)]
    unsafe {
        const GEOCLASS_NATION: i32 = 16;
        const GEO_ISO2: i32 = 4;
        let geo = GetUserGeoID(GEOCLASS_NATION);
        if geo != -1 {
            let mut buf = [0u16; 8];
            let len = GetGeoInfoW(geo, GEO_ISO2, buf.as_mut_ptr(), 8, 0);
            if len >= 2 {
                let s: String = buf[..2]
                    .iter()
                    .filter_map(|&c| char::from_u32(c as u32))
                    .map(|c| c.to_ascii_uppercase())
                    .collect();
                if s.len() == 2 {
                    return s;
                }
            }
        }
    }
    "US".to_string()
}

pub fn regulatory_max_power_dbm(country: &str, band_ghz: u32) -> u32 {
    match country.to_ascii_uppercase().as_str() {
        "US" | "CA" | "TW" => {
            if band_ghz == 6 { 24 } else { 30 }
        }
        "00" => 20,
        _ => {
            if band_ghz == 2 { 20 } else { 23 }
        }
    }
}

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
    pub applied_tx_power_dbm: u32,
    pub max_reg_power_dbm: u32,
    pub nss: u32,
    pub aspm_enabled: bool,
    pub power_save: bool,
    pub monitor_mode: bool,
    pub eht_mlo_enabled: bool,
    pub auto_detect: bool,
    pub tx_bytes: u64,
    pub rx_bytes: u64,
}

impl Default for TunnelState {
    fn default() -> Self {
        let cc = detect_system_country_code();
        let max_reg = regulatory_max_power_dbm(&cc, 5);
        Self {
            tunnel_up: false,
            adapter_name: "mt76-tun".to_string(),
            adapter_ip: "10.76.0.2/24".to_string(),
            chip: "MT7925".to_string(),
            country_code: cc,
            band_ghz: 5,
            channel: 36,
            channel_width: 160,
            tx_power_dbm: max_reg,
            applied_tx_power_dbm: max_reg,
            max_reg_power_dbm: max_reg,
            nss: 2,
            aspm_enabled: false,
            power_save: false,
            monitor_mode: false,
            eht_mlo_enabled: true,
            auto_detect: true,
            tx_bytes: 0,
            rx_bytes: 0,
        }
    }
}

impl TunnelState {
    pub fn to_json(&self) -> String {
        format!(
            "{{\"tunnel_up\":{},\"adapter_name\":\"{}\",\"adapter_ip\":\"{}\",\"chip\":\"{}\",\"country_code\":\"{}\",\"band_ghz\":{},\"channel\":{},\"channel_width\":{},\"tx_power_dbm\":{},\"applied_tx_power_dbm\":{},\"max_reg_power_dbm\":{},\"nss\":{},\"aspm_enabled\":{},\"power_save\":{},\"monitor_mode\":{},\"eht_mlo_enabled\":{},\"auto_detect\":{},\"tx_bytes\":{},\"rx_bytes\":{}}}",
            self.tunnel_up,
            self.adapter_name,
            self.adapter_ip,
            self.chip,
            self.country_code,
            self.band_ghz,
            self.channel,
            self.channel_width,
            self.tx_power_dbm,
            self.applied_tx_power_dbm,
            self.max_reg_power_dbm,
            self.nss,
            self.aspm_enabled,
            self.power_save,
            self.monitor_mode,
            self.eht_mlo_enabled,
            self.auto_detect,
            self.tx_bytes,
            self.rx_bytes
        )
    }

    pub fn run_autodetect(&mut self) {
        self.auto_detect = true;
        self.country_code = detect_system_country_code();
        self.band_ghz = 5;
        self.channel = 36;
        self.channel_width = if self.chip == "MT7925" { 160 } else { 80 };
        self.aspm_enabled = false;
        self.power_save = false;
        self.max_reg_power_dbm = regulatory_max_power_dbm(&self.country_code, self.band_ghz);
        self.tx_power_dbm = self.max_reg_power_dbm;
        self.applied_tx_power_dbm = self.max_reg_power_dbm;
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
    if let Some(v) = parse_bool_field(body, "auto_detect") {
        state.auto_detect = v;
    }

    state.max_reg_power_dbm = regulatory_max_power_dbm(&state.country_code, state.band_ghz);
    state.applied_tx_power_dbm = state.tx_power_dbm.min(state.max_reg_power_dbm);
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
        } else if first_line.starts_with("POST /autodetect") {
            st.run_autodetect();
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
    fn updates_settings_and_clamps_to_reg_max() {
        let mut st = TunnelState::default();
        apply_json_patch(
            &mut st,
            r#"{"country_code":"de","band_ghz":6,"channel":37,"tx_power_dbm":30,"aspm_enabled":false}"#,
        );
        assert_eq!(st.country_code, "DE");
        assert_eq!(st.band_ghz, 6);
        assert_eq!(st.channel, 37);
        assert_eq!(st.max_reg_power_dbm, 23);
        assert_eq!(st.applied_tx_power_dbm, 23);
        assert!(!st.aspm_enabled);
    }

    #[test]
    fn autodetect_sets_valid_country() {
        let mut st = TunnelState::default();
        st.run_autodetect();
        assert_eq!(st.country_code.len(), 2);
        assert_eq!(st.applied_tx_power_dbm, st.max_reg_power_dbm);
    }
}
