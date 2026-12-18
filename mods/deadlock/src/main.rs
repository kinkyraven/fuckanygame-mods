mod lovelock;
mod tail;
#[cfg(test)]
mod tests;

use lovelock::{Feed, Record};
use std::error::Error;
use std::io;
use std::net::UdpSocket;
use std::path::PathBuf;
use std::time::{Duration, Instant, SystemTime, UNIX_EPOCH};

fn log_path() -> Result<PathBuf, Box<dyn Error>> {
    if let Some(path) = std::env::args_os().nth(1) {
        return Ok(path.into());
    }
    let steam = steamlocate::SteamDir::locate()?;
    let (game, library) = steam
        .find_app(1422450)?
        .ok_or("Deadlock not found. Pass the path to game/citadel/console.log.")?;
    Ok(library
        .resolve_app_dir(&game)
        .join("game/citadel/console.log"))
}

fn main() -> Result<(), Box<dyn Error>> {
    let path = log_path()?;
    let socket = UdpSocket::bind("127.0.0.1:0")?;
    let send = |message: &str| {
        if let Err(error) = socket.send_to(message.as_bytes(), "127.0.0.1:42425") {
            eprintln!("Mod Link send failed: {error}");
        }
    };
    let mut tail = tail::Tail::default();
    let mut feed = Feed::default();
    let mut last_seen: Option<Instant> = None;
    let mut heartbeat = Instant::now();
    println!(
        "Watching {}. Use -condebug and the Lovelock add-on. Ctrl+C to stop.",
        path.display()
    );
    loop {
        let result = tail.poll(&path, |line| {
            let now = SystemTime::now()
                .duration_since(UNIX_EPOCH)
                .unwrap_or_default();
            if let Some(record) = feed.parse(line, now.as_millis() as u64) {
                if last_seen.is_none() {
                    println!("Receiving Lovelock events.");
                    heartbeat = Instant::now();
                }
                last_seen = Some(Instant::now());
                if let Record::Event(name) = record {
                    send(&format!("@game deadlock\n!{name}"));
                }
            }
        });
        match result {
            Ok(()) => (),
            Err(e) if e.kind() == io::ErrorKind::NotFound => last_seen = None,
            Err(e) => return Err(e.into()),
        }
        // Lovelock has no periodic heartbeat. Stop advertising after a quiet spell.
        if last_seen.is_some_and(|t| t.elapsed() >= Duration::from_secs(30)) {
            last_seen = None;
        }
        if last_seen.is_some() && Instant::now() >= heartbeat {
            send(lovelock::DECLARATIONS);
            heartbeat = Instant::now() + Duration::from_secs(2);
        }
        std::thread::sleep(Duration::from_millis(50));
    }
}
