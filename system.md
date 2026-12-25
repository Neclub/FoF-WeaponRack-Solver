# FoF Weapon Rack Solver — system reference

Version **1.3.0**. Windows desktop helper for the Favor of Fortune (Eriak Zek) weapon-rack mechanic in EverQuest. The app records a 4×4 rack layout, searches for a shortest legal move list, and can watch the EQ chat log, copy a paste string, animate the solution, and optionally post images to a Discord webhook.

This document is for people changing the code. Player-facing steps live in `docs/Weapon-Rack-Solver-User-Manual.html`. Release notes live in `CHANGELOG.md`.

## What the program is

One Win32 process, no installer, no third-party libraries. `WinMain` in `src/app.c` starts the UI, which is split across the `app`, `settings`, `eqlog`, `ui_draw`, `win_*` modules that share `src/app_internal.h`. Puzzle search, log parsing, image encoding, Discord upload, and the GitHub update check are separate C modules called from that UI.

```
EQ chat log ──poll──► logmon ──► board (UI)
manual keys/clicks ──────────► board (UI)
                                    │
                                    ▼  worker thread
                                 solver (bidirectional BFS)
                                    │
                    ┌───────────────┼────────────────┐
                    ▼               ▼                ▼
              clipboard        demo / codes     Discord webhook
              paste string     windows          (PNG + GIF)
```

Startup also asks GitHub whether a newer release exists. A newer tag opens a yes/no dialog; it does not download or replace the EXE.

## Puzzle rules

These rules are the contract between the raid mechanic and `wr_solve`. Changing any of them changes which boards are solvable.

| Rule | Detail |
| --- | --- |
| Board | 4 racks, 4 slots each. Slot 0 is the top; slot 3 is the bottom. |
| Weapons | Sword, Spear, Axe. A legal puzzle has **exactly 4 of each** (12 weapons). Other slots are empty. |
| Stack | Weapons occupy slots from the top downward. The moveable piece on a rack is the **bottom-most occupied slot** (highest index that is not empty). |
| Move | Take that bottom weapon and place it on a different rack. |
| Placement | On an empty rack, the weapon goes in slot 0 (the top). On a rack that already has weapons, it goes in the slot **immediately below** the current bottom (`bottom + 1`). A rack whose bottom is already slot 3 is full and cannot accept another weapon. |
| Match | The destination must be empty, or its current bottom weapon must be the **same type** as the weapon being moved. You cannot stack a sword on a spear. |
| Goal | Exactly one rack empty, and the other three racks each filled with four of one type: one sword rack, one spear rack, one axe rack. Which rack holds which type does not matter. There are 4 × 6 = **24** goal boards. |
| Already solved | Zero moves. The UI says the board is already solved. |

A gap entered by hand or read from chat (cell code 4) is **display only**. Before search, every gap is rewritten to empty (0). The solver never sees a distinct gap type.

Holes are preserved. A layout such as sword, empty, axe is not compacted. Search only removes the current bottom weapon and only inserts directly under the current bottom (or at the top of an empty rack). A hole above the bottom stays until a later placement lands in that slot.

Manual entry refuses a fifth sword, spear, or axe (`Already have 4 Swords`) and leaves the board unchanged. A log import does not apply that cap. Instead, `pull_matches` records each imported rack in `g_log_rack_mask`; once all four bits are set it runs `wr_validate_counts` and shows the `Swords n/4`-style count message. Partial imports (fewer than 4 racks) show no count error. Any manual edit or Clear resets the mask.

### Move text

Each move is `R<src><Sw|Sp|Ax>>R<dst>` with 1-based rack numbers. Example: `R4Ax>R3` moves an axe from rack 4 onto rack 3.

`WrSolveResult.paste` holds the full comma-space separated move list, for example `R2Sw>R1, R3Ax>R4`. The clipboard, Copy button, and session log all use that full string; there is no chunked variant.

## Board encoding

