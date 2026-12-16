# Army Men: Sarge's Heroes — Recompiled (Dreamcast)

[![Get it on RecompLauncher](https://recomplauncher.com/assets/press/launcher/badge-dark.svg)](https://recomplauncher.com/game/army-men-sarges-heroes-recomp)
[![Verified developer on RecompStore](https://recompstore.com/assets/press/verified-dark.svg)](https://recompstore.com/dev/theurbanninja1993-sketch)

An unofficial native port of the Dreamcast version of **Army Men: Sarge's Heroes**, built
with [Dreamcomp](https://github.com/danielgomesvieira2000/dreamcomp).

**[Download v0.1.8](https://github.com/theurbanninja1993-sketch/army-men-sarges-heroes-recomp/releases/tag/v0.1.8)** for Windows, Linux, Android or iOS/iPadOS. Bring your own supported Dreamcast disc image. Mobile builds require a CHD. No game assets are included.

This release adds camera-relative 360° movement to Modern controls. Select **Settings → Controls → Modern** to try it. Classic controls remain available. The first public mobile builds have had limited device testing. Feedback with your device, region, level and log is welcome.

## European discs (English / 60 Hz)

All four downloads include the European **T9708D V1.001** preview alongside USA support.
In the original startup screen, confirm with A. The European runtime always uses
English at 60 Hz. Other languages and 50 Hz remain unsupported.

Player testing covers the complete first campaign level and loading/brief gameplay in every
PAL mission, reported to run at full speed. Snow's helicopter audio was also checked.
A Scorch auto-aim marker issue was reported in both PAL and NTSC. Capture-based corrections
are implemented, verified and confirmed during gameplay in both regions. Multiplayer setup, scope rendering and per-player controls have been checked.
Complete campaign playthroughs, other multiplayer maps and sustained four-player play remain
unverified; please report the level/map and reproduction steps with any issues.

PAL has a separate default memory card in `dreamcomp/armymensh_pal_en60`; launcher settings
remain shared. Existing cards are not converted between regions. A custom `--vmu` path is
respected.

### Desktop performance

The Windows control-flow improvements and the faster interpolation introduced in
the previews are included. Testing on a Windows laptop covered USA and Europe
at 4×. The reported ultrawide flicker, occasional PAL subtitle flicker and
slowdowns on some Windows systems still need feedback. Steam Deck has not
been validated separately.

## Play

### Linux

1. Download the Linux x86_64 archive from [Releases](https://github.com/theurbanninja1993-sketch/army-men-sarges-heroes-recomp/releases) and extract it.
2. Run `./army-men-sarges-heroes-recomp` in the extracted directory. If your file manager asks,
   allow the executable to run.
3. In the launcher, choose **Load Game** and select your own Dreamcast disc image:
   **CDI, GDI, CUE/BIN, or CHD**. Keep a GDI/CUE's accompanying track files together.
4. Choose **Start Game**. The launcher remembers the disc location and your settings.

### Windows

1. Download the Windows x64 archive from [Releases](https://github.com/theurbanninja1993-sketch/army-men-sarges-heroes-recomp/releases) and extract it somewhere writable.
2. Run `army-men-sarges-heroes-recomp.exe`. If Windows asks, allow it.
3. In the launcher, choose **Load Game** and select your own Dreamcast disc image:
   **CDI, GDI, CUE/BIN, or CHD**. Keep a GDI/CUE's accompanying track files together.
4. Choose **Start Game**. The launcher remembers the disc location and your settings.

The Windows build is a console program, so a console window stays open with the log. Keep it while
testing or reporting an issue.

### Android

Install the **Android-arm64.apk** on a 64-bit ARM device running Android 9 or newer with Vulkan 1.1. The release installs alongside the private prototype and uses its own storage. Keep the prototype if you need its saves.

### iPhone and iPad

Download **iOS-arm64-unsigned.ipa** for an ARM64 iPhone or iPad running iOS or iPadOS 16 or newer. Sign and sideload it with your own Apple signing identity. The IPA requires signing before installation and renewal when your provisioning expires. To update, keep the same signing identity and app identifier. Back up both memory cards before reinstalling.

### First launch on mobile

1. Choose **Import CHD** and select your own supported CHD in the file picker. The app stores a local copy. Leave room for another copy when replacing it.
2. Choose USA or Europe, tap **Play** and start at 1×. Increase resolution if performance allows.
3. Tap the gear or press Select to open settings. Tap the screen once if the gear is hidden. Touch controls default to Classic. Choose **Edit touch layout** to reposition controls, then **Done** and **Apply & resume**.
4. Save in game before exiting. USA and Europe use separate memory cards. Uninstalling can remove local saves and imported discs.

See the [Android guide](android/README.md) and [iOS guide](https://github.com/theurbanninja1993-sketch/army-men-sarges-heroes-recomp/blob/5ff3071315b07b7343f90e6e6a6c2f9deae9c0dc/ios/README.md) for controls, settings and logs.

### Supported discs

The port checks the executable in your own USA **T-9715N V1.001** or European image.

| Image contents | Boot executable SHA-1 |
|---|---|
| USA GD-ROM layout (including GDI/CHD dumps) | `5f49f40a0a30fe240d8868025201326b266e369b` |
| Previously supported CDI copy | `51384b12a9de6d9a44caecaadafd29dca86807cf` |
| PAL T9708D V1.001 (English/60 Hz preview only) | `7e1288a58f26eedf76cc7bdbaeb53a72a9332fbc` |

The executable hash, rather than the image extension or filename, determines compatibility.
Other revisions and modified game executables are rejected.
PAL verification also checks the English60 secondary executable and transfer payload.
Your image stays on your device.
No disc image, extracted assets, BIOS, saves, or generated game source are distributed here.
The release executable includes the compiled static translation and still requires your disc.

### Desktop requirements

- **Linux:** x86_64, glibc 2.39 or newer (Ubuntu 24.04 or a compatible/newer distribution), a
  Vulkan-capable GPU with working drivers, and a desktop session.
- **Windows:** Windows 10/11 x64 and a Vulkan-capable GPU with current drivers. SDL3 is bundled and
  the Microsoft C/C++ runtime is linked statically, so no redistributable is needed.
- Keyboard and mouse or a gamepad.

### RecompLauncher on desktop

The release includes `recomplauncher.json`, so [RecompLauncher](https://recomplauncher.com/)
can install it, ask for your own game image and start the game directly. Pick your own
`.cdi`, `.gdi` (keep its track files beside it), `.cue` with its `.bin`, or `.chd`.
RecompLauncher writes the path into the game's settings, skips the port's own launcher, and
shows the common video and control settings on the game's page.

## Features

- Native mouse camera with horizontal-only/full camera modes and separate camera/aim sensitivities.
- Classic and Modern controller modes, including right-stick camera control in Modern mode.
- Expanded widescreen, HUD placement options, resolution scaling, and frame interpolation.
- Mouse navigation in supported game menus and keyboard entry for level passwords.
- Optional developer-logo skipping and added helicopter audio for the Snow introduction.
- A launcher with disc validation and saved graphics, sound, and control settings.

Press **Escape** or controller **Select/Back** for the port settings. The game's Start button
remains its pause/menu button. Some settings require a restart, as marked in the menu.

### Desktop frame optimizations

Frame optimizations default to **On** for USA and Europe on Windows and Linux.
To disable them, open **General → Frame optimizations**, choose **Off**, apply,
and restart the game. Your saved choice takes precedence over the default.
For a single run, pass `--set frame_optimizations=false` or `--set frame_optimizations=true`.

At all frame rates the renderer groups compatible draw calls and uses a specialized
filter for 2×2 downsampling. At 60 FPS with standard latency it can also leave
an unchanged image on screen and alternate render targets. Large render targets
fall back to a single buffer above 10,485,760 pixels. Interpolated frames keep
their own render target. The FPS counter and capture tools force fresh presentations,
so turn them off when measuring repeat-frame savings.

### Modern controls

Sarge faces the direction you move. Turn the camera independently to look around.
The left stick supports analog speed in any direction. WASD supports eight
directions and follows Player 1’s control mode. While the grenade marker is active,
the stick and WASD use the original gradual turning and distance controls.
Free movement resumes after release.

In **Settings → Controls → Modern facing**, select a style and press **Apply**.
The setting applies to everyone using Modern controls.

| Style | Firing without aiming | Entering aim |
|---|---|---|
| 1. Aim to view (default) | Fire where Sarge faces | Sarge turns toward the view |
| 2. Fire to view | Turn toward the view and fire | Sarge turns toward the view |
| 3. Aim to Sarge | Fire where Sarge faces | Camera turns toward Sarge’s heading |

| Action | Keyboard/mouse | Modern controller |
|---|---|---|
| Camera | Mouse | Right stick |
| Move relative to camera | WASD | Left stick |
| Strafe while firing (style 2) | A/D | Move left stick sideways |
| Fire | Left mouse | RT |
| Aim | Hold right mouse | Hold LT |
| Sniper zoom while aiming | W/S | D-pad up/down |
| Quick zoom while aiming | Shift | RB |
| Change weapon | See Controls settings | X |
| Prone | See Controls settings | B |

Classic mode retains the original controller mappings. Bindings and sensitivities can be changed
in the desktop launcher or port settings. In **Controls → Player 1–4 → Edit Profile**, each controller
can choose **Use main setting**, **Classic**, or **Modern**. Use main setting is the default
and follows the mode at the top of Controls. Press **Apply** to save; changes take effect
immediately. Controller button bindings remain shared.

### Troubleshooting

If interpolation produces visual artifacts, select 60 FPS and restart. If brightness flickers,
try disabling adaptive sync/VRR for the application; this affected testing on the development
system. Report the level, settings, hardware, and reproduction steps in GitHub Issues.

## Build from source

See [BUILDING.md](BUILDING.md) for desktop and mobile build instructions. The modified Dreamcomp source used by this port is included in
`dreamcomp/`; historical patches are retained for reference and must not be reapplied to it.
Building requires your own matching game image. Generated translation and extracted game files
are local build outputs and must never be committed or uploaded.

## AI use disclosure

This project was developed with extensive assistance from AI coding agents, including code,
reverse-engineering analysis, debugging, tests, and documentation. The maintainer directed the
work and tested gameplay. AI assistance can introduce mistakes; this release may still have
bugs or incomplete behavior. Please evaluate it on that basis and report reproducible issues.

## License and credits

Project-specific original code is licensed under **GPL-2.0-or-later**, as decided at the start
of this project. See [LICENSE](LICENSE) and [LICENSE-NOTICE.md](LICENSE-NOTICE.md).
Dependencies retain their own licenses; see [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

Thanks to the Dreamcomp, dream-recomp, Flycast, SDL, RmlUi, FreeType, and libchdr contributors.
This is an unofficial fan project, not affiliated with or endorsed by the game's rights holders.
The license does not grant rights to the original game, its assets, names, or trademarks.
