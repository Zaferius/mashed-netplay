use crate::{Config, Result, ensure, mapping, stun};
use serde_json::{Value, json};
use std::net::{IpAddr, SocketAddr, UdpSocket};

pub fn validate(cfg: &Config) -> Result<()> {
    if cfg.stun.is_some()
        || cfg.mapping.is_some()
        || cfg.gateway.is_some()
        || cfg.advertise.is_some()
    {
        ensure!(cfg.network, "network opt-in required");
    }
    stun::check_server(cfg.bind, cfg.stun)?;
    match (cfg.mapping, cfg.gateway) {
        (Some(_), Some(gateway)) => {
            ensure!(
                cfg.bind.is_ipv4()
                    && cfg.bind.ip() != IpAddr::V4(gateway)
                    && stun::valid_endpoint(SocketAddr::new(gateway.into(), 5351))
                    && cfg.bind.ip().is_loopback() == gateway.is_loopback(),
                "invalid mapping gateway"
            );
        }
        (None, None) => {}
        _ => anyhow::bail!("mapping requires a gateway"),
    }
    if let Some(advertise) = cfg.advertise {
        ensure!(
            stun::valid_endpoint(advertise)
                && classify(advertise.ip()) == "global"
                && advertise.is_ipv4() == cfg.bind.is_ipv4()
                && !cfg.bind.ip().is_loopback(),
            "invalid advertised endpoint"
        );
    }
    Ok(())
}

pub struct Internet {
    observed: Option<SocketAddr>,
    stun_attempted: bool,
    advertised: Option<SocketAddr>,
    worker: Option<mapping::Worker>,
}

pub async fn open(cfg: &Config) -> Result<(UdpSocket, Internet)> {
    let bind = cfg.bind;
    let target = cfg.stun;
    let (wire, observed) = tokio::task::spawn_blocking(move || -> Result<_> {
        let wire = UdpSocket::bind(bind)?;
        let observed = target.and_then(|s| stun::observe(&wire, s).ok());
        Ok((wire, observed))
    })
    .await??;
    Ok((
        wire,
        Internet {
            observed,
            stun_attempted: target.is_some(),
            advertised: cfg.advertise,
            worker: None,
        },
    ))
}

impl Internet {
    pub fn start_mapping(&mut self, cfg: &Config, addr: SocketAddr) {
        if let (SocketAddr::V4(local), Some(gateway), Some(method)) =
            (addr, cfg.gateway, cfg.mapping)
        {
            self.worker = Some(mapping::Worker::start(local, gateway, method));
        }
    }

    fn mapping(&self) -> Option<mapping::State> {
        self.worker
            .as_ref()
            .map(|worker| worker.state.borrow().clone())
    }

    fn candidates(
        &self,
        local: SocketAddr,
        mapping: Option<&mapping::State>,
    ) -> Option<(SocketAddr, &'static str)> {
        [
            (self.advertised, "operator"),
            (mapping.and_then(|state| state.endpoint), "mapping"),
            (Some(local), "direct"),
            (self.observed, "stun"),
        ]
        .into_iter()
        .find_map(|(addr, source)| {
            let addr = addr.filter(|addr| classify(addr.ip()) == "global")?;
            Some((addr, source))
        })
    }

    pub fn candidate(&self, local: SocketAddr) -> Option<SocketAddr> {
        self.candidates(local, self.mapping().as_ref())
            .map(|(addr, _)| addr)
    }

    pub fn report(&self, local: SocketAddr) -> Value {
        let mapping = self.mapping();
        let wan = mapping.as_ref().and_then(|state| state.gateway_wan);
        let wan_scope = wan.map(classify);
        let observed_scope = self.observed.map(|a| classify(a.ip()));
        let topology = match (wan, wan_scope, self.observed) {
            (_, _, _) if observed_scope == Some("shared") => "shared_address_space",
            (_, Some("shared"), _) => "shared_address_space",
            (_, Some("private"), _) => "possible_upstream_nat",
            (Some(wan), _, Some(stun)) if wan != stun.ip() => "gateway_and_stun_differ",
            (Some(wan), _, Some(stun)) if wan == stun.ip() => "gateway_and_stun_agree",
            (None, _, Some(stun)) if stun == local => "direct_address_observed",
            (None, _, Some(_)) => "translated_gateway_unknown",
            _ => "unknown",
        };
        let candidate = self.candidates(local, mapping.as_ref());
        json!({"event":"diagnostics","listening":local,"listening_scope":classify(local.ip()),
            "stun":self.observed,"stun_state":if self.observed.is_some() {"observed"} else if self.stun_attempted {"unavailable"} else {"disabled"},
            "mapping":mapping,"gateway_wan_scope":wan_scope,"stun_scope":observed_scope,"topology":topology,"external_candidate":candidate.map(|(addr, _)|addr),
            "candidate_source":candidate.map(|(_,source)|source),"external_verification":"independent_peer_required"})
    }

    pub async fn finish(self) -> Result<Option<mapping::State>> {
        match self.worker {
            Some(worker) => Ok(Some(worker.finish().await?)),
            None => Ok(None),
        }
    }
}

fn classify(ip: IpAddr) -> &'static str {
    match ip.to_canonical() {
        ip if ip.is_loopback() => "loopback",
        IpAddr::V4(ip) => match ip.octets() {
            [100, second, ..] if (64..=127).contains(&second) => "shared",
            _ if ip.is_private() => "private",
            [0 | 127 | 224..=255, ..]
            | [192, 0, 0 | 2, _]
            | [169, 254, ..]
            | [198, 18 | 19, ..]
            | [198, 51, 100, _]
            | [203, 0, 113, _] => "special",
            _ => "global",
        },
        IpAddr::V6(ip) if ip.is_unique_local() => "private",
        IpAddr::V6(ip)
            if (ip.segments()[0] & 0xe000) == 0x2000
                && !(ip.segments()[0] == 0x2001 && ip.segments()[1] == 0xdb8) =>
        {
            "global"
        }
        _ => "special",
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn classify_known_ranges() {
        for (ip, expected) in [
            ("10.0.0.1", "private"),
            ("100.127.0.1", "shared"),
            ("203.0.113.1", "special"),
            ("1.1.1.1", "global"),
            ("2001:db8::1", "special"),
            ("2606:4700::1", "global"),
            ("::ffff:192.168.1.1", "private"),
            ("::1", "loopback"),
        ] {
            assert_eq!(classify(ip.parse().unwrap()), expected, "{ip}");
        }
    }
}
