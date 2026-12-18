mod feed;
mod tail;
#[cfg(test)]
mod tests;

use feed::Feed;
use std::error::Error;
use std::io;
use std::net::UdpSocket;
use std::path::PathBuf;
use std::time::{Duration, SystemTime, UNIX_EPOCH};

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
    let mut tail = tail::Tail::default();
    let mut feed = Feed::default();
    println!(
        "Watching {}. Use -condebug and the FEG VPK. Ctrl+C to stop.",
        path.display()
    );
    let mut connected = false;
    loop {
        let result = tail.poll(&path, |line| {
            let now = SystemTime::now()
                .duration_since(UNIX_EPOCH)
                .unwrap_or_default();
            if let Some(packet) = feed.packet(line, now.as_millis() as u64) {
                if !connected {
                    println!("Receiving FEG events.");
                    connected = true;
                }
                if let Err(error) = socket.send_to(packet.as_bytes(), "127.0.0.1:42425") {
                    eprintln!("Mod Link send failed: {error}");
                }
            }
        });
        match result {
            Ok(()) => (),
            Err(e) if e.kind() == io::ErrorKind::NotFound => connected = false,
            Err(e) => return Err(e.into()),
        }
        std::thread::sleep(Duration::from_millis(50));
    }
}