`wr_pack` / `wr_unpack` store a board in one `uint32_t`:

- 4 racks × 8 bits, rack 0 in the low byte, rack 3 in the high byte.
- Each rack is 4 slots × 2 bits. Slot 0 (top) is the low pair.
- Codes: `0` empty, `1` sword, `2` spear, `3` axe.

Mono racks used by the goal test:

| Rack | Bits | Constant |
| --- | --- | --- |
| Four swords | `01 01 01 01` | `FULL_SW` = `0x55` |
| Four spears | `10 10 10 10` | `FULL_SP` = `0xAA` |
| Four axes | `11 11 11 11` | `FULL_AX` = `0xFF` |
| Empty | `0x00` | |

`wr_is_goal` accepts a board only when the four rack bytes are one empty rack plus all three mono constants.

UI cell codes match the solver except for gaps: `0` empty, `1` Sw, `2` Sp, `3` Ax, `4` gap. Colors: sword blue, spear green, axe amber-orange. Filled slots draw a weapon icon inside the colored border; gaps draw `-`.

Final rack labels (`final_labels`) are `0` Empty, `1` Sword, `2` Spear, `3` Axe, `4` Mixed. Mixed means the rack is not empty and not four of one type.

## Solver

`src/solver.c`, public API in `src/solver.h`. The search state lives in `src/hashset.h` (`BoardMap`), an open-addressing map from packed board to parent board, move meta, and the last source/destination rack. It grows when the load factor reaches one half. Hash is a 32-bit finalizer; capacity is always a power of two.

### Search

Unweighted shortest path by **bidirectional breadth-first search**.

1. Reject the board unless weapon counts are exactly 4/4/4.
2. If `wr_is_goal(start)`, return success with zero moves.
3. Build the 24 goal boards (`init_goals`).
4. Forward frontier starts at the input board. Backward frontier starts at all 24 goals. Both maps begin with the root’s parent equal to itself.
5. Each round expands **one layer of the smaller queue**. A layer is every node present in that queue at the start of the round, so both sides stay level-by-level.
6. Stop when a newly generated board is already in the other map. That board is the meet state.
7. Rebuild the path: walk parents from meet back to the start and reverse those edges, then walk the backward map from meet to its goal root and **invert** each edge (swap source and destination, keep the weapon code).

Both sides generate **legal forward moves**. The backward half is not a separate inverse-move generator. Inverting those edges is valid because of the match rule: a weapon just placed is the new bottom, and the rack it left is either empty or now shows the same type underneath, so the piece can always move back. The resulting path is a legal forward solution from start to a goal.

`expand_layer` skips the immediate undo of the edge that created the current node (`src == last_dst && dst == last_src`). That neighbor is the parent and is already in the map, so the skip does not change the shortest path.

Move meta is packed in 16 bits: `src | (dst << 2) | (code << 4)`, with `src` and `dst` 0-based.

If the queues drain with no meet, the result is `No solution found`. Some count-legal boards are unsolvable under the match rule. `src/test_solver.c` keeps one of those as a regression (`writeup sample unsolvable`).

Limits: `WR_MAX_MOVES` 256. A longer path would be truncated while rebuilding. Practical rack puzzles are far shorter.

`solve_ms` is wall time of `wr_solve` via `clock()`.

### What the solver does not do

- It does not know about EQ, chat tags, or gaps.
- It does not prefer a particular empty rack or weapon order. The first meet of the bidirectional search is the shortest path it reports; several shortest paths can exist.
- It does not run on the UI thread. `app.c` calls it from `solve_thread`.

## Application shell

Product behavior is split across the modules in the module map below; they share globals and prototypes through `src/app_internal.h`. The window is owner-drawn GDI, not a dialog resource. Main, demo, and codes windows use a hit-test list (`Hit`) rebuilt during paint. Settings and Discord settings use real Win32 controls, subclassed so they match the dark palette.

