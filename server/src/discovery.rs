use crate::{
    emit,
    session::{Invite, LAN_TOKEN, Room, name_ok, random},
    wire::Bucket,
};
use anyhow::{Result, ensure};
use if_addrs::{IfAddr, Ifv4Addr};
use serde::{Deserialize, Serialize};
use serde_json::json;
use std::{
    io::{self, Read},
    net::{IpAddr, Ipv4Addr, SocketAddr, UdpSocket as StdSocket},
    time::{Duration, Instant},
};
use tokio::{net::UdpSocket, sync::oneshot, time::interval};

const PORT: u16 = 35784;
const PREFIX: &[u8] = b"MFLD1.";
const NONCE_LEN: usize = 16;
const TARGET_OFFSET: usize = PREFIX.len() + NONCE_LEN;
const MAX_REPLY: usize = 1200;
const QUERY_SIZE: usize = 256;
pub const MAX_DATAGRAM: usize = 65536;

#[derive(Clone, Copy)]
pub struct Scope {
    ip: Ipv4Addr,
    mask: Ipv4Addr,
}

impl Scope {
    fn new(adapter: &Adapter) -> Self {
        Self {
            ip: adapter.address.ip,
            mask: adapter.address.netmask,
        }
    }

    pub fn allows(self, local: Option<IpAddr>, peer: IpAddr) -> bool {
        local == Some(self.ip.into()) && self.contains(peer)
    }

    fn contains(self, other: IpAddr) -> bool {
        matches!(other, IpAddr::V4(ip) if same_subnet(self.ip, ip, self.mask))
    }
}

fn same_subnet(local: Ipv4Addr, peer: Ipv4Addr, mask: Ipv4Addr) -> bool {
    !peer.is_unspecified()
        && !peer.is_broadcast()
        && !peer.is_multicast()
        && peer.is_loopback() == local.is_loopback()
        && (u32::from(local) & u32::from(mask)) == (u32::from(peer) & u32::from(mask))
}

struct Adapter {
    address: Ifv4Addr,
    discovery: bool,
}

fn adapters() -> Vec<Adapter> {
    let mut addresses = vec![Adapter {
        address: Ifv4Addr {
            ip: Ipv4Addr::LOCALHOST,
            netmask: Ipv4Addr::new(255, 0, 0, 0),
            prefixlen: 8,
            broadcast: None,
        },
        discovery: true,
    }];
    for adapter in if_addrs::get_if_addrs().unwrap_or_default() {
        if addresses.len() == 16 {
            break;
        }
        if let IfAddr::V4(address) = adapter.addr
            && adapter.oper_status == if_addrs::IfOperStatus::Up
            && !address.ip.is_loopback()
            && !address.ip.is_unspecified()
            && !address.ip.is_multicast()
            && !address.ip.is_broadcast()
            && !addresses.iter().any(|other| other.address.ip == address.ip)
        {
            let name = adapter.name.to_ascii_lowercase();
            // These virtual adapters use otherwise public-looking IPv4 blocks.
            let virtual_lan = match address.ip.octets()[0] {
                25 => name.contains("hamachi"),
                26 => name.contains("radmin"),
                _ => false,
            };
            let discovery = address.prefixlen != 0
                && (address.ip.is_private() || address.ip.is_link_local() || virtual_lan);
            addresses.push(Adapter { address, discovery });
        }
    }
    addresses
}

#[derive(Serialize, Deserialize)]
#[serde(deny_unknown_fields)]
struct Entry {
    title: String,
    players: u8,
    capacity: u8,
    invite: Invite,
}

pub struct Listener {
    pub socket: UdpSocket,
    pub scopes: Vec<Scope>,
    budget: Bucket,
}

impl Listener {
    pub async fn open(ip: IpAddr) -> Result<Self> {
        let scopes: Vec<_> = adapters()
            .iter()
            .filter(|adapter| {
                adapter.discovery && (ip.is_unspecified() || ip == IpAddr::V4(adapter.address.ip))
            })
            .map(Scope::new)
            .collect();
        ensure!(!scopes.is_empty(), "no local discovery interface");
        let socket = UdpSocket::bind((Ipv4Addr::UNSPECIFIED, PORT))
            .await
            .map_err(|_| anyhow::anyhow!("discovery port unavailable"))?;
        Ok(Self {
            socket,
            scopes,
            budget: Bucket::new(24, 24),
        })
    }

