use crate::{
    session::*,
    wire::{self, Bucket, Decoder, Layout},
    *,
};
use quinn::{Connection, Incoming};
use std::{
    collections::HashMap,
    sync::{Arc, Mutex},
    time::Instant,
};
use tokio::{
    net::UdpSocket,
    sync::Semaphore,
    time::{interval, timeout},
};

type Shared = Arc<Mutex<Room>>;

async fn handshake(incoming: Incoming, room: &Shared) -> Result<(Connection, u8)> {
    let conn = incoming.await?;
    let (mut tx, mut rx) = conn.accept_bi().await?;
    let answer = match serde_json::from_slice::<Hello>(&rx.read_to_end(1024).await?) {
        Ok(h) => room.lock().unwrap().admit(h, &conn),
        Err(_) => Answer::error("invalid"),
    };
    let slot = answer.slot;
    if slot == 0 {
        room.lock().unwrap().rejected += 1;
    }
    if tx.write_all(&serde_json::to_vec(&answer)?).await.is_err() || tx.finish().is_err() {
        if slot != 0 {
            room.lock().unwrap().depart(slot, conn.stable_id(), false);
        }
        bail!("admission response failed")
    }
    if slot == 0 {
        let _ = tx.stopped().await;
        bail!("refused")
    }
    log("connected", slot);
    Ok((conn, slot))
}

#[derive(serde::Deserialize, serde::Serialize)]
#[serde(deny_unknown_fields)]
pub struct Preference {
    pub ready: bool,
    pub vehicle: u8,
    #[serde(default, skip_serializing_if = "is_false")]
    pub query: bool,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub revision: Option<u32>,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    pub colour: Option<u8>,
}

fn is_false(value: &bool) -> bool {
    !value
}

fn lobby_error(reason: &str) -> Value {
    json!({"event":"lobby_error","reason":reason})
}

fn preferences(room: &mut Room, slot: u8, change: Preference) -> Value {
    if change.query {
        return room.status();
    }
    if let Some(lobby) = &room.lobby {
        if lobby.current_match.is_some() {
            return lobby_error("match_armed");
        }
        if Some(lobby.revision) != change.revision {
            return lobby_error("configuration_changed");
        }
    }
    if let Some(colour) = change.colour {
        return match room.change_colour(slot, colour) {
            Ok(()) => room.status(),
            Err(reason) => lobby_error(reason),
        };
    }
    let seat = room.seats[slot as usize - 2].as_mut().unwrap();
    seat.ready = change.ready;
    seat.vehicle = change.vehicle;
    room.status()
}

fn lobby_command(room: &mut Room, command: &str, game_running: bool) -> Value {
    if game_running {
        return lobby_error("game_running");
    }
    if let Some(colour) = command.strip_prefix("colour ") {
        let Ok(colour) = colour.parse() else {
            return lobby_error("invalid_colour");
        };
        return match room.change_colour(1, colour) {
            Ok(()) => room.status(),
            Err(reason) => lobby_error(reason),
        };
    }
    let Some(lobby) = room.lobby.as_mut() else {
        return lobby_error("lobby_disabled");
    };
    match command {
        "begin" => {
            if lobby.current_match.is_some() {
                return lobby_error("match_armed");
            }
            if lobby.options.is_none() {
                return lobby_error("configure_first");
            }
            let mut vehicles = [0; 3];
            let mut colours = [lobby.host_colour, 0, 0, 0];
            let mut roster = [1, 0, 0, 0];
            let mut count = 1;
            let flexible = room.invite.flexible;
            for (index, seat) in room.seats.iter().take(room.invite.drivers as usize - 1).enumerate() {
                let driver = seat.as_ref().filter(|s| {
                    s.connection.as_ref().is_some_and(|c| c.close_reason().is_none())
                });
                if let Some(driver) = driver {
                    if !driver.ready {
                        return lobby_error("driver_not_ready");
                    }
                    roster[count] = index as u8 + 2;
                    vehicles[count - 1] = driver.vehicle;
                    colours[count] = driver.colour;
                    count += 1;
                } else if !flexible {
                    return lobby_error("driver_not_ready");
                }
            }
            if count < 2 {
                return lobby_error("need_two_drivers");
            }
            let Some(race) = lobby.begin(vehicles, colours, roster) else {
                return lobby_error("configure_first");
            };
            let layout = Layout::new(race.drivers(), flexible);
            json!({"event":"armed","match":race,"environment":race.environment(layout)})
        }
        "finish" => {
            if !lobby.finish() {
                return lobby_error("no_match");
            }
            room.game_epoch = None;
            room.setup = None;
            room.active = false;
            room.presentation = 0;
            for seat in room.seats.iter_mut().flatten() {
                seat.ready = false;
            }
            json!({"event":"lobby_ready","lobby":lobby})
        }
        command => {
            if lobby.current_match.is_some() {
                return lobby_error("match_armed");
            }
            let Some(options) = lobby::RaceOptions::parse(command) else {
                return lobby_error("invalid_race_options");
            };
            lobby.configure(options);
            for seat in room.seats.iter_mut().flatten() {
                seat.ready = false;
            }
            json!({"event":"configured","lobby":lobby})
        }
    }
}

