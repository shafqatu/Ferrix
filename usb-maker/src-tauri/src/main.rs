// Ferrix USB Maker: the window (ui/) and its commands. The engine that finds
// sticks, writes and verifies is ferrix-usb-core (../core).
#![cfg_attr(not(debug_assertions), windows_subsystem = "windows")]

mod cli;

use ferrix_usb_core::write::{self, Event, Job};
use ferrix_usb_core::{disks, image, FailCode, Failure};
use serde::Serialize;
use std::sync::atomic::{AtomicBool, Ordering};
use std::sync::{Arc, Mutex};
use tauri::{AppHandle, Emitter, State};

const THEMES: &[&str] = &["Frosted", "Glass", "Gel", "Unix Classic", "Gray Classic", "Mono"];

#[derive(Default)]
struct Writer {
    cancel: Mutex<Option<Arc<AtomicBool>>>,
}

#[derive(Serialize)]
#[serde(rename_all = "camelCase")]
struct AppInfo {
    version: String,
    computer: &'static str,
    theme: String,
    /// Whether Ferrix releases can be downloaded yet (not until there is a
    /// release site).
    releases: bool,
    /// FERRIX_USB_AUTOTEST_IMAGE: go through the flow by itself, then quit.
    autotest: Option<String>,
}

fn computer() -> &'static str {
    if cfg!(windows) {
        "Windows"
    } else if cfg!(target_os = "macos") {
        "macOS"
    } else {
        "Linux"
    }
}

/// FERRIX_THEME, else the Ferrix desktop's theme when running on Ferrix
/// (~/.config/ferrix/shell.json), else Frosted.
fn theme() -> String {
    if let Ok(t) = std::env::var("FERRIX_THEME") {
        if THEMES.contains(&t.as_str()) {
            return t;
        }
    }
    let config = std::env::var_os("XDG_CONFIG_HOME")
        .map(std::path::PathBuf::from)
        .or_else(|| std::env::var_os("HOME").map(|h| std::path::PathBuf::from(h).join(".config")));
    if let Some(dir) = config {
        if let Ok(text) = std::fs::read_to_string(dir.join("ferrix/shell.json")) {
            if let Ok(v) = serde_json::from_str::<serde_json::Value>(&text) {
                if let Some(t) = v.get("theme").and_then(|t| t.as_str()).filter(|t| THEMES.contains(t)) {
                    return t.to_string();
                }
            }
        }
    }
    "Frosted".into()
}

#[tauri::command]
fn app_info(app: AppHandle) -> AppInfo {
    AppInfo {
        version: app.package_info().version.to_string(),
        computer: computer(),
        theme: theme(),
        releases: false,
        autotest: std::env::var("FERRIX_USB_AUTOTEST_IMAGE").ok(),
    }
}

#[tauri::command]
async fn inspect_image(path: String) -> Result<image::ImageInfo, Failure> {
    tauri::async_runtime::spawn_blocking(move || image::inspect(std::path::Path::new(&path)))
        .await
        .map_err(|e| Failure::new(FailCode::Io, "The image couldn’t be read.").detail(e.to_string()))?
}

#[tauri::command]
async fn list_disks() -> Result<Vec<disks::Disk>, Failure> {
    tauri::async_runtime::spawn_blocking(disks::list)
        .await
        .map_err(|e| Failure::new(FailCode::Io, "The USB sticks couldn’t be listed.").detail(e.to_string()))?
}

/// Starts writing on its own thread; progress and the result arrive as
/// "usb-write" events.
#[tauri::command]
fn start_write(app: AppHandle, writer: State<Writer>, job: Job) -> Result<(), Failure> {
    let mut slot = writer.cancel.lock().unwrap();
    if slot.is_some() {
        return Err(Failure::new(FailCode::Io, "A stick is being written already."));
    }
    // The cheap checks happen here, so mistakes show at once.
    write::check(&job)?;
    let cancel = Arc::new(AtomicBool::new(false));
    *slot = Some(cancel.clone());
    drop(slot);
    std::thread::spawn(move || {
        let mut emit = |e: Event| {
            let _ = app.emit("usb-write", &e);
        };
        #[cfg(windows)]
        let result = ferrix_usb_core::helper::run_elevated(&job, &cancel, &mut emit);
        #[cfg(not(windows))]
        let result = write::run(&job, &cancel, &mut emit);
        let last = match result {
            Ok(summary) => Event::Done(summary),
            Err(failure) => Event::Failed(failure),
        };
        if let Some(state) = tauri::Manager::try_state::<Writer>(&app) {
            *state.cancel.lock().unwrap() = None;
        }
        let _ = app.emit("usb-write", &last);
    });
    Ok(())
}

#[tauri::command]
fn cancel_write(writer: State<Writer>) {
    if let Some(c) = writer.cancel.lock().unwrap().as_ref() {
        c.store(true, Ordering::SeqCst);
    }
}

/// Opens a stick's volume in the file manager, so people can check what's on
/// it before erasing. Only mount points of listed sticks are accepted.
#[tauri::command]
fn show_files(path: String) -> Result<(), Failure> {
    let listed = disks::list()?
        .iter()
        .any(|d| d.volumes.iter().any(|v| v.mount.as_deref() == Some(path.as_str())));
    if !listed {
        return Err(Failure::new(FailCode::Io, "That isn’t on a listed stick."));
    }
    let opener = if cfg!(windows) {
        "explorer"
    } else if cfg!(target_os = "macos") {
        "open"
    } else {
        "xdg-open"
    };
    std::process::Command::new(opener)
        .arg(&path)
        .spawn()
        .map(|_| ())
        .map_err(|e| Failure::io("The files couldn’t be shown", &e))
}

#[tauri::command]
fn autotest_finish(app: AppHandle, ok: bool, message: String) {
    if std::env::var_os("FERRIX_USB_AUTOTEST_IMAGE").is_none() {
        return;
    }
    println!("autotest {}: {message}", if ok { "passed" } else { "FAILED" });
    app.exit(if ok { 0 } else { 1 });
}

fn main() {
    let args: Vec<String> = std::env::args().collect();
    #[cfg(windows)]
    if args.get(1).map(|a| a == "--helper").unwrap_or(false) {
        std::process::exit(ferrix_usb_core::helper::helper_main(&args[2..]));
    }
    if let Some(code) = cli::run(&args) {
        std::process::exit(code);
    }

    tauri::Builder::default()
        .plugin(tauri_plugin_dialog::init())
        .manage(Writer::default())
        .invoke_handler(tauri::generate_handler![app_info, inspect_image, list_disks, start_write, cancel_write, show_files, autotest_finish])
        .run(tauri::generate_context!())
        .expect("Ferrix USB Maker couldn’t start");
}
