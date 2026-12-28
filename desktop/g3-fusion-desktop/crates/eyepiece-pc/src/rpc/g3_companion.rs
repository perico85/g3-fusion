//! Wireless G3 Fusion Companion integration for DJI Goggles 3:
//! - UDP `:4176` auto-discovery (`G3CAST?` -> `G3CAST! <stream_port> <http_port> <name>`)
//!   plus a direct HTTP fallback probe on `192.168.4.1:4178` (Goggles 3 5 GHz hotspot)
//!   in case Windows Firewall blocks UDP broadcast responses.
//! - Read-only HTTP `:4178` proxy for live goggles telemetry (`/api/info`),
//!   microSD DVR listing (`/api/dvr`), and streamed clip download (`/api/dvr/<id>`).
//!
//! Zero extra crate dependencies: uses `std::net` inside `tokio::task::spawn_blocking`
//! and `futures_util::stream::unfold` for bounded-memory downloads.
//!
//! SPDX-License-Identifier: AGPL-3.0-or-later

use serde::Serialize;
use serde_json::Value as Json;
use std::collections::HashMap;
use std::io::{Read, Write};
use std::net::{Ipv4Addr, SocketAddr, SocketAddrV4, TcpStream, UdpSocket};
use std::time::{Duration, Instant};

pub const G3_CAST_UDP_PORT: u16 = 4176;
pub const G3_CAST_STREAM_PORT: u16 = 4175;
pub const G3_CAST_HTTP_PORT: u16 = 4178;
pub const G3_HOTSPOT_IP: Ipv4Addr = Ipv4Addr::new(192, 168, 4, 1);

const MAX_JSON_BYTES: usize = 512 * 1024;
const MAX_HEADER_BYTES: usize = 8 * 1024;

#[derive(Debug, Clone, Serialize, PartialEq, Eq)]
pub struct DiscoveredGoggles {
    pub name: String,
    pub ip: String,
    pub stream_port: u16,
    pub http_port: u16,
    pub host_port: String,
    pub source: String,
}

/// Parses a `G3CAST! <stream_port> <http_port> <name>` UDP discovery response.
pub fn parse_discovery_reply(raw: &str, ip: Ipv4Addr) -> Option<DiscoveredGoggles> {
    let trimmed = raw.trim();
    let rest = trimmed.strip_prefix("G3CAST!")?.trim();
    let mut parts = rest.splitn(3, char::is_whitespace);
    let stream_port: u16 = parts.next()?.parse().ok()?;
    let http_port: u16 = parts.next()?.parse().ok()?;
    if stream_port == 0 || http_port == 0 {
        return None;
    }
    let name = parts
        .next()
        .map(str::trim)
        .filter(|s| !s.is_empty())
        .unwrap_or("DJI Goggles 3")
        .to_string();
    Some(DiscoveredGoggles {
        name,
        ip: ip.to_string(),
        stream_port,
        http_port,
        host_port: format!("{ip}:{stream_port}"),
        source: "udp".into(),
    })
}

/// Validates that `host` is a private LAN IPv4 address (RFC1918, e.g. Goggles 3 hotspot
/// `192.168.4.1` or home Wi-Fi) and `port` is an unprivileged port (>= 1024).
pub fn validate_ipv4_port(host: &str, port: Option<u16>, default_port: u16) -> Result<SocketAddr, String> {
    let ip: Ipv4Addr = host
        .trim()
        .parse()
        .map_err(|_| "invalid IPv4 address (expected e.g. 192.168.4.1)".to_string())?;
    if !ip.is_private() {
        return Err("host must be a private local-network IPv4 address (e.g. 192.168.4.1)".into());
    }
    let port = port.unwrap_or(default_port);
    if port < 1024 {
        return Err("port must be between 1024 and 65535".into());
    }
    Ok(SocketAddr::V4(SocketAddrV4::new(ip, port)))
}