    pub fn response(&mut self, probe: &[u8], peer: SocketAddr, room: &mut Room) -> Option<Vec<u8>> {
        if probe.len() != QUERY_SIZE || !probe.starts_with(PREFIX) {
            return None;
        }
        // Broadcast probes get only waiting rooms. Direct probes identify the
        // destination IP and can return a full or racing room for admission feedback.
        let target =
            Ipv4Addr::from(<[u8; 4]>::try_from(&probe[TARGET_OFFSET..TARGET_OFFSET + 4]).ok()?);
        let scope = self
            .scopes
            .iter()
            .filter(|scope| {
                (target.is_unspecified() || target == scope.ip) && scope.contains(peer.ip())
            })
            .max_by_key(|scope| u32::from(scope.mask).count_ones())?;
        if !self.budget.allow() {
            return None;
        }
        room.sweep();
        let used = room.seats.iter().flatten().count();
        let lobby = room.lobby.as_ref()?;
        if target.is_unspecified()
            && (room.active || lobby.current_match.is_some() || used == room.seats.len())
        {
            return None;
        }
        let mut invite = room.invite.clone();
        // Only the source-scoped admission marker and public certificate go on the LAN.
        invite.token = LAN_TOKEN.into();
        invite.address.set_ip(scope.ip.into());
        let entry = Entry {
            title: room.title.clone(),
            players: (used + 1) as u8,
            capacity: (room.seats.len() + 1) as u8,
            invite,
        };
        let mut reply = probe.to_vec();
        serde_json::to_writer(&mut reply, &entry).ok()?;
        (reply.len() <= MAX_REPLY).then_some(reply)
    }
}

pub async fn receive(
    listener: &Option<Listener>,
    buffer: &mut [u8],
) -> io::Result<(usize, SocketAddr)> {
    match listener {
        Some(listener) => listener.socket.recv_from(buffer).await,
        None => std::future::pending().await,
    }
}

struct BrowserSocket {
    socket: StdSocket,
    scope: Scope,
    broadcast: Option<Ipv4Addr>,
}

impl BrowserSocket {
    fn open(addr: Ifv4Addr) -> io::Result<Self> {
        let socket = StdSocket::bind((addr.ip, 0))?;
        socket.set_nonblocking(true)?;
        socket.set_broadcast(true)?;
        Ok(Self {
            socket,
            scope: Scope {
                ip: addr.ip,
                mask: addr.netmask,
            },
            broadcast: addr.broadcast,
        })
    }

    fn probe(&self, query: &[u8]) {
        let _ = self.socket.send_to(query, (self.scope.ip, PORT));
        if let Some(broadcast) = self.broadcast {
            let _ = self.socket.send_to(query, (broadcast, PORT));
        }
    }

    fn poll(&self, query: &[u8]) {
        let mut buffer = [0; MAX_REPLY + 1];
        for _ in 0..16 {
            let Ok((size, peer)) = self.socket.recv_from(&mut buffer) else {
                break;
            };
            if peer.port() != PORT || !self.scope.contains(peer.ip()) {
                continue;
            }
            if let Ok(entry) = parse_entry(query, &buffer[..size], peer.ip())
                && entry.invite.flexible
                && entry.players < entry.capacity
            {
                emit(json!({
                    "event":"lan_room", "title":entry.title, "players":entry.players,
                    "capacity":entry.capacity, "locked":entry.invite.locked,
                    "ip":peer.ip(), "id":entry.invite.room,
                }));
            }
        }
    }
}

