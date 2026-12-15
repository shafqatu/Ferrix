//! Windows: the storage APIs list USB and SD-card disks. Writing needs an
//! administrator, so the app starts a short-lived elevated copy of itself
//! (see `helper.rs`) that locks and dismounts the stick's volumes, clears its
//! partition table and writes \\.\PhysicalDriveN directly.
//!
//! The few Win32 calls used are declared here, with their structures read by
//! byte offset, so nothing depends on a bindings crate's layout.

use super::Opened;
use crate::disks::{Disk, Volume};
use crate::{FailCode, Failure};
use std::fs::File;
use std::os::windows::io::{FromRawHandle, RawHandle};
use std::ptr::{null, null_mut};

#[allow(non_snake_case, clippy::upper_case_acronyms)]
pub(crate) mod ffi {
    use std::ffi::c_void;
    pub type HANDLE = isize;
    pub type BOOL = i32;

    pub const INVALID_HANDLE_VALUE: HANDLE = -1;
    pub const GENERIC_READ: u32 = 0x8000_0000;
    pub const GENERIC_WRITE: u32 = 0x4000_0000;
    pub const FILE_SHARE_READ: u32 = 1;
    pub const FILE_SHARE_WRITE: u32 = 2;
    pub const OPEN_EXISTING: u32 = 3;
    pub const FILE_FLAG_NO_BUFFERING: u32 = 0x2000_0000;
    pub const FILE_FLAG_WRITE_THROUGH: u32 = 0x8000_0000;
    pub const ERROR_ACCESS_DENIED: u32 = 5;
    pub const ERROR_CANCELLED: u32 = 1223;
    pub const ERROR_PIPE_CONNECTED: u32 = 535;

    pub const IOCTL_STORAGE_QUERY_PROPERTY: u32 = 0x002D_1400;
    pub const IOCTL_STORAGE_GET_DEVICE_NUMBER: u32 = 0x002D_1080;
    pub const IOCTL_DISK_GET_DRIVE_GEOMETRY_EX: u32 = 0x0007_00A0;
    pub const IOCTL_DISK_DELETE_DRIVE_LAYOUT: u32 = 0x0007_C100;
    pub const IOCTL_DISK_UPDATE_PROPERTIES: u32 = 0x0007_0140;
    pub const IOCTL_VOLUME_GET_VOLUME_DISK_EXTENTS: u32 = 0x0056_0000;
    pub const FSCTL_LOCK_VOLUME: u32 = 0x0009_0018;
    pub const FSCTL_DISMOUNT_VOLUME: u32 = 0x0009_0020;

    pub const BUS_USB: u32 = 7;
    pub const BUS_SD: u32 = 12;
    pub const BUS_MMC: u32 = 13;

    pub const PIPE_ACCESS_INBOUND: u32 = 1;
    pub const PIPE_ACCESS_OUTBOUND: u32 = 2;
    pub const FILE_FLAG_FIRST_PIPE_INSTANCE: u32 = 0x0008_0000;
    pub const PIPE_REJECT_REMOTE_CLIENTS: u32 = 8;
    pub const WAIT_OBJECT_0: u32 = 0;
    pub const SEE_MASK_NOCLOSEPROCESS: u32 = 0x40;
    pub const SW_HIDE: i32 = 0;
    pub const TOKEN_QUERY: u32 = 8;
    pub const TOKEN_ELEVATION: u32 = 20;

    #[repr(C)]
    pub struct SHELLEXECUTEINFOW {
        pub cbSize: u32,
        pub fMask: u32,
        pub hwnd: isize,
        pub lpVerb: *const u16,
        pub lpFile: *const u16,
        pub lpParameters: *const u16,
        pub lpDirectory: *const u16,
        pub nShow: i32,
        pub hInstApp: isize,
        pub lpIDList: *mut c_void,
        pub lpClass: *const u16,
        pub hkeyClass: isize,
        pub dwHotKey: u32,
        pub hIconOrMonitor: isize,
        pub hProcess: HANDLE,
    }

