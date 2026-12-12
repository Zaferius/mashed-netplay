//! One room owner or guest bridge per process. stdout is the private
//! operator channel. Only stderr contains structured, redacted diagnostics.
mod guest;
mod host;
mod internet;
mod lobby;
mod mapping;
mod native_pipe;
mod session;
mod stun;
mod wire;

use anyhow::{Context, Result, bail, ensure};
use serde_json::{Value, json};
use session::{Invite, PROTOCOL, name_ok};
use sha2::{Digest, Sha256};
use std::{
    io::{self, BufRead, Write},
    net::{Ipv4Addr, SocketAddr},
    path::PathBuf,
    process::{Child, Command, Stdio},
    sync::Arc,
    time::{Duration, SystemTime, UNIX_EPOCH},
};
use tokio::net::UdpSocket;

type Commands = tokio::sync::mpsc::Receiver<String>;
struct Config {
    host: bool,
    pipe: bool,
    native_pipe: bool,
    network: bool,
    password: bool,
    capacity: u8,
    drivers: u8,
    game_wire: Option<u8>,
    bind: SocketAddr,
    host_port: u16,
    client_port: u16,
    game: Option<PathBuf>,
    stun: Option<SocketAddr>,
    mapping: Option<mapping::Method>,
    gateway: Option<Ipv4Addr>,
    advertise: Option<SocketAddr>,
    lobby: bool,
}
#[derive(serde::Deserialize)]
#[serde(default, deny_unknown_fields)]
struct Init {
    invite: String,
    password: String,
    name: String,
    room: String,
    version: u8,
    wire: Option<u8>,
}
impl Default for Init {
    fn default() -> Self {
        Self {
            invite: String::new(),
            password: String::new(),
            name: "Player".into(),
            room: "Private race".into(),
            version: PROTOCOL,
            wire: None,
        }
    }
}
fn emit(v: Value) {
    if native_pipe::emit(&v) {
        return;
    }
    println!("{v}");
    let _ = io::stdout().flush();
}
fn log(event: &str, slot: u8) {
    eprintln!(
        "{}",
        json!({"time_ms":SystemTime::now().duration_since(UNIX_EPOCH).unwrap_or_default().as_millis(),"event":event,"slot":slot,"protocol":PROTOCOL})
    );
}
fn print_invitation(i: &Invite) {
    emit(json!({"event":"invite","code":i.code()}));
}
fn usage() {
    println!(
        "MashedServer host [--bind 127.0.0.1:35783] [--capacity 2..4] [--drivers 2..4] [--password]\nMashedServer join\nOptions: --game PATH --host-port N --client-port N --network --pipe\nCommands: status, play, stop. Host: invite, reset. Guest: disconnect, reconnect, players, vehicle 0..3, ready, wait, leave.\nInternet host options: --stun IP:port --map auto|pcp|nat-pmp|upnp --gateway IPv4 --advertise IP:port\nHost diagnostics: diagnostics, external-invite\nManaged lobby: --lobby, configure INDEX PICKUPS LENGTH MARKERS VEHICLE, begin, finish\nKeep the invitation private. Only use --network on an approved interface."
    );
}
impl Config {
    fn parse() -> Result<Self> {
        let mut args = std::env::args().skip(1);
        let mode = args.next().unwrap_or_default();
        let mut cfg = Config {
            host: mode == "host",
            pipe: false,
            native_pipe: false,
            network: false,
            password: false,
            bind: "127.0.0.1:35783".parse()?,
            capacity: 4,
            drivers: 2,
            game_wire: None,
            host_port: 35781,
            client_port: 35782,
            game: None,
            stun: None,
            mapping: None,
            gateway: None,
            advertise: None,
            lobby: false,
        };
        if mode != "host" && mode != "join" {
            usage();
            std::process::exit(if mode == "--help" { 0 } else { 2 })
        }
        while let Some(key) = args.next() {
            let mut value = || args.next().context("missing argument");
            match key.as_str() {
                "--pipe" => cfg.pipe = true,
                "--native-pipe" => cfg.native_pipe = true,
                "--network" => cfg.network = true,
                "--lobby" if cfg.host => cfg.lobby = true,
                "--password" if cfg.host => cfg.password = true,
                "--bind" if cfg.host => cfg.bind = value()?.parse()?,
                "--capacity" if cfg.host => cfg.capacity = value()?.parse()?,
                "--drivers" if cfg.host => cfg.drivers = value()?.parse()?,
                "--game-wire" if !cfg.host => cfg.game_wire = Some(value()?.parse()?),
                "--host-port" => cfg.host_port = value()?.parse()?,
                "--client-port" => cfg.client_port = value()?.parse()?,
                "--stun" if cfg.host => cfg.stun = Some(value()?.parse()?),
                "--map" if cfg.host => cfg.mapping = Some(mapping::Method::parse(&value()?)?),
                "--gateway" if cfg.host => cfg.gateway = Some(value()?.parse()?),
                "--advertise" if cfg.host => cfg.advertise = Some(value()?.parse()?),
                "--game" => cfg.game = Some(PathBuf::from(value()?).canonicalize()?),
                _ => bail!("unknown option"),
            }
        }
        ensure!(
            !cfg.native_pipe || cfg.pipe,
            "native pipe requires private input"
        );
        ensure!(
            cfg.game_wire.is_none_or(|wire| matches!(wire, 18 | 19)),
            "version"
        );
        cfg.lobby |= cfg.drivers > 2;
        ensure!(
            (2..=cfg.capacity).contains(&cfg.drivers)
                && cfg.host_port != 0
                && cfg.client_port != 0
                && cfg.host_port != cfg.client_port
                && (2..=4).contains(&cfg.capacity),
            "invalid settings"
        );
        ensure!(
            !cfg.bind.ip().is_unspecified()
                && !cfg.bind.ip().is_multicast()
                && (cfg.network || cfg.bind.ip().is_loopback()),
            "invalid bind"
        );
        internet::validate(&cfg)?;
        Ok(cfg)
    }
    fn port(&self) -> u16 {
        if self.host {
            self.host_port
        } else {
            self.client_port
        }
    }
}
struct Launch<'a> {
    cfg: &'a Config,
    bridge: u16,
    drivers: u8,
    child: Option<Child>,
}
impl<'a> Launch<'a> {
    fn new(cfg: &'a Config, bridge: u16, drivers: u8) -> Self {
        Self {
            cfg,
            bridge,
            drivers,
            child: None,
        }
    }
    fn running(&self) -> bool {
        self.child.is_some()
    }
    fn poll(&mut self) {
        if let Some(child) = self.child.as_mut()
            && let Ok(Some(status)) = child.try_wait()
        {
            self.child = None;
            emit(json!({"event":"game_exited","success":status.success()}));
        }
    }
    fn start(&mut self, slot: u8, plan: Option<lobby::Match>) -> bool {
        if let Ok(child) = self.spawn(slot, plan) {
            emit(json!({"event":"game_started","pid":child.id(),"slot":slot}));
            self.child = Some(child);
            true
        } else {
            emit(json!({"event":"launch_failed"}));
            false
        }
    }
    fn spawn(&self, slot: u8, plan: Option<lobby::Match>) -> Result<Child> {
        ensure!(!self.running(), "already started");
        let file = self.cfg.game.as_ref().context("missing --game")?;
        ensure!(
            file.file_name()
                .is_some_and(|n| n.eq_ignore_ascii_case("MFLng.netplay.exe")),
            "unrecognized executable"
        );
        let root = file.parent().context("missing game directory")?;
        let profile = if root.join("mflng/netplay-install-v1.txt").is_file() {
            let app_data = std::env::var_os("LOCALAPPDATA")
                .context("missing per-user application directory")?;
            let key = Sha256::digest(root.to_string_lossy().as_bytes());
            PathBuf::from(app_data)
                .join("MashedNetplay")
                .join("profiles")
                .join(format!("{key:x}"))
        } else {
            root.join("netplay-profile")
        };
        std::fs::create_dir_all(&profile)?;
        let mut cmd = Command::new(file);
        for (k, _) in std::env::vars_os() {
            if k.to_string_lossy().to_uppercase().starts_with("MFL_") {
                cmd.env_remove(k);
            }
        }
        if let Some(plan) = plan {
            cmd.env("MFL_NETPLAY_ROOM_RACE", plan.environment(self.drivers));
        }
        Ok(cmd
            .current_dir(root)
            .env("LOCALAPPDATA", profile)
            .env("MFL_NETPLAY_ROLE", if slot == 1 { "H" } else { "C" })
            .env("MFL_NETPLAY_DRIVERS", self.drivers.to_string())
            .env("MFL_NETPLAY_SLOT", slot.to_string())
            .env(
                "MFL_NETPLAY_SHARED_KEYBOARD",
                if self.cfg.network || self.cfg.native_pipe || self.drivers > 2 {
                    "0"
                } else {
                    "1"
                },
            )
            .env("MFL_NETPLAY_HOST_PORT", self.cfg.host_port.to_string())
            .env("MFL_NETPLAY_CLIENT_PORT", self.cfg.client_port.to_string())
            .env("MFL_NETPLAY_BRIDGE_PORT", self.bridge.to_string())
            .stdin(Stdio::null())
            .stdout(Stdio::null())
            .stderr(Stdio::null())
            .spawn()?)
    }
}
fn line(limit: usize) -> Result<String> {
    use std::io::Read;
    let mut s = String::new();
    let n = io::stdin()
        .lock()
        .take(limit as u64 + 1)
        .read_line(&mut s)?;
    ensure!(n > 0 && n <= limit, "bad line");
    Ok(s.trim().to_owned())
}
fn configure(cfg: &Config) -> Result<Init> {
    let mut init = Init::default();
    if cfg.pipe {
        init = serde_json::from_str(&line(4096)?)?;
    } else {
        eprint!("Player name: ");
        init.name = line(64)?;
        if cfg.host {
            eprint!("Room name: ");
            init.room = line(64)?;
        } else {
            init.invite = rpassword::prompt_password("Invitation: ")?;
        }
        if cfg.password || (!cfg.host && Invite::parse(&init.invite)?.locked) {
            init.password = rpassword::prompt_password("Room password: ")?;
            ensure!(!init.password.is_empty(), "empty password");
        }
    }
    ensure!(!cfg.password || !init.password.is_empty(), "empty password");
    ensure!(
        name_ok(&init.name) && name_ok(&init.room) && init.password.len() <= 128,
        "invalid settings"
    );
    Ok(init)
}
async fn run() -> Result<()> {
    let mut cfg = Config::parse()?;
    if cfg.native_pipe {
        native_pipe::enable();
        // Two game windows can use native lobbies on the same machine.
        let local = std::net::UdpSocket::bind("127.0.0.1:0")?
            .local_addr()?
            .port();
        if cfg.host {
            cfg.host_port = local;
        } else {
            cfg.client_port = local;
        }
    }
    let init = configure(&cfg)?;
    let game = Arc::new(UdpSocket::bind("127.0.0.1:0").await?);
    ensure!(
        game.local_addr()?.port() != cfg.port(),
        "game port conflict"
    );
    game.connect(("127.0.0.1", cfg.port())).await?;
    let (tx, input) = tokio::sync::mpsc::channel(16);
    std::thread::spawn(move || {
        while let Ok(s) = line(256) {
            if tx.blocking_send(s).is_err() {
                break;
            }
        }
    });
    if cfg.host {
        host::run(cfg, init, game, input).await
    } else {
        guest::run(cfg, init, game, input).await
    }
}
#[tokio::main(flavor = "current_thread")]
async fn main() {
    if let Err(err) = run().await {
        let reason = match err.to_string().as_str() {
            "version" => "version",
            "capacity" => "capacity",
            "credentials" => "credentials",
            "resume" => "resume",
            "invalid invitation" => "invalid_invite",
            "network opt-in required" => "network_disabled",
            "invalid bind" => "invalid_bind",
            "invalid settings" => "settings",
            _ => "connection_or_configuration",
        };
        emit(json!({"event":"error","reason":reason}));
        log("failure", 0);
        std::process::exit(1);
    }
}
