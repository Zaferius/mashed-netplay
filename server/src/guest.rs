use crate::{
    host::Preference,
    session::*,
    wire::{self, Bucket, Decoder, Layout},
    *,
};
use quinn::Connection;
use std::sync::Arc;

async fn lobby_request(c: &Connection, pref: &Preference) -> Result<Value> {
    Ok(serde_json::from_slice(
        &timeout(Duration::from_secs(3), request(c, pref)).await??,
    )?)
}
use tokio::{
    net::UdpSocket,
    time::{interval, timeout},
};

#[derive(Clone, Copy)]
struct Route {
    id: u64,
    slot: u8,
    layout: Layout,
}

fn match_route(status: &Value, invite: &Invite, room_slot: u8) -> Option<Route> {
    let race = &status["lobby"]["current_match"];
    let id = race["id"].as_u64()?;
    if !invite.flexible {
        return (room_slot <= invite.drivers).then_some(Route {
            id, slot: room_slot, layout: Layout::new(invite.drivers, false),
        });
    }
    let roster = race["roster"].as_array()?;
    let slots: Vec<_> = roster.iter().take_while(|v| **v != 0).map(Value::as_u64)
        .collect::<Option<_>>()?;
    let drivers = slots.len();
    if roster.len() != 4 || !(2..=invite.drivers as usize).contains(&drivers)
        || slots.first() != Some(&1)
        || slots.windows(2).any(|pair| pair[0] >= pair[1] || pair[1] > u64::from(invite.drivers)) {
        return None;
    }
    let index = slots.iter().position(|&seat| seat == u64::from(room_slot))?;
    Some(Route { id, slot: index as u8 + 1, layout: Layout::new(drivers as u8, true) })
}

fn observe_route(route: &mut Option<Route>, status: &Value, invite: &Invite, slot: u8, decoder: &mut Decoder) {
    let next = match_route(status, invite, slot);
    if next.map(|r| r.id) != route.map(|r| r.id) {
        *decoder = Decoder::default();
    }
    *route = next;
}