    #[link(name = "kernel32")]
    extern "system" {
        pub fn CreateFileW(name: *const u16, access: u32, share: u32, sa: *const c_void, disposition: u32, flags: u32, template: HANDLE) -> HANDLE;
        pub fn DeviceIoControl(h: HANDLE, code: u32, inb: *const c_void, insize: u32, outb: *mut c_void, outsize: u32, returned: *mut u32, overlapped: *mut c_void) -> BOOL;
        pub fn CloseHandle(h: HANDLE) -> BOOL;
        pub fn GetLastError() -> u32;
        pub fn FindFirstVolumeW(name: *mut u16, len: u32) -> HANDLE;
        pub fn FindNextVolumeW(h: HANDLE, name: *mut u16, len: u32) -> BOOL;
        pub fn FindVolumeClose(h: HANDLE) -> BOOL;
        pub fn GetVolumePathNamesForVolumeNameW(volume: *const u16, names: *mut u16, len: u32, returned: *mut u32) -> BOOL;
        pub fn GetVolumeInformationW(root: *const u16, name: *mut u16, name_len: u32, serial: *mut u32, max_component: *mut u32, flags: *mut u32, fs: *mut u16, fs_len: u32) -> BOOL;
        pub fn GetDiskFreeSpaceExW(dir: *const u16, avail: *mut u64, total: *mut u64, free: *mut u64) -> BOOL;
        pub fn GetWindowsDirectoryW(buf: *mut u16, len: u32) -> u32;
        pub fn CreateNamedPipeW(name: *const u16, open_mode: u32, pipe_mode: u32, max: u32, out_size: u32, in_size: u32, timeout: u32, sa: *const c_void) -> HANDLE;
        pub fn ConnectNamedPipe(h: HANDLE, overlapped: *mut c_void) -> BOOL;
        pub fn WaitForSingleObject(h: HANDLE, ms: u32) -> u32;
        pub fn GetExitCodeProcess(h: HANDLE, code: *mut u32) -> BOOL;
        pub fn GetCurrentProcess() -> HANDLE;
        pub fn GetCurrentProcessId() -> u32;
        pub fn Sleep(ms: u32);
    }
    #[link(name = "advapi32")]
    extern "system" {
        pub fn OpenProcessToken(process: HANDLE, access: u32, token: *mut HANDLE) -> BOOL;
        pub fn GetTokenInformation(token: HANDLE, class: u32, info: *mut c_void, len: u32, returned: *mut u32) -> BOOL;
    }
    #[link(name = "shell32")]
    extern "system" {
        pub fn ShellExecuteExW(info: *mut SHELLEXECUTEINFOW) -> BOOL;
    }
}

use ffi::*;

/// Free bytes for this user on the disk holding `dir`.
pub fn free_space(dir: &std::path::Path) -> Option<u64> {
    let w = wide(&dir.display().to_string());
    let (mut avail, mut total, mut free) = (0u64, 0u64, 0u64);
    (unsafe { GetDiskFreeSpaceExW(w.as_ptr(), &mut avail, &mut total, &mut free) } != 0).then_some(avail)
}

pub(crate) fn wide(s: &str) -> Vec<u16> {
    s.encode_utf16().chain(Some(0)).collect()
}

fn from_wide(buf: &[u16]) -> String {
    let end = buf.iter().position(|&c| c == 0).unwrap_or(buf.len());
    String::from_utf16_lossy(&buf[..end])
}

/// A handle closed when dropped.
pub(crate) struct Handle(pub HANDLE);

impl Handle {
    pub fn into_raw(self) -> HANDLE {
        let h = self.0;
        std::mem::forget(self);
        h
    }
}

impl Drop for Handle {
    fn drop(&mut self) {
        if self.0 != INVALID_HANDLE_VALUE && self.0 != 0 {
            unsafe { CloseHandle(self.0) };
        }
    }
}

