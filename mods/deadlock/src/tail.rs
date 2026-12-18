use same_file::Handle;
use std::io::{self, Read, Seek, SeekFrom};
use std::path::Path;

#[derive(Default)]
pub struct Tail {
    file: Option<Handle>,
    started: bool,
    partial: Vec<u8>,
    oversized: bool,
}

impl Tail {
    pub fn poll(&mut self, path: &Path, mut line: impl FnMut(&str)) -> io::Result<()> {
        let first = !std::mem::replace(&mut self.started, true);
        let current = Handle::from_file(std::fs::File::open(path)?)?;
        if self.file.as_ref() != Some(&current) {
            self.file = Some(current);
            self.partial.clear();
            self.oversized = false;
        }
        let file = self.file.as_mut().unwrap().as_file_mut();
        let len = file.metadata()?.len();
        let mut offset = file.stream_position()?;
        if first || len.saturating_sub(offset) > 256 * 1024 {
            // Never play history at launch or catch up a backlog after suspend.
            file.seek(SeekFrom::End(0))?;
            self.partial.clear();
            self.oversized = false;
            return Ok(());
        }
        if len < offset {
            file.rewind()?;
            offset = 0;
            self.partial.clear();
            self.oversized = false;
        }
        let mut buf = [0; 8192];
        let mut available = file.take(len - offset);
        loop {
            let n = available.read(&mut buf)?;
            if n == 0 {
                return Ok(());
            }
            for &byte in &buf[..n] {
                if byte == b'\n' {
                    if !self.oversized {
                        if let Ok(text) = std::str::from_utf8(&self.partial) {
                            line(text);
                        }
                    }
                    self.partial.clear();
                    self.oversized = false;
                } else if self.partial.len() < 8192 {
                    self.partial.push(byte);
                } else {
                    self.oversized = true;
                }
            }
        }
    }
}
