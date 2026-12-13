use crate::{lobby::Lobby, wire::Layout};
use anyhow::{Result, bail, ensure};
use base64::{Engine, engine::general_purpose::URL_SAFE_NO_PAD as B64};
use quinn::{ClientConfig, Connection, Endpoint, ServerConfig, TransportConfig};
use rustls::pki_types::{CertificateDer, PrivatePkcs8KeyDer};
use serde::{Deserialize, Serialize};
use serde_json::{Value, json};
use sha2::{Digest, Sha256};
use std::{
    net::{SocketAddr, UdpSocket},
    sync::Arc,
    time::{Duration, Instant},
};
use subtle::ConstantTimeEq;
use tokio::time::timeout;

pub const PROTOCOL: u8 = 1;
pub const LAN_TOKEN: &str = "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA";
const DNS: &str = "room.mashed.invalid";
pub const WAIT: Duration = Duration::from_secs(6);
pub fn random<const N: usize>() -> String {
    let mut data = [0; N];
    getrandom::fill(&mut data).expect("OS random source unavailable");
    B64.encode(data)
}
pub fn equal(a: &str, b: &str) -> bool {
    Sha256::digest(a.as_bytes())
        .ct_eq(&Sha256::digest(b.as_bytes()))
        .into()
}
pub fn name_ok(name: &str) -> bool {
    !name.trim().is_empty() && name.len() <= 32 && !name.chars().any(|x| x.is_control())
}

fn two_drivers() -> u8 {
    2
}

fn fixed_room(flexible: &bool) -> bool {
    !flexible
}

fn legacy_drivers(drivers: &u8) -> bool {
    *drivers == 2
}

#[derive(Serialize, Deserialize, Clone)]
#[serde(deny_unknown_fields)]
pub struct Invite {
    pub version: u8,
    pub address: SocketAddr,
    pub room: String,
    pub token: String,
    pub locked: bool,
    #[serde(default = "two_drivers", skip_serializing_if = "legacy_drivers")]
    pub drivers: u8,
    #[serde(default, skip_serializing_if = "fixed_room")]
    pub flexible: bool,
    cert: String,
}
impl Invite {
    pub fn wire(&self) -> u8 {
        if self.flexible || self.drivers > 2 { 25 } else { 18 }
    }

