//! Opens the player's own copy of the game in a window and forwards what
//! `signals.js` reads to Fuck Any Game. The game files are never changed.
#![windows_subsystem = "windows"]

use std::error::Error;
use std::net::UdpSocket;
use std::path::{Component, Path, PathBuf};
use std::{env, fs};

use percent_encoding::percent_decode_str;
use tao::dpi::LogicalSize;
use tao::event::{Event, WindowEvent};
use tao::event_loop::{ControlFlow, EventLoop};
use tao::window::WindowBuilder;
use wry::http::{header::{CONTENT_SECURITY_POLICY, CONTENT_TYPE}, Response};
use wry::{PageLoadEvent, WebContext, WebViewBuilder, WebViewBuilderExtWindows};

const TITLE: &str = "Degrees of Lewdity";
// Browser saves belong to this address, so it must never change.
const HOME: &str = "fag://degrees-of-lewdity/";
const SIGNALS: &str = include_str!("signals.js");
const FEED: &str = "127.0.0.1:42425";
const HELLO: &str = "\
@game degrees-of-lewdity
@event orgasm
@var active 0 1
@var scene 0 100
@var thrust 0 100
@var front 0 100
@var front_thrust 0 100
@var back 0 100
@var back_thrust 0 100
@var mouth 0 100
@var arousal 0 100
@var nonconsent 0 1
";
// The game's own policy, so scripts added to a modded copy can't reach the network either.
const POLICY: &str = "default-src 'self' 'unsafe-inline' 'unsafe-eval' data: blob:";

/// A file dropped on the companion, then the last one played, then a picker.
fn game_file(data: &Path) -> Option<PathBuf> {
    let saved = data.join("game.txt");
    let html = |file: &PathBuf| file.is_file()
        && file.extension().is_some_and(|kind| kind.eq_ignore_ascii_case("html"));
    let file = env::args_os().nth(1).map(PathBuf::from).filter(html)
        .or_else(|| fs::read_to_string(&saved).ok().map(PathBuf::from).filter(html))
        .or_else(|| rfd::FileDialog::new().set_title(TITLE).add_filter("HTML", &["html"]).pick_file())?
        .canonicalize().ok()?;
    let _ = fs::write(saved, file.to_str()?);
    Some(file)
}

/// The game page, or a web file beside it such as an image. Never anything outside its folder.
fn read(game: &Path, path: &str) -> Option<(Vec<u8>, &'static str)> {
    let path = percent_decode_str(path).decode_utf8().ok()?;
    let path = Path::new(path.trim_start_matches('/'));
    // Plain names only: `..`, drives and network shares would leave the folder.
    if !path.components().all(|part| matches!(part, Component::Normal(_))) {
        return None;
    }
    let file = if path.as_os_str().is_empty() { game.to_owned() } else { game.parent()?.join(path) };
    let kind = match file.extension()?.to_str()?.to_ascii_lowercase().as_str() {
        "html" => "text/html; charset=utf-8",
        "js" => "text/javascript",
        "css" => "text/css",
        "json" => "application/json",
        "svg" => "image/svg+xml",
        "png" => "image/png",
        "gif" => "image/gif",
        "jpg" => "image/jpeg",
        "webp" => "image/webp",
        "mp3" => "audio/mpeg",
        "wav" => "audio/wav",
        // ModLoader copies can load mods from beside the game.
        "zip" => "application/zip",
        _ => return None,
    };
    Some((fs::read(file).ok()?, kind))
}

/// Page scripts can only send this game's values and its orgasm event, never other commands.
fn packet(body: &str) -> String {
    let value = |line: &str| line.split_once('=').is_some_and(|(name, value)|
        name.bytes().all(|b| b == b'_' || b.is_ascii_lowercase()) && value.parse::<u8>().is_ok());
    let lines: Vec<_> = body.lines().filter(|line| *line == "!orgasm" || value(line)).collect();
    HELLO.to_owned() + &lines.join("\n")
}

/// Every value at 0, so toys rest as soon as the window closes or reloads.
fn rest() -> String {
    let names = HELLO.lines().filter_map(|line| line.strip_prefix("@var ")?.split(' ').next());
    HELLO.to_owned() + &names.map(|name| format!("{name}=0")).collect::<Vec<_>>().join("\n")
}

