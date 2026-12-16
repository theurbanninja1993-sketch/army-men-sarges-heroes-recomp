# iOS and iPadOS

The v0.1.8 release provides an unsigned IPA for personal signing and sideloading.
Use your own Apple signing identity. To update, use the same identity and bundle
identifier and install over the existing app. Back up your cards before updating.
This is an early mobile release. Testing has focused on iPad, USA gameplay and a
limited selection of missions. Other devices, PAL and long sessions need feedback.
Modern controls pass the original stick directions through during grenade aiming.


The app targets physical ARM64 devices running iOS or iPadOS 16 or
later. Import a USA or European CHD through Files. The launcher checks the
boot file and the two additional European executables before replacing an
import. Both regions can stay installed. Choose a region and tap Play or
use D-pad left/right and the bottom face button on a paired controller.
Europe is an English / 60 Hz preview. Confirm with A at the language screen.

The first run defaults to 1× resolution and 60 fps. Touch layout starts in
Classic with one stick. Controller layout starts in Modern. The two settings
are independent and each remembers your selection. Expanded
follows the landscape display from 4:3 through 16:9. Open the settings panel
with the gear, Select/Back, Escape or F1. Start in gameplay still opens the
game's own pause menu. The separate settings panel pauses the game.

- Controls offers Classic or Modern, rumble, touch size and opacity. Auto
  hides the touch pad while a controller is connected. Tap once to reveal
  the gear when it fades. On supports touch and a controller together.
  Modern moves relative to the view with the left stick. The right stick
  orbits independently. Modern facing applies to both Modern layouts.
  **1 · Aim to view** (default) fires where Sarge faces and turns him to the view
  when you aim. **2 · Fire to view** faces the view when firing
  or aiming and strafes while firing sideways. **3 · Aim to Sarge** fires
  where Sarge faces and turns the camera to his heading when you aim.
  While aiming, RB quick-zooms and D-pad up/down adjusts scoped zoom.
- Edit touch layout lets you drag the sticks, buttons, D-pad and gear.
  Move toolbar changes its position. Reset affects just the current layout.
  Classic and Modern each have a separate compact and wide layout. Tap
  Done, then Apply & resume to keep changes. Cancel discards edits.
- Graphics sets resolution (1× to 8×), aspect, HUD layout and sharp 2D.
  Start at 1× on older hardware. Sound sets volume and soft clipping.
  General changes frame rate and timing on the next game launch.
- Use the shoulder buttons for tabs, the D-pad to move and adjust,
  bottom/right face buttons to confirm/cancel and Start to apply.
  Exit game asks for confirmation and returns to Play. Save in game first.

Settings are shared. The USA card (vmu_a1.bin), European card (vmu_pal_a1.bin)
and latest last-run.txt are accessible in Files under On My iPad → Sarge’s
Heroes. Share log exports that log. Back up the cards before uninstalling.

## Measuring slowdowns

The diagnostic build writes an `iOS perf` line in last-run.txt every 120 guest
ticks, including the current scale and mission phase. Phase and scale changes
end the previous interval. Settings pauses are excluded. Compare the same
scene at 1× and 3× with the same frame rate and timing. Use Exit game to
finish the log and Share log before starting another game.

- `guest_hz` counts guest ticks per second. Full speed is about 59.94 even
  when a scene draws only 30 new frames per second. `logo_ticks` counts
  ticks with developer video playback polls.
- `cpu_ms` measures the game thread per tick. A negative value means unavailable.
  `render_ms` and `present_ms` include time spent waiting. The fence waits
  and texture decoding overlap those times and cannot be added to them.
- `over25` and `over33` count slow ticks. `worst_tick` identifies the worst
  interval in each sample. Audio underruns and dropped samples are deltas.
  The log stays on the device until shared or copied over USB.

## Build 12 frame optimizations

General → Frame optimizations defaults to On. Return to Play and start a new
session after changing it. Leave Batch geometry and Async presentation on.
Switch just Frame optimizations off to compare with Build 11 at the same scale.

- With interpolation and framebuffer write-back off, alternate between two
  render targets up to 4,194,304 pixels each. Larger sizes and failed spare
  allocations fall back to one. Direct frames allocate CPU readback storage
  only if requested. The log counts draws to the second target.
- Leave an unchanged rendered image on screen for up to two extra ticks.
  New draws, CPU video, overlays, the FPS counter and captures still present.
  Input, audio and game timing continue on each tick.
- Use four explicit samples for a 2×2 downsampling footprint, keeping the same
  positions, order and weights. Other footprints keep the general filter.
- On the timer fallback, wake up to 120 µs early to finish at the deadline.

Compare the 3× USA opening through the objectives and a minute of movement.
Check tick rate, worst intervals, fence waits, audio and responsiveness. An
earlier return from a render may shift the wait to the display queue.

## Build 11 presentation test

General → Async presentation defaults to On. Apply and return to Play, then
start the game again. MoltenVK processes graphics submissions and presents
on its serial dispatch queue. Off restores the synchronous path. Both modes
use FIFO display sync, the existing fences, the same image filters and the
selected resolution. The log reports the requested queue mode for the new
instance, or the driver default if layer settings were unavailable.