    pub fn code(&self) -> String {
        format!("MFL1.{}", B64.encode(serde_json::to_vec(self).unwrap()))
    }
    pub fn parse(s: &str) -> Result<Self> {
        ensure!(s.len() <= 2048, "invalid invite");
        let data = B64.decode(
            s.strip_prefix("MFL1.")
                .ok_or_else(|| anyhow::anyhow!("invalid invite"))?,
        )?;
        let a: Self = serde_json::from_slice(&data)?;
        let ip = a.address.ip();
        ensure!(
            a.version == PROTOCOL
                && (2..=4).contains(&a.drivers)
                && !ip.is_multicast()
                && !ip.is_unspecified()
                && a.address.port() > 0
                && !matches!(ip,std::net::IpAddr::V4(x) if x.is_broadcast())
                && B64.decode(&a.room)?.len() == 16
                && B64.decode(&a.token)?.len() == 32
                && B64.decode(&a.cert)?.len() <= 1024,
            "invalid invite"
        );
        Ok(a)
    }
}
fn transport() -> Arc<TransportConfig> {
    let mut cfg = TransportConfig::default();
    cfg.keep_alive_interval(Some(Duration::from_secs(2)))
        .max_idle_timeout(Some(Duration::from_secs(9).try_into().unwrap()))
        .max_concurrent_bidi_streams(4u8.into())
        .max_concurrent_uni_streams(0u8.into())
        .stream_receive_window(4096u32.into())
        .receive_window(16384u32.into())
        .datagram_receive_buffer_size(Some(128 * 1024))
        .datagram_send_buffer_size(64 * 1024);
    Arc::new(cfg)
}
pub fn create(socket: UdpSocket, locked: bool, drivers: u8, flexible: bool) -> Result<(Endpoint, Invite)> {
    let keys = rcgen::generate_simple_self_signed(vec![DNS.to_owned()])?;
    let cert = CertificateDer::from(keys.cert);
    let key = PrivatePkcs8KeyDer::from(keys.signing_key.serialize_der());
    let mut cfg = ServerConfig::with_single_cert(vec![cert.clone()], key.into())?;
    cfg.transport_config(transport());
    cfg.migration(false);
    let ep = Endpoint::new(
        quinn::EndpointConfig::default(),
        Some(cfg),
        socket,
        Arc::new(quinn::TokioRuntime),
    )?;
    let invite = Invite {
        version: PROTOCOL,
        address: ep.local_addr()?,
        room: random::<16>(),
        token: random::<32>(),
        locked,
        drivers,
        flexible,
        cert: B64.encode(cert),
    };
    Ok((ep, invite))
}
pub fn client(a: &Invite) -> Result<Endpoint> {
    let mut roots = rustls::RootCertStore::empty();
    roots.add(CertificateDer::from(B64.decode(&a.cert)?))?;
    let mut cfg = ClientConfig::with_root_certificates(Arc::new(roots))?;
    cfg.transport_config(transport());
    let mut ep = Endpoint::client(
        if a.address.is_ipv4() {
            "0.0.0.0:0"
        } else {
            "[::]:0"
        }
        .parse()?,
    )?;
    ep.set_default_client_config(cfg);
    Ok(ep)
}
#[derive(Serialize, Deserialize)]
#[serde(deny_unknown_fields)]
pub struct Hello {
    pub version: u8,
    pub wire: u8,
    pub room: String,
    pub token: String,
    pub password: String,
    pub name: String,
    pub resume: Option<String>,
}
#[derive(Serialize, Deserialize)]
pub struct Answer {
    pub status: String,
    pub slot: u8,
    pub resume: Option<String>,
    #[serde(default)]
    pub managed_lobby: bool,
}
impl Answer {
    pub fn error(status: &str) -> Self {
        Self {
            status: status.into(),
            slot: 0,
            resume: None,
            managed_lobby: false,
        }
    }
}
pub async fn request(c: &Connection, msg: &impl Serialize) -> Result<Vec<u8>> {
    let (mut tx, mut rx) = c.open_bi().await?;
    tx.write_all(&serde_json::to_vec(msg)?).await?;
    tx.finish()?;
    Ok(rx.read_to_end(2048).await?)
}
pub async fn connect(
    ep: &Endpoint,
    invite: &Invite,
    hello: &Hello,
) -> Result<(Connection, Answer)> {
    let c = timeout(WAIT, ep.connect(invite.address, DNS)?).await??;
    let answer: Answer = serde_json::from_slice(&timeout(WAIT, request(&c, hello)).await??)?;
    if answer.status != "ok" {
        let reason = match answer.status.as_str() {
            "credentials" => "credentials",
            "version" => "version",
            "capacity" => "capacity",
            "resume" => "resume",
            "busy" => "busy",
            _ => "invalid",
        };
        bail!(reason)
    }
    ensure!(
        (2..=4).contains(&answer.slot) && answer.resume.as_ref().is_some_and(|s| s.len() == 43),
        "invalid answer"
    );
    Ok((c, answer))
}

pub struct Seat {
    pub key: String,
    pub name: String,
    pub connection: Option<Connection>,
    pub until: Instant,
    pub ready: bool,
    pub vehicle: u8,
    pub colour: u8,
}
pub struct Room {
    pub lobby: Option<Lobby>,
    pub invite: Invite,
    pub password: String,
    pub discovery: Vec<crate::discovery::Scope>,
    pub owner: String,
    pub title: String,
    pub seats: Vec<Option<Seat>>,
    pub game_epoch: Option<u32>,
    pub setup: Option<Vec<u8>>,
    pub active: bool,
    pub presentation: u8,
    pub sent: u64,
    pub received: u64,
    pub bad: u64,
    pub limited: u64,
    pub rejected: u64,
}
impl Room {
    pub fn sweep(&mut self) {
        for seat in &mut self.seats {
            if seat
                .as_ref()
                .is_some_and(|s| s.connection.is_none() && s.until <= Instant::now())
            {
                *seat = None;
            }
        }
    }
    pub fn status(&self) -> Value {
        let list:Vec<_>=self.seats.iter().enumerate().filter_map(|(i,seat)|seat.as_ref().map(|s|
   json!({"slot":i+2,"name":s.name,"online":s.connection.is_some(),"ready":s.ready,"vehicle":s.vehicle,"colour":s.colour}))).collect();
        json!({"event":"status","lobby":self.lobby,"owner":self.owner,"room":self.title,"capacity":self.seats.len()+1,"drivers":self.invite.drivers,"flexible":self.invite.flexible,"players":list,
  "active":self.active,"presentation":self.presentation,"forwarded_host":self.sent,"forwarded_guest":self.received,"invalid":self.bad,"rate_limited":self.limited,"refused":self.rejected})
    }
    pub fn colour_taken(&self, slot: u8, colour: u8) -> bool {
        (slot != 1 && self.lobby.as_ref().map_or(0, |lobby| lobby.host_colour) == colour)
            || self.seats.iter().enumerate().any(|(i, seat)| {
                i + 2 != slot as usize && seat.as_ref().is_some_and(|s| s.colour == colour)
            })
    }

