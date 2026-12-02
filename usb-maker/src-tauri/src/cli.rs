//! The same engine from a terminal, for tests and scripts:
//!
//!   ferrix-usb-maker list                 the sticks the window would show
//!   ferrix-usb-maker inspect IMAGE        what an image is
//!   ferrix-usb-maker write IMAGE DISK     write and check (DISK as `list` names it)
//!
//! `write` asks you to type the stick's short name, like the window does,
//! unless the target is a test target (FERRIX_USB_TEST_TARGET).

use ferrix_usb_core::write::{self, Event, Job, Stage};
use ferrix_usb_core::{disks, human_size, image};
use std::io::{BufRead, IsTerminal, Write};
use std::sync::atomic::AtomicBool;

const USAGE: &str = "Usage:
  ferrix-usb-maker                        open the window
  ferrix-usb-maker list                   list the USB sticks it may write
  ferrix-usb-maker inspect IMAGE          say what an image is
  ferrix-usb-maker write IMAGE DISK [--allow-large] [--no-verify]
                                          write IMAGE to DISK and check it
Testing: FERRIX_USB_TEST_TARGET=/path/file.img lists that file as a stick named \"test\".
         FERRIX_USB_ALLOW_DISK_IMAGES=1 also lists attached disk images (macOS) and loop
         devices (Linux), which `write` accepts with --confirm NAME instead of typing.";

/// Returns Some(exit code) when the arguments asked for a command.
pub fn run(args: &[String]) -> Option<i32> {
    let cmd = args.get(1)?.as_str();
    // Arguments macOS adds when an app is opened from Finder.
    if cmd.starts_with("-psn_") {
        return None;
    }
    Some(match cmd {
        "list" => list(),
        "inspect" => match args.get(2) {
            Some(p) => inspect(p),
            None => usage(),
        },
        "write" => match (args.get(2), args.get(3)) {
            (Some(img), Some(disk)) => write_cmd(img, disk, &args[4..]),
            _ => usage(),
        },
        "-h" | "--help" | "help" => {
            println!("{USAGE}");
            0
        }
        _ => usage(),
    })
}

fn usage() -> i32 {
    eprintln!("{USAGE}");
    2
}

fn list() -> i32 {
    match disks::list() {
        Ok(list) if list.is_empty() => {
            println!("No USB sticks or other removable disks are plugged in.");
            0
        }
        Ok(list) => {
            for d in list {
                println!("{:<14} {:<32} {:>8}  {}", d.short_name, d.name, human_size(d.size), d.bus);
                for v in &d.volumes {
                    let used = v.used.map(|u| format!(", {} used", human_size(u))).unwrap_or_default();
                    println!("{:<14}   {} {}{}{}", "", if v.label.is_empty() { "(no name)" } else { &v.label }, v.fs, used, v.mount.as_ref().map(|m| format!(" at {m}")).unwrap_or_default());
                }
            }
            0
        }
        Err(e) => {
            eprintln!("{e}");
            1
        }
    }
}

fn inspect(path: &str) -> i32 {
    match image::inspect(std::path::Path::new(path)) {
        Ok(info) => {
            println!("{}", serde_json::to_string_pretty(&info).unwrap_or_default());
            if info.incomplete {
                eprintln!("This image looks incomplete, or is still being built.");
                return 1;
            }
            0
        }
        Err(e) => {
            eprintln!("{e}");
            1
        }
    }
}

fn write_cmd(img: &str, wanted: &str, flags: &[String]) -> i32 {
    let list = match disks::list() {
        Ok(l) => l,
        Err(e) => {
            eprintln!("{e}");
            return 1;
        }
    };
    let Some(disk) = list.into_iter().find(|d| disks::confirm_matches(wanted, &d.short_name) || d.id == wanted) else {
        eprintln!("{wanted} isn’t a USB stick this computer can see. `ferrix-usb-maker list` shows them.");
        return 1;
    };
    // Disk images and loop devices (listed only with FERRIX_USB_ALLOW_DISK_IMAGES=1)
    // stand in for sticks in tests, so they may be confirmed with --confirm.
    let test_device = disk.bus.starts_with("Disk image") || disk.bus.starts_with("Loop device");
    let scripted = flags.windows(2).find(|w| w[0] == "--confirm").map(|w| w[1].clone());
    let typed = if disk.test {
        disk.short_name.clone()
    } else if let (true, Some(name)) = (test_device, scripted) {
        name
    } else {
        if !std::io::stdin().is_terminal() {
            eprintln!("Writing a real stick needs a person at a terminal to confirm. Nothing was written.");
            return 1;
        }
        println!("About to ERASE {} ({}, {}) and write {img}.", disk.display_id, disk.name, human_size(disk.size));
        for v in &disk.volumes {
            println!("  Now on it: {} {} {}", v.label, v.fs, v.used.map(|u| format!("{} used", human_size(u))).unwrap_or_default());
        }
        print!("Type {} to erase it, or anything else to stop: ", disk.short_name);
        let _ = std::io::stdout().flush();
        let mut line = String::new();
        let _ = std::io::stdin().lock().read_line(&mut line);
        line.trim().to_string()
    };
    let job = Job {
        image: img.into(),
        disk,
        typed,
        allow_large: flags.iter().any(|f| f == "--allow-large"),
        verify: !flags.iter().any(|f| f == "--no-verify"),
    };
    let cancel = AtomicBool::new(false);
    let mut last_stage = None;
    let mut emit = |e: Event| match e {
        Event::Stage { stage } => {
            if last_stage.is_some() {
                println!();
            }
            last_stage = Some(stage);
            print!(
                "{}",
                match stage {
                    Stage::Permission => "Asking for permission…",
                    Stage::Preparing => "Getting the stick ready…",
                    Stage::Writing => "Writing…",
                    Stage::Verifying => "Checking…",
                    Stage::Ejecting => "Ejecting…",
                }
            );
            let _ = std::io::stdout().flush();
        }
        Event::Progress { done, total, rate, .. } => {
            print!("\r{:<10} {:>3}%  {} of {}  {:.0} MB/s   ", if last_stage == Some(Stage::Verifying) { "Checking" } else { "Writing" }, done * 100 / total.max(1), human_size(done), human_size(total), rate / 1e6);
            let _ = std::io::stdout().flush();
        }
        _ => {}
    };
    match write::run(&job, &cancel, &mut emit) {
        Ok(s) => {
            println!();
            println!("Done: {} bytes written{}. SHA-256 {}", s.bytes, if s.verified { " and checked" } else { " (not checked)" }, s.sha256);
            0
        }
        Err(f) => {
            println!();
            eprintln!("{f}");
            1
        }
    }
}
