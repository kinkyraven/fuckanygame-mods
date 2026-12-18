use serde::Deserialize;
use std::collections::VecDeque;

pub const DECLARATIONS: &str = "@game deadlock\n@event death\n@event kill\n@event assist\n@event ability_used\n@event cooldown_ready";

#[derive(Deserialize)]
struct Message<'a> {
    schema: u8,
    event: &'a str,
    session_id: &'a str,
    client_time_ms: u64,
    sequence: Option<u64>,
    ability_slot: Option<u8>,
}

#[derive(Debug, PartialEq)]
pub enum Record {
    Ready,
    Event(&'static str),
}

#[derive(Default)]
pub struct Feed {
    // Panorama can recreate its HUD and restart the sequence in a new session.
    sessions: VecDeque<(String, u64)>,
}

impl Feed {
    pub fn parse(&mut self, line: &str, now_ms: u64) -> Option<Record> {
        let (prefix, json) = line.split_once("[DEADLOCK_DEATH_HOOK]")?;
        // Accept Source timestamps and console channels, never a marker embedded in chat.
        let channel = prefix
            .trim_start_matches(|c: char| c.is_ascii_digit() || " /:-.\t".contains(c))
            .trim();
        if !matches!(
            channel,
            "" | "[Console]" | "[Panorama]" | "[PanoramaScript]"
        ) {
            return None;
        }
        let m: Message = serde_json::from_str(json).ok()?;
        if m.schema != 1
            || m.client_time_ms.abs_diff(now_ms) > 2000
            || !(1..=64).contains(&m.session_id.len())
            || !m
                .session_id
                .bytes()
                .all(|b| b.is_ascii_alphanumeric() || b == b'-')
        {
            return None;
        }
        // Only fixed names cross Mod Link. No text or device commands from the log.
        let name = match m.event {
            "hook_ready" | "ability_catalog" => return Some(Record::Ready),
            "local_player_death" => "death",
            "local_player_kill" => "kill",
            "local_player_assist" => "assist",
            "ability_used" if m.ability_slot? > 0 => "ability_used",
            "ability_cooldown_ready" if m.ability_slot? > 0 => "cooldown_ready",
            _ => return None,
        };
        let sequence = m.sequence?;
        if sequence == 0 {
            return None;
        }
        if let Some((_, last)) = self.sessions.iter_mut().find(|(id, _)| id == m.session_id) {
            if sequence <= *last {
                return None;
            }
            *last = sequence;
        } else {
            if self.sessions.len() == 16 {
                self.sessions.pop_front();
            }
            self.sessions.push_back((m.session_id.to_owned(), sequence));
        }
        Some(Record::Event(name))
    }
}
