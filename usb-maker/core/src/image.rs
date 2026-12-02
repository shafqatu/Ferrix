//! What an image file is, before anything is written.

use crate::{FailCode, Failure};
use serde::{Deserialize, Serialize};
use std::fs::File;
use std::io::{self, BufReader, Read, Seek, SeekFrom};
use std::path::{Path, PathBuf};
use std::time::UNIX_EPOCH;

#[derive(Debug, Clone, Copy, Serialize, Deserialize, PartialEq, Eq)]
#[serde(rename_all = "lowercase")]
pub enum Compression {
    None,
    Zstd,
    Xz,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct ImageInfo {
    pub path: String,
    pub file_name: String,
    pub compression: Compression,
    /// Bytes in the file itself.
    pub file_size: u64,
    /// Bytes that go on the stick (the unpacked size for .zst and .xz).
    pub size: u64,
    /// When the file was last changed, in seconds since 1970 (its build time).
    pub built: u64,
    pub gpt: Option<Gpt>,
    /// A GPT disk with an EFI system partition and a root or /usr partition
    /// for a known architecture, like every Ferrix image.
    pub ferrix: bool,
    /// "x86_64" or "arm64", from the root partition's type.
    pub arch: Option<String>,
    /// The partition table describes a bigger disk than the file holds: the
    /// image was cut short, or is still being built.
    pub incomplete: bool,
    /// A newer build of the same machine type next to this image (Ferrix's
    /// out/<arch>-hardware vs out/<arch>), as `scripts/usb.sh` warns.
    pub newer_build: Option<NewerBuild>,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct Gpt {
    pub sector_size: u32,
    /// The disk size the partition table was made for.
    pub disk_bytes: u64,
    pub partitions: Vec<Partition>,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct Partition {
    pub type_guid: String,
    pub name: String,
    pub first_lba: u64,
    pub last_lba: u64,
}

#[derive(Debug, Clone, Serialize, Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct NewerBuild {
    pub path: String,
    pub built: u64,
}

const ESP: &str = "C12A7328-F81F-11D2-BA4B-00A0C93EC93B";
/// Discoverable Partitions Specification: root and /usr per architecture.
const ARCH_TYPES: &[(&str, &str)] = &[
    ("4F68BCE3-E8CD-4DB1-96E7-FBCAF984B709", "x86_64"), // root x86-64
    ("8484680C-9521-48C6-9C11-B0720656F69E", "x86_64"), // usr x86-64
    ("B921B045-1DF0-41C3-AF44-4C6F280D3FAE", "arm64"),  // root arm64
    ("B0E01050-EE5F-4390-949A-9101B17104E9", "arm64"),  // usr arm64
];

fn unreadable(path: &Path, why: impl Into<String>) -> Failure {
    Failure::new(FailCode::ImageUnreadable, "This file can’t be used as an image.")
        .detail(format!("{}: {}", path.display(), why.into()))
}

/// Looks at an image without changing it.
pub fn inspect(path: &Path) -> Result<ImageInfo, Failure> {
    let meta = std::fs::metadata(path).map_err(|e| unreadable(path, e.to_string()))?;
    if !meta.is_file() {
        return Err(unreadable(path, "not a regular file"));
    }
    let file_size = meta.len();
    if file_size == 0 {
        return Err(unreadable(path, "the file is empty"));
    }
    let built = meta
        .modified()
        .ok()
        .and_then(|t| t.duration_since(UNIX_EPOCH).ok())
        .map(|d| d.as_secs())
        .unwrap_or(0);

    let mut f = File::open(path).map_err(|e| unreadable(path, e.to_string()))?;
    let mut magic = [0u8; 6];
    let got = read_full(&mut f, &mut magic).map_err(|e| unreadable(path, e.to_string()))?;
    let compression = if got >= 4 && magic[..4] == [0x28, 0xB5, 0x2F, 0xFD] {
        Compression::Zstd
    } else if got == 6 && magic == [0xFD, b'7', b'z', b'X', b'Z', 0x00] {
        Compression::Xz
    } else {
        Compression::None
    };

    let size = match compression {
        Compression::None => file_size,
        Compression::Zstd => zstd_content_size(&mut f).map_err(|e| unreadable(path, e))?,
        Compression::Xz => xz_uncompressed_size(&mut f).map_err(|e| unreadable(path, e))?,
    };
    if size == 0 {
        return Err(unreadable(path, "the image is empty"));
    }

    // The first 64 KiB hold the protective MBR and the GPT, for 512 and 4096
    // byte sectors alike.
    let mut head = vec![0u8; 64 * 1024];
    let mut reader = open_reader_as(path, compression).map_err(|e| unreadable(path, e.to_string()))?;
    let n = read_full(&mut reader, &mut head).map_err(|e| unreadable(path, e.to_string()))?;
    head.truncate(n);
    let gpt = parse_gpt(&head);

    let arch = gpt.as_ref().and_then(|g| {
        g.partitions.iter().find_map(|p| ARCH_TYPES.iter().find(|(t, _)| *t == p.type_guid).map(|(_, a)| a.to_string()))
    });
    let has_esp = gpt.as_ref().map(|g| g.partitions.iter().any(|p| p.type_guid == ESP)).unwrap_or(false);
    let incomplete = gpt.as_ref().map(|g| g.disk_bytes > size).unwrap_or(false);

    Ok(ImageInfo {
        path: path.display().to_string(),
        file_name: path.file_name().map(|n| n.to_string_lossy().into_owned()).unwrap_or_default(),
        compression,
        file_size,
        size,
        built,
        ferrix: has_esp && arch.is_some(),
        arch,
        incomplete,
        gpt,
        newer_build: newer_build(path, built),
    })
}

/// A reader of the bytes that go on the stick (unpacked for .zst and .xz).
pub fn open_reader(info: &ImageInfo) -> io::Result<Box<dyn Read + Send>> {
    open_reader_as(Path::new(&info.path), info.compression)
}

fn open_reader_as(path: &Path, compression: Compression) -> io::Result<Box<dyn Read + Send>> {
    let f = File::open(path)?;
    match compression {
        Compression::None => Ok(Box::new(BufReader::with_capacity(1 << 20, f))),
        #[cfg(feature = "compressed")]
        Compression::Zstd => Ok(Box::new(zstd::stream::read::Decoder::new(f)?)),
        #[cfg(feature = "compressed")]
        Compression::Xz => Ok(Box::new(liblzma::read::XzDecoder::new_multi_decoder(BufReader::with_capacity(1 << 20, f)))),
        #[cfg(not(feature = "compressed"))]
        _ => Err(io::Error::new(io::ErrorKind::Unsupported, "this build can’t unpack compressed images")),
    }
}

/// Reads until `buf` is full or the end; returns how much was read.
pub(crate) fn read_full(r: &mut dyn Read, buf: &mut [u8]) -> io::Result<usize> {
    let mut n = 0;
    while n < buf.len() {
        match r.read(&mut buf[n..]) {
            Ok(0) => break,
            Ok(k) => n += k,
            Err(e) if e.kind() == io::ErrorKind::Interrupted => {}
            Err(e) => return Err(e),
        }
    }
    Ok(n)
}

fn guid(b: &[u8]) -> String {
    format!(
        "{:08X}-{:04X}-{:04X}-{:02X}{:02X}-{:02X}{:02X}{:02X}{:02X}{:02X}{:02X}",
        u32::from_le_bytes([b[0], b[1], b[2], b[3]]),
        u16::from_le_bytes([b[4], b[5]]),
        u16::from_le_bytes([b[6], b[7]]),
        b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]
    )
}

fn le64(b: &[u8], at: usize) -> u64 {
    u64::from_le_bytes(b[at..at + 8].try_into().unwrap())
}

fn le32(b: &[u8], at: usize) -> u32 {
    u32::from_le_bytes(b[at..at + 4].try_into().unwrap())
}

/// Parses a GPT from the start of a disk image (512- or 4096-byte sectors).
pub fn parse_gpt(head: &[u8]) -> Option<Gpt> {
    for sector in [512usize, 4096] {
        if head.len() < sector + 92 || &head[sector..sector + 8] != b"EFI PART" {
            continue;
        }
        let h = &head[sector..];
        let alternate_lba = le64(h, 32);
        let entries_lba = le64(h, 72) as usize;
        let count = le32(h, 80) as usize;
        let entry_size = le32(h, 84) as usize;
        if entry_size < 128 || count > 1024 {
            return None;
        }
        let mut partitions = Vec::new();
        for i in 0..count {
            let at = entries_lba * sector + i * entry_size;
            if at + 128 > head.len() {
                break;
            }
            let e = &head[at..at + 128];
            if e[..16].iter().all(|&x| x == 0) {
                continue;
            }
            let name: Vec<u16> = e[56..128].chunks(2).map(|c| u16::from_le_bytes([c[0], c[1]])).take_while(|&c| c != 0).collect();
            partitions.push(Partition {
                type_guid: guid(&e[..16]),
                name: String::from_utf16_lossy(&name),
                first_lba: le64(e, 32),
                last_lba: le64(e, 40),
            });
        }
        let my_lba = le64(h, 24);
        let last_lba = alternate_lba.max(my_lba).max(partitions.iter().map(|p| p.last_lba).max().unwrap_or(0));
        return Some(Gpt { sector_size: sector as u32, disk_bytes: (last_lba + 1) * sector as u64, partitions });
    }
    None
}

/// The unpacked size from a zstd frame header.
fn zstd_content_size(f: &mut File) -> Result<u64, String> {
    let mut h = [0u8; 18];
    f.seek(SeekFrom::Start(0)).map_err(|e| e.to_string())?;
    let n = read_full(f, &mut h).map_err(|e| e.to_string())?;
    if n < 6 {
        return Err("the zstd file is too short".into());
    }
    let fhd = h[4];
    let fcs_flag = fhd >> 6;
    let single = (fhd >> 5) & 1 == 1;
    let did_flag = fhd & 3;
    let at = 5 + if single { 0 } else { 1 } + [0, 1, 2, 4][did_flag as usize];
    let fcs_len = match (fcs_flag, single) {
        (0, true) => 1,
        (0, false) => 0,
        (1, _) => 2,
        (2, _) => 4,
        _ => 8,
    };
    if fcs_len == 0 || at + fcs_len > n {
        return Err("the zstd file doesn’t say how big the image is (compress it with `zstd` from a file, not a pipe)".into());
    }
    let mut v: u64 = 0;
    for i in (0..fcs_len).rev() {
        v = (v << 8) | h[at + i] as u64;
    }
    if fcs_len == 2 {
        v += 256;
    }
    Ok(v)
}

/// The unpacked size of an .xz file, from the index of each stream (read
/// backwards from the end, so nothing is unpacked).
fn xz_uncompressed_size(f: &mut File) -> Result<u64, String> {
    let len = f.seek(SeekFrom::End(0)).map_err(|e| e.to_string())?;
    let mut pos = len;
    let mut total: u64 = 0;
    let mut streams = 0;
    let read_at = |f: &mut File, at: u64, buf: &mut [u8]| -> Result<(), String> {
        f.seek(SeekFrom::Start(at)).map_err(|e| e.to_string())?;
        f.read_exact(buf).map_err(|e| e.to_string())
    };
    while pos > 0 {
        // Stream padding: zero bytes in groups of four.
        let mut word = [0u8; 4];
        if pos < 12 {
            return Err("the .xz file is damaged".into());
        }
        read_at(f, pos - 4, &mut word)?;
        if word == [0; 4] {
            pos -= 4;
            continue;
        }
        let mut footer = [0u8; 12];
        read_at(f, pos - 12, &mut footer)?;
        if &footer[10..12] != b"YZ" {
            return Err("the .xz file is damaged (no stream footer)".into());
        }
        let backward = (le32(&footer, 4) as u64 + 1) * 4;
        let index_start = (pos - 12).checked_sub(backward).ok_or("the .xz file is damaged")?;
        let mut index = vec![0u8; backward as usize];
        read_at(f, index_start, &mut index)?;
        if index[0] != 0 {
            return Err("the .xz file is damaged (bad index)".into());
        }
        let mut at = 1;
        let varint = |at: &mut usize| -> Result<u64, String> {
            let mut v: u64 = 0;
            for i in 0..9 {
                let b = *index.get(*at).ok_or("the .xz file is damaged")?;
                *at += 1;
                v |= ((b & 0x7F) as u64) << (7 * i);
                if b & 0x80 == 0 {
                    return Ok(v);
                }
            }
            Err("the .xz file is damaged".into())
        };
        let records = varint(&mut at)?;
        let mut blocks: u64 = 0;
        for _ in 0..records {
            let unpadded = varint(&mut at)?;
            let uncompressed = varint(&mut at)?;
            blocks += (unpadded + 3) & !3;
            total += uncompressed;
        }
        pos = index_start.checked_sub(blocks + 12).ok_or("the .xz file is damaged")?;
        streams += 1;
    }
    if streams == 0 {
        return Err("the .xz file is empty".into());
    }
    Ok(total)
}

/// `scripts/usb.sh`'s check: a USB image in out/<base>-hardware/ that is more
/// than an hour older than the newest build in out/<base>/ is probably
/// missing recent work.
fn newer_build(path: &Path, built: u64) -> Option<NewerBuild> {
    let dir = path.parent()?;
    let name = dir.file_name()?.to_string_lossy();
    let base = name.strip_suffix("-hardware")?;
    let sibling: PathBuf = dir.parent()?.join(base);
    let mut best: Option<NewerBuild> = None;
    for entry in std::fs::read_dir(&sibling).ok()? {
        let p = entry.ok()?.path();
        if p.extension().map(|e| e == "raw").unwrap_or(false) {
            let t = std::fs::metadata(&p).ok()?.modified().ok()?.duration_since(UNIX_EPOCH).ok()?.as_secs();
            if best.as_ref().map(|b| t > b.built).unwrap_or(true) {
                best = Some(NewerBuild { path: p.display().to_string(), built: t });
            }
        }
    }
    best.filter(|b| b.built > built + 3600)
}

#[cfg(test)]
pub(crate) mod tests_support {
    /// A Ferrix-like disk image of `sectors` 512-byte sectors whose partition
    /// table matches its size, filled with varied bytes after the table.
    pub fn tiny_gpt_image(sectors: u64) -> Vec<u8> {
        let mut d = tiny_gpt(sectors, sectors);
        let mut x: u32 = 0x9E37_79B9;
        for b in d[34 * 512..].iter_mut() {
            x ^= x << 13;
            x ^= x >> 17;
            x ^= x << 5;
            *b = x as u8;
        }
        d
    }