fn parse_entry(query: &[u8], packet: &[u8], source: IpAddr) -> Result<Entry> {
    ensure!(
        packet.len() <= MAX_REPLY && packet.starts_with(query),
        "invalid response"
    );
    let entry: Entry = serde_json::from_slice(&packet[query.len()..])?;
    ensure!(
        entry.invite.address.ip() == source
            && entry.invite.token == LAN_TOKEN
            && entry.invite.drivers <= entry.capacity
            && (2..=4).contains(&entry.capacity)
            && (1..=entry.capacity).contains(&entry.players)
            && name_ok(&entry.title),
        "invalid room"
    );
    Invite::parse(&entry.invite.code())?;
    Ok(entry)
}

fn query() -> [u8; QUERY_SIZE] {
    let mut query = [0; QUERY_SIZE];
    query[..PREFIX.len()].copy_from_slice(PREFIX);
    query[PREFIX.len()..TARGET_OFFSET].copy_from_slice(random::<12>().as_bytes());
    query
}

pub async fn lookup(ip: Ipv4Addr, room_id: &str) -> Result<Invite> {
    ensure!(
        !ip.is_unspecified() && !ip.is_broadcast() && !ip.is_multicast(),
        "no room at that IP"
    );
    let socket = UdpSocket::bind((Ipv4Addr::UNSPECIFIED, 0)).await?;
    socket
        .connect((ip, PORT))
        .await
        .map_err(|_| anyhow::anyhow!("no room at that IP"))?;
    let mut probe = query();
    probe[TARGET_OFFSET..TARGET_OFFSET + 4].copy_from_slice(&ip.octets());
    let mut buffer = [0; MAX_REPLY + 1];
    for _ in 0..3 {
        socket
            .send(&probe)
            .await
            .map_err(|_| anyhow::anyhow!("no room at that IP"))?;
        if let Ok(Ok(size)) =
            tokio::time::timeout(Duration::from_millis(750), socket.recv(&mut buffer)).await
            && let Ok(entry) = parse_entry(&probe, &buffer[..size], ip.into())
        {
            ensure!(
                room_id.is_empty() || room_id == entry.invite.room,
                "room changed"
            );
            return Ok(entry.invite);
        }
    }
    anyhow::bail!("no room at that IP")
}

pub async fn browse() -> Result<()> {
    let (quit, mut stop) = oneshot::channel();
    std::thread::spawn(move || {
        let mut byte = [0; 1];
        let _ = io::stdin().read(&mut byte);
        let _ = quit.send(());
    });
    let mut sockets = Vec::<BrowserSocket>::new();
    let mut timer = interval(Duration::from_millis(50));
    let mut probe_at = Instant::now();
    let mut interfaces_at = probe_at;
    let mut probe = [0; QUERY_SIZE];
    loop {
        tokio::select! {
            _ = &mut stop => return Ok(()),
            _ = timer.tick() => {
                let now = Instant::now();
                if now >= interfaces_at {
                    let adapters = adapters();
                    sockets = adapters.into_iter().filter(|adapter| adapter.discovery)
                        .filter_map(|adapter| BrowserSocket::open(adapter.address).ok()).collect();
                    interfaces_at = now + Duration::from_secs(5);
                    probe_at = now;
                }
                if now >= probe_at {
                    probe = query();
                    for socket in &sockets { socket.probe(&probe); }
                    probe_at = now + Duration::from_millis(850);
                }
                for socket in &sockets { socket.poll(&probe); }
            }
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn local_room_checks_both_the_destination_interface_and_peer_subnet() {
        let local = Ipv4Addr::new(192, 168, 40, 2);
        let scope = Scope {
            ip: local,
            mask: Ipv4Addr::new(255, 255, 255, 0),
        };
        let neighbour = Ipv4Addr::new(192, 168, 40, 5);
        let other_adapter = Ipv4Addr::new(192, 168, 40, 3);
        let outside = Ipv4Addr::new(192, 168, 41, 5);
        assert!(scope.allows(Some(local.into()), neighbour.into()));
        assert!(!scope.allows(Some(other_adapter.into()), neighbour.into()));
        assert!(!scope.allows(Some(local.into()), outside.into()));
        assert!(!scope.allows(None, neighbour.into()));
    }
}
