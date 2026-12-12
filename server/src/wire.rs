//! The game still decodes its own v18 frame. Reject unexpected directions,
//! bad lengths and unsafe guest input before it can reach the local socket.
use quinn::Connection;
use std::time::{Duration, Instant};

#[link(name = "kernel32")]
unsafe extern "system" {
    fn GetTickCount() -> u32;
}
pub fn ticks() -> u32 {
    unsafe { GetTickCount() }
}
pub fn word(b: &[u8], i: usize) -> u32 {
    u32::from_be_bytes(b[i..i + 4].try_into().unwrap())
}

pub struct Bucket {
    at: Instant,
    tokens: f64,
    burst: f64,
    rate: f64,
}
impl Bucket {
    pub fn new(rate: u32, burst: u32) -> Self {
        Self {
            at: Instant::now(),
            tokens: burst as f64,
            burst: burst as f64,
            rate: rate as f64,
        }
    }
    pub fn allow(&mut self) -> bool {
        let now = Instant::now();
        self.tokens =
            (self.tokens + now.duration_since(self.at).as_secs_f64() * self.rate).min(self.burst);
        self.at = now;
        if self.tokens < 1.0 {
            return false;
        }
        self.tokens -= 1.0;
        true
    }
}

pub const MAX_MESSAGE: usize = 1848;

pub fn setup_size(drivers: u8) -> usize {
    if drivers == 2 { 28 } else { 32 }
}

pub fn has_seat(packet: &[u8], drivers: u8, seat: u8) -> bool {
    drivers == 2 || packet.last() == Some(&seat)
}

pub fn valid(b: &[u8], host: bool, drivers: u8) -> bool {
    let group = drivers > 2;
    let max = if group { MAX_MESSAGE } else { 1440 };
    if !(16..=max).contains(&b.len()) || word(b, 4) == 0 {
        return false;
    }
    let magic = &b[..4];
    let setup_magic = match (host, group) {
        (true, false) => b"MFPI",
        (false, false) => b"MFAI",
        (true, true) => b"MFPJ",
        (false, true) => b"MFAJ",
    };
    let tagged = group && !host;
    let tag_ok = !tagged || (2..=drivers).contains(b.last().unwrap());
    if magic == setup_magic {
        if b.len() != setup_size(drivers) + usize::from(tagged)
            || b[16..18] != [drivers, 0]
            || b[18] >= 45
            || b[19] >= 40
            || b[20] >= 15
            || b[21] >= 3
            || b[22] >= 3
            || b[23] >= 2
            || !tag_ok
        {
            return false;
        }
        let slots = if group { 4 } else { 2 };
        let mut colours = 0;
        for i in 0..slots {
            let vehicle = b[24 + i];
            let colour = b[24 + slots + i];
            if i >= drivers as usize {
                if vehicle != 0 || colour != 0 {
                    return false;
                }
            } else {
                if vehicle >= 4 || colour >= 6 || colours & (1 << colour) != 0 {
                    return false;
                }
                colours |= 1 << colour;
            }
        }
        return true;
    }
    if !host {
        return magic == if group { b"MFCJ" } else { b"MFCI" }
            && b.len() == 32 + usize::from(tagged)
            && tag_ok
            && word(b, 16) <= 510
            && b[22] <= 7
            && b[23] <= 1
            && (b[23] == 0 || word(b, 24) > 0)
            && word(b, 28) > 0;
    }
    if magic == if group { b"MFSJ" } else { b"MFSI" } {
        let frame = if group { 844 } else { 540 };
        if b.len() < frame
            || word(b, frame - 4) > 25
            || !matches!(word(b, 24), 5..=7 | 9 | 11)
            || word(b, 28) >= 40
            || word(b, 32) == 0
            || word(b, frame - 8) > 255
        {
            return false;
        }
        let base = frame
            + 24 * word(b, frame - 4) as usize
            + if matches!(word(b, 28), 2 | 6) { 196 } else { 0 };
        return b.len() >= base
            && (b.len() - base).is_multiple_of(52)
            && (b.len() - base) / 52 <= drivers as usize;
    }
    if b.len() < 32 || word(b, 16) == 0 || word(b, 24) >= 40 {
        return false;
    }
    let key = word(b, 28);
    let bank = key >> 16;
    let mask = key & 65535;
    let stride = match magic {
        b"MFXI" => return (1..=16).contains(&key) && b.len() == 32 + 80 * key as usize,
        b"MFOI" if bank < 4 => 56,
        b"MFMI" if bank < 2 => 68,
        b"MFRI" if bank == 0 && mask < 32 => 72,
        b"MFDI" if bank < 2 || (bank == 2 && mask < 256) => 56,
        _ => return false,
    };
    mask != 0 && b.len() == 32 + stride * mask.count_ones() as usize
}