DPI: per-monitor v2 in `src/wrc.manifest`, plus `SetProcessDpiAwarenessContext` at startup. Layout sizes go through `S(px)`, which scales 96-DPI pixels by the window DPI. Fonts are recreated when DPI changes.

Dark title bars use DWM. Scrollbars are dark. The main window repaints without erasing (`WM_ERASEBKGND` returns 1) to avoid flicker.

### Windows

| Class | Role |
| --- | --- |
| `WRcMain` | Puzzle entry, counts, solve result, auto toggles, log status. |
| `WRcDemo` | Plays the move list on a copy of the solved snapshot. One step every 700 ms while playing. |
| `WRcCodes` | One colored chip per move (`R2Sw>R1`). Scrolls when the list is long. |
| `WRcSettings` | EQ log path, parse tags, hotkeys, link to Discord settings. |
| `WRcDiscord` | Webhook URL and which attachments to send. |

Tool windows remember position, size, and maximized state in the INI. On show, the app clamps them back onto a monitor.

**On top** sets `WS_EX_TOPMOST` and a 750 ms timer reapplies z-order so the main window stays above the game.

### Main window flow

Top to bottom, the main window shows:

1. Title (`FoF Weapon Rack Solver` plus `APP_VERSION`), On top, Settings.
2. Shortcut hint. Keys render as small keycaps from the current hotkey table.
3. Auto solve, Auto demo, Auto codes. **Scan recent** appears only when a log path is set.
4. Session log file name, and the EQ monitor status (Watching, Idle, last matched token, scan result).
5. Sw / Sp / Ax counters. Green border at exactly 4, red above 4.
6. Puzzle board (editable) and, after a solve, the goal board with rack labels.
7. Weapon buttons (Sword, Spear, Axe, Gap, Undo, Clear, Solve), then either the result panel (move count, time, paste, Codes / Demo / Copy) or, before a solve and when there is room, a status card (`Ready to solve` / `Waiting for weapons` plus the missing counts and the Solve key hint).

Clicking a slot selects it. Placing a weapon writes that cell and advances the selection left-to-right, top-to-bottom, then to the next rack. Arrow keys move the selection. Rack hotkeys jump to the top of that rack. Undo clears the selected cell, or steps backward when it is already empty. Clear wipes the board and logs `clear`.

Default hotkeys (overridable in settings): S sword, D spear, A axe, Space gap, Backspace undo, Enter solve, 1–4 select rack. Bindings apply when the main window is focused. Ctrl and Alt combinations are ignored. Settings captures a new key by clicking the binding and pressing a key; Esc cancels.

### Weapon icons