Keep Batch geometry on for both runs. Compare the same Level 1 opening at
3×. The Build 10 slowdown fell about 10–13 seconds before the objectives.
Compare guest ticks, late ticks, audio and fence waits across that whole
section. A shorter presentation call can move the wait into the next render.

- `acquire_ms`, `submit_ms` and `flip_ms` are mean times per guest tick in
  image acquisition, window command submission and queue presentation.
  They measure the calling thread and can overlap work on other threads.
- `worst_acquire`, `worst_submit` and `worst_flip` break down the same
  slowest tick as `worst_present`. `worst_window` is the window fence wait.
  `worst_offscreen` is the separate fence wait inside scene rendering.

## Build 10 rendering test

Graphics → Batch geometry defaults to On for both regions. It groups consecutive
triangle strips that share draw state, preserves their order with primitive
restart and uploads 32-byte vertices. Off uses individual strips and the
original 56-byte vertex format. Apply the choice, exit to Play and start the
game again to rebuild the pipelines. Keep resolution, camera and timing the
same for a comparison. No changes to saves or disc imports are needed.

In the log, check the startup line for the active mode. Compare `strip_calls`
with `polygons` to measure draw reduction. `draws` still counts guest renders.
For each sample the slowest tick has these additional timings in milliseconds.

- `worst_guest` spans the previous sample timestamp to the start of the
  vblank callback. This can include rendering, disc reads, audio work,
  time off the CPU and the previous log write.
- `worst_hook` covers the vblank hooks. `worst_input` covers the input poll.
  `worst_pace` is remaining time after those spans and presentation,
  including intentional pacing sleeps.
- `worst_disc` covers CHD cache misses and `worst_queue` covers SDL sound
  queue work. These overlap the spans above. Compare with `worst_cpu`
  and `worst_wait` to help distinguish CPU work from blocking.

## Build 6 performance checks

Both regions use a RAM page table, the revised ARM7 audio CPU and scheduler,
and the ARM64 YUV converter with compact uploads for overlapping video rows.
The USA build additionally uses checked short paths for the movie decoder,
geometry, memory transfers and waits. It propagates guest task changes through
translated calls. PAL keeps its overlay dispatch and interrupt handling.
Switching regions flushes the function and resume caches.

Compare unskipped USA logos at 3× against build 5, especially ticks 600–720.
Compare the section just before Level 1 objectives, then stand in the opening
view for 20 seconds at 3×, 1× and 3× again. Check for picture corruption,
changed audio timing, menu input and correct return to Play before trying PAL.

## Hosted Mac

The workflow on the ios-build-check branch builds the engine, UIKit launcher
and handwritten port hooks and helpers, plus two standalone toolchain checks. It
downloads checksum-pinned SDL 3.4.18 sources and MoltenVK 1.4.2 for iOS.
Xcode cross-compiles for ARM64. On Intel Macs the runner's NDK supplies
glslc solely for compiling portable SPIR-V shaders. The job checks device
architecture, platform, framework install name, Vulkan and guest ABI exports.
It retains the generic ios-runtime artifact for three days and the build log
for seven days. No game files, signing keys or Apple accounts are used there.
On a Mac with Xcode, CMake, Ninja and glslc, set IOS_ENGINE_OUT to an
absolute output directory and run `bash ios/check.sh` to reproduce this step.

## Local build on Linux

Use the matching source revision, Python 3, CMake, Ninja, Clang and LLVM
with the Mach-O linker. Put the original supported USA boot file in the
ignored game/extracted/fs folder as described in BUILDING.md. The combined
build also requires the PAL files named in game/armymensh_pal_*.toml,
including the extracted transfer code. Use a fresh
guest output directory when rebuilding. Run these commands at repository root,
replacing RUN_ID with the successful workflow run number.

```sh
gh run download RUN_ID -n ios-runtime -D build-ios/runtime
cmake -G Ninja -S dreamcomp/engine -B build-ios/host -DDREAM_BUILD_TESTS=OFF -DDREAM_WERROR=OFF -DDREAM_DEV_INTERPRETER=OFF -DDREAM_RENDERER=OFF
cmake --build build-ios/host --target dream-translate --parallel 3
mkdir -p build-ios/gen
build-ios/host/translator/dream-translate game --config game/armymensh.toml --guest-returns --cached-ram-switches --out-dir build-ios/gen
for stage in probe en60 xfer; do
  build-ios/host/translator/dream-translate game --config "game/armymensh_pal_${stage}.toml" --out-dir build-ios/gen --overlay-full --no-fold
done
python3 ios/guest.py build-ios/gen build-ios/guest
python3 ios/package.py build-ios/runtime build-ios/guest build-ios/ArmyMen.ipa
```

The guest compiler only uses the freestanding subset of the runtime headers.
The packager links the translated objects and the downloaded framework,
then checks the IPA structure and CRCs. Keep the local translation, objects, signed app and disc private.
Only distribute the audited unsigned IPA. The app still needs personal signing and provisioning
before it can run on a device. The build checks do not exercise runtime
graphics, sound, saving or controller input.
