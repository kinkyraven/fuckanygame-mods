use super::feed::{Feed, DECLARATIONS};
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

#[test]
fn forwards_only_fresh_feg_events_in_order() {
    let mut feed = Feed::default();
    let mut packet = |line| feed.packet(line, 10000);
    for invalid in [
        "Player: [FEG-DL/1] 7000 1 10000 death",
        "[Chat] [FEG-DL/1] 7000 1 10000 kill",
        "[FEG-DL/2] 7000 1 10000 death",
        "[FEG-DL/1] 7000 1 7001 kill",
        "[FEG-DL/1] 7000 1 13000 kill",
        "[FEG-DL/1] 7000 1 10000 death ~pain",
        "[FEG-DL/1] 7000 1 10000 unknown",
        "[FEG-DL/1] 7000 0 10000 assist",
    ] {
        assert_eq!(packet(invalid), None);
    }
    assert_eq!(
        packet("12/18 13:45:03 [Console] [FEG-DL/1] 7000 1 10000 heartbeat"),
        Some(DECLARATIONS)
    );
    assert_eq!(
        packet("[Panorama] [FEG-DL/1] 7000 2 10000 kill"),
        Some("@game deadlock\n!kill")
    );
    assert_eq!(packet("[FEG-DL/1] 7000 2 10000 kill"), None);
    assert_eq!(
        packet("[FEG-DL/1] 9900 1 10000 assist"),
        Some("@game deadlock\n!assist")
    );
    assert_eq!(packet("[FEG-DL/1] 7000 3 10000 kill"), None);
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