`src/make_weapons.ps1` (run by `build.bat`) trims the background-free art in `assets\`, scales each weapon to a tuned visible width, and centers it on an equal **256×192** canvas so all three icons scale uniformly. The axe is recolored amber-orange. Output goes to `build\weapon_sword.png`, `weapon_spear.png`, and `weapon_axe.png`, which `src/wrc.rc` embeds as `RCDATA` (`IDR_PNG_SWORD`, `IDR_PNG_SPEAR`, `IDR_PNG_AXE`).

At runtime `src/ui_draw.c` decodes each resource once with WIC into premultiplied `32bppPBGRA` pixels. `icon_bitmap` keeps a **4-slot LRU cache per weapon** (`ICON_CACHE_SLOTS`) of DIB sections already scaled to the requested slot size, and `draw_slot_icon` blits them with `GdiAlphaBlend`. `icons_free_scaled` drops the scaled copies on DPI change. If decoding fails, slots fall back to the `Sw` / `Sp` / `Ax` text labels.

The same `draw_slot` path renders the main window, the Demo window, and all Discord board attachments (`puzzle.png`, `solve.png`, and `autosolve.gif`).

### Solve lifecycle

`g_board_gen` increments on every board edit and on every log apply. `start_solve`:

1. Does nothing if a solve is already running.
2. Requires 4/4/4. A manual solve with a bad count shows the count string as an error. An automatic solve returns quietly.
3. Copies the board into a `SolveJob`. Gaps become 0 in both `packed` (solver input) and `snap` (demo / Discord start). `shown` keeps gaps so the session log can print them.
4. Sets `g_solving` and starts `solve_thread`. If the thread cannot start, it solves on the UI thread instead.
5. The worker calls `wr_solve` and posts `WM_APP_SOLVED` with the job pointer.

`apply_solve_result` drops the job when `job->gen != g_board_gen` (the board changed mid-search). If auto-solve is on, it starts a new search for the current board. A matching successful job:

- Stores `g_result`, the start snapshot, and the move list.
- Copies `paste` to the clipboard (`copy_solution(1)`).
- Opens Demo if auto-demo is on and there is at least one move.
- Opens Codes if auto-codes is on and there is at least one move.
- Queues a Discord post when a webhook URL is set.
- Scrolls the main window so the result is in view.

A failed job hides the previous result and shows `result.error`.

Demo playback uses the same bottom/place rules as the solver (`bottom_index`, `place_index`). If a recorded move does not match the piece actually on the bottom, playback stops.

## Log monitor

`src/logmon.c` is a pure parser. File IO, Scan recent, and the board update live in `src/eqlog.c`.

### Token grammar

Default config (`lm_config_defaults`):

| Field | Default | Meaning |
| --- | --- | --- |
| Rack tags | `R1` `R2` `R3` `R4` | Prefix, then exactly four weapon characters. |
| Axe / sword / spear / blank | `1` `2` `3` `` ` `` | Mapped to cells 3, 1, 2, 4. |

Example token: `R212`3` is rack 2, top to bottom: axe, sword, gap, spear.

Tags must be unique and non-empty. The four weapon characters must be distinct and non-empty. An invalid saved config is replaced with the defaults on load.

`lm_parse_line` scans a line left to right. A match requires:

- The character before the tag is not a letter, digit, `_`, or backtick (so `XR212`3` does not match).
- The longest configured tag that matches at that position (so `WR1` wins over `R1` when both could apply).
- The next four characters each map to a weapon or blank.
- The character after those four is end-of-string, whitespace, or one of `' " , . ) ] !`.

One line may contain several tokens. At most four matches are returned to the app (`LmMatch` array of 4). EQ timestamps and channel text around the token are ignored.

### Live watch

When log monitoring is enabled and a path is set, `WM_CREATE` starts a **250 ms** timer.

- The file is opened with read sharing so EQ can keep writing it.
- The offset starts at the current end. Lines that already exist are not applied until **Scan recent**.
- Each tick reads new bytes, splits on `\n` (CR stripped), and parses complete lines.
- If the file shrinks, the offset jumps to the new end and status becomes `Watching (rotated)`. A partial line buffer is discarded.
- Open failure sets `Idle - cannot open log` or `Idle - no log path`.

Each match updates that rack’s latest slots under `g_lock`, bumps a global sequence number, and stores the source line on `g_origin` for the session log. The UI thread copies only racks whose sequence is newer than `g_seen_seq` (`pull_matches`). Latest token per rack wins. Applying any rack bumps `g_board_gen`, clears the previous solution, and auto-solves when that flag is on and the counts are 4/4/4.

### Scan recent

`scan_file` reads the last **64 KB** of the configured log (`LOGMON_SCAN_RECENT`) line by line and applies matches in order. `scan_tail` is line-aware:

- When the window starts mid-file, it seeks one byte early and skips everything up to the first `\n`, so a partial first line is never parsed (and a window that begins exactly on a line start still keeps that line).
- A final line without a trailing newline (EQ still writing) is parsed too.
- A failed `SetFilePointerEx` returns `Cannot seek log` instead of scanning from the wrong place.

If the 64 KB pass finds nothing and the file is larger, it retries once with the last **256 KB** (`LOGMON_SCAN_RETRY`). Status is `Scan found N match(es)` (with ` (last 256KB)` after a retry), `Scan - no matches in recent log (last 256KB)`, or `Scan - no matches in recent log (whole log)` for small files.