async fn serve_peer(c: Connection, slot: u8, room: Shared, game: Arc<UdpSocket>) {
    let mut decoder = Decoder::default();
    let mut gameplay = Bucket::new(180, 90);
    let mut requests = Bucket::new(4, 8);
    let mut violations = 0;
    let id = c.stable_id();
    let mut leave = false;
    loop {
        tokio::select! {
         closed=c.closed()=>{
          leave=matches!(closed,quinn::ConnectionError::ApplicationClosed(ref a) if a.error_code==0u8.into());
          break
         }
         raw=c.read_datagram()=>{
          let Ok(raw)=raw else{continue};
          if !gameplay.allow() {room.lock().unwrap().limited+=1;violations+=1;}
          else {
           let mut r=room.lock().unwrap();
           if !r.owns(slot,id){break}
           let Some(layout)=r.race_layout() else{continue};
           let Some(race_slot)=r.race_slot(slot) else{continue};
           if let Some(data)=decoder.decode(&raw,false,layout) {
            let valid=match &data[..4] {
             b"MFAI"|b"MFAJ"=>r.setup.as_ref().is_some_and(|s|s[16..]==data[16..layout.setup_size()]),
             b"MFCI"|b"MFCJ"=>r.active,
             _=>false
            };
            if valid && layout.has_seat(&data,race_slot) {if game.try_send(&data).is_ok(){r.received+=1;}}
            else{r.bad+=1;}
           }else{r.bad+=1;violations+=1;}
          }
          if violations>120 {c.close(4u8.into(),b"limit");break}
         }
         stream=c.accept_bi()=>{
          let Ok((mut tx,mut rx))=stream else{continue};
          if !requests.allow(){room.lock().unwrap().limited+=1;c.close(4u8.into(),b"limit");break}
          let Ok(Ok(data))=timeout(Duration::from_secs(1),rx.read_to_end(128)).await else{break};
          let Ok(change)=serde_json::from_slice::<Preference>(&data) else{break};
          if change.vehicle>3{break}
          let result={
           let mut r=room.lock().unwrap();
           if !r.owns(slot,id){break}
           preferences(&mut r,slot,change)
          };
          if !matches!(timeout(Duration::from_secs(1),tx.write_all(result.to_string().as_bytes())).await,Ok(Ok(()))){break}
          let _=tx.finish();
         }
        }
    }
    room.lock().unwrap().depart(slot, id, leave);
    log("disconnected", slot);
}