const CHUNK: usize = 1000;
pub fn send(c: &Connection, id: &mut u32, b: &[u8]) -> bool {
    *id = id.wrapping_add(1);
    for (index, chunk) in b.chunks(CHUNK).enumerate() {
        let mut frame = Vec::with_capacity(8 + chunk.len());
        frame.extend([1, index as u8]);
        frame.extend((b.len() as u16).to_be_bytes());
        frame.extend(id.to_be_bytes());
        frame.extend(chunk);
        if c.send_datagram(frame.into()).is_err() {
            return false;
        }
    }
    true
}

struct Part {
    id: u32,
    at: Instant,
    data: Vec<u8>,
    index: u8,
}
pub struct Decoder {
    drivers: u8,
    parts: [Option<Part>; 16],
    offset: Option<i32>,
}
impl Decoder {
    pub fn new(drivers: u8) -> Self {
        Self {
            drivers,
            parts: Default::default(),
            offset: None,
        }
    }

    pub fn decode(&mut self, packet: &[u8], host: bool) -> Option<Vec<u8>> {
        if packet.len() < 9 || packet[0] != 1 {
            return None;
        }
        let len = u16::from_be_bytes([packet[2], packet[3]]) as usize;
        let index = packet[1];
        let id = word(packet, 4);
        let start = index as usize * CHUNK;
        if !(16..=if self.drivers > 2 { MAX_MESSAGE } else { 1440 }).contains(&len)
            || start >= len
            || packet.len() != 8 + (len - start).min(CHUNK)
        {
            return None;
        }
        let mut b = if len <= CHUNK {
            packet[8..].to_vec()
        } else {
            let slot = &mut self.parts[id as usize % 16];
            if let Some(mut part) = slot.take().filter(|p| {
                p.id == id
                    && p.index != index
                    && p.data.len() == len
                    && p.at.elapsed() < Duration::from_millis(125)
            }) {
                part.data[start..start + packet.len() - 8].copy_from_slice(&packet[8..]);
                part.data
            } else {
                let mut data = vec![0; len];
                data[start..start + packet.len() - 8].copy_from_slice(&packet[8..]);
                *slot = Some(Part {
                    id,
                    at: Instant::now(),
                    data,
                    index,
                });
                return None;
            }
        };
        if !valid(&b, host, self.drivers) {
            return None;
        }
        // The DLL checks Windows uptime. Translate using the lowest observed
        // one-way offset on this connection, preserving excess queueing time.
        let now = ticks();
        let diff = now.wrapping_sub(word(&b, 12)) as i32;
        let base = self.offset.get_or_insert(diff);
        let drift = diff.wrapping_sub(*base);
        if !(-2000..250).contains(&drift) {
            return None;
        }
        if drift < 0 {
            *base = diff
        }
        b[12..16].copy_from_slice(&now.wrapping_sub(drift.max(0) as u32).to_be_bytes());
        Some(b)
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn malformed() {
        let mut b = [0u8; 32];
        b[..4].copy_from_slice(b"MFCI");
        b[7] = 1;
        b[31] = 1;
        assert!(valid(&b, false, 2));
        assert!(!valid(&b, true, 2));
        for i in 0..32 {
            assert!(!valid(&b[..i], false, 2));
        }
        b[22] = 8;
        assert!(!valid(&b, false, 2));
        b[22] = 0;
        b[18] = 2;
        assert!(!valid(&b, false, 2));
        let mut d = Decoder::new(2);
        for n in 0..=1500 {
            assert!(d.decode(&vec![255; n], true).is_none());
        }
    }
    #[test]
    fn reorder() {
        let mut b = vec![0; 1140];
        b[..4].copy_from_slice(b"MFSI");
        b[7] = 1;
        b[27] = 6;
        b[35] = 1;
        b[539] = 25;
        let piece = |i: u8, data: &[u8]| {
            let mut x = vec![1, i, 4, 116, 0, 0, 0, 12];
            x.extend(data);
            x
        };
        let mut d = Decoder::new(2);
        assert!(d.decode(&piece(1, &b[1000..]), true).is_none());
        let out = d.decode(&piece(0, &b[..1000]), true).unwrap();
        assert_eq!(out[16..], b[16..]);
    }
    #[test]
    fn group_input_is_bound_to_its_admitted_seat() {
        let mut data = [0; 33];
        data[..4].copy_from_slice(b"MFCJ");
        data[7] = 1;
        data[31] = 1;
        data[32] = 3;
        assert!(valid(&data, false, 3));
        assert!(has_seat(&data, 3, 3));
        assert!(!has_seat(&data, 3, 2));
        assert!(!valid(&data, false, 2));
        assert!(!valid(&data, true, 3));
        data[32] = 4;
        assert!(!valid(&data, false, 3));
        assert!(valid(&data, false, 4));
    }

    #[test]
    fn burst() {
        let mut b = Bucket::new(1, 3);
        assert!(b.allow() && b.allow() && b.allow() && !b.allow());
    }
}