## Discord

`src/discord.c` POSTs `multipart/form-data` to the saved webhook URL. `discord_validate_webhook_url` requires `https://`, an exact match against the official host list `DISCORD_HOSTS` (`discord.com`, `discordapp.com`, and their `ptb.` / `canary.` variants; look-alikes such as `discord.com.evil.com` are rejected), and a path of `/api/webhooks/<numeric id>/<token>` (an optional `/api/v<n>/webhooks/...` version segment and query string are allowed). The Discord settings dialog runs it on **Save and Close** and shows the specific error; `discord_webhook_send` runs it again before any network call. Nothing is sent when the URL is blank, when every attachment toggle is off, or when a previous send is still running (`g_discord_busy`).

After a successful solve, `queue_discord_after_solve` renders on the UI thread, then `discord_thread` uploads:

| Toggle | File | Content |
| --- | --- | --- |
| Puzzle | `puzzle.png` | Start snapshot (gaps already flattened to empty), drawn with weapon icons. |
| Solve | `solve.png` | Goal board, drawn with weapon icons. |
| Autosolve video | `autosolve.gif` | Start frame plus one frame per move, delay `DEMO_STEP_MS / 10` centiseconds (70), drawn with weapon icons, `Solution demo` title, and per-move step caption. Omitted when there are zero moves. |
| Codes | `codes.png` | Move chips. |

Message body is `FoF Weapon Rack Solver` plus a local timestamp. At most four files (`DISCORD_MAX_FILES`). The session log records `discord: sent` or the failure text. A skipped overlapping send is `skipped: send already in progress`.

PNG encoding uses Windows Imaging Component (`src/imgenc.c`). GDI DIB alpha is forced to opaque first; Discord rejects a fully transparent PNG. GIF is a hand-written GIF89a encoder: a diversity-aware shared 256-color palette across frames (multi-pass distance + frequency selection so anti-aliased weapon icons and highlight borders stay crisp), then LZW. `imgenc_free` releases those buffers.

## Update check

`src/update.c` GETs `https://api.github.com/repos/Neclub/FoF-WeaponRack-Solver/releases/latest` with WinHTTP, reads `tag_name`, and strips a leading `v`. `update_is_newer` compares dotted `major.minor.patch` numerically. The dialog offers to open `https://github.com/Neclub/FoF-WeaponRack-Solver/releases/latest`. Network errors and “not newer” are silent. The check runs once at startup on a background thread and posts `WM_APP_UPDATE` only when a newer version exists.

`APP_VERSION` in `src/app_internal.h` and `FILEVERSION` / `PRODUCTVERSION` in `src/wrc.rc` must stay in lockstep. The manifest `assemblyIdentity` version should match too.

## Settings and files

