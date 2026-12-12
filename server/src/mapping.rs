//! Short-lived UDP leases on the selected local IPv4 gateway.
use anyhow::{Context, Result, bail, ensure};
use igd_next::{Gateway, GatewayIpVersion, PortMappingProtocol::UDP, SearchOptions};
use serde::Serialize;
use std::{
    io,
    net::{IpAddr, Ipv4Addr, SocketAddr, SocketAddrV4, UdpSocket},
    sync::mpsc::{self, RecvTimeoutError, Sender},
    time::{Duration, Instant},
};
use tokio::{sync::watch, task::JoinHandle};

const LEASE_SECONDS: u32 = 120;

#[derive(Clone, Copy, Debug, Serialize)]
#[serde(rename_all = "snake_case")]
pub enum Method {
    Auto,
    Pcp,
    NatPmp,
    Upnp,
}

impl Method {
    pub fn parse(value: &str) -> Result<Self> {
        match value {
            "auto" => Ok(Self::Auto),
            "pcp" => Ok(Self::Pcp),
            "nat-pmp" => Ok(Self::NatPmp),
            "upnp" => Ok(Self::Upnp),
            _ => bail!("unknown mapping method"),
        }
    }
}

#[derive(Clone, Debug, Serialize)]
pub struct State {
    pub status: &'static str,
    pub method: Option<Method>,
    pub endpoint: Option<SocketAddr>,
    pub gateway_wan: Option<IpAddr>,
    pub lifetime_seconds: Option<u32>,
    pub attempts: Vec<Attempt>,
}

#[derive(Clone, Debug, Serialize)]
pub struct Attempt {
    method: Method,
    status: &'static str,
}

pub struct Worker {
    pub state: watch::Receiver<State>,
    stop: Sender<()>,
    task: JoinHandle<State>,
}

impl Worker {
    pub fn start(local: SocketAddrV4, gateway: Ipv4Addr, method: Method) -> Self {
        let (update, state) = watch::channel(State {
            status: "pending",
            method: None,
            endpoint: None,
            gateway_wan: None,
            lifetime_seconds: None,
            attempts: Vec::new(),
        });
        let (stop, stop_rx) = mpsc::channel();
        let task = tokio::task::spawn_blocking(move || {
            let mut state = update.borrow().clone();
            let gateway = SocketAddrV4::new(gateway, 5351);
            let methods: &[Method] = match method {
                Method::Auto => &[Method::Pcp, Method::NatPmp, Method::Upnp],
                Method::Pcp => &[Method::Pcp],
                Method::NatPmp => &[Method::NatPmp],
                Method::Upnp => &[Method::Upnp],
            };
            for &method in methods {
                if !matches!(stop_rx.try_recv(), Err(mpsc::TryRecvError::Empty)) {
                    break;
                }
                match Lease::open(local, gateway, method, &mut state.gateway_wan) {
                    Ok((mut lease, mut lifetime)) => {
                        state.attempts.push(Attempt {
                            method,
                            status: "mapped",
                        });
                        state.method = Some(method);
                        loop {
                            state.status = "mapped";
                            state.endpoint = Some(lease.endpoint());
                            state.gateway_wan = Some(lease.endpoint().ip());
                            state.lifetime_seconds = Some(lifetime);
                            let _ = update.send(state.clone());
                            if stop_rx
                                .recv_timeout(Duration::from_secs(u64::from((lifetime / 2).max(1))))
                                != Err(RecvTimeoutError::Timeout)
                            {
                                break;
                            }
                            match lease.renew() {
                                Ok(seconds) => lifetime = seconds,
                                Err(_) => {
                                    state.status = "renewal_failed";
                                    state.endpoint = None;
                                    state.lifetime_seconds = None;
                                    let _ = update.send(state.clone());
                                    let _ = stop_rx.recv();
                                    break;
                                }
                            }
                        }
                        state.status = if lease.remove().is_ok() {
                            "removed"
                        } else {
                            "removal_unconfirmed"
                        };
                        state.endpoint = None;
                        state.lifetime_seconds = None;
                        let _ = update.send(state.clone());
                        return state;
                    }
                    Err(error) => {
                        let status = match error.to_string().as_str() {
                            "gateway timeout" => "timeout",
                            "gateway refused" => "refused",
                            "gateway unsupported" => "unsupported",
                            "gateway response invalid" => "invalid_response",
                            "UPnP discovery" => "not_discovered",
                            _ => "unavailable",
                        };
                        state.attempts.push(Attempt { method, status });
                        let _ = update.send(state.clone());
                    }
                }
            }
            state.status = "no_mapping";
            let _ = update.send(state.clone());
            state
        });
        Self { state, stop, task }
    }

    pub async fn finish(self) -> Result<State> {
        let _ = self.stop.send(());
        Ok(self.task.await?)
    }
}

