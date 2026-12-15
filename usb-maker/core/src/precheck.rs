//! The check before anything is erased.
//!
//! A split image can only be known complete by reading it: a missing last
//! part leaves every name in order. So before the stick is touched:
//!
//! - with the release's description beside it, each file's SHA-256 is
//!   compared with the one described (and signed, when the signed list is
//!   there too): seconds;
//! - a .zst without a description is unpacked once to its end: zstd's own
//!   checksum and the size in its header must both hold.
//!
//! The window runs it in the background while the stick is chosen, and won't
//! erase until it has passed; the command line runs it before writing.

use crate::image::{self, read_full, ImageInfo, Precheck};
use crate::parts;
use crate::{FailCode, Failure};
use std::sync::atomic::{AtomicBool, Ordering};

/// How many bytes the check reads: for the progress bar.
pub fn total(info: &ImageInfo) -> u64 {
    match info.precheck {
        Precheck::None => 0,
        Precheck::Hashes => info.listed.as_ref().map(|l| l.files.iter().map(|f| f.size).sum()).unwrap_or(0),
        Precheck::Unpack => info.size,
    }
}

/// Runs the check; `progress(done, total)` is called as it goes.
pub fn run(info: &ImageInfo, cancel: &AtomicBool, progress: &mut dyn FnMut(u64, u64)) -> Result<(), Failure> {
    match info.precheck {
        Precheck::None => Ok(()),
        Precheck::Hashes => match &info.listed {
            Some(l) => parts::check_files(l, cancel, progress),
            None => Ok(()),
        },
        Precheck::Unpack => unpack(info, cancel, progress),
    }
}

fn ends_early(info: &ImageInfo, why: String) -> Failure {
    if info.parts.is_empty() {
        Failure::new(FailCode::ImageIncomplete, "This image is cut short or damaged. Nothing was erased.")
            .detail(format!("{}: {why}. Download it again.", info.file_name))
    } else {
        Failure::new(FailCode::PartMissing, "A part of this image is missing or damaged")
            .detail(format!(
                "{} parts ({}) were read, and the image doesn’t end where it should: {why}. If there are more parts, put them all in one folder and choose the first again. Nothing was erased.",
                info.parts.len(),
                info.parts.iter().map(|p| p.name.rsplit('.').next().unwrap_or("").to_string()).collect::<Vec<_>>().join(", ")
            ))
    }
}

fn unpack(info: &ImageInfo, cancel: &AtomicBool, progress: &mut dyn FnMut(u64, u64)) -> Result<(), Failure> {
    let mut r = image::open_reader(info).map_err(|e| ends_early(info, e.to_string()))?;
    let mut buf = vec![0u8; 4 << 20];
    let mut done = 0u64;
    loop {
        if cancel.load(Ordering::SeqCst) {
            return Err(Failure::new(FailCode::Cancelled, "The check was stopped."));
        }
        let n = read_full(&mut r, &mut buf).map_err(|e| ends_early(info, e.to_string()))?;
        if n == 0 {
            break;
        }
        done += n as u64;
        if done > info.size {
            return Err(ends_early(info, format!("it unpacks to more than the {} bytes its header says", info.size)));
        }
        progress(done.min(info.size), info.size);
    }
    if done != info.size {
        return Err(ends_early(info, format!("it unpacks to {done} of the {} bytes its header says", info.size)));
    }
    Ok(())
}