Running from `build\FoF_WeaponRack_Solver.exe`, the app treats the **parent of `build`** as the root (the folder name comparison is case-insensitive). Otherwise the root is the EXE directory. That is where the INI and `logs\` live.

| Path | Role |
| --- | --- |
| `FoF_WeaponRack_Solver_settings.ini` | Window, log, parse, hotkeys, Discord, tool-window placement. Gitignored. |
| `logs\FoF_WeaponRack_Solver_YYYY-MM-DD_HH-MM-SS.log` | One file per process start. |

Session log lines look like `[timestamp] event: detail`. Events include `session_start`, `log_parse`, `solve`, `solve_failed`, `copy`, `clear`, `discord`, `update`. `solve` lines include move count, milliseconds, a per-rack layout, the original EQ line when the rack still matches what was parsed, and the paste string.

INI sections the app reads and writes:

| Section | Keys |
| --- | --- |
| `window` | `x y w h topmost auto_solve auto_demo auto_codes`. Minimum restored size 640×520. `topmost` defaults to 1 when the key is missing; auto flags default to 0. |
| `log` | `path`, `enabled` |
| `parse` | `rack1`–`rack4`, `axe`, `sword`, `spear`, `blank` |
| `hotkeys` | `sword spear axe gap undo solve rack1 rack2 rack3 rack4` as names (`S`, `Space`, `Bksp`, `Enter`, `F1`, …) |
| `demo`, `codes`, `settings`, `discord` | `x y w h max` for tool windows |
| `discord` | `url puzzle solve video codes` |

Weapon characters are stored as a single character. Hotkey names go through `vk_to_name` / `name_to_vk`.

Do not commit a settings file. It can contain an EQ path and a webhook URL.

## Threads and locks

| Work | Where it runs | How it returns |
| --- | --- | --- |
| Painting, input, log poll, PNG/GIF render | UI thread | — |
| `wr_solve` | `solve_thread` | `PostMessage(WM_APP_SOLVED)` |
| GitHub GET | `update_thread` | `PostMessage(WM_APP_UPDATE)` only if newer |
| Webhook POST | `discord_thread` | Session log only. COM initialized on that thread. |

`g_lock` covers log-monitor state (`g_seq`, per-rack slots, EQ status, origins) and the Discord URL/toggles when queueing a job. `g_paths.log_lock` covers appending the session log. The board itself is UI-thread only. Workers must not touch `g_board`.

If `PostMessage` fails, the worker frees the job. Discord failures free the job inside the worker.

## Build and tests

`build.bat` (and `start.bat`, which builds then launches):

1. Finds `cl`, or loads VS 2022 `vcvars64.bat` from Community, Professional, or BuildTools.
2. Builds the icon with `src\make_icon.ps1` from `Icon\Medieval Weapon Rack Trio.png` into `build\FoF_WeaponRack_Solver.ico`.
3. Builds the weapon icons with `src\make_weapons.ps1 -NoPreview` into `build\weapon_sword.png`, `weapon_spear.png`, `weapon_axe.png`.
4. `rc` compiles `src\wrc.rc` (icon, weapon PNG `RCDATA`, manifest, VERSIONINFO).
5. Loops over `SRCS` (`solver logmon imgenc discord update settings eqlog ui_draw win_demo_codes win_settings win_main app`), compiling each with `cl /O2 /W4 /std:c17 /D_CRT_SECURE_NO_WARNINGS`. To add a module, add it to `SRCS`.
6. Links a Windows subsystem EXE with `user32 gdi32 comdlg32 comctl32 dwmapi uxtheme ole32 windowscodecs winhttp shell32`.
7. Builds and runs all 4 test suites: `test_solver.exe`, `test_logmon.exe`, `test_imgenc.exe`, and `test_update.exe`. The build prints `Build OK` only if all pass.

There is no CMake and no package manager. Warnings are `/W4`; a build with zero warnings is the bar.

Tests to keep:

- Already solved → 0 moves.
- One-move axe transfer → paste `R4Ax>R3`.
- A known match-rule-illegal sample does not solve.
- A solvable mixed layout ends on a goal board.
- Bad counts do not solve.
- A board with holes solves, replays legally move by move, fills an original hole, and matches `final_board`.
- A long board (10+ moves) replays legally and its paste is comma-space formatted.
- Log parser: default token, EQ line wrapper, four tokens on one line, glued prefix rejected, unknown rack rejected, custom tags, example string `R212`3`.
- Image encoder: writes a PNG frame and an animated GIF.
- Update compare: `update_is_newer` on equal, newer, older, `v`-prefixed, short, empty, and invalid versions.
- Discord URL: `discord_validate_webhook_url` accepts official webhook URLs and rejects wrong scheme, host, path, and blank input; `discord_webhook_send` validates before sending.

## Module map

