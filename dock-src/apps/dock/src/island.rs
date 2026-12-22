//! Mac Island & Dock: the island at the top of the screen is Mac Island
//! (`MacIsland.exe`, next to `muelle.exe`), a program of its own so a problem
//! in either never takes the other down. The dock starts it once its first
//! frame is up and asks it to close when the dock exits; the island keeps a
//! single copy of itself, so starting it again (after the dock recovers from
//! a crash) does nothing.

use std::{os::windows::process::CommandExt, path::PathBuf, process::Command, time::Duration};

const CREATE_NO_WINDOW: u32 = 0x0800_0000;
const ISLAND_EXE: &str = "MacIsland.exe";

fn island_exe() -> Option<PathBuf> {
    let exe = std::env::current_exe().ok()?;
    let island = exe.parent()?.join(ISLAND_EXE);
    island.is_file().then_some(island)
}

/// Starts the island if it isn't running.
pub fn start() {
    let Some(exe) = island_exe() else {
        muelle_shell::log::line("isla: MacIsland.exe no está junto al dock");
        return;
    };
    match Command::new(&exe).creation_flags(CREATE_NO_WINDOW).spawn() {
        Ok(_) => muelle_shell::log::line("isla: iniciada"),
        Err(error) => muelle_shell::log::line(&format!("isla: no se pudo iniciar: {error}")),
    }
}

/// Asks the island to close, waiting briefly for the request to be sent.
pub fn stop() {
    let Some(exe) = island_exe() else {
        return;
    };
    if let Ok(mut child) = Command::new(&exe)
        .arg("--quit")
        .creation_flags(CREATE_NO_WINDOW)
        .spawn()
    {
        for _ in 0..20 {
            if matches!(child.try_wait(), Ok(Some(_))) {
                break;
            }
            std::thread::sleep(Duration::from_millis(50));
        }
    }
}
