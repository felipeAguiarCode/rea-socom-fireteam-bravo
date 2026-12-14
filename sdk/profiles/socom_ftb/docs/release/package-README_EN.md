# SOCOM: U.S. Navy SEALs Fireteam Bravo — PC (v0.71.0)

An **unofficial** Windows port of SOCOM: U.S. Navy SEALs Fireteam Bravo (PSP, 2005), made by **static recompilation**: the original game code was translated into native x64 code. There is no emulator, interpreter or JIT, and it is not a remake. This is an **experimental** release.

Source code, releases and issue reports: <https://github.com/felipeAguiarCode/rea-socom-fireteam-bravo>.

> **No game data is included.** You need your own copy of the game as an ISO: the US release **UCUS-98615, version 1.01**. Other regions or versions are refused.
>
> Versão em português: [README.md](README.md).

## Requirements

- Windows 10 (1903 or newer) or Windows 11, 64-bit.
- A Direct3D 12 GPU with an up-to-date driver.
- About 500 MB free for the imported game files (plus about 10 MB per save state).
- The game ISO (UCUS-98615 v1.01).

## Installing and first start

1. Extract this folder anywhere (e.g. `C:\Games\SOCOM-FTB`). It does not need to be writable.
2. Run `app\socom-ftb.exe`.
3. On the first start it asks for the ISO. The game files are copied **once** to your user folder (seconds to a minute, depending on the disk) and the game executable is checked by SHA-256. The ISO is only read, never changed.
4. Done. Later starts go straight to the game.

You can also drop the ISO on `socom-ftb.exe`, or pass an already extracted folder (the one holding `PSP_GAME`) on the command line.

## Controls (keyboard and mouse, PC shooter layout)

| Action | Keyboard/mouse | Xbox controller |
|---|---|---|
| Move / strafe | W S / A D (Alt = walk) | Left stick |
| Aim (turn, look up/down) | Mouse | Right stick |
| Fire | Left button | RT or A |
| Aim down the scope (hold) | Right button | LT |
| Target lock (hold) | Q | LB |
| Cycle targets | Middle button or T | RS |
| Reload / interact | R / F | X |
| Stance (crouch/prone) | C or Ctrl | Y |
| Team commands | E | B |
| Next / previous weapon | Mouse wheel | RB |
| Weapon slot 1–5 | 1–5 | — |
| Digital camera | 0 | — |
| Game weapon menu | X | D-pad ← |
| Night vision + / − | N / B | D-pad ↑ / ↓ |
| Free look | Z | D-pad → |
| Tactical map | Tab or M | Back |
| Pause | Esc | Start |
| Menus | Arrows, Enter, Backspace or mouse | D-pad, A, B |
| Fullscreen | Alt+Enter or F11 | — |
| Performance counter (off, FPS, full) / record a benchmark | F9 / Shift+F9 | — |

To remap: **Esc → OPTIONS → CONTROLS**, or **SETTINGS → CONTROLLER LAYOUT** in the main menu. Every action takes two keys and two controller buttons.

## PC features