enum Lease {
    Pcp {
        wire: UdpSocket,
        local: SocketAddrV4,
        nonce: [u8; 12],
        external: SocketAddr,
    },
    Pmp {
        wire: UdpSocket,
        local: SocketAddrV4,
        external: SocketAddr,
    },
    Upnp {
        gateway: Box<Gateway>,
        local: SocketAddrV4,
        external: SocketAddr,
    },
}

impl Lease {
    fn open(
        local: SocketAddrV4,
        gateway: SocketAddrV4,
        method: Method,
        wan: &mut Option<IpAddr>,
    ) -> Result<(Self, u32)> {
        match method {
            Method::Pcp => {
                let wire = gateway_socket(local, gateway)?;
                let mut nonce = [0; 12];
                getrandom::fill(&mut nonce).map_err(anyhow::Error::msg)?;
                let (external, lifetime) = pcp(&wire, local, nonce, None, LEASE_SECONDS)?;
                Ok((
                    Self::Pcp {
                        wire,
                        local,
                        nonce,
                        external,
                    },
                    lifetime,
                ))
            }
            Method::NatPmp => {
                let wire = gateway_socket(local, gateway)?;
                let ip = pmp_address(&wire)?;
                *wan = Some(ip.into());
                let (port, lifetime) = pmp_map(&wire, local.port(), local.port(), LEASE_SECONDS)?;
                let external = SocketAddr::new(ip.into(), port);
                Ok((
                    Self::Pmp {
                        wire,
                        local,
                        external,
                    },
                    lifetime,
                ))
            }
            Method::Upnp => {
                let mut options = SearchOptions::default();
                options.bind_addr = SocketAddr::new((*local.ip()).into(), 0);
                options.gateway_ip_version = GatewayIpVersion::V4;
                options.timeout = Some(Duration::from_secs(3));
                options.single_search_timeout = Some(Duration::from_millis(1000));
                let router = igd_next::search_gateway(options).context("UPnP discovery")?;
                ensure!(
                    router.addr.ip() == IpAddr::V4(*gateway.ip()),
                    "unexpected IGD gateway"
                );
                let ip = router.get_external_ip()?;
                *wan = Some(ip);
                ensure!(
                    super::stun::valid_endpoint(SocketAddr::new(ip, 1)) && ip.is_ipv4(),
                    "gateway response invalid"
                );
                let port =
                    router.add_any_port(UDP, local.into(), LEASE_SECONDS, "Mashed Netplay")?;
                Ok((
                    Self::Upnp {
                        gateway: Box::new(router),
                        local,
                        external: SocketAddr::new(ip, port),
                    },
                    LEASE_SECONDS,
                ))
            }
            Method::Auto => unreachable!(),
        }
    }

    fn endpoint(&self) -> SocketAddr {
        match self {
            Self::Pcp { external, .. }
            | Self::Pmp { external, .. }
            | Self::Upnp { external, .. } => *external,
        }
    }

    fn renew(&mut self) -> Result<u32> {
        match self {
            Self::Pcp {
                wire,
                local,
                nonce,
                external,
            } => {
                let (next, seconds) = pcp(wire, *local, *nonce, Some(*external), LEASE_SECONDS)?;
                *external = next;
                Ok(seconds)
            }
            Self::Pmp {
                wire,
                local,
                external,
            } => {
                let ip = pmp_address(wire)?;
                let (port, seconds) = pmp_map(wire, local.port(), external.port(), LEASE_SECONDS)?;
                *external = SocketAddr::new(ip.into(), port);
                Ok(seconds)
            }
            Self::Upnp {
                gateway,
                local,
                external,
            } => {
                let ip = gateway.get_external_ip()?;
                gateway.add_port(
                    UDP,
                    external.port(),
                    (*local).into(),
                    LEASE_SECONDS,
                    "Mashed Netplay",
                )?;
                external.set_ip(ip);
                Ok(LEASE_SECONDS)
            }
        }
    }

    fn remove(self) -> Result<()> {
        match self {
            Self::Pcp {
                wire,
                local,
                nonce,
                external,
            } => {
                pcp(&wire, local, nonce, Some(external), 0)?;
            }
            Self::Pmp { wire, local, .. } => {
                pmp_map(&wire, local.port(), 0, 0)?;
            }
            Self::Upnp {
                gateway, external, ..
            } => gateway.remove_port(UDP, external.port())?,
        }
        Ok(())
    }
}

fn gateway_socket(local: SocketAddrV4, target: SocketAddrV4) -> io::Result<UdpSocket> {
    let socket = UdpSocket::bind(SocketAddrV4::new(*local.ip(), 0))?;
    socket.connect(target)?;
    Ok(socket)
}