pub(crate) fn open(path: &str, access: u32, flags: u32) -> Result<Handle, u32> {
    let w = wide(path);
    let h = unsafe { CreateFileW(w.as_ptr(), access, FILE_SHARE_READ | FILE_SHARE_WRITE, null(), OPEN_EXISTING, flags, 0) };
    if h == INVALID_HANDLE_VALUE {
        Err(unsafe { GetLastError() })
    } else {
        Ok(Handle(h))
    }
}

fn ioctl(h: HANDLE, code: u32, input: &[u8], out: &mut [u8]) -> Result<u32, u32> {
    let mut returned = 0u32;
    let ok = unsafe {
        DeviceIoControl(
            h,
            code,
            if input.is_empty() { null() } else { input.as_ptr() as *const _ },
            input.len() as u32,
            if out.is_empty() { null_mut() } else { out.as_mut_ptr() as *mut _ },
            out.len() as u32,
            &mut returned,
            null_mut(),
        )
    };
    if ok != 0 {
        Ok(returned)
    } else {
        Err(unsafe { GetLastError() })
    }
}

fn le32(b: &[u8], at: usize) -> u32 {
    u32::from_le_bytes(b[at..at + 4].try_into().unwrap())
}
fn le64(b: &[u8], at: usize) -> u64 {
    u64::from_le_bytes(b[at..at + 8].try_into().unwrap())
}

struct Descriptor {
    removable: bool,
    bus: u32,
    vendor: String,
    product: String,
    serial: String,
}

fn descriptor(h: HANDLE) -> Option<Descriptor> {
    // STORAGE_PROPERTY_QUERY { StorageDeviceProperty, PropertyStandardQuery }
    let query = [0u8; 12];
    let mut out = vec![0u8; 1024];
    ioctl(h, IOCTL_STORAGE_QUERY_PROPERTY, &query, &mut out).ok()?;
    let text = |off: u32| -> String {
        let off = off as usize;
        if off == 0 || off >= out.len() {
            return String::new();
        }
        let s = &out[off..];
        let end = s.iter().position(|&c| c == 0).unwrap_or(s.len());
        String::from_utf8_lossy(&s[..end]).trim().to_string()
    };
    // STORAGE_DEVICE_DESCRIPTOR: RemovableMedia at 10, VendorIdOffset 12,
    // ProductIdOffset 16, SerialNumberOffset 24, BusType 28.
    Some(Descriptor {
        removable: out[10] != 0,
        bus: le32(&out, 28),
        vendor: text(le32(&out, 12)),
        product: text(le32(&out, 16)),
        serial: text(le32(&out, 24)),
    })
}

/// (disk size, bytes per sector) from DISK_GEOMETRY_EX.
fn geometry(h: HANDLE) -> Option<(u64, u32)> {
    let mut out = [0u8; 256];
    ioctl(h, IOCTL_DISK_GET_DRIVE_GEOMETRY_EX, &[], &mut out).ok()?;
    Some((le64(&out, 24), le32(&out, 20)))
}

fn extents_disks(h: HANDLE) -> Vec<u32> {
    let mut out = vec![0u8; 8 + 24 * 32];
    if ioctl(h, IOCTL_VOLUME_GET_VOLUME_DISK_EXTENTS, &[], &mut out).is_err() {
        return vec![];
    }
    let count = le32(&out, 0).min(32) as usize;
    (0..count).map(|i| le32(&out, 8 + i * 24)).collect()
}

/// The disks holding Windows itself.
fn system_disks() -> Vec<u32> {
    let mut buf = [0u16; 300];
    let n = unsafe { GetWindowsDirectoryW(buf.as_mut_ptr(), buf.len() as u32) } as usize;
    let dir = from_wide(&buf[..n.min(buf.len())]);
    let Some(letter) = dir.get(..2) else { return vec![] };
    match open(&format!(r"\\.\{letter}"), 0, 0) {
        Ok(h) => extents_disks(h.0),
        Err(_) => vec![],
    }
}

struct VolInfo {
    guid_path: String,
    disks: Vec<u32>,
    letters: Vec<String>,
    label: String,
    fs: String,
    size: u64,
    used: Option<u64>,
}

