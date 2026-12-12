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
