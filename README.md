# FoF Weapon Rack Solver

**Version 1.3.0**

Helper for the **Favor of Fortune – Eriak Zek** raid in EverQuest. During the weapon-rack mechanic, you need to sort axes, swords, and spears across four racks. This app takes the current rack layout (typed in by hand or read from the EQ log), finds a short sequence of moves to finish the puzzle, and can show demos, codes, and optional Discord posts.

![FoF Weapon Rack Solver interface](docs/screenshot.png)

## Download

[Latest build](https://github.com/Neclub/FoF-WeaponRack-Solver/releases/latest) — download `FoF_WeaponRack_Solver.exe` only from the [official GitHub releases](https://github.com/Neclub/FoF-WeaponRack-Solver/releases/latest).

## Features

- **Visual racks** — Sword, Spear, and Axe icons with colored borders, so the puzzle and the solved goal are easy to read at a glance.
- **Fast manual entry** — type the whole board with the keyboard or click slots and buttons with the mouse. The app refuses a fifth Sword, Spear, or Axe.
- **EverQuest log watch (optional)** — reads rack codes that other players post in chat (via your EQ chat log file) as they appear, or press **Scan recent** to pull the latest codes from the log. See [How EQ log reading works](#how-eq-log-reading-works).
- **Shortest solution, guaranteed** — a bidirectional breadth-first search finds the fewest legal moves.
- **Demo and Codes windows** — animated move-by-move playback and a color-coded list of move codes.
- **Discord uploads (optional)** — post puzzle/solution PNGs and an animated GIF to a Discord webhook you configure.
- **Update check** — on startup, the app tells you when a newer GitHub release is available.

## Quick Start (3 steps)

1. **Enter the 4 racks.** Type `A` (axe), `S` (sword), `D` (spear), or `Space` (gap) for each slot, or turn on EQ log monitoring in **Settings** to have the racks filled in from the codes your raid posts in chat.
2. **Solve.** Press `Enter` (or turn on **Auto solve**). The shortest move list is computed and copied to your clipboard automatically.
3. **Use it.** Paste the moves into EQ chat, or step through them in the **Demo** or **Codes** windows.

## How EQ log reading works

"Reading the log" does **not** mean the app looks at the game. When you type `/log on`, EverQuest writes every chat line your character sees into a plain text file. This app reads that text file and looks for **rack codes that other players posted in chat**.

It is built for raids that **assign players to racks**. Each player is given one or more racks to watch. They type what is on their rack as a short code in chat, for example:

```
Alice tells the raid, 'R12312'
Bob tells the raid, 'R23123'
Carol tells the raid, 'R31231'
Dave tells the raid, 'R4````'
```

Because you see that chat, those lines land in your log file. The app picks the codes out, fills in each rack on your board, and (with **Auto solve** on) solves as soon as all four racks are in. Nobody has to read racks aloud, and you do not have to type anything.

- A code is `R` + rack number + the four slots top to bottom: `1` axe, `2` sword, `3` spear, `` ` `` empty (changeable in **Settings**). Example: `R12312`.
- One player can cover several racks by posting several codes in one line, for example `R12312 R23123`.
- If a rack is posted again, the newest code wins, so corrections update the board.
- You only get codes from chat your character can see (raid, group, guild, tells, and your own messages).
- The app only **reads** the file. It never sends chat, clicks, or touches the game.
- No log? You can always type the racks in by hand instead.

Setup steps and pictures are on the wiki: [EverQuest Log Monitor](https://github.com/Neclub/FoF-WeaponRack-Solver/wiki/EverQuest-Log-Monitor).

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