    pub fn change_colour(&mut self, slot: u8, colour: u8) -> Result<(), &'static str> {
        self.sweep();
        let lobby = self.lobby.as_ref().ok_or("lobby_disabled")?;
        if lobby.current_match.is_some() {
            return Err("match_armed");
        }
        if colour >= 6 {
            return Err("invalid_colour");
        }
        if self.colour_taken(slot, colour) {
            return Err("colour_taken");
        }
        if slot == 1 {
            self.lobby.as_mut().unwrap().host_colour = colour;
        } else {
            let seat = self.seats[slot as usize - 2].as_mut().ok_or("seat_missing")?;
            seat.colour = colour;
        }
        Ok(())
    }

    pub fn race_layout(&self) -> Option<Layout> {
        if self.invite.flexible {
            self.lobby.as_ref()?.current_match.map(|race| Layout::new(race.drivers(), true))
        } else {
            Some(Layout::new(self.invite.drivers, false))
        }
    }

    pub fn race_slot(&self, room_slot: u8) -> Option<u8> {
        if self.invite.flexible {
            self.lobby.as_ref()?.current_match?.race_slot(room_slot)
        } else {
            (room_slot <= self.invite.drivers).then_some(room_slot)
        }
    }

    pub fn admit(&mut self, h: Hello, c: &Connection) -> Answer {
        self.sweep();
        if h.version != PROTOCOL || h.wire != self.invite.wire() {
            return Answer::error("version");
        }
        let local = c.local_ip();
        let peer = c.remote_address().ip();
        let lan_peer = self.discovery.iter().any(|scope| scope.allows(local, peer));
        if !((equal(&h.token, &self.invite.token) | (lan_peer & equal(&h.token, LAN_TOKEN)))
            & equal(&h.room, &self.invite.room)
            & equal(&h.password, &self.password))
        {
            return Answer::error("credentials");
        }
        if !name_ok(&h.name) {
            return Answer::error("invalid");
        }
        let index = if let Some(key) = h.resume {
            let Some(i) = self.seats.iter().position(|v| {
                v.as_ref()
                    .is_some_and(|s| equal(&s.key, &key) && s.name == h.name)
            }) else {
                return Answer::error("resume");
            };
            i
        } else {
            if self.invite.flexible && self.lobby.as_ref().is_some_and(|l| l.current_match.is_some()) {
                return Answer::error("busy");
            }
            let Some(i) = self.seats.iter().enumerate().position(|(i, s)| {
                s.is_none()
                    && !(i + 1 < self.invite.drivers as usize
                        && (self.active
                            || self
                                .lobby
                                .as_ref()
                                .is_some_and(|lobby| lobby.current_match.is_some())))
            }) else {
                return Answer::error("capacity");
            };
            i
        };
        let slot = (index + 2) as u8;
        let old = self.seats[index].take();
        let key = old
            .as_ref()
            .map(|x| x.key.clone())
            .unwrap_or_else(random::<32>);
        let vehicle = old.as_ref().map_or(0, |x| x.vehicle);
        let colour = old.as_ref().map(|s| s.colour).unwrap_or_else(|| {
            ((index as u8 + 1)..6).chain(0..=index as u8)
                .find(|&colour| !self.colour_taken(slot, colour))
                .expect("at most four of six colours can be reserved")
        });
        if let Some(prev) = old.and_then(|x| x.connection) {
            prev.close(3u8.into(), b"reconnected")
        }
        self.seats[index] = Some(Seat {
            key: key.clone(),
            connection: Some(c.clone()),
            name: h.name,
            until: Instant::now(),
            ready: false,
            vehicle,
            colour,
        });
        Answer {
            status: "ok".into(),
            slot,
            resume: Some(key),
            managed_lobby: self.lobby.is_some(),
        }
    }
    pub fn owns(&self, slot: u8, id: usize) -> bool {
        self.seats[slot as usize - 2]
            .as_ref()
            .and_then(|s| s.connection.as_ref())
            .is_some_and(|c| c.stable_id() == id)
    }
    pub fn depart(&mut self, slot: u8, id: usize, leave: bool) {
        if !self.owns(slot, id) {
            return;
        }
        let seat = &mut self.seats[slot as usize - 2];
        if leave {
            *seat = None
        } else if let Some(s) = seat {
            s.connection = None;
            s.ready = false;
            s.until = Instant::now() + Duration::from_secs(12);
        }
    }
}
