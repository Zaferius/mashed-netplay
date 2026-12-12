//! RFC 8489 Binding on the same local UDP socket used by QUIC.
use anyhow::{Result, bail, ensure};
use std::{
    net::{IpAddr, Ipv4Addr, Ipv6Addr, SocketAddr, UdpSocket},
    time::{Duration, Instant},
};

const COOKIE: [u8; 4] = 0x2112_a442u32.to_be_bytes();

pub fn observe(socket: &UdpSocket, server: SocketAddr) -> Result<SocketAddr> {
    let mut request = [0; 20];
    request[..2].copy_from_slice(&1u16.to_be_bytes());
    request[4..8].copy_from_slice(&COOKIE);
    getrandom::fill(&mut request[8..]).map_err(anyhow::Error::msg)?;
    let result = exchange(socket, server, request);
    socket.set_read_timeout(None)?;
    result
}

fn exchange(socket: &UdpSocket, server: SocketAddr, request: [u8; 20]) -> Result<SocketAddr> {
    let mut response = [0; 1501];
    for milliseconds in [500, 1000] {
        socket.send_to(&request, server)?;
        let until = Instant::now() + Duration::from_millis(milliseconds);
        while let Some(left) = until
            .checked_duration_since(Instant::now())
            .filter(|d| !d.is_zero())
        {
            socket.set_read_timeout(Some(left))?;
            match socket.recv_from(&mut response) {
                Ok((size, source)) if source == server => {
                    if let Some(address) = decode(&response[..size], &request[4..]) {
                        return Ok(address);
                    }
                }
                Ok(_) => {}
                Err(err)
                    if matches!(
                        err.kind(),
                        std::io::ErrorKind::TimedOut | std::io::ErrorKind::WouldBlock
                    ) =>
                {
                    break;
                }
                Err(err) => return Err(err.into()),
            }
        }
    }
    bail!("STUN observation unavailable")
}

fn decode(response: &[u8], cookie_and_id: &[u8]) -> Option<SocketAddr> {
    if !(20..=1500).contains(&response.len())
        || response[..2] != [1, 1]
        || &response[4..20] != cookie_and_id
    {
        return None;
    }
    let length = u16::from_be_bytes(response[2..4].try_into().ok()?) as usize;
    if length + 20 != response.len() || !length.is_multiple_of(4) {
        return None;
    }
    let mut address = None;
    let mut attrs = &response[20..];
    while !attrs.is_empty() {
        let kind = u16::from_be_bytes(attrs.get(..2)?.try_into().ok()?);
        let size = u16::from_be_bytes(attrs.get(2..4)?.try_into().ok()?) as usize;
        let bytes = attrs.get(4..4 + size)?;
        attrs = attrs.get(4 + size.next_multiple_of(4)..)?;
        if kind != 0x20 {
            continue;
        }
        if address.is_some() || bytes.len() < 8 || bytes[0] != 0 {
            return None;
        }
        let port = u16::from_be_bytes(bytes[2..4].try_into().ok()?) ^ 0x2112;
        let mut ip = [0u8; 16];
        for (i, value) in bytes[4..].iter().enumerate() {
            *ip.get_mut(i)? = *value ^ cookie_and_id[i];
        }
        let ip = match (bytes[1], size) {
            (1, 8) => IpAddr::V4(Ipv4Addr::from(<[u8; 4]>::try_from(&ip[..4]).ok()?)),
            (2, 20) => IpAddr::V6(Ipv6Addr::from(ip)),
            _ => return None,
        };
        if !valid_endpoint(SocketAddr::new(ip, port)) {
            return None;
        }
        address = Some(SocketAddr::new(ip, port));
    }
    address
}

pub fn valid_endpoint(addr: SocketAddr) -> bool {
    let ip = addr.ip();
    addr.port() != 0
        && !ip.is_unspecified()
        && !ip.is_multicast()
        && !matches!(ip, IpAddr::V4(v4) if v4.is_broadcast())
}

pub fn check_server(bind: SocketAddr, server: Option<SocketAddr>) -> Result<()> {
    if let Some(server) = server {
        ensure!(
            valid_endpoint(server) && bind.is_ipv4() == server.is_ipv4(),
            "invalid STUN endpoint"
        );
        ensure!(
            bind.ip().is_loopback() == server.ip().is_loopback(),
            "STUN endpoint scope mismatch"
        );
    }
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn requires_matching_transaction_and_exact_length() {
        let mut response = [
            1, 1, 0, 12, 0x21, 0x12, 0xa4, 0x42, 0xa, 0xb, 0xc, 0xd, 0xe, 0xf, 1, 2, 3, 4, 5, 6, 0,
            0x20, 0, 8, 0, 1, 0xa1, 0x47, 0xea, 0x12, 0xd5, 0x54,
        ];
        let id = response[4..20].to_vec();
        assert_eq!(
            decode(&response, &id),
            Some("203.0.113.22:32853".parse().unwrap())
        );
        assert!(decode(&response[0..31], &id).is_none());
        response[19] ^= 1;
        assert!(decode(&response, &id).is_none());
    }
}