pub async fn run(cfg: Config, init: Init, game: Arc<UdpSocket>, mut input: Commands) -> Result<()> {
    let (socket, mut internet) = internet::open(&cfg).await?;
    let (ep, invite) = create(socket, !init.password.is_empty(), cfg.drivers, cfg.flexible)?;
    internet.start_mapping(&cfg, invite.address);
    let mut discovery = if cfg.local_interfaces {
        Some(discovery::Listener::open(invite.address.ip()).await?)
    } else if cfg.discover {
        discovery::Listener::open(invite.address.ip()).await.ok()
    } else {
        None
    };
    let room = Arc::new(Mutex::new(Room {
        lobby: cfg.lobby.then(lobby::Lobby::default),
        invite: invite.clone(),
        password: init.password,
        discovery: discovery.as_ref().map_or_else(Vec::new, |listener| listener.scopes.clone()),
        owner: init.name,
        title: init.room,
        seats: (1..cfg.capacity).map(|_| None).collect(),
        game_epoch: None,
        setup: None,
        active: false,
        presentation: 0,
        sent: 0,
        received: 0,
        bad: 0,
        limited: 0,
        rejected: 0,
    }));
    let port = game.local_addr()?.port();
    emit(
        json!({"event":"listening","address":invite.address,"capacity":cfg.capacity,"drivers":cfg.drivers,"bridge":port,"slot":1,"version":PROTOCOL,"locked":invite.locked}),
    );
    if !cfg.pipe {
        print_invitation(&invite)
    }
    log("started", 1);
    let mut launch = Launch::new(&cfg, port);
    let mut limits = HashMap::new();
    let mut global = Bucket::new(32, 40);
    let permits = Arc::new(Semaphore::new(12));
    let mut data = [0; wire::MAX_MESSAGE + 1];
    let mut discovery_data = [0; discovery::MAX_DATAGRAM];
    let mut id = 0;
    let mut timer = interval(Duration::from_millis(500));
    let mut local_budget = Bucket::new(1200, 480);
    let mut last_clean = Instant::now();
    loop {
        tokio::select! {
         _=tokio::signal::ctrl_c()=>break,
         probe=discovery::receive(&discovery, &mut discovery_data), if discovery.is_some()=>{
          if let Ok((size, peer)) = probe {
           let listener=discovery.as_mut().unwrap();
           let response=listener.response(&discovery_data[..size], peer, &mut room.lock().unwrap());
           if let Some(response)=response {
            let _=listener.socket.try_send_to(&response, peer);
           }
          }else{
           discovery=None;
           room.lock().unwrap().discovery.clear();
          }
         }
         _=timer.tick()=>{
          launch.poll();
          let mut r=room.lock().unwrap(); r.sweep();
          for seat in &mut r.seats {
           if let Some(s)=seat && let Some(reason)=s.connection.as_ref().and_then(|c|c.close_reason()){
            if matches!(reason,quinn::ConnectionError::ApplicationClosed(ref a) if a.error_code==0u8.into()){
             *seat=None;
            }else{
             s.connection=None;s.ready=false;s.until=Instant::now()+Duration::from_secs(12);
            }
           }
          }
          // A child can open its bridge after the original setup datagram.
          if cfg.flexible && !r.active && let Some(mut setup)=r.setup.clone() {
           setup[12..16].copy_from_slice(&wire::ticks().to_be_bytes());
           let peers:Vec<_>=r.seats.iter().enumerate()
            .filter(|(index,_)| r.race_slot(*index as u8 + 2).is_some())
            .filter_map(|(_,s)|s.as_ref().and_then(|s|s.connection.clone())).collect();
           for peer in peers {
            if wire::send(&peer,&mut id,&setup){r.sent+=1;}
           }
          }
          if last_clean.elapsed()>Duration::from_secs(60){limits.clear();last_clean=Instant::now();}
         }
         command=input.recv()=>match command.as_deref(){
          None|Some("stop")|Some("quit")=>break,
          Some("invite")=>print_invitation(&invite),
          Some("diagnostics")=>emit(internet.report(invite.address)),
          Some("external-invite")=>{
           if let Some(address)=internet.candidate(invite.address){
            let mut external=invite.clone();
            external.address=address;
            print_invitation(&external);
           }else{emit(json!({"event":"external_unavailable"}))}
          },
          Some("status")=>emit(room.lock().unwrap().status()),
          Some("play")=>{
           let r=room.lock().unwrap();
           let race=r.lobby.as_ref().and_then(|lobby|lobby.current_match);
           let layout=r.race_layout();
           let active=r.active;
           drop(r);
           if cfg.lobby && race.is_none(){emit(lobby_error("arm_first"))}
           else if cfg.lobby && active {emit(lobby_error("finish_first"))}
           else if let Some(layout)=layout {launch.start(race.map_or(0, |race| u64::from(race.id)),1,layout,race);}
          }
          Some(cmd @ ("race_live" | "race_pause" | "race_resume")) if cfg.in_process=>{
           let mut r=room.lock().unwrap();
           if r.lobby.as_ref().is_some_and(|l|l.current_match.is_some()) {
            match cmd {
             "race_live"=>r.presentation |= 1,
             "race_pause"=>r.presentation |= 2,
             _=>r.presentation &= !2,
            }
           }
          }
          Some("race_done") if cfg.in_process=>{
           launch.finish_in_process();
           let mut room=room.lock().unwrap();
           if room.lobby.as_ref().is_some_and(|lobby|lobby.current_match.is_some()) {
            emit(lobby_command(&mut room,"finish",false));
           }
          }
          Some(cmd) if cmd=="begin" || cmd=="finish" || cmd=="configure" || cmd.starts_with("configure ") || cmd.starts_with("colour ")=>{
           emit(lobby_command(&mut room.lock().unwrap(),cmd,launch.running()));
          }
          Some("reset") if !launch.running() && !cfg.lobby=>{
           let mut r=room.lock().unwrap();
           r.game_epoch=None;r.active=false;r.setup=None;
           for s in &mut r.seats {if let Some(old)=s.take().and_then(|x|x.connection){old.close(2u8.into(),b"reset")}}
           emit(json!({"event":"reset"}));
          }
          _=>emit(json!({"event":"invalid_command"}))
         },
         incoming=ep.accept()=>{
          let Some(incoming)=incoming else{break};
          let ip=incoming.remote_address().ip();
          if cfg.local_interfaces && !discovery.as_ref().is_some_and(|listener|
            listener.scopes.iter().any(|scope| scope.allows(incoming.local_ip(),ip))) {
           incoming.ignore();continue
          }
          if !global.allow() || (limits.len()>=128 && !limits.contains_key(&ip)) ||
           !limits.entry(ip).or_insert_with(||Bucket::new(6,18)).allow(){
            room.lock().unwrap().limited+=1;incoming.ignore();continue
          }
          if !incoming.remote_address_validated(){let _=incoming.retry();continue}
          let Ok(permit)=permits.clone().try_acquire_owned() else{incoming.refuse();continue};
          let room=room.clone();let game=game.clone();
          tokio::spawn(async move{
            let session=timeout(WAIT,handshake(incoming,&room)).await;
            drop(permit);
            if let Ok(Ok((c,slot)))=session {serve_peer(c,slot,room,game).await}
            else{log("admission_failed",0);}
          });
         }
         result=game.recv(&mut data)=>{
          let Ok(n)=result else{continue};
          let mut r=room.lock().unwrap();
          if !local_budget.allow(){r.limited+=1;continue}
          let b=&data[..n];
          let Some(layout)=r.race_layout() else{continue};
          if !wire::valid(b,true,layout) || wire::ticks().wrapping_sub(wire::word(b,12))>=250 {r.bad+=1;continue}
          let epoch=wire::word(b,4);
          if let Some(lobby)=&r.lobby {
           let Some(race)=lobby.current_match else{continue};
           if matches!(&b[..4],b"MFPI"|b"MFPJ") && !race.matches_setup(b,layout){r.bad+=1;continue}
          }
          if matches!(&b[..4],b"MFPI"|b"MFPJ") {
           if r.game_epoch.is_some_and(|old|old!=epoch) && r.active {r.bad+=1;continue}
           if r.game_epoch.is_none(){log("host_game",1);}
           r.game_epoch=Some(epoch);r.setup=Some(b.to_vec());
          }
          if r.game_epoch!=Some(epoch) {r.bad+=1;continue}
          if matches!(&b[..4],b"MFSI"|b"MFSJ"){r.active=true;}
          let peers:Vec<_>=r.seats.iter().enumerate()
           .filter(|(index,_)| r.race_slot(*index as u8 + 2).is_some())
           .filter_map(|(_,s)|s.as_ref().and_then(|s|s.connection.clone())).collect();
          for peer in peers {
           if wire::send(&peer,&mut id,b){r.sent+=1;}
          }
         }
        }
    }
    let stats = room.lock().unwrap().status();
    ep.close(1u8.into(), b"shutdown");
    let _ = timeout(Duration::from_secs(2), ep.wait_idle()).await;
    let mapping = internet.finish().await?;
    log("stopped", 1);
    emit(json!({"event":"stopped","stats":stats,"mapping_cleanup":mapping}));
    Ok(())
}
