// SPDX-License-Identifier: MIT
// IPv4/IPv6 packet inspector & stats for bridging Wintun <-> mt76_win_engine.

#[derive(Debug, Clone, PartialEq, Eq)]
pub struct IpPacketSummary {
    pub version: u8,
    pub protocol: u8,
    pub length: usize,
}

pub fn inspect_ip_packet(pkt: &[u8]) -> Option<IpPacketSummary> {
    if pkt.is_empty() {
        return None;
    }
    let version = pkt[0] >> 4;
    match version {
        4 if pkt.len() >= 20 => {
            let total_len = u16::from_be_bytes([pkt[2], pkt[3]]) as usize;
            Some(IpPacketSummary {
                version: 4,
                protocol: pkt[9],
                length: total_len.min(pkt.len()),
            })
        }
        6 if pkt.len() >= 40 => {
            let payload_len = u16::from_be_bytes([pkt[4], pkt[5]]) as usize;
            Some(IpPacketSummary {
                version: 6,
                protocol: pkt[6],
                length: (40 + payload_len).min(pkt.len()),
            })
        }
        _ => None,
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn parses_ipv4_packet() {
        let mut pkt = vec![0u8; 20];
        pkt[0] = 0x45; // IPv4, IHL=5
        pkt[2..4].copy_from_slice(&20u16.to_be_bytes());
        pkt[9] = 6; // TCP
        let s = inspect_ip_packet(&pkt).expect("valid ipv4");
        assert_eq!(s.version, 4);
        assert_eq!(s.protocol, 6);
        assert_eq!(s.length, 20);
    }

    #[test]
    fn rejects_short_packet() {
        assert_eq!(inspect_ip_packet(&[0x45, 0x00]), None);
    }
}
