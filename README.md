# FoF Weapon Rack Solver

**Version 1.2**

Helper for the **Favor of Fortune – Eriak Zek** raid in EverQuest. During the weapon-rack mechanic, you need to sort axes, swords, and spears across four racks. This app takes the current rack layout (typed in by hand or read from the EQ log), finds a short sequence of moves to finish the puzzle, and can show demos, codes, and optional Discord posts.

![FoF Weapon Rack Solver interface](docs/screenshot.png)

## Download

[Latest build](https://github.com/Neclub/FoF-WeaponRack-Solver/releases/latest) — download `FoF_WeaponRack_Solver.exe` only from the [official GitHub releases](https://github.com/Neclub/FoF-WeaponRack-Solver/releases/latest).

## Antivirus / false positives

Some antivirus scanners may flag this EXE. That is a common false positive for small unsigned Windows tools that:

- Optionally monitor the EverQuest log file
- Copy paste codes to the clipboard
- Check GitHub for updates
- Optionally post to a Discord webhook you configure

The project is open source. Prefer the GitHub release binary. If Windows SmartScreen or your AV blocks it, allow / unblock that specific file, or build from source with `build.bat`.

Current release scan: [VirusTotal report](https://www.virustotal.com/gui/file/42e65aecc0bd1e8b779c7794ee265f334d5081289d831ec1699836995b671176?nocache=1).

Maintainers: see [docs/false-positive-reporting.md](docs/false-positive-reporting.md) for vendor submission steps after a release.

## Manual

[Weapon Rack Solver User Manual](docs/Weapon-Rack-Solver-User-Manual.docx)
