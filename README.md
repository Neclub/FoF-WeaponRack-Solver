# FoF Weapon Rack Solver

**Version 1.3.0**

Helper for the **Favor of Fortune – Eriak Zek** raid in EverQuest. During the weapon-rack mechanic, you need to sort axes, swords, and spears across four racks. This app takes the current rack layout (typed in by hand or read from the EQ log), finds a short sequence of moves to finish the puzzle, and can show demos, codes, and optional Discord posts.

![FoF Weapon Rack Solver interface](docs/screenshot.png)

## Download

[Latest build](https://github.com/Neclub/FoF-WeaponRack-Solver/releases/latest) — download `FoF_WeaponRack_Solver.exe` only from the [official GitHub releases](https://github.com/Neclub/FoF-WeaponRack-Solver/releases/latest).

## Features

- **Visual racks** — Sword, Spear, and Axe icons with colored borders, so the puzzle and the solved goal are easy to read at a glance.
- **Fast manual entry** — type the whole board with the keyboard or click slots and buttons with the mouse. The app refuses a fifth Sword, Spear, or Axe.
- **EverQuest log watch (optional)** — reads rack lines from your EQ chat log as they appear, or press **Scan recent** to pull the latest layout from the log.
- **Shortest solution, guaranteed** — a bidirectional breadth-first search finds the fewest legal moves.
- **Demo and Codes windows** — animated move-by-move playback and a color-coded list of move codes.
- **Discord uploads (optional)** — post puzzle/solution PNGs and an animated GIF to a Discord webhook you configure.
- **Update check** — on startup, the app tells you when a newer GitHub release is available.

## Quick Start (3 steps)

1. **Enter the 4 racks.** Type `A` (axe), `S` (sword), `D` (spear), or `Space` (gap) for each slot, or turn on EQ log monitoring in **Settings**.
2. **Solve.** Press `Enter` (or turn on **Auto solve**). The shortest move list is computed and copied to your clipboard automatically.
3. **Use it.** Paste the moves into EQ chat, or step through them in the **Demo** or **Codes** windows.

## Default Hotkeys

All bindings can be changed in **Settings**.

| Key | Action |
| --- | --- |
| `A` | Place Axe |
| `S` | Place Sword |
| `D` | Place Spear |
| `Space` | Place gap (empty slot) |
| `Backspace` | Undo last slot |
| `1`–`4` | Jump to rack 1–4 |
| Arrow keys | Move the selected slot |
| `Enter` | Solve |

## Build from Source

Install **Visual Studio 2022** with the **Desktop development with C++** workload, then run:

```bat
build.bat
```

The script builds the app icon and weapon icons, compiles with `/W4`, and runs all 4 unit test suites. The finished program is `build\FoF_WeaponRack_Solver.exe`.

## Manual

- [Read the Wiki](https://github.com/Neclub/FoF-WeaponRack-Solver/wiki) — picture guide with screenshots, an animated demo, and step-by-step instructions.
- [Read the User Manual online](https://htmlpreview.github.io/?https://github.com/Neclub/FoF-WeaponRack-Solver/blob/main/docs/Weapon-Rack-Solver-User-Manual.html) — opens as a normal web page.
- [Download the User Manual (DOCX)](https://github.com/Neclub/FoF-WeaponRack-Solver/raw/main/docs/Weapon-Rack-Solver-User-Manual.docx) — Word version.

## Antivirus / false positives

Some antivirus scanners may flag this EXE. That is a common false positive for small unsigned Windows tools that:

- Optionally monitor the EverQuest log file
- Copy paste codes to the clipboard
- Check GitHub for updates
- Optionally post to a Discord webhook you configure

The project is open source. Prefer the GitHub release binary. If Windows SmartScreen or your AV blocks it, allow / unblock that specific file, or build from source with `build.bat`.

v1.3.0 release scan: [VirusTotal report](https://www.virustotal.com/gui/file/014e77ade78412cc06ff9cebbd97aba7643991c4cdf2cf53ddf1d14c7eb14503?nocache=1) (SHA-256 `014e77ade78412cc06ff9cebbd97aba7643991c4cdf2cf53ddf1d14c7eb14503`). Maintainers refresh this link after publishing each new release on GitHub Releases.

Maintainers: see [docs/false-positive-reporting.md](docs/false-positive-reporting.md) for vendor submission steps after a release.