- **Save and load anywhere** (Esc → SAVE GAME / LOAD GAME): 12 slots plus the mission start. When you die, MISSION FAILED offers loading the last save, an instant restart or the main menu.
- **Video and audio options** (Esc → OPTIONS → VIDEO / AUDIO, or SETTINGS → △/C → PC OPTIONS in the main menu): fullscreen, VSync, Hor+ widescreen (for 21:9 and 32:9 monitors), texture filtering, FPS counter, pause in background, volume and mouse sensitivity. Options that only apply after restarting the game show "APPLIES AFTER A RESTART".
- **UI / DISPLAY** (main menu → MODS → UI / DISPLAY): final image resolution (Auto or 854×480 to 2560×1440), internal render scale 1x to 4x (1x is the PSP original), anti-aliasing ON/OFF, draw distance, fullscreen and the crosshair: the original one or a PC one (dot, cross, circle, T, chevron) with colour, size, opacity, dynamic spread and outline. APPLY applies at once.
- **Draw distance** (UI / DISPLAY → DRAW DISTANCE): how far missions are drawn, from ORIGINAL (the PSP's view distance and fog) to 8X, the default. The PSP hid most of the scenery behind a short fog; at 8X the distant towers, trees and terrain are drawn, and so are the plain walls at the edge of some levels. A change applies from the next mission start.
- **Performance counter:** F9 cycles off, FPS and FULL (1% low, worst frame, CPU and present time, draws, triangles, 3D size). Shift+F9 starts and stops a benchmark that writes every frame to `logs\benchmark-<date>-<time>.csv` and shows a summary.
- **HUD** (OPTIONS → HUD ELEMENTS): toggle the minimap, crosshair, health bars, names, objectives, weapon and interaction prompts; ORIGINAL, MINIMAL and NO HUD presets.
- **MODS** (replaces AD HOC in the main menu): GAMEPLAY (player, teammate and enemy health and damage; Aim Assist; ghost teammate), UI / DISPLAY and INSTALLED MODS (turns user mods on and off and orders them).

## User mods

Put each mod in its own folder `%LOCALAPPDATA%\SOCOM-FTB\ucus98615_v101\mods\<id>\` with a `mod.ini`:

```ini
[Mod]
Id=author.my_pack
Name=My texture pack
Version=1.0.0
Author=You
License=CC-BY-4.0
ApiVersion=1
Variant=ucus98615_v101
Permissions=textures
```

A mod may bring `textures\` (replacement PNGs, permission `textures`), `hud.ini` (HUD preset, `hud`), `settings.ini` (settings preset, `config`) and `data\` (replacements for the `PSP_GAME\USRDIR\RUN\MOVIES\COMMON\*.pmf` videos, `data`). Mods never run code: a mod carrying a program or script is refused. Order and on/off live in `config\mods.ini`; changes apply at the next start.

**Textures:** with `Dump=true` in the `[Textures]` section of `settings.ini`, every new texture is written to `textures\dump\` with a name such as `256x128_0123456789abcdef.png`. A PNG of the same name in `textures\replacements\` (or in a mod's `textures\`) replaces it. Any resolution works as long as the aspect ratio is the same.

## Where your data lives

Everything is in `%LOCALAPPDATA%\SOCOM-FTB\ucus98615_v101\`, never in the program folder:

| Folder | Contents |
|---|---|
| `game\` | Files imported from your ISO |
| `saves\` | Game saves (emulated Memory Stick) |
| `savestates\` | PC save states |
| `config\` | `settings.ini`, `controls.ini`, `hud.ini`, `gameplay_mods.ini`, `mods.ini` |
| `mods\`, `textures\` | Mods and textures |
| `logs\` | Session log and crash reports |

**Updating:** extract the new version into another folder and use it; saves, settings and mods stay where they are. **Uninstalling:** delete the program folder and, if you wish, the folder above.

## Troubleshooting

- **Safe mode:** hold **Shift** while starting the game, or run `socom-ftb.exe --safe-mode`: default settings, no mods, original HUD.
- **Back to defaults:** `socom-ftb.exe --reset-settings` (the current files move to `config\backup-<date>`).
- **Errors:** the game shows the message and the log location. Attach `logs\socom-ftb.log` (and any `crash-*.txt`) when reporting a problem. Logs contain no game data.
- **Other options:** `socom-ftb.exe --help`.

## Limitations

- Release status: every project gate (G0 to G7) passed, G3, G4 and G7 with the caveats below; details in `validation-report.md` and `build-manifest.json`.
- Multiplayer (Ad Hoc and Infrastructure) does not work: networking is disabled.
- In testing, the 14 missions were loaded in sequence, played in parts and completed by a test hook that follows the game's own success path; the mission objectives were not completed by hand (see `validation-report.md`).
- The Xbox controller was validated by injecting XInput states, not with a physical controller.
- The game runs at its original cadence (see `validation-report.md`).
- Hor+ widescreen widens the view on monitors wider than the PSP; on 16:9 the difference is minimal (the PSP is already 480×272) and on 16:10 the picture gets bars.

## Legal

A non-commercial fan project, not affiliated with Sony Interactive Entertainment or Zipper Interactive. SOCOM and PSP are trademarks of their owners. This package contains no ISO, game files or game art; `socom-ftb.exe` contains the game code translated to x64 and only works with your own copy of the game. Third-party licenses are in `app\licenses\` (PSPRecomp: MIT; FFmpeg: LGPL 2.1+, with source instructions in `FFmpeg-SOURCE.txt`).