pub async fn run(cfg: Config, init: Init, game: Arc<UdpSocket>, mut input: Commands) -> Result<()> {
    let invite = if let Some(ip) = init.ip {
        ensure!(ip.is_loopback() || cfg.network, "network opt-in required");
        crate::discovery::lookup(ip, &init.room_id).await?
    } else {
        Invite::parse(&init.invite).map_err(|_| anyhow::anyhow!("invalid invitation"))?
    };
    ensure!(
        invite.address.ip().is_loopback() || cfg.network,
        "network opt-in required"
    );
    ensure!(
        cfg.game_wire.is_none_or(|wire| wire == invite.wire()),
        "version"
    );
    let ep = client(&invite)?;
    let mut h = Hello {
        version: init.version,
        wire: init.wire.unwrap_or_else(|| invite.wire()),
        room: invite.room.clone(),
        token: invite.token.clone(),
        password: init.password,
        name: init.name,
        resume: None,
    };
    let (mut c, a) = connect(&ep, &invite, &h).await?;
    let slot = a.slot;
    let drivers = invite.drivers;
    let managed = a.managed_lobby;
    h.resume = a.resume;
    let port = game.local_addr()?.port();
    emit(json!({"event":"joined","slot":slot,"drivers":drivers,"bridge":port,"version":PROTOCOL}));
    log("joined", slot);
    let mut launch = Launch::new(&cfg, port);
    let fixed = (!invite.flexible && slot <= drivers)
        .then_some(Route { id: 0, slot, layout: Layout::new(drivers, false) });
    let mut route = None;
    let mut data = [0; wire::MAX_MESSAGE + 1];
    let mut id = 0;
    let mut decoder = Decoder::default();
    let mut budget = Bucket::new(180, 90);
    let mut inbound = Bucket::new(2200, 800);
    let mut timer = interval(Duration::from_millis(500));
    let mut sent = 0u64;
    let mut recv = 0u64;
    let mut rejected = 0u64;
    let mut pref = Preference {
        ready: false,
        vehicle: 0,
        query: false,
        revision: None,
        colour: None,
    };
    let mut launched_match = 0;
    let mut auto_attempted_match = 0;
    let mut suspended = false;
    loop {
        tokio::select! {
         _=tokio::signal::ctrl_c()=>break,
         _=timer.tick()=>{launch.poll();},
         reason=c.closed(),if !suspended=>{
          if matches!(reason,quinn::ConnectionError::TimedOut|quinn::ConnectionError::Reset){
           suspended=true;
           emit(json!({"event":"suspended","slot":slot}));
          }else{
           emit(json!({"event":"server_closed"}));break
          }
         },
         command=input.recv()=>{
          match command.as_deref(){
           None|Some("stop")|Some("leave")|Some("quit")=>break,
           Some("status")=>emit(json!({"event":"status","slot":slot,"sent":sent,"received":recv,"invalid":rejected,"suspended":suspended})),
           Some("play") if !suspended && slot<=drivers=>{
            if managed {
             pref.query=true;
             let status=lobby_request(&c,&pref).await?;
             pref.query=false;
             observe_route(&mut route,&status,&invite,slot,&mut decoder);
             if let Some(r)=route.filter(|r|r.id>launched_match) {
              if launch.start(r.id,r.slot,r.layout,None) {launched_match=r.id;}
             }else{
              emit(json!({"event":"lobby_error","reason":"new_match_required"}));
             }
            }else if let Some(r)=fixed {launch.start(0,r.slot,r.layout,None);}
           },
           Some("race_done") if cfg.in_process=>{launch.finish_in_process();},
           Some("disconnect") if !suspended=>{
            suspended=true;c.close(3u8.into(),b"pause");emit(json!({"event":"suspended","slot":slot}));
           }
           Some("reconnect") if suspended=>{
            let (next,a)=connect(&ep,&invite,&h).await?;
            ensure!(a.slot==slot,"slot changed");
            c=next;h.resume=a.resume;decoder=Decoder::default();pref.ready=false;suspended=false;
            emit(json!({"event":"resumed","slot":slot}));
           }
           Some(cmd) if !suspended && (matches!(cmd,"ready"|"wait"|"players"|"vehicle 0"|"vehicle 1"|"vehicle 2"|"vehicle 3") || (managed && cmd.starts_with("colour ")))=>{
            if managed {
             pref.query=true;
             let status=lobby_request(&c,&pref).await?;
             pref.query=false;
             if cmd=="players" {
              observe_route(&mut route,&status,&invite,slot,&mut decoder);
              if (cfg.in_process || cfg.game.is_some()) && invite.flexible && !launch.running()
                 && let Some(r)=route.filter(|r|r.id>launched_match && r.id!=auto_attempted_match) {
               auto_attempted_match=r.id;
               if launch.start(r.id,r.slot,r.layout,None) {launched_match=r.id;}
              }
              emit(status);
              continue
             }
             if cmd.starts_with("colour ") && status["lobby"]["host_colour"].as_u64().is_none() {
              emit(json!({"event":"lobby_error","reason":"colour_unavailable"}));
              continue
             }
             if launch.running() {
              emit(json!({"event":"lobby_error","reason":"game_running"}));
              continue
             }
             pref.revision=status["lobby"]["revision"].as_u64().and_then(|n|n.try_into().ok());
            }
            match cmd {
             "ready"=>pref.ready=true,
             "wait"=>pref.ready=false,
             "players"=>(),
             _ if cmd.starts_with("colour ")=>{
              let Ok(colour)=cmd[7..].parse() else {
               emit(json!({"event":"lobby_error","reason":"invalid_colour"}));
               continue
              };
              pref.colour=Some(colour);
             },
             _=>{pref.vehicle=cmd.as_bytes()[8]-b'0';if managed{pref.ready=false;}}
            }
            let result=lobby_request(&c,&pref).await?;
            pref.colour=None;
            emit(result);
           }
           _=>emit(json!({"event":"invalid_command"}))
          }
         }
         result=game.recv(&mut data)=>{
          let Ok(n)=result else{continue};
          if suspended {continue}
          let Some(r)=route.or(fixed) else{continue};
          let b=&data[..n];
          if !budget.allow() || !wire::valid(b,false,r.layout) || !r.layout.has_seat(b,r.slot) || wire::ticks().wrapping_sub(wire::word(b,12))>=250 {rejected+=1;continue}
          if wire::send(&c,&mut id,b) {sent+=1;if sent==1{log("client_game",slot);}}
         }
         result=c.read_datagram(),if !suspended=>{
          let Ok(raw)=result else{continue};
          let Some(r)=route.or(fixed) else{continue};
          if !inbound.allow() {rejected+=1;continue}
          if let Some(data)=decoder.decode(&raw,true,r.layout) && game.send(&data).await.is_ok() {recv+=1}
         }
        }
    }
    c.close(0u8.into(), b"leave");
    let _ = timeout(Duration::from_secs(2), ep.wait_idle()).await;
    log("left", slot);
    emit(json!({"event":"left","slot":slot,"sent":sent,"received":recv,"invalid":rejected}));
    Ok(())
}