| File | Responsibility |
| --- | --- |
| `src/app_internal.h` | Shared UI globals, constants (`APP_VERSION`, `SETTINGS_NAME`, timers, colors), structs, and prototypes for the app modules. |
| `src/app.c` | `WinMain`, global definitions, window class registration, solve thread and result handling, Discord queue/thread, update check. |
| `src/settings.c` | Root/log paths, session log, INI load/save, hotkey names and defaults. |
| `src/eqlog.c` | EQ log live watch, Scan recent, applying matched racks to the board (`pull_matches`, `g_log_rack_mask`). |
| `src/ui_draw.c` | Fonts, DPI scaling, hit testing, buttons, slots, weapon icon decode/cache/blend, PNG/GIF renders for Discord. |
| `src/win_demo_codes.c` | Demo and Codes windows. |
| `src/win_settings.c` | Settings and Discord settings dialogs (dark-themed Win32 controls, hotkey capture, webhook validation on save). |
| `src/win_main.c` | Main window paint/layout, manual entry, keyboard and mouse handling, copy. |
| `src/solver.c`, `solver.h` | Validation, pack/unpack, bidirectional BFS, paste formatting. |
| `src/hashset.h` | Header-only board map used only by the solver. |
| `src/logmon.c`, `logmon.h` | Tag config and line parser. No Win32. |
| `src/imgenc.c`, `imgenc.h` | PNG via WIC, animated GIF. |
| `src/discord.c`, `discord.h` | Webhook URL validation and multipart webhook POST via WinHTTP. |
| `src/update.c`, `update.h` | Latest-release check and version compare. |
| `src/wrc.rc`, `wrc.manifest`, `wrc_res.h` | Version resource, weapon PNG `RCDATA`, DPI manifest, resource ids. |
| `src/make_icon.ps1` | Builds the multi-size app `.ico`. |
| `src/make_weapons.ps1` | Builds the equalized 256×192 weapon PNGs from `assets\`. |
| `src/test_solver.c`, `test_logmon.c`, `test_imgenc.c`, `test_update.c` | Console tests run by `build.bat` (solver, parser, image encoder, update compare + Discord URL validation). |
| `build.bat`, `start.bat` | Compile, test, optional launch. |

Only the app modules (`app.c`, `settings.c`, `eqlog.c`, `ui_draw.c`, `win_*.c`) know about windows. Keep `solver` and `logmon` free of Win32 so the console tests stay host-independent.

## Invariants

When changing behavior, these are the ones that are easy to break:

1. **Counts.** A solve runs only with exactly four swords, four spears, and four axes. Manual entry still blocks a fifth of any type.
2. **Bottom and match.** Moves take the highest-index occupied slot and may land only on an empty rack or on the same weapon type. Placement index is 0 if empty, else `bottom + 1`, and never past slot 3.
3. **Gaps are empty at solve time.** Do not teach the solver a fifth weapon code.
4. **Shortest path.** The search is unweighted BFS. Do not turn it into a heuristic that can skip a shorter solution unless that is an explicit product change. The immediate-undo skip is safe only because that neighbor is the parent.
5. **Stale results.** Any board mutation increments `g_board_gen`. Applying a solve whose generation does not match drops it.
6. **Log tail, not the whole file.** Live watch starts at EOF. Historical codes need Scan recent, which reads the last 64 KB and falls back to the last 256 KB only when that finds nothing.
7. **Parser boundaries.** A token needs a non-identifier character before it and a delimiter after the four codes. Longest tag wins.
8. **Version triple.** `APP_VERSION`, `wrc.rc` file/product version, and the manifest version move together. The update check compares against `APP_VERSION`.
9. **Clipboard and network stay optional.** Solving must still work with no log path and no webhook. Discord and the update check must not block the UI thread.
10. **Secrets.** Webhook URLs and EQ log paths stay in the gitignored INI. Do not hardcode them and do not log the webhook URL.

## Out of scope

The app does not click the game, inject into EverQuest, or send chat. It does not download update binaries. It does not ship a solver service or a non-Windows build. `Capture\` images and any INI keys the loader does not read are local artifacts, not part of the runtime contract.
