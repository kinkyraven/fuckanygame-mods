use super::lovelock::{Feed, Record, DECLARATIONS};
use super::tail::Tail;
use std::fs::{self, OpenOptions};
use std::io::Write;

#[test]
fn imported_signals_match_the_heartbeat() {
    let manifest: serde_json::Value = serde_json::from_str(include_str!("../mod.json")).unwrap();
    let mut lines = vec![format!("@game {}", manifest["game"].as_str().unwrap())];
    for event in manifest["events"].as_array().unwrap() {
        lines.push(format!("@event {}", event["name"].as_str().unwrap()));
    }
    assert_eq!(lines.join("\n"), DECLARATIONS);
}

fn message(event: &str, sequence: u64) -> String {
    format!(
        r#"12/18 13:45:03 [Console] [DEADLOCK_DEATH_HOOK]{{"schema":1,"event":"{event}","mod_version":"0.1.0","session_id":"abc-1","client_time_ms":10000,"sequence":{sequence},"ability_slot":2}}"#
    )
}

#[test]
fn only_named_events_cross_mod_link_once_per_session() {
    let mut feed = Feed::default();
    let ready = r#"[DEADLOCK_DEATH_HOOK]{"schema":1,"event":"hook_ready","session_id":"abc-1","client_time_ms":10000}"#;
    assert_eq!(feed.parse(ready, 10001), Some(Record::Ready));
    for (i, (source, signal)) in [
        ("local_player_death", "death"),
        ("local_player_kill", "kill"),
        ("local_player_assist", "assist"),
        ("ability_used", "ability_used"),
        ("ability_cooldown_ready", "cooldown_ready"),
    ]
    .into_iter()
    .enumerate()
    {
        let line = message(source, i as u64 + 1);
        assert_eq!(feed.parse(&line, 10100), Some(Record::Event(signal)));
        assert!(DECLARATIONS
            .lines()
            .any(|l| l == format!("@event {signal}")));
        assert_eq!(feed.parse(&line, 10101), None);
    }
    let first = message("local_player_death", 1);
    assert_eq!(feed.parse(&first, 10102), None);
    assert_eq!(
        feed.parse(&first.replace("abc-1", "abc-2"), 10103),
        Some(Record::Event("death"))
    );
}

#[test]
fn rejects_stale_future_chat_malformed_and_unknown_events() {
    let mut feed = Feed::default();
    let line = message("local_player_death", 1);
    assert_eq!(feed.parse(&line, 15000), None);
    assert_eq!(feed.parse(&line, 5000), None);
    for invalid in [
        format!("Player: {line}"),
        line.replace("[Console]", "[Chat]"),
        line.replace("\"schema\":1", "\"schema\":2"),
        line.replace("\"sequence\"", "\"missing\""),
        message("ability_used", 1).replace("\"ability_slot\":2", "\"ability_slot\":0"),
        message("~pain", 1),
        line.replace('}', ""),
    ] {
        assert_eq!(feed.parse(&invalid, 10000), None);
    }
    assert_eq!(feed.parse(&line, 10000), Some(Record::Event("death")));
}

#[test]
fn tail_skips_history_and_handles_split_truncated_and_replaced_logs() {
    let dir = tempfile::tempdir().unwrap();
    let path = dir.path().join("console.log");
    fs::write(&path, "old\n").unwrap();
    let mut tail = Tail::default();
    let mut lines = Vec::new();
    let mut poll = || {
        tail.poll(&path, |s| lines.push(s.trim().to_owned()))
            .unwrap()
    };
    poll();
    let append = |bytes: &[u8]| {
        OpenOptions::new()
            .append(true)
            .open(&path)
            .unwrap()
            .write_all(bytes)
            .unwrap()
    };
    append(b"ne");
    poll();
    append(b"w\r\n\xff\n");
    append(&[b'x'; 9000]);
    append(b"\nunfinished");
    poll();
    fs::write(&path, "reset\n").unwrap();
    poll();
    fs::rename(&path, dir.path().join("old.log")).unwrap();
    fs::write(&path, "replacement\n").unwrap();
    poll();
    poll();
    assert_eq!(lines, ["new", "reset", "replacement"]);
}
