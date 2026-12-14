# SOCOM Fireteam Bravo Launcher

Play your own copy of **SOCOM: U.S. Navy SEALs Fireteam Bravo** (PSP, 2005)
as a native Windows 10/11 program, with mouse aiming, an Xbox controller,
a sharper and wider picture, and save states. Unzip the release, run
`socom-ftb.exe`, point it at your ISO once and play. Your ISO is only
read, never changed: the game files are imported once into your user
folder.

There is no emulator inside. The game's own executable was **statically
recompiled** ahead of time into x64 code with
[PSPRecomp](https://github.com/jessicanataliagta/PSPRecomp), and the PSP
system services it calls are rewritten for Windows: Direct3D 12 for the
graphics chip, native audio, and FFmpeg for the videos.

This project contains no game files: you need your own copy of the game.

> **Experimental (v0.71).** Tested on one Windows 11 laptop (Intel Core 7
> 150U, NVIDIA GeForce MX570 A) by automated sessions that drive the real
> executable with injected keyboard, mouse and controller input. In those
> sessions all 14 campaign missions loaded and played, and the campaign was
> carried to its ending through the game's own success path, with the
> objectives marked done by a test hook. Not tested yet: every objective
> played by hand, a physical Xbox controller, other GPUs, and Windows 10.
> Reports are welcome, working or not
> ([bug-report form](https://github.com/felipeAguiarCode/rea-socom-fireteam-bravo/issues/new?template=bug-report.yml)).

[![Gameplay preview: the first mission, a look at the teammate, walking, mouse aiming and a shot through the scope (click for the 30-second clip with sound)](.preview/gameplay-preview.gif)](.preview/gameplay.mp4)

▶ **[Watch the 30-second clip with sound (MP4, 3.5 MB)](.preview/gameplay.mp4)**

*Recorded from the launcher on the test laptop: a 1280×720 window, internal
resolution 3x, 4x MSAA, keyboard and mouse. Shown here: the start of the
first mission, a look at the teammate, a burst, a shot through the scope, a
weapon switch, then the PC pause menu saving to a slot. The input comes
from the automation channel, so the movement is scripted.*

## Problems this launcher solves

| Problem | What the launcher does |
| --- | --- |
| The game only runs on a PSP or in an emulator | Runs as a native x64 program. The whole executable is recompiled, so there is no interpreter or JIT, and code the recompiler didn't cover stops with a message instead of guessing |
| A 480×272 picture | Renders at up to 4x internally (8x from `settings.ini`) with optional 4x MSAA, then scales to the output size you pick, from 854×480 to 2560×1440 or your window |
| A short fog hides most of each level | Draw distance up to 8x the PSP's view distance and fog, the default: towers, trees and terrain far away are drawn. ORIGINAL restores the PSP look |
| No way to tell how well it runs | A built-in performance counter (F9: frame rate, 1% low, CPU time, draws) and a benchmark that writes every frame to a CSV (Shift+F9) |
| A PSP-shaped view on wide monitors | Hor+ widescreen shows more of the scene on 21:9 and 32:9 screens without stretching, and keeps the HUD and menus in the central frame |
| One analog nub for moving and aiming | Mouse aiming on both axes, written straight into the game's aim instead of faking a stick. Hold the right button for the scope (slower in proportion to the zoom), the wheel or 1–5 for weapons, and every action can be remapped |
| No modern controller | Xbox controllers through XInput, remappable. The menu buttons stay fixed, so remapping can't lock you out |
| Progress is saved only between missions | Save states: 12 slots plus an automatic START at the beginning of each mission, loaded instantly. Dying offers LOAD LAST SAVE, RESTART MISSION or RETURN TO MAIN MENU |
| The Ad Hoc menu does nothing offline | Becomes **MODS**: health and damage per side, aim assist, a ghost second operator, display options and user mods |
| A fixed HUD and crosshair | Seven HUD elements that each turn on or off, three presets, and PC crosshairs (seven shapes, colour, size, opacity, dynamic spread, outline) |
| Your ISO should stay as it is | The ISO is opened read-only and imported once. The program folder is never written to; saves, settings and mods live in `%LOCALAPPDATA%` |

## Screenshots

| In a mission (1280×720, internal 3x) | Ultra-wide 21:9 (Hor+, 1680×720) |
| --- | --- |
| ![The first mission at 1280×720, internal resolution 3x, firing with the original HUD](.preview/mission.jpg) | ![Hor+ widescreen in a 1680×720 window: a wider scene, the HUD in the central frame](.preview/widescreen.jpg) |

More shots sit next to what they show: the pause menu's
[save slots](#the-pc-menus), [MODS > UI / DISPLAY with a PC
crosshair](#mods--ui--display) and the [remapping
table](#keyboard-and-mouse).

## What you need

- Windows 10 (1903 or newer) or Windows 11, 64-bit.
- A Direct3D 12 graphics card with a current driver.
- About 500 MB free for the imported game files, plus about 10 MB per save
  state.
- Your own ISO of the US release of the game, **UCUS-98615, disc version
  1.01**.

The recompiled code matches exactly one executable, so other regions and
versions are refused: the import checks the game's `BOOT.BIN` by SHA-256.
If yours is refused,
report its codes (never the files) on the
[game-version form](https://github.com/felipeAguiarCode/rea-socom-fireteam-bravo/issues/new?template=unknown-version.yml).

<details>
<summary>The supported files, to check by hand</summary>

| File | SHA-256 |
| --- | --- |
| The ISO (UCUS-98615 v1.01) | `1bd7374ce5cdde045ea8d2b8705a8b46d6926dde683d0c0b1afd93bb4c6499c9` |
| `PSP_GAME/SYSDIR/BOOT.BIN` inside it (checked on import) | `e0c59264362281904bd5149325f985a96d1b15269da4ba4fefa9afd66dea961b` |

</details>

## Download and install

Download `sft-<version>.zip` from the
[latest release](https://github.com/felipeAguiarCode/rea-socom-fireteam-bravo/releases/latest).

### Windows

1. Unzip `sft-<version>.zip` anywhere, for example `C:\Games\SOCOM-FTB`.
   The folder doesn't need to be writable, and no administrator rights are
   needed.
2. Run `app\socom-ftb.exe`.

The executable is not signed, so the first start from a downloaded zip may
show "Windows protected your PC": click *More info*, then *Run anyway*.

The zip also holds `README.md` (Portuguese) and `README_EN.md`, the
changelog, the validation report of that build, `build-manifest.json`
(versions, hashes and toolchain), `checksums.sha256`, and the licences in
`app\licenses\`.

### Linux and the Steam Deck

Not tested. The launcher is a Windows program that needs Direct3D 12.

## First run

1. Start `socom-ftb.exe`. It asks for your ISO.
2. It copies the game files **once** into
   `%LOCALAPPDATA%\SOCOM-FTB\ucus98615_v101\game` and checks the game's
   executable by SHA-256. The ISO is opened read-only. On the test laptop
   500 files (509 MB) took about 4 seconds.
3. The game starts. Later starts go straight to the game.

You can also drop the ISO on `socom-ftb.exe`, or pass an extracted folder
(the one holding `PSP_GAME`) on the command line.

## The PC menus

The PC options live inside the game's own menus, and they work with the
mouse (hover, click, right click to go back, wheel to scroll), the keyboard
or a pad.

- **Pause menu (Esc / Start):** RESUME, **SAVE GAME**, **LOAD GAME** (the 12
  slots and the mission's START), RESTART MISSION, ABORT MISSION and
  **OPTIONS**. SAVE GAME asks before overwriting a slot.
- **OPTIONS:** HUD ELEMENTS, CONTROLS, LOOK (PAD) and VIDEO / AUDIO. In the
  main menu they are under SETTINGS → △/C → PC OPTIONS, and the controls
  table replaces the PSP drawing on SETTINGS → CONTROLLER LAYOUT.
- **MODS** (in place of AD HOC in the main menu): GAMEPLAY, UI / DISPLAY,
  INSTALLED MODS and RESET ALL MODS.

![The pause menu's SAVE GAME list: 12 slots with the mission and the date, slot 1 just saved](.preview/save-game.jpg)

*SAVE GAME from the pause menu: slot 1 holds the first mission, saved a
moment earlier. LOAD GAME lists the same slots plus the mission's START.*

| HUD preset | What it shows |
| --- | --- |
| **ORIGINAL** | everything, as on the PSP |
| **MINIMAL** | only the crosshair, the weapon and the interaction prompts |
| **NO HUD** | nothing |

The seven HUD elements are the minimap, crosshair, health bars, names,
objectives, weapon (with ammo and magazines) and interaction prompts. A
hidden prompt only hides the popup: interacting still works.

**MODS > GAMEPLAY** changes health and damage for the player, the teammate
and the enemies (1–200%, proportional, so the differences between weapons
and enemies stay), turns Aim Assist off (no lock-on or auto-aim; the pad's
right stick then also aims vertically), and turns the second operator off
(LONESTAR holds at the insertion point, invisible and out of the fight, yet
still completes the objectives only he can). The defaults are the original
game. When a mission starts with any value changed, a short summary shows
at the top of the screen.

### MODS > UI / DISPLAY

The output resolution, the internal resolution scale, anti-aliasing, the
draw distance, fullscreen and the PC crosshair, with a live preview of the
crosshair next to the panel. The keys behind each line are in
[Options](#options).

| The panel | The chosen crosshair in a mission |
| --- | --- |
| ![MODS > UI / DISPLAY: output resolution, internal scale 3x, anti-aliasing on, draw distance 8X, and the crosshair options with a green CROSS + DOT preview](.preview/mods-display.jpg) | ![The first mission with the green CROSS + DOT PC crosshair at 125% in place of the game's reticle](.preview/pc-crosshair.jpg) |

**Draw distance** multiplies each level's view distance and fog. The PSP
hid most of the scenery behind a short fog; the default, 8X, draws the
distant watchtowers, palm trees, islands and terrain it covered. It also
shows the plain walls at the edge of some levels: ORIGINAL restores the PSP
look, and 2X–4X sit in between. A change takes effect from the next
mission start.

| ORIGINAL (the PSP's view distance) | 8X (the default) |
| --- | --- |
| ![A campaign beach at the original draw distance: the fog hides the rock island and the palm trees are faint shapes](.preview/draw-distance-original.jpg) | ![The same beach at 8X: the rock island, its palm trees and the far tree line are drawn, and the gray walls at the edge of the level show sharply](.preview/draw-distance-8x.jpg) |

### Performance counter and benchmark

**F9** cycles the performance readout in the top-left corner: off, FPS,
and full, which adds the 1% low, the worst frame, CPU and present time per
frame, draws, triangles, the 3D size, MSAA and the draw distance.
**Shift+F9** starts and stops a benchmark: every frame goes to
`logs\benchmark-<date>-<time>.csv`, and a summary (average FPS, 1% low,
worst frame) shows when it stops.

![The FULL performance readout over a mission at 8X draw distance: FPS 59.8, 1% low 52.2, CPU 8.3 ms, 573 draws, 21.0K triangles, 3D 1450x816, MSAA 4X](.preview/fps-counter.jpg)

## Gamepad

Xbox controllers (and others that speak XInput) work out of the box:

| Action | Xbox controller |
| --- | --- |
| Move / aim | Left stick / right stick |
| Fire | RT or A |
| Scope (hold) / target lock (hold) | LT / LB |
| Cycle targets | RS |
| Reload / interact | X |
| Stance | Y |
| Team commands | B |
| Next weapon | RB |
| Weapon menu / free look | D-pad ← / D-pad → |
| Night vision + / − | D-pad ↑ / ↓ |
| Tactical map / pause | Back / Start |

In menus the D-pad or left stick moves, A confirms and B goes back, even
after remapping. Each action takes two pad buttons in the CONTROLS table.
OPTIONS → LOOK (PAD) inverts the right stick's vertical axis.

## Keyboard and mouse

The mouse aims directly, horizontally and vertically: the launcher writes
the player's heading and pitch into the game, with no stick emulation.
Holding the right button aims down the scope, as in modern shooters.

| Action | Keys |
| --- | --- |
| Move / strafe | W S / A D (Alt = walk) |
| Aim | Mouse |
| Fire / scope (hold) | Left button / right button |
| Target lock (hold) / cycle targets | Q / middle button or T |
| Reload / interact | R / F |
| Stance (crouch, prone) | C or Ctrl |
| Team commands | E |
| Next / previous weapon | Mouse wheel |
| Weapon slot 1–5 / digital camera | 1–5 / 0 |
| The game's weapon menu | X |
| Night vision + / − | N / B |
| Free look | Z |
| Tactical map | Tab or M |
| Pause | Esc |
| Fullscreen | Alt+Enter or F11 |
| FPS counter (off, FPS, full) / record a benchmark | F9 / Shift+F9 |
| Menus | Arrows, Enter, Backspace, Esc, or the mouse |

To remap, open **Esc → OPTIONS → CONTROLS**. Every action takes two keys:
←/→ pick the column, Enter waits for the new key or button, Delete clears
it, and RESET TO DEFAULTS restores the table. The bindings are saved in
`config\controls.ini`. Mouse sensitivity is in OPTIONS → VIDEO / AUDIO.

![OPTIONS → CONTROLS: the remapping table with two keys and two pad buttons per action](.preview/controls.jpg)

## Options

Every PC setting is saved in
`%LOCALAPPDATA%\SOCOM-FTB\ucus98615_v101\config\settings.ini`. Most of them
are also in the menus. `socom-ftb.exe --write-default-settings <file>`
writes a commented copy of every key with its default.

| `settings.ini` key | In the game | Values | Default | What it changes |
| --- | --- | --- | --- | --- |
| `[Display] OutputResolution` | MODS > UI / DISPLAY: RESOLUTION | `Auto` or `WIDTHxHEIGHT` | `Auto` | The size of the final picture, separate from the internal 3D resolution. In a window the window takes that size; fullscreen fits it to the monitor |
| `[Display] Fullscreen` | UI / DISPLAY: FULLSCREEN, VIDEO / AUDIO: DISPLAY MODE, Alt+Enter, F11 | `true`, `false` | `false` | Borderless fullscreen |
| `[Display] VSync` | VIDEO / AUDIO: VSYNC | `true`, `false` | `false` | Waits for the screen's refresh |
| `[Display] ShowFPS` | VIDEO / AUDIO: FPS COUNTER, F9 | `Off`, `Fps`, `Full` (`true` = `Fps`) | `Off` | The performance readout in the top-left corner. `Fps` shows the frame rate; `Full` adds the 1% low, the worst frame, CPU and present time per frame, draws, triangles and the 3D size |
| `[Display] RunInBackground` | VIDEO / AUDIO: PAUSE IN BACKGROUND (inverted) | `true`, `false` | `false` | Whether the game keeps running when the window loses focus |
| `[Widescreen] Enabled` | VIDEO / AUDIO: WIDESCREEN (HOR+) | `true`, `false` | `false` | Widens the 3D view on screens wider than the PSP |
| `[Widescreen] AspectRatio` | VIDEO / AUDIO: WIDESCREEN (HOR+) | `auto` or `x:y` from 1.2:1 to 4:1 | `auto` | The shape to widen to; `auto` follows the window |
| `[Rendering] InternalScale` | UI / DISPLAY: INTERNAL RESOLUTION SCALE | `1`–`8` (menu: 1–4) | `3` | Internal 3D resolution as a multiple of 480×272. Above the output size it works as supersampling |
| `[Rendering] MSAA` | UI / DISPLAY: ANTI-ALIASING (ON = 4) | `1` (off), `2`, `4`, `8`, `16` | `1` | Multisample anti-aliasing |
| `[Rendering] DrawDistance` | UI / DISPLAY: DRAW DISTANCE | `1`–`8` (menu: ORIGINAL, 2X, 3X, 4X, 6X, 8X) | `8` | How far missions are drawn, as a multiple of each level's own view distance and fog. Takes effect from the next mission start |
| `[Rendering] AnisotropicFiltering` | VIDEO / AUDIO: TEXTURE FILTERING | `1`–`16` | `1` | Sharper textures at an angle |
| `[Audio] Volume` | VIDEO / AUDIO: MASTER VOLUME | `0`–`400` (%) | `100` | Volume over the game's own mix |
| `[Controls] MouseSensitivity` | VIDEO / AUDIO: MOUSE SENSITIVITY | `1`–`100` | `12` | Mouse aiming speed |
| `[Controls] InvertCameraY` | OPTIONS > LOOK (PAD) | `true`, `false` | `false` | Inverts the pad's vertical look |
| `[Interface] Crosshair` | UI / DISPLAY: CROSSHAIR | `Original`, `Dot`, `Cross`, `CrossDot`, `Circle`, `CircleDot`, `T`, `Chevron` | `Original` | The game's reticle or a PC crosshair |
| `[Interface] CrosshairColor` | UI / DISPLAY: CROSSHAIR COLOR | `Original`, `White`, `Green`, `Red`, `Cyan`, `Yellow`, `Magenta` | `Original` | PC crosshairs only |
| `[Interface] CrosshairSize` / `CrosshairOpacity` | UI / DISPLAY | `50`–`200` / `20`–`100` (%) | `100` / `100` | PC crosshairs only |
| `[Interface] CrosshairSpread` | UI / DISPLAY: CROSSHAIR SPREAD | `Dynamic`, `Static` | `Dynamic` | Dynamic opens with the game's reticle while moving and firing |
| `[Interface] CrosshairOutline` | UI / DISPLAY: CROSSHAIR OUTLINE | `true`, `false` | `true` | A dark outline around the PC crosshair |
| `[Textures] Dump` | — (file only) | `true`, `false` | `false` | Writes every new texture to `textures\dump\` for texture-pack authors |

In the main menu, **APPLY** on UI / DISPLAY takes the resolution, internal
scale and anti-aliasing into effect at once. VIDEO / AUDIO options that
need a restart say so.

With `[Widescreen] Enabled = true` the 3D view widens to the window. In a
1680×720 window (21:9) the scene gains width on both sides, while the HUD
and the menus stay in the central frame, as in the
[ultra-wide screenshot](#screenshots).

Command-line switches:

- `--safe-mode`: built-in settings only, no mods, default HUD. Holding
  **Shift** while starting does the same.
- `--reset-settings`: restores every PC setting. The current files move to
  `config\backup-<date>`; saves are kept.
- `--write-default-settings <file>`: writes the defaults and exits.
- `--console`: opens a console with diagnostic output.
- `--version`, `--help`.

## Where things live

| What | Where |
| --- | --- |
| The program | wherever you unzipped it; it is never written to |
| The game imported from your ISO | `%LOCALAPPDATA%\SOCOM-FTB\ucus98615_v101\game` |
| The game's own saves (emulated Memory Stick) | `...\saves` |
| Save states | `...\savestates\slotN.sst` (about 9 MB each) |
| Settings | `...\config\settings.ini`, `controls.ini`, `hud.ini`, `gameplay_mods.ini`, `mods.ini` |
| User mods and texture packs | `...\mods\<id>\` |
| Texture dumps and replacements | `...\textures\dump\`, `...\textures\replacements\` |
| Session log and crash reports | `...\logs\socom-ftb.log`, `crash-*.txt` |

**User mods** are folders under `mods\` with a `mod.ini` (id, name,
version, licence and permissions). A mod can bring replacement textures, a
HUD preset, a settings preset or replacement videos. Mods never run code: a
mod that carries a program or a script is refused. MODS > INSTALLED MODS
turns them on and off and sets their order; the full format is in
`README_EN.md` inside the zip. **Textures** dumped with `Dump=true` can be
replaced by a PNG of the same name in `textures\replacements\`, at any
resolution with the same aspect ratio.

## Troubleshooting

- **The ISO is refused**: it is not UCUS-98615 v1.01. Compare its SHA-256
  with the table under [What you need](#what-you-need) and report the codes
  on the
  [game-version form](https://github.com/felipeAguiarCode/rea-socom-fireteam-bravo/issues/new?template=unknown-version.yml).
- **It doesn't start, or a setting broke the picture**: hold **Shift**
  while starting (safe mode), or run `socom-ftb.exe --reset-settings`.
- **"SAVE IS FROM ANOTHER BUILD"**: a save state holds the whole machine,
  and one written by a build with different internal structures is refused
  instead of being half-loaded. The game's own saves in `saves\` always
  carry over between versions.
- **The mouse moves too fast or too slow**: OPTIONS → VIDEO / AUDIO → MOUSE
  SENSITIVITY.
- **Anything else**: the game shows the error and where the log is. Open an
  issue with the
  [bug-report form](https://github.com/felipeAguiarCode/rea-socom-fireteam-bravo/issues/new?template=bug-report.yml)
  and attach `logs\socom-ftb.log` (and any `crash-*.txt`). Logs contain no
  game data. Never attach game files.

## Known limitations

- Multiplayer (Ad Hoc and Infrastructure) doesn't work: networking is off.
- Only the US release, UCUS-98615 v1.01, is supported.
- The game runs at its own pace, one new frame per 59.94 Hz refresh; there
  is no frame-rate setting.
- On 16:9 screens widescreen adds little (the PSP is already close to
  16:9), and 16:10 shows bars.
- Not tested yet: the objectives played by hand (the automated runs
  completed them through a test hook), a physical Xbox controller (tested
  with injected XInput states), other GPUs, Windows 10, and Linux or the
  Steam Deck.

## Uninstall

1. **Back up your saves first** if you want them:
   `%LOCALAPPDATA%\SOCOM-FTB\ucus98615_v101\saves` (and `savestates`).
2. Delete the program folder.
3. Delete `%LOCALAPPDATA%\SOCOM-FTB` (the imported game, about 500 MB,
   settings, saves and logs).

Your ISO was never changed, so there is nothing to undo there.

## For developers

How it works:
1. PSPRecomp loads the game's `BOOT.BIN` (a relocatable PRX) and finds its
   functions.
2. It decodes the Allegrex, FPU and VFPU instructions and emits one C++
   function per 0x1000 bytes of game code.
3. MSVC compiles that corpus with the host runtime into `socom-ftb.exe`.
4. Every PSP import the game calls is implemented in the SOCOM profile:
   threads, files, the GE graphics chip, audio, video and savedata. Code
   the corpus doesn't cover stops with a diagnostic; there is no fallback
   interpreter.

```text
README.md, LICENSE, .github/        this page, the licence, issue forms
.preview/                           the screenshots and the clip above
CLAUDE.md, *.md                     working notes and the original plan (Portuguese)
sdk/                                PSPRecomp: ELF loader, decoder, code generator, runtime
  src/ include/ tools/ tests/       the generic framework and its tests
  profiles/socom_ftb/               everything specific to this game
    host/                           HLE, D3D12 renderer, audio, input, PC menus, mods
    config/                         variant manifest (hashes), NIDs, dev settings
    scripts/                        play, regression, stability, publish, export
    tools/                          prepare_game.py and helpers
    tests/                          profile tests on synthetic data
    third_party/ffmpeg/             FFmpeg 7.1 (LGPL): headers, import libs, DLLs
    docs/                           design and test documents 00–12, ADRs (Portuguese)
```

The generated C++ corpus is derived from the game and is **never
committed**: you produce it from your own copy.

Build (Windows x64; tested with the Visual Studio 2026 Build Tools, MSVC
14.51, CMake 4.4 and Ninja; Python 3), in a shell prepared by
`VsDevCmd.bat -arch=x64 -host_arch=x64`:

```bat
rem 1. Framework and code generator
cmake -S sdk -B sdk\out\framework -G Ninja -DCMAKE_BUILD_TYPE=Release -DPSPRECOMP_PROFILE=""
cmake --build sdk\out\framework

rem 2. Extract and check your game (the ISO is only read)
python sdk\profiles\socom_ftb\tools\prepare_game.py "<your ISO>"

rem 3. Generate the corpus (keep the 0x1000 unit span)
sdk\out\framework\psp_recomp.exe sdk\profiles\socom_ftb\game\ucus98615_v101\PSP_GAME\SYSDIR\BOOT.BIN --auto sdk\profiles\socom_ftb\generated 0x08804000 0x1000

rem 4. Build the game (about an hour for the full corpus)
cmake -S sdk -B sdk\out\socom -G Ninja -DCMAKE_BUILD_TYPE=Release -DPSPRECOMP_PROFILE=socom_ftb -DPSPRECOMP_BUILD_TESTS=OFF -DPSPRECOMP_BUILD_PROFILE_TESTS=OFF -DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded
cmake --build sdk\out\socom --target socom_ftb

rem 5. Play
sdk\profiles\socom_ftb\scripts\play.cmd
```

Two MSVC details keep the generated code fast. Each unit is one C++
function, and MSVC compiles an oversized function **without optimization**
(warning C4883), hence the 0x1000 span and `/w14883`. The corpus also uses
`/Ob1`, because `/Ob0` ignores `__forceinline` and turns every register and
memory access into a call.

- Tests: `ctest --test-dir sdk\out\framework` for the framework. For the
  profile, build and run `socom_profile_tests`, `socom_ge_tests` and
  `socom_audio_resampler_tests`. `scripts\mission_sweep.ps1` loads and plays
  all 14 missions through the executable's control channel.
- Packaging: `scripts\publish_dist.ps1 -Version <semver>` builds with the
  static runtime, stages from an allowlist, rejects game files by name and
  by signature, runs a smoke test from the package and writes checksums.
  `scripts\export_source.ps1` makes the snapshot pushed here, with the same
  checks.
- Documentation, in Portuguese: the
  [profile README](sdk/profiles/socom_ftb/README.md),
  [docs/](sdk/profiles/socom_ftb/docs/) (architecture, HLE, graphics,
  timing, input, HUD and textures, modding, testing, packaging, backlog)
  and the [changelog](sdk/profiles/socom_ftb/docs/release/CHANGELOG.md).

## Built on PSPRecomp

`sdk/` is [PSPRecomp](https://github.com/jessicanataliagta/PSPRecomp)
(MIT) at `f6e7d41`, with small generic changes to the framework. Its
GTA: Vice City Stories profile is not part of this repository. Parts of the
SOCOM host layer (the GE renderer, the D3D12 backend, audio and the window)
started as copies of that profile and say so in the code. Anything
game-specific stays in `sdk/profiles/socom_ftb/`; the framework stays
generic.

## Contributing

- Bugs, fixes and test reports from other machines are welcome: issues and
  pull requests here. The
  [bug-report form](https://github.com/felipeAguiarCode/rea-socom-fireteam-bravo/issues/new?template=bug-report.yml)
  asks for what helps.
- Keep addresses, hooks and HLE in the profile, never in `sdk/src` or
  `sdk/include`.
- Never edit the generated corpus by hand: change behaviour through hooks,
  the profile or the generator.
- **Never attach game files** to an issue or a pull request: no ISO,
  `BOOT.BIN`, extracted data, save states or memory dumps.

## Credits

- **PSPRecomp** contributors, for the static recompilation framework and
  the VCS profile this host layer started from (MIT).
- **ThirteenAG**,
  [WidescreenFixesPack](https://github.com/ThirteenAG/WidescreenFixesPack),
  for the 2D rectangle correction ported for the widescreen HUD (MIT).
- **FFmpeg** 7.1, for ATRAC3plus audio and H.264 video decoding (LGPL 2.1
  or later, dynamically linked).
- The application icon was made for this project and uses no game art.

Full list with licences:
[THIRD_PARTY.md](sdk/profiles/socom_ftb/THIRD_PARTY.md).

## Legal

SOCOM: U.S. Navy SEALs Fireteam Bravo © Sony Interactive Entertainment.
This is a non-commercial fan project, not affiliated with or endorsed by
Sony Interactive Entertainment or Zipper Interactive. SOCOM and PSP are
trademarks of their owners.

The repository contains no game files, and neither does the release. The
release's `socom-ftb.exe` contains the game's code translated to x64 and
runs only with your own copy of the game, whose data, audio, video and
textures are read from your import at run time. The screenshots and the
clip were captured from the launcher to show what it does.

Our code is under the MIT licence ([LICENSE](LICENSE)). Bundled components
keep their own licences
([THIRD_PARTY.md](sdk/profiles/socom_ftb/THIRD_PARTY.md)).
