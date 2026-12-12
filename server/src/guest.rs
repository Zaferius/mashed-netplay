use crate::{
    host::Preference,
    session::*,
    wire::{self, Bucket, Decoder},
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

pub async fn run(cfg: Config, init: Init, game: Arc<UdpSocket>, mut input: Commands) -> Result<()> {
    let invite = Invite::parse(&init.invite).map_err(|_| anyhow::anyhow!("invalid invitation"))?;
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
    let mut launch = Launch::new(&cfg, port, drivers);
    let mut data = [0; wire::MAX_MESSAGE + 1];
    let mut id = 0;
    let mut decoder = Decoder::new(drivers);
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
    };
    let mut launched_match = 0;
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
             let id=status["lobby"]["current_match"]["id"].as_u64().unwrap_or(0);
             if id<=launched_match {
              emit(json!({"event":"lobby_error","reason":"new_match_required"}));
             }else if launch.start(slot,None){
              launched_match=id;
              decoder=Decoder::new(drivers);
             }
            }else{launch.start(slot,None);}
           },
           Some("disconnect") if !suspended=>{
            suspended=true;c.close(3u8.into(),b"pause");emit(json!({"event":"suspended","slot":slot}));
           }
           Some("reconnect") if suspended=>{
            let (next,a)=connect(&ep,&invite,&h).await?;
            ensure!(a.slot==slot,"slot changed");
            c=next;h.resume=a.resume;decoder=Decoder::new(drivers);pref.ready=false;suspended=false;
            emit(json!({"event":"resumed","slot":slot}));
           }
           Some(cmd) if !suspended && matches!(cmd,"ready"|"wait"|"players"|"vehicle 0"|"vehicle 1"|"vehicle 2"|"vehicle 3")=>{
            if managed {
             pref.query=true;
             let status=lobby_request(&c,&pref).await?;
             pref.query=false;
             if cmd=="players" {emit(status);continue}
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
             _=>{pref.vehicle=cmd.as_bytes()[8]-b'0';if managed{pref.ready=false;}}
            }
            emit(lobby_request(&c,&pref).await?);
           }
           _=>emit(json!({"event":"invalid_command"}))
          }
         }
         result=game.recv(&mut data)=>{
          let Ok(n)=result else{continue};
          if suspended || slot>drivers {continue}
          let b=&data[..n];
          if !budget.allow() || !wire::valid(b,false,drivers) || !wire::has_seat(b,drivers,slot) || wire::ticks().wrapping_sub(wire::word(b,12))>=250 {rejected+=1;continue}
          if wire::send(&c,&mut id,b) {sent+=1;if sent==1{log("client_game",slot);}}
         }
         result=c.read_datagram(),if !suspended=>{
          let Ok(raw)=result else{continue};
          if !inbound.allow() || slot>drivers {rejected+=1;continue}
          if let Some(data)=decoder.decode(&raw,true) && game.send(&data).await.is_ok() {recv+=1}
         }
        }
    }
    c.close(0u8.into(), b"leave");
    let _ = timeout(Duration::from_secs(2), ep.wait_idle()).await;
    log("left", slot);
    emit(json!({"event":"left","slot":slot,"sent":sent,"received":recv,"invalid":rejected}));
    Ok(())
}