fn main() {
    if let Err(error) = run() {
        rfd::MessageDialog::new().set_title(TITLE).set_level(rfd::MessageLevel::Error)
            .set_description(error.to_string()).show();
    }
}

fn run() -> Result<(), Box<dyn Error>> {
    let data = PathBuf::from(env::var("LOCALAPPDATA")?).join("FEG Degrees of Lewdity");
    fs::create_dir_all(&data)?;
    let Some(game) = game_file(&data) else { return Ok(()) };
    let feed = UdpSocket::bind("127.0.0.1:0")?;
    feed.connect(FEED)?;

    let events = EventLoop::new();
    let window = WindowBuilder::new().with_title(TITLE)
        .with_inner_size(LogicalSize::new(1280, 900)).build(&events)?;
    let mut context = WebContext::new(Some(data));
    let _view = WebViewBuilder::new_with_web_context(&mut context)
        .with_custom_protocol("fag".into(), move |_, request| {
            let found = read(&game, request.uri().path());
            let (status, (body, kind)) = found.map_or((404, Default::default()), |file| (200, file));
            Response::builder().status(status).header(CONTENT_TYPE, kind)
                .header(CONTENT_SECURITY_POLICY, POLICY).body(body.into()).unwrap()
        })
        .with_https_scheme(true)
        .with_navigation_handler(|url| url.starts_with("https://fag."))
        .with_initialization_script(SIGNALS)
        .with_ipc_handler({
            let feed = feed.try_clone()?;
            move |message| { let _ = feed.send(packet(message.body()).as_bytes()); }
        })
        .with_on_page_load_handler({
            let feed = feed.try_clone()?;
            move |event, _| if let PageLoadEvent::Started = event { let _ = feed.send(rest().as_bytes()); }
        })
        .with_url(HOME)
        .build(&window)?;

    events.run(move |event, _, flow| {
        *flow = ControlFlow::Wait;
        if let Event::WindowEvent { event: WindowEvent::CloseRequested, .. } = event {
            let _ = feed.send(rest().as_bytes());
            *flow = ControlFlow::Exit;
        }
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn serves_only_web_files_in_the_game_folder() {
        let root = env::temp_dir().join(format!("feg-dol-{}", std::process::id()));
        fs::create_dir_all(root.join("game/img")).unwrap();
        for file in ["secret.html", "game/any name.html", "game/img/a b.png", "game/B.PNG", "game/notes.txt"] {
            fs::write(root.join(file), file).unwrap();
        }
        let game = root.join("game/any name.html").canonicalize().unwrap();
        assert_eq!(read(&game, "/").unwrap().0, b"game/any name.html");
        assert_eq!(read(&game, "/img/a%20b.png").unwrap(), (b"game/img/a b.png".to_vec(), "image/png"));
        assert_eq!(read(&game, "/B.PNG").unwrap().1, "image/png");
        // This computer's own share, so the file does exist.
        let share = game.display().to_string().replace(r"\\?\", r"\\localhost\").replacen(':', "$", 1);
        let outside = format!("/{}", root.join("secret.html").display());
        for path in ["/../secret.html", "/%2e%2e/secret.html", "/..\\secret.html", &share, &outside, "/notes.txt", "/missing.png", "/img"] {
            assert!(read(&game, path).is_none(), "{path}");
        }
        fs::remove_dir_all(root).unwrap();
    }

    #[test]
    fn page_scripts_cannot_send_other_commands() {
        let sent = packet("back_thrust=80\n!orgasm\n@game other\n~pain shock 100\n{\"game\":\"x\"}\n!hit\n~a=1\nscene=x");
        assert_eq!(sent.strip_prefix(HELLO), Some("back_thrust=80\n!orgasm"));
    }

    #[test]
    fn closing_rests_every_value() {
        let sent = rest();
        assert_eq!(sent.matches("=0").count(), HELLO.matches("@var").count());
        assert!(sent.contains("\nactive=0\n") && sent.contains("\nback_thrust=0\n"));
    }
}
