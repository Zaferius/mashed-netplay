//! A bounded, local line interface for the x86 game's native menu.
//! Transport packets continue to use the normal session protocol.
use serde_json::Value;
use std::io::{self, Write};
use std::sync::atomic::{AtomicBool, Ordering};

static ENABLED: AtomicBool = AtomicBool::new(false);

pub fn enable() {
    ENABLED.store(true, Ordering::Relaxed);
}

fn field<'a>(message: &'a Value, key: &str) -> &'a str {
    message[key].as_str().unwrap_or("")
}

fn number(message: &Value, key: &str) -> u64 {
    message[key].as_u64().unwrap_or(0)
}

// The game font supports the ASCII menu alphabet. Strip delimiters and
// represent unsupported glyphs without losing the rest of a display name.
fn label(s: &str) -> String {
    s.chars()
        .take(32)
        .map(|c| {
            if c.is_ascii_alphanumeric() || " _-.'".contains(c) {
                c
            } else {
                '?'
            }
        })
        .collect()
}

pub fn emit(message: &Value) -> bool {
    if !ENABLED.load(Ordering::Relaxed) {
        return false;
    }
    let mut out = io::stdout().lock();
    let event = field(message, "event");
    match event {
        "lan_room" => {
            let _ = writeln!(out, "lan_room {} {} {} {} {} {}",
                number(message, "players"), number(message, "capacity"),
                usize::from(message["locked"] == true), field(message, "ip"),
                field(message, "id"), label(field(message, "title")));
        }
        "invite" => {
            let _ = writeln!(out, "invite {}", field(message, "code"));
        }
        "listening" => {
            let _ = writeln!(out, "listening {}", number(message, "drivers"));
        }
        "joined" => {
            let _ = writeln!(
                out,
                "joined {} {}",
                number(message, "slot"),
                number(message, "drivers")
            );
        }
        "status" if message["players"].is_array() => {
            let lobby = &message["lobby"];
            let _ = writeln!(
                out,
                "room {} {} {} {} {}",
                number(message, "drivers"),
                number(message, "capacity"),
                number(&lobby["current_match"], "id"),
                usize::from(message["active"] == true),
                label(field(message, "room"))
            );
            let _ = writeln!(out, "race_state {} {}", number(&lobby["current_match"], "id"),
                             number(message, "presentation"));
            let options = &lobby["options"];
            if options.is_object() {
                let _ = writeln!(
                    out, "options {} {} {} {} {} {}",
                    number(options, "index"), number(options, "powerups"),
                    number(options, "length"), number(options, "markers"),
                    number(options, "vehicle"),
                    options["model_group"].as_u64().unwrap_or_else(|| number(options, "index") % 15)
                );
            }
            let _ = writeln!(out, "colour 1 {}", number(lobby, "host_colour"));
            let _ = writeln!(
                out,
                "player 1 1 1 {} {}",
                number(&lobby["options"], "vehicle"),
                label(field(message, "owner"))
            );
            if let Some(players) = message["players"].as_array() {
                for row in players.iter().take(3) {
                    let _ = writeln!(
                        out,
                        "player {} {} {} {} {}",
                        number(row, "slot"),
                        usize::from(row["online"] == true),
                        usize::from(row["ready"] == true),
                        number(row, "vehicle"),
                        label(field(row, "name"))
                    );
                    if let Some(colour) = row["colour"].as_u64() {
                        let _ = writeln!(out, "colour {} {colour}", number(row, "slot"));
                    }
                }
            }
            let _ = writeln!(out, "end_room");
        }
        "error" | "lobby_error" => {
            let _ = writeln!(out, "error {}", field(message, "reason"));
        }
        "armed" => {
            let _ = writeln!(out, "armed {}", number(&message["match"], "id"));
        }
        "race_start" => {
            let _ = writeln!(
                out, "race_start {} {} {} {} {} {} {}",
                number(message, "id"), number(message, "slot"), number(message, "drivers"),
                number(message, "bridge"), number(message, "model"),
                field(message, "settings"), field(message, "colours"),
            );
        }
        "game_started" => {
            let _ = writeln!(out, "game_started {}", number(message, "pid"));
        }
        "configured" | "lobby_ready" | "game_exited" | "suspended" | "resumed" | "left"
        | "stopped" | "server_closed" | "launch_failed" | "invalid_command" => {
            let _ = writeln!(out, "{event}");
        }
        _ => {}
    }
    let _ = out.flush();
    true
}
