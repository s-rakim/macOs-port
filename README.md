# macOS port for Windows 10

One app that gives Windows 10 a Mac-style desktop, without Windhawk:

- **The island** from [Mac Island & Dock](https://island.caliberda.com.br/) by caliberda (a Windhawk mod),
  built as a standalone program (`MacIsland.exe`), Faísca included.
- **The dock** from [Muelle](https://github.com/crafter-station/Muelle), with all its dock features and settings.
  Muelle's own top menu bar is turned off, because the island takes the top of the screen.
- **Shared settings and themes**: the dock's `config.json` holds an `island` section the island reads,
  and the island follows the dock's theme (Appearance) until a theme is picked in the island.

> Work in progress. The island builds and runs. The dock fork, the shared Settings page and the installer are still being finished.

## Layout

| Path | What it is |
|---|---|
| `src/island/mac-island-dock.wh.cpp` | Mac Island & Dock 3.5.0 source, unmodified (GPL-3.0) |
| `src/shim/windhawk_api.h` | Stand-in for Windhawk's API, so the mod builds as a normal program |
| `src/app/runtime.cpp` | The host: settings, storage (`HKCU\Software\MacIslandDock`), theme link, `--quit` / `--reload` / `--island-settings` |
| `dock-src/` | Muelle (MIT), forked at upstream commit `633943abb64e18c65a777af6fc173d84369eac3a`, with the changes below |
| `tools/` | Settings defaults generator, Windhawk settings import, `.res` writer, screenshot helper |
| `build.ps1` | Builds `dist\MacIsland.exe` |
| `build-dock.ps1` | Builds the dock (`muelle.exe`, `muelle_hook.dll`; `-Settings` for the Settings app) |

Changes in `dock-src`:
- `crates/muelle-config`: an `island` section kept as-is on save; menu bar and self-updates forced off.
- `apps/dock/src/island.rs`: starts `MacIsland.exe` with the dock and closes it when the dock exits.
- `apps/dock/build.rs`: takes a prebuilt `.res` (no resource compiler with LLVM-MinGW).

## Building

Needs: the LLVM-MinGW compiler in `toolchain\` (Windhawk's `C:\Program Files\Windhawk\Compiler`, copied whole,
plus `bin\x86_64-w64-mingw32-clang.exe`, `bin\x86_64-w64-mingw32-clang++.exe` and `bin\clang.exe` as copies of `clang-20.exe`,
and `bin\dlltool.exe` as a copy of Rust's `llvm-ar.exe`), Python 3, Rust with the `x86_64-pc-windows-gnullvm` target,
and Node.js for the Settings app.

```powershell
.\build.ps1          # the island
.\build-dock.ps1     # the dock
```

## Licenses

- Mac Island & Dock: GPL-3.0, by caliberda. The combined work is GPL-3.0 (`LICENSE`).
- Muelle: MIT, Copyright (c) 2026 Muelle contributors (`dock-src/LICENSE`).
- `src/shim/windhawk_utils.h`: from Windhawk (GPL-3.0).
