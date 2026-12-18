//! Optional feedback receiver. The temporary Xbox pad never submits input reports.

use std::sync::atomic::{AtomicBool, AtomicU64, Ordering::Relaxed};
use std::sync::Mutex;
use std::thread::{self, JoinHandle};
use std::time::{Duration, Instant};
use vigem_client::{Client, TargetId, Xbox360Wired};

static WORKER: Mutex<Option<JoinHandle<()>>> = Mutex::new(None);
static STOP: AtomicBool = AtomicBool::new(false);
static SAMPLE: AtomicU64 = AtomicU64::new(0);

const READY: u32 = 1 << 16;
const STALE: Duration = Duration::from_millis(350);

// Store the latest pair and both peaks together. A burst that ends between
// game frames appears in one sample, then the next read returns the held pair.
fn publish(sample: &AtomicU64, low: u8, high: u8) {
    let held = u64::from(READY | u32::from(u16::from_le_bytes([low, high])));
    let _ = sample.fetch_update(Relaxed, Relaxed, |old| {
        let [a, b] = (old as u16).to_le_bytes();
        let peaks = u16::from_le_bytes([low.max(a), high.max(b)]);
        Some((held << 16) | u64::from(peaks))
    });
}

fn take(sample: &AtomicU64) -> u32 {
    let old = sample.fetch_and(!0xffff, Relaxed);
    let peaks = old as u16;
    if peaks == 0 {
        (old >> 16) as u32
    } else {
        READY | u32::from(peaks)
    }
}

fn listen() -> Result<(), vigem_client::Error> {
    let mut pad = Xbox360Wired::new(Client::connect()?, TargetId::XBOX360_WIRED);
    pad.plugin()?;
    // Avoid an indefinite wait_ready() while Windows assigns the XInput slot.
    let start = Instant::now();
    while !matches!(pad.get_user_index(), Ok(0..=3)) {
        if STOP.load(Relaxed) || start.elapsed() >= Duration::from_secs(3) {
            return Ok(());
        }
        thread::park_timeout(Duration::from_millis(25));
    }

    // The request cancels its pending I/O on drop before the pad is unplugged.
    let mut request = std::pin::pin!(pad.request_notification()?);
    request.as_mut().request();
    SAMPLE.store(u64::from(READY) << 16, Relaxed);
    let mut last = None;
    while !STOP.load(Relaxed) {
        if let Some(event) = request.as_mut().poll(false)? {
            publish(&SAMPLE, event.large_motor, event.small_motor);
            last = Some(Instant::now());
            request.as_mut().request();
        } else {
            if last.is_some_and(|time| time.elapsed() >= STALE) {
                SAMPLE.store(u64::from(READY) << 16, Relaxed);
                last = None;
            }
            thread::park_timeout(Duration::from_millis(4));
        }
    }
    Ok(())
}

#[no_mangle]
pub extern "C" fn fag_rumble_start() {
    let _ = std::panic::catch_unwind(|| {
        let mut worker = WORKER.lock().unwrap_or_else(|e| e.into_inner());
        if worker.is_some() {
            return;
        }
        STOP.store(false, Relaxed);
        *worker = thread::Builder::new()
            .name("FAG rumble".into())
            .spawn(|| {
                let _ = std::panic::catch_unwind(listen);
                SAMPLE.store(0, Relaxed);
            })
            .ok();
    });
}

/// Bits 0..7 are low frequency, 8..15 high frequency, 16 receiver ready.
#[no_mangle]
pub extern "C" fn fag_rumble_read() -> u32 {
    take(&SAMPLE)
}

#[no_mangle]
pub extern "C" fn fag_rumble_stop() {
    let _ = std::panic::catch_unwind(|| {
        let mut worker = WORKER.lock().unwrap_or_else(|e| e.into_inner());
        if let Some(handle) = worker.take() {
            STOP.store(true, Relaxed);
            handle.thread().unpark();
            let _ = handle.join();
        }
        SAMPLE.store(0, Relaxed);
    });
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn short_bursts_survive_one_read_and_held_levels_persist() {
        let sample = AtomicU64::new(0);
        assert_eq!(take(&sample), 0);
        publish(&sample, 0x42, 0x14);
        publish(&sample, 0x03, 0x80);
        publish(&sample, 0, 0);
        assert_eq!(take(&sample), READY | 0x8042);
        assert_eq!(take(&sample), READY);
        publish(&sample, 0x10, 0x20);
        assert_eq!(take(&sample), READY | 0x2010);
        assert_eq!(take(&sample), READY | 0x2010);
    }
}