fn exchange(
    wire: &UdpSocket,
    request: &[u8],
    matches_request: impl Fn(&[u8]) -> bool,
) -> Result<Vec<u8>> {
    let mut response = [0; 1101];
    for window in [250, 500, 1000] {
        wire.send(request)?;
        let until = Instant::now() + Duration::from_millis(window);
        while let Some(left) = until
            .checked_duration_since(Instant::now())
            .filter(|d| !d.is_zero())
        {
            wire.set_read_timeout(Some(left))?;
            match wire.recv(&mut response) {
                Ok(size) if matches_request(&response[..size]) => {
                    return Ok(response[..size].to_vec());
                }
                Ok(_) => {}
                Err(e)
                    if matches!(
                        e.kind(),
                        io::ErrorKind::WouldBlock | io::ErrorKind::TimedOut
                    ) =>
                {
                    break;
                }
                Err(e) => return Err(e.into()),
            }
        }
    }
    bail!("gateway timeout")
}

fn pcp(
    wire: &UdpSocket,
    local: SocketAddrV4,
    nonce: [u8; 12],
    preferred: Option<SocketAddr>,
    seconds: u32,
) -> Result<(SocketAddr, u32)> {
    let mut request = [0u8; 60];
    request[..2].copy_from_slice(&[2, 1]);
    request[4..8].copy_from_slice(&seconds.to_be_bytes());
    request[8..24].copy_from_slice(&local.ip().to_ipv6_mapped().octets());
    request[24..36].copy_from_slice(&nonce);
    request[36] = 17;
    request[40..42].copy_from_slice(&local.port().to_be_bytes());
    if let Some(address) = preferred {
        request[42..44].copy_from_slice(&address.port().to_be_bytes());
        request[44..60].copy_from_slice(&match address.ip() {
            IpAddr::V4(ip) => ip.to_ipv6_mapped().octets(),
            IpAddr::V6(ip) => ip.octets(),
        });
    }
    let reply = exchange(wire, &request, |r| {
        r.len() >= 8
            && r[1] == 129
            && ((r[0] == 0 && r[2..4] == [0, 1])
                || (r[0] == 2
                    && r.len() >= 24
                    && (r[3] != 0 || (r.len() >= 60 && r[24..42] == request[24..42]))))
    })?;
    if reply[0] != 2 || matches!(reply[3], 1 | 4) {
        bail!("gateway unsupported");
    }
    ensure!(reply[3] == 0, "gateway refused");
    let lifetime = u32::from_be_bytes(reply[4..8].try_into()?);
    ensure!(
        (seconds == 0) == (lifetime == 0),
        "gateway response invalid"
    );
    let address = std::net::Ipv6Addr::from(<[u8; 16]>::try_from(&reply[44..60])?).to_canonical();
    let port = u16::from_be_bytes(reply[42..44].try_into()?);
    let external = SocketAddr::new(address, port);
    ensure!(
        seconds == 0 || super::stun::valid_endpoint(external),
        "gateway response invalid"
    );
    Ok((external, lifetime.min(seconds)))
}

fn pmp_address(wire: &UdpSocket) -> Result<Ipv4Addr> {
    let reply = exchange(wire, &[0, 0], |r| r.len() >= 8 && r[..2] == [0, 128])?;
    pmp_status(&reply)?;
    ensure!(reply.len() == 12, "gateway response invalid");
    let ip = Ipv4Addr::new(reply[8], reply[9], reply[10], reply[11]);
    ensure!(
        super::stun::valid_endpoint(SocketAddr::new(ip.into(), 1)),
        "gateway response invalid"
    );
    Ok(ip)
}

fn pmp_map(wire: &UdpSocket, local: u16, external: u16, seconds: u32) -> Result<(u16, u32)> {
    let mut message = [0, 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0];
    message[4..6].copy_from_slice(&local.to_be_bytes());
    message[6..8].copy_from_slice(&external.to_be_bytes());
    message[8..12].copy_from_slice(&seconds.to_be_bytes());
    let reply = exchange(wire, &message, |r| {
        r.len() >= 8
            && r[..2] == [0, 129]
            && (r[2..4] != [0, 0] || (r.len() == 16 && r[8..10] == message[4..6]))
    })?;
    pmp_status(&reply)?;
    let port = u16::from_be_bytes(reply[10..12].try_into()?);
    let lifetime = u32::from_be_bytes(reply[12..16].try_into()?);
    ensure!(
        (seconds == 0 && lifetime == 0) || (seconds != 0 && lifetime != 0 && port != 0),
        "gateway response invalid"
    );
    Ok((port, lifetime.min(seconds)))
}

fn pmp_status(reply: &[u8]) -> Result<()> {
    match u16::from_be_bytes(reply[2..4].try_into()?) {
        0 => Ok(()),
        1 | 5 => bail!("gateway unsupported"),
        _ => bail!("gateway refused"),
    }
}