fn volumes() -> Vec<VolInfo> {
    let mut list = Vec::new();
    let mut name = [0u16; 512];
    let find = unsafe { FindFirstVolumeW(name.as_mut_ptr(), name.len() as u32) };
    if find == INVALID_HANDLE_VALUE {
        return list;
    }
    loop {
        let guid_path = from_wide(&name);
        let guid_w = wide(&guid_path);
        let disks = open(guid_path.trim_end_matches('\\'), 0, 0).map(|h| extents_disks(h.0)).unwrap_or_default();

        let mut paths = [0u16; 1024];
        let mut returned = 0u32;
        let mut letters = Vec::new();
        if unsafe { GetVolumePathNamesForVolumeNameW(guid_w.as_ptr(), paths.as_mut_ptr(), paths.len() as u32, &mut returned) } != 0 {
            for p in paths[..(returned as usize).min(paths.len())].split(|&c| c == 0) {
                if !p.is_empty() {
                    letters.push(String::from_utf16_lossy(p));
                }
            }
        }

        let mut label = [0u16; 261];
        let mut fs = [0u16; 261];
        let (mut serial, mut maxc, mut flags) = (0u32, 0u32, 0u32);
        let have_fs = unsafe {
            GetVolumeInformationW(guid_w.as_ptr(), label.as_mut_ptr(), label.len() as u32, &mut serial, &mut maxc, &mut flags, fs.as_mut_ptr(), fs.len() as u32)
        } != 0;
        let (mut avail, mut total, mut free) = (0u64, 0u64, 0u64);
        let have_space = unsafe { GetDiskFreeSpaceExW(guid_w.as_ptr(), &mut avail, &mut total, &mut free) } != 0;

        list.push(VolInfo {
            guid_path,
            disks,
            letters,
            label: if have_fs { from_wide(&label) } else { String::new() },
            fs: if have_fs { from_wide(&fs) } else { String::new() },
            size: if have_space { total } else { 0 },
            used: if have_space { Some(total.saturating_sub(free)) } else { None },
        });
        if unsafe { FindNextVolumeW(find, name.as_mut_ptr(), name.len() as u32) } == 0 {
            break;
        }
    }
    unsafe { FindVolumeClose(find) };
    list
}

pub fn list_removable() -> Result<Vec<Disk>, String> {
    let system = system_disks();
    let vols = volumes();
    let mut out = Vec::new();
    for n in 0u32..64 {
        let Ok(h) = open(&format!(r"\\.\PhysicalDrive{n}"), 0, 0) else { continue };
        let Some(desc) = descriptor(h.0) else { continue };
        let usb_or_card = matches!(desc.bus, BUS_USB | BUS_SD | BUS_MMC);
        if !(usb_or_card || desc.removable) || system.contains(&n) {
            continue;
        }
        let Some((size, _)) = geometry(h.0) else { continue };
        if size == 0 {
            continue;
        }
        let mine: Vec<&VolInfo> = vols.iter().filter(|v| v.disks.contains(&n)).collect();
        // A volume spread over this and another disk: not a plain stick.
        if mine.iter().any(|v| v.disks.iter().any(|d| *d != n)) {
            continue;
        }
        let letters: Vec<String> = mine.iter().flat_map(|v| v.letters.iter().map(|l| l.trim_end_matches('\\').to_string())).collect();
        let mut name = format!("{} {}", desc.vendor, desc.product).trim().to_string();
        if name.is_empty() {
            name = "USB stick".into();
        }
        let bus = match desc.bus {
            BUS_USB => "USB",
            BUS_SD | BUS_MMC => "SD card",
            _ => "Removable",
        }
        .to_string();
        let volumes = mine
            .iter()
            .map(|v| Volume {
                device: v.guid_path.clone(),
                label: v.label.clone(),
                fs: v.fs.clone(),
                size: v.size,
                used: v.used,
                mount: v.letters.first().cloned(),
            })
            .collect();
        let guids: Vec<&str> = mine.iter().map(|v| v.guid_path.as_str()).collect();
        out.push(Disk {
            id: n.to_string(),
            short_name: format!("Disk {n}"),
            display_id: if letters.is_empty() { format!("Disk {n}") } else { format!("Disk {n} · {}", letters.join(" ")) },
            fingerprint: format!("{name}|{}|{size}|{}", desc.serial, guids.join(",")),
            name,
            size,
            bus,
            volumes,
            test: false,
        });
    }
    Ok(out)
}

