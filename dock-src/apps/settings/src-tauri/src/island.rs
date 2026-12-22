//! Mac Island & Dock: the island (`MacIsland.exe`, next to this app) from the
//! dock's Settings. Its settings in `config.json` ("island") go through the
//! config like the dock's; its own choices (Faísca and the rest of its
//! settings window) are saved values in the registry, which it reads again
//! when asked (`--reload`).

use std::{
    os::windows::process::CommandExt, path::PathBuf, process::Command, thread, time::Duration,
};

use serde::Serialize;
use windows::{
    Win32::{
        System::Registry::{
            HKEY, HKEY_CURRENT_USER, KEY_READ, KEY_WRITE, REG_DWORD, REG_OPTION_NON_VOLATILE,
            RRF_RT_REG_DWORD, RegCloseKey, RegCreateKeyExW, RegGetValueW, RegSetValueExW,
        },
        UI::WindowsAndMessaging::FindWindowW,
    },
    core::{HSTRING, w},
};

const CREATE_NO_WINDOW: u32 = 0x0800_0000;
const STORAGE_KEY: &str = r"Software\MacIslandDock\LocalStorage";

fn island_exe() -> Option<PathBuf> {
    let exe = std::env::current_exe()
        .ok()?
        .with_file_name("MacIsland.exe");
    exe.is_file().then_some(exe)
}

fn run_island(args: &[&str]) -> Result<(), String> {
    let exe = island_exe().ok_or_else(|| "MacIsland.exe is missing".to_owned())?;
    Command::new(exe)
        .args(args)
        .creation_flags(CREATE_NO_WINDOW)
        .spawn()
        .map(|_| ())
        .map_err(|error| error.to_string())
}

/// Our island's host window is up.
fn host_running() -> bool {
    // SAFETY: plain window lookup by class name.
    unsafe { FindWindowW(w!("MacIslandDock.IslandHost"), None).is_ok() }
}

/// The island's window is up but not ours: Windhawk's copy of the mod.
fn windhawk_running() -> bool {
    // SAFETY: plain window lookup by class name.
    let island = unsafe { FindWindowW(w!("WindhawkMacIslandDockIsland"), None).is_ok() };
    island && !host_running()
}

fn read_int(name: &str) -> Option<i32> {
    let mut data = 0u32;
    let mut size = size_of::<u32>() as u32;
    // SAFETY: the buffer is a u32 and its size is passed.
    let result = unsafe {
        RegGetValueW(
            HKEY_CURRENT_USER,
            &HSTRING::from(STORAGE_KEY),
            &HSTRING::from(name),
            RRF_RT_REG_DWORD,
            None,
            Some((&raw mut data).cast()),
            Some(&raw mut size),
        )
    };
    result.is_ok().then_some(data as i32)
}

fn write_int(name: &str, value: i32) -> Result<(), String> {
    let mut key = HKEY::default();
    // SAFETY: the key handle is closed below; the data is a u32.
    unsafe {
        RegCreateKeyExW(
            HKEY_CURRENT_USER,
            &HSTRING::from(STORAGE_KEY),
            None,
            None,
            REG_OPTION_NON_VOLATILE,
            KEY_READ | KEY_WRITE,
            None,
            &raw mut key,
            None,
        )
        .ok()
        .map_err(|error| error.to_string())?;
        let bytes = (value as u32).to_le_bytes();
        let result = RegSetValueExW(key, &HSTRING::from(name), None, REG_DWORD, Some(&bytes));
        let _ = RegCloseKey(key);
        result.ok().map_err(|error| error.to_string())
    }
}

#[derive(Serialize)]
#[serde(rename_all = "camelCase")]
pub struct IslandStatus {
    installed: bool,
    running: bool,
    windhawk: bool,
    /// The values asked for, with the island's own default where none is kept.
    values: Vec<i32>,
}

/// The island's state and the saved values `names` (each with its default).
#[tauri::command]
pub fn island_status(names: Vec<(String, i32)>) -> IslandStatus {
    IslandStatus {
        installed: island_exe().is_some(),
        running: host_running(),
        windhawk: windhawk_running(),
        values: names
            .iter()
            .map(|(name, usual)| read_int(name).unwrap_or(*usual))
            .collect(),
    }
}

/// Saves one of the island's own choices and has it read them again.
#[tauri::command]
pub fn island_set(name: String, value: i32) -> Result<(), String> {
    if !name.starts_with("island") || name.len() > 64 {
        return Err("not an island setting".to_owned());
    }
    write_int(&name, value)?;
    if host_running() {
        run_island(&["--reload"])?;
    }
    Ok(())
}

/// The island's own settings window, with all its settings (Faísca's too).
#[tauri::command]
pub async fn island_open_settings() -> Result<(), String> {
    if !host_running() {
        run_island(&[])?;
        for _ in 0..40 {
            thread::sleep(Duration::from_millis(150));
            if host_running() {
                break;
            }
        }
        // (Its window comes a moment after the host.)
        thread::sleep(Duration::from_millis(900));
    }
    run_island(&["--island-settings"])
}

/// Starts the island again (or starts it, when it's off).
#[tauri::command]
pub async fn island_restart() -> Result<(), String> {
    if host_running() {
        run_island(&["--quit"])?;
        for _ in 0..40 {
            thread::sleep(Duration::from_millis(100));
            if !host_running() {
                break;
            }
        }
    }
    run_island(&[])
}