/// Discovers DJI Goggles 3 running G3 Fusion Remote Display (`pcdisplay_bridge -p 4175 -A`)
/// over Wi-Fi 5 GHz (Goggles hotspot `192.168.4.1` or shared LAN).
pub fn discover_wireless_goggles() -> Vec<DiscoveredGoggles> {
    let mut found: HashMap<Ipv4Addr, DiscoveredGoggles> = HashMap::new();

    if let Ok(sock) = UdpSocket::bind("0.0.0.0:0") {
        let _ = sock.set_broadcast(true);
        let _ = sock.set_read_timeout(Some(Duration::from_millis(80)));
        let targets = [
            SocketAddrV4::new(Ipv4Addr::BROADCAST, G3_CAST_UDP_PORT),
            SocketAddrV4::new(G3_HOTSPOT_IP, G3_CAST_UDP_PORT),
            SocketAddrV4::new(Ipv4Addr::new(192, 168, 4, 255), G3_CAST_UDP_PORT),
        ];
        for target in &targets {
            let _ = sock.send_to(b"G3CAST?", *target);
        }
        let start = Instant::now();
        let mut retried = false;
        let mut buf = [0u8; 256];
        while start.elapsed() < Duration::from_millis(450) {
            if !retried && start.elapsed() >= Duration::from_millis(140) {
                retried = true;
                for target in &targets {
                    let _ = sock.send_to(b"G3CAST?", *target);
                }
            }
            match sock.recv_from(&mut buf) {
                Ok((n, SocketAddr::V4(from))) => {
                    if let Ok(text) = std::str::from_utf8(&buf[..n]) {
                        if let Some(dev) = parse_discovery_reply(text, *from.ip()) {
                            found.entry(*from.ip()).or_insert(dev);
                        }
                    }
                }
                Ok(_) => {}
                Err(_) => continue,
            }
        }
    }

    // Fallback direct HTTP probe on the Goggles 3 hotspot IP (handles restrictive Windows Firewalls)
    if !found.contains_key(&G3_HOTSPOT_IP) {
        let addr = SocketAddr::V4(SocketAddrV4::new(G3_HOTSPOT_IP, G3_CAST_HTTP_PORT));
        if let Ok(info) = http_get_json(addr, "/api/info", Duration::from_millis(450)) {
            let stream_port = info
                .get("stream_port")
                .and_then(|v| v.as_u64())
                .and_then(|v| u16::try_from(v).ok())
                .filter(|&p| p >= 1024)
                .unwrap_or(G3_CAST_STREAM_PORT);
            let http_port = info
                .get("http_port")
                .and_then(|v| v.as_u64())
                .and_then(|v| u16::try_from(v).ok())
                .filter(|&p| p >= 1024)
                .unwrap_or(G3_CAST_HTTP_PORT);
            let name = info
                .get("model")
                .and_then(|v| v.as_str())
                .unwrap_or("DJI Goggles 3")
                .to_string();
            found.insert(
                G3_HOTSPOT_IP,
                DiscoveredGoggles {
                    name,
                    ip: G3_HOTSPOT_IP.to_string(),
                    stream_port,
                    http_port,
                    host_port: format!("{G3_HOTSPOT_IP}:{stream_port}"),
                    source: "hotspot-probe".into(),
                },
            );
        }
    }

    let mut list: Vec<DiscoveredGoggles> = found.into_values().collect();
    list.sort_by(|a, b| a.ip.cmp(&b.ip));
    list
}

fn find_header_end(buf: &[u8]) -> Option<usize> {
    buf.windows(4).position(|w| w == b"\r\n\r\n").map(|p| p + 4)
}

fn parse_status_code(header_text: &str) -> Result<u16, String> {
    let first = header_text.lines().next().ok_or("empty HTTP response")?;
    let code = first
        .split_whitespace()
        .nth(1)
        .ok_or("malformed HTTP status line")?
        .parse::<u16>()
        .map_err(|_| "invalid HTTP status code".to_string())?;
    Ok(code)
}

/// Sanitizes a downloaded DVR clip filename so it never injects headers or path separators.
pub fn sanitize_filename(raw: &str, fallback_id: u32) -> String {
    let cleaned: String = raw
        .chars()
        .filter(|c| c.is_ascii_alphanumeric() || matches!(c, '.' | '_' | '-'))
        .take(128)
        .collect();
    if cleaned.is_empty() || cleaned.starts_with('.') {
        format!("G3_DVR_{fallback_id}.mp4")
    } else {
        cleaned
    }
}

fn extract_headers(header_text: &str, clip_id: u32) -> (Option<u64>, String) {
    let mut content_length = None;
    let mut filename = format!("G3_DVR_{clip_id}.mp4");
    for line in header_text.lines().skip(1) {
        if let Some((k, v)) = line.split_once(':') {
            let key = k.trim().to_ascii_lowercase();
            let val = v.trim();
            if key == "content-length" {
                content_length = val.parse::<u64>().ok();
            } else if key == "content-disposition" {
                if let Some((_, rest)) = val.split_once("filename=") {
                    let raw = rest.trim().trim_matches('"');
                    filename = sanitize_filename(raw, clip_id);
                }
            }
        }
    }
    (content_length, filename)
}