    /// A minimal GPT disk image: protective MBR, header, ESP + root x86-64.
    pub fn tiny_gpt(total_sectors: u64, table_sectors: u64) -> Vec<u8> {
        let mut d = vec![0u8; (total_sectors * 512) as usize];
        d[510] = 0x55;
        d[511] = 0xAA;
        let h = 512;
        d[h..h + 8].copy_from_slice(b"EFI PART");
        d[h + 24..h + 32].copy_from_slice(&1u64.to_le_bytes());
        d[h + 32..h + 40].copy_from_slice(&(table_sectors - 1).to_le_bytes());
        d[h + 72..h + 80].copy_from_slice(&2u64.to_le_bytes());
        d[h + 80..h + 84].copy_from_slice(&128u32.to_le_bytes());
        d[h + 84..h + 88].copy_from_slice(&128u32.to_le_bytes());
        let put = |d: &mut Vec<u8>, i: usize, ty: [u8; 16], first: u64, last: u64, name: &str| {
            let at = 1024 + i * 128;
            d[at..at + 16].copy_from_slice(&ty);
            d[at + 32..at + 40].copy_from_slice(&first.to_le_bytes());
            d[at + 40..at + 48].copy_from_slice(&last.to_le_bytes());
            for (k, c) in name.encode_utf16().enumerate() {
                d[at + 56 + 2 * k..at + 58 + 2 * k].copy_from_slice(&c.to_le_bytes());
            }
        };
        // GUIDs in their on-disk (mixed-endian) byte order.
        let esp = [0x28, 0x73, 0x2A, 0xC1, 0x1F, 0xF8, 0xD2, 0x11, 0xBA, 0x4B, 0x00, 0xA0, 0xC9, 0x3E, 0xC9, 0x3B];
        let root = [0xE3, 0xBC, 0x68, 0x4F, 0xCD, 0xE8, 0xB1, 0x4D, 0x96, 0xE7, 0xFB, 0xCA, 0xF9, 0x84, 0xB7, 0x09];
        put(&mut d, 0, esp, 34, 40, "esp");
        put(&mut d, 1, root, 41, table_sectors - 34, "root-x86-64");
        d
    }
}

#[cfg(test)]
mod tests {
    use super::tests_support::tiny_gpt;
    use super::*;

