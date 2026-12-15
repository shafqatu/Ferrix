//! What differs per system: finding removable disks, getting permission to
//! write one, unmounting it, and ejecting it afterwards.

use std::fs::File;

/// A stick opened for writing and reading back.
pub struct Opened {
    pub file: File,
    /// Writes and reads must be whole multiples of this, at aligned offsets.
    pub align: usize,
    /// Kept alive until writing is over (Windows: the locked volumes).
    pub guard: Option<Box<dyn std::any::Any + Send>>,
}

#[cfg(target_os = "macos")]
mod macos;
#[cfg(target_os = "macos")]
pub use macos::*;

#[cfg(target_os = "linux")]
mod linux;
#[cfg(target_os = "linux")]
pub use linux::*;

#[cfg(windows)]
pub(crate) mod windows;
#[cfg(windows)]
pub use self::windows::*;

#[cfg(not(any(target_os = "macos", target_os = "linux", windows)))]
mod other {
    use crate::{disks::Disk, FailCode, Failure};
    pub fn list_removable() -> Result<Vec<Disk>, String> {
        Ok(vec![])
    }
    pub fn open_disk(_: &Disk) -> Result<super::Opened, Failure> {
        Err(Failure::new(FailCode::Io, "Writing sticks isn’t supported on this system."))
    }
    pub fn finish_disk(_: &Disk) {}
}
#[cfg(not(any(target_os = "macos", target_os = "linux", windows)))]
pub use other::*;

/// Free bytes on the disk holding `dir` (for downloads), when it can be told.
pub fn free_space(dir: &std::path::Path) -> Option<u64> {
    #[cfg(unix)]
    {
        use std::os::unix::ffi::OsStrExt;
        let c = std::ffi::CString::new(dir.as_os_str().as_bytes()).ok()?;
        let mut st: libc::statvfs = unsafe { std::mem::zeroed() };
        if unsafe { libc::statvfs(c.as_ptr(), &mut st) } != 0 {
            return None;
        }
        return Some(st.f_bavail as u64 * st.f_frsize as u64);
    }
    #[cfg(windows)]
    {
        return self::windows::free_space(dir);
    }
    #[allow(unreachable_code)]
    {
        let _ = dir;
        None
    }
}

/// Flushes everything written to the stick itself.
pub fn sync(f: &File) -> std::io::Result<()> {
    #[cfg(target_os = "macos")]
    {
        use std::os::fd::AsRawFd;
        let fd = f.as_raw_fd();
        // Files: F_FULLFSYNC flushes through to the drive.
        if unsafe { libc::fcntl(fd, libc::F_FULLFSYNC) } == 0 {
            return Ok(());
        }
        // Raw disks (/dev/rdiskN) don't take fsync; their writes aren't
        // cached by the system, and this asks the drive to empty its own
        // cache. _IO('d', 22)
        const DKIOCSYNCHRONIZECACHE: libc::c_ulong = 0x2000_6416;
        if unsafe { libc::ioctl(fd, DKIOCSYNCHRONIZECACHE) } == 0 {
            return Ok(());
        }
        return match f.sync_all() {
            Err(e) if matches!(e.raw_os_error(), Some(libc::ENOTTY) | Some(libc::ENOTSUP)) => Ok(()),
            other => other,
        };
    }
    #[cfg(not(target_os = "macos"))]
    f.sync_all()
}

/// Makes reads of a test file come from the disk, not memory.
pub fn no_cache(f: &File) {
    #[cfg(target_os = "macos")]
    {
        use std::os::fd::AsRawFd;
        unsafe { libc::fcntl(f.as_raw_fd(), libc::F_NOCACHE, 1) };
    }
    #[cfg(not(target_os = "macos"))]
    let _ = f;
}

/// Before reading back: drop anything cached, so the check reads the stick.
/// (Raw devices on macOS, O_DIRECT on Linux and unbuffered handles on Windows
/// bypass the cache anyway; this covers test files.)
pub fn before_read_back(f: &File) {
    #[cfg(target_os = "linux")]
    {
        use std::os::fd::AsRawFd;
        unsafe {
            libc::fdatasync(f.as_raw_fd());
            libc::posix_fadvise(f.as_raw_fd(), 0, 0, libc::POSIX_FADV_DONTNEED);
        }
    }
    #[cfg(not(target_os = "linux"))]
    let _ = f;
}