/// Issues a simple HTTP/1.1 GET against the Goggles 3 companion HTTP server and parses the JSON body.
pub fn http_get_json(addr: SocketAddr, path: &str, timeout: Duration) -> Result<Json, String> {
    let mut stream = TcpStream::connect_timeout(&addr, timeout)
        .map_err(|e| format!("cannot reach Goggles 3 companion at {addr}: {e}"))?;
    let _ = stream.set_read_timeout(Some(timeout));
    let _ = stream.set_write_timeout(Some(timeout));

    let req = format!("GET {path} HTTP/1.1\r\nHost: {}\r\nConnection: close\r\n\r\n", addr.ip());
    stream
        .write_all(req.as_bytes())
        .map_err(|e| format!("write to {addr} failed: {e}"))?;

    let mut raw = Vec::with_capacity(4096);
    let mut buf = [0u8; 4096];
    loop {
        match stream.read(&mut buf) {
            Ok(0) => break,
            Ok(n) => {
                if raw.len() + n > MAX_JSON_BYTES {
                    return Err("companion response too large".into());
                }
                raw.extend_from_slice(&buf[..n]);
            }
            Err(e) if e.kind() == std::io::ErrorKind::Interrupted => continue,
            Err(e) => return Err(format!("read from {addr} failed: {e}")),
        }
    }

    let hdr_end = find_header_end(&raw).ok_or("incomplete HTTP response from goggles")?;
    let header_text = std::str::from_utf8(&raw[..hdr_end]).map_err(|_| "invalid HTTP headers")?;
    let status = parse_status_code(header_text)?;
    if status != 200 {
        return Err(format!("goggles companion returned HTTP {status}"));
    }
    serde_json::from_slice(&raw[hdr_end..]).map_err(|e| format!("invalid JSON from goggles: {e}"))
}

pub struct OpenDvrStream {
    pub filename: String,
    pub content_length: Option<u64>,
    pub initial_bytes: Vec<u8>,
    pub stream: TcpStream,
}