    #[test]
    fn reads_a_ferrix_gpt() {
        let img = tiny_gpt(128, 128);
        let g = parse_gpt(&img).expect("gpt");
        assert_eq!(g.sector_size, 512);
        assert_eq!(g.partitions.len(), 2);
        assert_eq!(g.partitions[0].type_guid, ESP);
        assert_eq!(g.partitions[1].name, "root-x86-64");
        assert_eq!(g.disk_bytes, 128 * 512);
    }

    #[test]
    fn spots_an_incomplete_image() {
        let dir = std::env::temp_dir().join(format!("fxusb-img-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let p = dir.join("short.raw");
        // The table describes 256 sectors, the file holds 128.
        std::fs::write(&p, tiny_gpt(128, 256)).unwrap();
        let info = inspect(&p).unwrap();
        assert!(info.incomplete);
        assert!(info.ferrix);
        assert_eq!(info.arch.as_deref(), Some("x86_64"));
        std::fs::write(&p, tiny_gpt(128, 128)).unwrap();
        assert!(!inspect(&p).unwrap().incomplete);
        std::fs::remove_dir_all(&dir).ok();
    }

    #[test]
    fn not_a_disk_image() {
        let dir = std::env::temp_dir().join(format!("fxusb-txt-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let p = dir.join("notes.img");
        std::fs::write(&p, b"hello, this is not a disk").unwrap();
        let info = inspect(&p).unwrap();
        assert!(!info.ferrix && info.gpt.is_none() && !info.incomplete);
        std::fs::remove_dir_all(&dir).ok();
    }

    #[cfg(feature = "compressed")]
    #[test]
    fn sizes_inside_zstd_and_xz() {
        use std::io::Write;
        let dir = std::env::temp_dir().join(format!("fxusb-z-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let raw = tiny_gpt(2048, 2048);
        let z = dir.join("a.raw.zst");
        let mut enc = zstd::stream::write::Encoder::new(File::create(&z).unwrap(), 3).unwrap();
        enc.set_pledged_src_size(Some(raw.len() as u64)).unwrap();
        enc.include_contentsize(true).unwrap();
        enc.write_all(&raw).unwrap();
        enc.finish().unwrap();
        let info = inspect(&z).unwrap();
        assert_eq!(info.compression, Compression::Zstd);
        assert_eq!(info.size, raw.len() as u64);
        assert!(info.ferrix);

        let x = dir.join("a.raw.xz");
        let mut enc = liblzma::write::XzEncoder::new(File::create(&x).unwrap(), 6);
        enc.write_all(&raw).unwrap();
        enc.finish().unwrap();
        let info = inspect(&x).unwrap();
        assert_eq!(info.compression, Compression::Xz);
        assert_eq!(info.size, raw.len() as u64);
        assert!(info.ferrix);
        std::fs::remove_dir_all(&dir).ok();
    }

    #[test]
    fn warns_about_a_newer_build() {
        let root = std::env::temp_dir().join(format!("fxusb-out-{}", std::process::id()));
        let hw = root.join("x86-64-hardware");
        let vm = root.join("x86-64");
        std::fs::create_dir_all(&hw).unwrap();
        std::fs::create_dir_all(&vm).unwrap();
        let img = hw.join("ferrix_0.0.1.raw");
        std::fs::write(&img, tiny_gpt(64, 64)).unwrap();
        std::fs::write(vm.join("ferrix_0.0.1.raw"), b"x").unwrap();
        let built = std::fs::metadata(&img).unwrap().modified().unwrap().duration_since(UNIX_EPOCH).unwrap().as_secs();
        // Same age: no warning. Two hours older: warning.
        assert!(newer_build(&img, built).is_none());
        assert!(newer_build(&img, built - 7200).is_some());
        std::fs::remove_dir_all(&root).ok();
    }
}
