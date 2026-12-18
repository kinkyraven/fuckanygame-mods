pub const DECLARATIONS: &str = "@game deadlock\n@event death\n@event kill\n@event assist\n@event ability_used\n@event cooldown_ready";

#[derive(Default)]
pub struct Feed {
    // A newly created HUD starts its own sequence. Retired HUDs cannot resume.
    cursor: (u64, u64),
}

impl Feed {
    pub fn packet(&mut self, line: &str, now_ms: u64) -> Option<&'static str> {
        let (prefix, body) = line.split_once("[FEG-DL/1] ")?;
        let channel = prefix
            .trim_start_matches(|c: char| c.is_ascii_digit() || " /:-.\t".contains(c))
            .trim();
        if !matches!(
            channel,
            "" | "[Console]" | "[Panorama]" | "[PanoramaScript]"
        ) {
            return None;
        }
        let mut fields = body.split_ascii_whitespace();
        let started = fields.next()?.parse::<u64>().ok()?;
        let sequence = fields.next()?.parse::<u64>().ok()?;
        let time = fields.next()?.parse::<u64>().ok()?;
        if started == 0
            || sequence == 0
            || started > time
            || time.abs_diff(now_ms) > 2000
            || (started, sequence) <= self.cursor
        {
            return None;
        }
        // Never copy game text into the Mod Link protocol.
        let packet = match fields.next()? {
            "heartbeat" => DECLARATIONS,
            "kill" => "@game deadlock\n!kill",
            "assist" => "@game deadlock\n!assist",
            "death" => "@game deadlock\n!death",
            "ability_used" => "@game deadlock\n!ability_used",
            "cooldown_ready" => "@game deadlock\n!cooldown_ready",
            _ => return None,
        };
        if fields.next().is_some() {
            return None;
        }
        self.cursor = (started, sequence);
        Some(packet)
    }
}