/// Opens a streaming HTTP download for `/api/dvr/<clip_id>` on the Goggles 3 companion server.
pub fn open_dvr_stream(addr: SocketAddr, clip_id: u32) -> Result<OpenDvrStream, String> {
    let mut stream = TcpStream::connect_timeout(&addr, Duration::from_secs(3))
        .map_err(|e| format!("cannot reach Goggles 3 DVR server at {addr}: {e}"))?;
    let _ = stream.set_read_timeout(Some(Duration::from_secs(10)));
    let _ = stream.set_write_timeout(Some(Duration::from_secs(5)));

    let req = format!(
        "GET /api/dvr/{clip_id} HTTP/1.1\r\nHost: {}\r\nConnection: close\r\n\r\n",
        addr.ip()
    );
    stream
        .write_all(req.as_bytes())
        .map_err(|e| format!("DVR request write failed: {e}"))?;

    let mut header_buf = Vec::with_capacity(1024);
    let mut tmp = [0u8; 2048];
    let hdr_end = loop {
        let n = match stream.read(&mut tmp) {
            Ok(n) => n,
            Err(e) if e.kind() == std::io::ErrorKind::Interrupted => continue,
            Err(e) => return Err(format!("DVR header read failed: {e}")),
        };
        if n == 0 {
            return Err("goggles closed connection before HTTP headers".into());
        }
        header_buf.extend_from_slice(&tmp[..n]);
        if let Some(end) = find_header_end(&header_buf) {
            break end;
        }
        if header_buf.len() > MAX_HEADER_BYTES {
            return Err("goggles HTTP headers too large".into());
        }
    };

    let header_text =
        std::str::from_utf8(&header_buf[..hdr_end]).map_err(|_| "invalid HTTP headers from goggles")?;
    let status = parse_status_code(header_text)?;
    if status != 200 {
        return Err(format!("DVR clip not available (HTTP {status})"));
    }
    let (content_length, filename) = extract_headers(header_text, clip_id);
    let initial_bytes = header_buf[hdr_end..].to_vec();

    Ok(OpenDvrStream {
        filename,
        content_length,
        initial_bytes,
        stream,
    })
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::net::TcpListener;
    use std::thread;

    #[test]
    fn parses_g3cast_discovery_reply() {
        let ip = Ipv4Addr::new(192, 168, 4, 1);
        let parsed = parse_discovery_reply("G3CAST! 4175 4178 Goggles3\n", ip).unwrap();
        assert_eq!(parsed.name, "Goggles3");
        assert_eq!(parsed.ip, "192.168.4.1");
        assert_eq!(parsed.stream_port, 4175);
        assert_eq!(parsed.http_port, 4178);
        assert_eq!(parsed.host_port, "192.168.4.1:4175");
        assert!(parse_discovery_reply("HELLO 4175 4178", ip).is_none());
        assert!(parse_discovery_reply("G3CAST! 0 4178 Goggles3", ip).is_none());
    }

    #[test]
    fn validates_ipv4_and_ports_strictly() {
        assert_eq!(
            validate_ipv4_port("192.168.4.1", None, G3_CAST_HTTP_PORT).unwrap(),
            SocketAddr::from(([192, 168, 4, 1], 4178))
        );
        assert_eq!(
            validate_ipv4_port("10.0.0.42", Some(4178), G3_CAST_HTTP_PORT).unwrap(),
            SocketAddr::from(([10, 0, 0, 42], 4178))
        );
        assert!(validate_ipv4_port("127.0.0.1", Some(4178), 4178).is_err());
        assert!(validate_ipv4_port("169.254.169.254", Some(4178), 4178).is_err());
        assert!(validate_ipv4_port("8.8.8.8", Some(4178), 4178).is_err());
        assert!(validate_ipv4_port("example.com", Some(4178), 4178).is_err());
        assert!(validate_ipv4_port("192.168.4.1", Some(80), 4178).is_err());
        assert!(validate_ipv4_port("192.168.4.1\r\nX: y", Some(4178), 4178).is_err());
    }

    #[test]
    fn sanitizes_dvr_filenames() {
        assert_eq!(sanitize_filename("DJI_0042.MP4", 0), "DJI_0042.MP4");
        assert_eq!(sanitize_filename("../../etc/passwd", 3), "G3_DVR_3.mp4");
        assert_eq!(sanitize_filename("clip\"\r\nX.mov", 1), "clipX.mov");
    }

    #[test]
    fn fetches_json_and_streams_dvr_from_mock_companion() {
        let listener = TcpListener::bind("127.0.0.1:0").unwrap();
        let addr = listener.local_addr().unwrap();
        let server = thread::spawn(move || {
            for _ in 0..2 {
                let (mut conn, _) = listener.accept().unwrap();
                let mut req = [0u8; 512];
                let n = conn.read(&mut req).unwrap();
                let req_str = std::str::from_utf8(&req[..n]).unwrap();
                if req_str.starts_with("GET /api/info ") {
                    let body = r#"{"model":"DJI Goggles 3","battery":84,"cpu_c":41,"sd_free_mb":12000}"#;
                    let resp = format!(
                        "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: {}\r\nConnection: close\r\n\r\n{}",
                        body.len(),
                        body
                    );
                    conn.write_all(resp.as_bytes()).unwrap();
                } else if req_str.starts_with("GET /api/dvr/0 ") {
                    let payload = b"FAKE-MP4-BYTES-123456";
                    let resp = format!(
                        "HTTP/1.1 200 OK\r\nContent-Type: video/mp4\r\nContent-Length: {}\r\nContent-Disposition: attachment; filename=\"DJI_0001.MP4\"\r\nConnection: close\r\n\r\n",
                        payload.len()
                    );
                    conn.write_all(resp.as_bytes()).unwrap();
                    conn.write_all(payload).unwrap();
                }
            }
        });

        let info = http_get_json(addr, "/api/info", Duration::from_secs(2)).unwrap();
        assert_eq!(info["battery"], 84);
        assert_eq!(info["model"], "DJI Goggles 3");

        let mut dvr = open_dvr_stream(addr, 0).unwrap();
        assert_eq!(dvr.filename, "DJI_0001.MP4");
        assert_eq!(dvr.content_length, Some(21));
        let mut all = dvr.initial_bytes;
        dvr.stream.read_to_end(&mut all).unwrap();
        assert_eq!(&all, b"FAKE-MP4-BYTES-123456");

        server.join().unwrap();
    }
}