/// Runs with administrator rights (the elevated helper, or an app started
/// as administrator).
pub fn open_disk(disk: &Disk) -> Result<Opened, Failure> {
    let n: u32 = disk.id.parse().map_err(|_| Failure::new(FailCode::Io, "That isn’t a disk number.").detail(disk.id.clone()))?;
    let busy = |why: String| {
        Failure::new(
            FailCode::Busy,
            format!("Something is using “{}”. Close any files or windows from it and try again. Nothing was written.", disk.name),
        )
        .detail(why)
    };
    // Lock and dismount every volume on the stick, and keep them locked
    // until writing is over, so Windows can't mount them mid-write.
    let mut locked: Vec<Handle> = Vec::new();
    for v in volumes().into_iter().filter(|v| v.disks.contains(&n)) {
        let path = v.guid_path.trim_end_matches('\\').to_string();
        let h = open(&path, GENERIC_READ | GENERIC_WRITE, 0).map_err(|e| {
            if e == ERROR_ACCESS_DENIED {
                Failure::new(FailCode::Permission, "Permission wasn’t given, so nothing was written.")
            } else {
                busy(format!("opening {path}: error {e}"))
            }
        })?;
        let mut done = false;
        for _ in 0..20 {
            if ioctl(h.0, FSCTL_LOCK_VOLUME, &[], &mut []).is_ok() {
                done = true;
                break;
            }
            unsafe { Sleep(250) };
        }
        if !done {
            return Err(busy(format!("{} stays in use", v.letters.first().cloned().unwrap_or(path))));
        }
        let _ = ioctl(h.0, FSCTL_DISMOUNT_VOLUME, &[], &mut []);
        locked.push(h);
    }
    let h = open(&format!(r"\\.\PhysicalDrive{n}"), GENERIC_READ | GENERIC_WRITE, FILE_FLAG_NO_BUFFERING | FILE_FLAG_WRITE_THROUGH).map_err(|e| {
        if e == ERROR_ACCESS_DENIED {
            Failure::new(FailCode::Permission, "Permission wasn’t given, so nothing was written.")
        } else {
            Failure::new(FailCode::Io, "The stick couldn’t be opened.").detail(format!("error {e}"))
        }
    })?;
    // The old partitions go first, so nothing remounts while writing.
    let _ = ioctl(h.0, IOCTL_DISK_DELETE_DRIVE_LAYOUT, &[], &mut []);
    let sector = geometry(h.0).map(|g| g.1).unwrap_or(512).max(512) as usize;
    let file = unsafe { File::from_raw_handle(h.into_raw() as RawHandle) };
    Ok(Opened { file, align: sector.max(4096), guard: Some(Box::new(locked)) })
}

pub fn finish_disk(disk: &Disk) {
    if let Ok(h) = open(&format!(r"\\.\PhysicalDrive{}", disk.id), GENERIC_READ, 0) {
        let _ = ioctl(h.0, IOCTL_DISK_UPDATE_PROPERTIES, &[], &mut []);
    }
}

/// Whether this process already runs as administrator.
pub fn is_elevated() -> bool {
    let mut token: HANDLE = 0;
    if unsafe { OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &mut token) } == 0 {
        return false;
    }
    let token = Handle(token);
    let mut elevated: u32 = 0;
    let mut returned = 0u32;
    let ok = unsafe { GetTokenInformation(token.0, TOKEN_ELEVATION, &mut elevated as *mut u32 as *mut _, 4, &mut returned) };
    ok != 0 && elevated != 0
}

