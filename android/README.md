# Android for USA and Europe

The APK targets **arm64-v8a, Android 9 (API 28) or newer, Vulkan 1.1**. It uses SDL3 for the game window, audio, and physical controllers. Use **Import CHD** to pick your own USA or European image. The launcher
verifies the boot executable and, for PAL, both secondary payloads before
replacing the copy for that region. Allow free space for each imported CHD
and for a temporary copy during replacement. The launcher remembers the
last selected region. USA uses the original `game.chd` and `vmu_a1.bin`.
Europe uses `game-pal.chd` and `vmu_pal_a1.bin`. Both share settings and
the most recent run log. Uninstalling clears the private copies and saves.

**Europe is an English / 60 Hz preview.** The original language and video
screen appears. Confirm with A to continue. The PAL loader uses the English
60 Hz executable regardless of the options displayed. The separate PAL
process loads the same translated overlays and hooks as the desktop preview.
Android enables local handling of ordinary PAL tail jumps, as on Windows.
The USA-only guest shortcuts stay in the USA library.

Select **Play** to start. The defaults are 1× rendering and 60 FPS. The picker has an **Export last game log** button. Include the device model and first failing step when reporting issues.

## Touch controls and in-game settings

Open Settings with the gear near the top of the game, Android Back, controller Select, Escape or F1. This pauses the game. When the control pad is hidden, the gear disappears after four seconds. Tap the screen once to reveal it again. **Start** in the game still opens the original pause menu.

Choose **Controls → Edit touch layout** and drag the buttons, sticks, D-pad,
Start or gear. Tap the instruction above the editor buttons to move its
toolbar. **Reset** restores the current layout. **Done** returns to Settings,
where **Apply & resume** saves the changes. Cancel inside the editor discards
its latest changes. Cancel in Settings discards the full draft. The editor
works even if touch input is off. Choose On or Auto to use it in game.

Positions are relative to the usable screen area. Touch layout defaults to
Classic with one stick. Modern has its own two-stick layout. Selecting either
leaves the saved controller layout and the RG DS mapping alone. Each has a wide and compact
profile, with a width-to-height threshold of 1.5. The tested Samsung phone's
outer and unfolded displays fall on opposite sides of this threshold.

- **Controls** offers Auto, On and Off for the touch pad. Auto shows the buttons on phones without a physical controller. It hides them when a gamepad is connected and on the RG DS. On keeps them usable alongside a physical controller. Size and opacity are adjustable. Scroll to adjust controller rumble.
- **Classic** uses the original Dreamcast controls. **Modern** moves relative to the camera with the left stick. The right stick looks around independently. Choose **Modern facing** under Controls, then apply. **1 · Aim to view** (default) fires where Sarge faces and turns him toward the view when aiming. **2 · Fire to view** faces the view while firing or aiming. Move sideways while firing to strafe. **3 · Aim to Sarge** fires where Sarge faces and turns the camera to his heading when aiming. This setting applies to both Modern layouts. LT aims, RT fires and RB performs quick zoom while aiming. Use the D-pad up and down for scoped zoom. The RG DS also has Nintendo layout and shares its layout with the Play screen.
- **Graphics** changes resolution from 1× to 8×, aspect ratio, HUD placement and sharp 2D graphics. Expanded follows the screen up to 16:9. Higher resolutions increase GPU and memory use.
- **Sound** controls volume and soft clipping. **General** changes frame rate and timing for the next launch.

Tap **Apply & resume** to save. **Cancel** or Back discards the draft. **Exit game** asks for confirmation and returns to Play without saving game progress. With a controller, use L1/R1 for tabs, the D-pad to navigate and change values, the usual confirm/cancel buttons, and Start to apply. The panel uses Android views and Dreamcomp's live settings. The desktop binding editor, per-player profiles, HUD editor and mods browser are outside the Android panel.

The input sampling test runs from the port root.

```sh
c++ -std=c++20 -O2 -Idreamcomp/engine/render/include android/test_mobile_input.cpp -pthread -o build-android/test-mobile-input
build-android/test-mobile-input
javac -d build-android/test-layout android/java/org/dreamcomp/armymensh/TouchPositions.java android/TestTouchPositions.java
java -ea -cp build-android/test-layout org.dreamcomp.armymensh.TestTouchPositions
```

## Landscape on phones

Both activities request user landscape. The native entry point also sets
`SDL_HINT_ORIENTATIONS` before SDL creates the resizable window. Without
the hint, SDL 3.4.18 changed the game's orientation to full user on the
Samsung SM-F971U, overriding the manifest.

Keep Vulkan in the same coordinates as the touch overlay. The renderer
does not pre-rotate its image, so it requests the identity transform when
available and lets Android handle display rotation. A successful present
can return `VK_SUBOPTIMAL_KHR` continuously in this mode. Actual size
changes are checked in `Window::begin_frame`.

The previous build showed a sideways, stretched game under upright touch
controls on the 2448×1848 screen. The player confirmed the corrected
image after rotating the phone. For future tests, check both landscape
directions, especially on portrait-native phones, and verify the
game image, touch controls and Settings remain aligned.

## RG DS controls

Tap **Controls** below **Play** to cycle through **Classic**, **Modern**
and **Nintendo**. The picker remembers your choice, including selections
from the earlier two-layout build. Classic is the default. Nintendo keeps
the original camera and matches the Dreamcast actions to the letters
printed on the RG DS. Classic matches the physical button positions.

| Action | Classic | Modern | Nintendo |
| --- | --- | --- | --- |
| Confirm / cancel in menus | B / A | A / B | A / B |
| Jump / prone | B / X | A / B | A / Y |
| Fire / change weapon | Y / A | R2 / X | X / B |
| Aim | L1 or L2 | L1 or L2 | L1 or L2 |
| Strafe modifier / quick zoom while aiming | R1 or R2 | R1 | R1 or R2 |
| Zoom in / out while aiming | X / B | D-pad up / down | Y / A |
| Camera | Original left-stick turn | Right stick | Original left-stick turn |

The built-in retrogame_joypad reports L2 and R2 as digital buttons 15
and 16. Its SDL mapping matches the Android GUID. All three layouts passed
the on-device replay of 14 presses and releases. Classic and Modern
matched the earlier build. The player completed Level 1 with Classic, Modern
and Nintendo and confirmed that all three layouts work.

## Local build

Build both native libraries in separate build trees. Follow the PAL extraction
steps in [BUILDING.md](../BUILDING.md) first. Set `TRANSLATE` to the host
`dream-translate` executable. The PAL CMake step splits large translation
units at complete function boundaries. It keeps one registration table per
overlay. Build serially on memory-constrained machines and point `TMPDIR`
at a disk-backed directory.

Generate fresh USA C++ units using the desktop build in BUILDING.md and the dreamcomp sources in this checkout. For the RGDS jump-table comparison, run the rebuilt host tool with `dream-translate game --config game/armymensh.toml --out-dir build-android/aliased-gen --cached-ram-switches` and point USA_GEN_DIR to that output directory. This prototype uses those private outputs on the build host. The Android toolchain compiles the units for ARM64.

The local build used Google's NDK r27d, Android platform 35, build-tools 35.0.0, a JDK, CMake, Ninja, glslc, and SDL 3.4.18. Run the following from the port repository with absolute paths for SDL_SRC, NDK, ANDROID_PLATFORM_DIR and BUILD_TOOLS. USA_GEN_DIR must point to the host build's game/gen.

~~~sh
tc="$NDK/build/cmake/android.toolchain.cmake"
cmake -S "$SDL_SRC" -B build-android-sdl -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE="$tc" -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-28 \
  -DCMAKE_BUILD_TYPE=Release -DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TEST_LIBRARY=OFF \
  -DCMAKE_SHARED_LINKER_FLAGS=-Wl,-z,max-page-size=16384 \
  -DCMAKE_INSTALL_PREFIX="$PWD/build-android-sdl/install"
cmake --build build-android-sdl --target install
cmake -S android -B build-android -G Ninja -DCMAKE_TOOLCHAIN_FILE="$tc" \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-28 \
  -DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON -DCMAKE_BUILD_TYPE=Release \
  -DSDL3_DIR="$PWD/build-android-sdl/install/lib/cmake/SDL3" -DUSA_GEN_DIR="$USA_GEN_DIR"
cmake --build build-android --target main disc_check --parallel 1
mkdir -p build-android-pal/pal-gen
for profile in armymensh_pal_probe armymensh_pal_en60 armymensh_pal_xfer; do
  "$TRANSLATE" game --config "game/$profile.toml" --out-dir build-android-pal/pal-gen --overlay-full --no-fold
done
cmake -S android -B build-android-pal -G Ninja -DCMAKE_TOOLCHAIN_FILE="$tc" \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-28 \
  -DANDROID_SUPPORT_FLEXIBLE_PAGE_SIZES=ON -DCMAKE_BUILD_TYPE=Release \
  -DSDL3_DIR="$PWD/build-android-sdl/install/lib/cmake/SDL3" \
  -DPAL_GEN_DIR="$PWD/build-android-pal/pal-gen" -DARMY_ANDROID_RAM_PAGES=ON \
  -DARMY_ANDROID_SINGLE_THREAD=ON -DARMY_ANDROID_BATCH_STRIPS=ON \
  -DARMY_ANDROID_RGDS_PLACEMENT=OFF -DARMY_ANDROID_PERFORMANCE_LOG=ON
cmake --build build-android-pal --target main --parallel 1
python3 android/package.py --platform "$ANDROID_PLATFORM_DIR" --tools "$BUILD_TOOLS" \
  --sdl-source "$SDL_SRC" --sdl-lib build-android-sdl/install/lib/libSDL3.so \
  --native build-android/libmain.so --pal-native build-android-pal/libmain_pal.so \
  --strip "$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip" \
  --test-key build-android/test-key.jks --out dist/sarges-heroes-android-dual.apk
~~~

The test key is for private builds only. For distribution, replace `--test-key build-android/test-key.jks` with `--release-key /private/path/release.p12 --password-file /private/path/release.pass`. Keep both files outside the repository. The public package ID is `org.dreamcomp.armymensh.release`. It installs separately from the test build. Imports and saves are separate.

For the v0.1.8 USA build, regenerate the USA translation with `--guest-returns --cached-ram-switches` after changing hooks and pass that directory as `USA_GEN_DIR`. Enable the following CMake options in addition to the base configure command.

~~~sh
cmake -S android -B build-android -DARMY_ANDROID_RAM_PAGES=ON -DARMY_ANDROID_GUEST_RETURNS=ON \
  -DARMY_ANDROID_USA_GEOMETRY=ON -DARMY_ANDROID_PLAIN_DISPATCH=ON -DARMY_ANDROID_BATCH_USA_WAIT=ON \
  -DARMY_ANDROID_BATCH_STRIPS=ON -DARMY_ANDROID_SINGLE_THREAD=ON -DARMY_ANDROID_OPTIMIZE_GUEST=ON \
  -DARMY_ANDROID_PERFORMANCE_LOG=ON
~~~

Source builds can omit the profile-based function ordering file. Rebuild both libraries after changing shared controls. During grenade aiming, the game handles left-stick directions until release.

## Dual-region device check

On the Samsung SM-F971U the launcher retained the original USA copy,
imported the verified European CHD and switched between both runtimes.
A moved touch control survived a relaunch. Reset restored the default.
After enabling local PAL tail handling, the first 120 guest ticks took about
two seconds. The English 60 Hz game reached Level 1. Several two-second
gameplay samples were near 60 guest ticks/s at 4×. Some loading and video
samples were slower. This check did not cover the whole campaign, PAL save
reload, the RG DS PAL runtime or manual layout changes on the cover display.

## RGDS performance experiment

Use the jump-table translation and the single-thread option for all comparison builds. Set `ARMY_ANDROID_OPTIMIZE_GUEST=ON` to compile the translated units at `-O2`. Set `ARMY_ANDROID_BATCH_USA_WAIT=ON` to enable the USA wait-loop experiment. Both options default off.

USA routine `0x0c10cce0` polls the VBlank-in counter at `0x8c20cd68` and calls slot 7 on each pass. That slot can change during execution. The experiment batches complete 34-cycle passes only when the slot holds the empty callback, the stack and registers match a settled iteration, and the timeout and next scheduled event are both still ahead. Other callbacks, timeout handling and interrupt delivery follow the translated path. The 34-cycle count is specific to the current generated USA code.

For a controlled comparison, use the same region, starting VMU, fixed RTC seed and button sequence. Compare guest cycles, PC, main RAM and device counters at the same guest frame. On hardware, compare Dreamcomp's speed multiplier in the same level 1 scene.

The RGDS rendering comparison adds `-DARMY_ANDROID_BATCH_STRIPS=ON` to the optimized wait-loop build. It joins adjacent triangle strips that share the same Vulkan draw state using primitive restart. Capture replays can select the same renderer with `DREAM_BATCH_STRIPS=1`.

The current RGDS baseline includes `-DARMY_ANDROID_PLAIN_DISPATCH=ON` alongside strip batching. Five readings at the start of level 1 averaged 36.1 FPS (0.60× game speed) on the handheld. Indirect guest calls still look up their target and support non-local returns and interrupt handling. This translation has no overlay tail transfers, so its calls can skip the thread-local bookkeeping used to service them. A generated unit that calls `tail_transfer` will fail to link with this option enabled.

### Combined RGDS build

Use the host translator from this checkout to generate the USA units with both
`--cached-ram-switches` and `--guest-returns`. Set `USA_GEN_DIR` to those
units. In addition to the single-thread, optimized guest, wait-loop, strip
batching and plain-dispatch settings above, enable `ARMY_ANDROID_RAM_PAGES`
and `ARMY_ANDROID_GUEST_RETURNS`. The page lookup covers the main RAM mirrors.
Translated calls can return a pending guest PC to the runner directly. Native
call boundaries still unwind through interrupt handlers and cleanup scopes.

The combined build also caches the next device deadline, visits active audio
voices in channel order, optimizes common ARM7 instructions, and batches
writes of converted movie pixels into video RAM. The local hardware test APK
is `dist/sarges-heroes-rgds-combined.apk`.

On the test RGDS, both windowed builds ran at 1× with the same scripted
controller inputs, RTC seed and scratch save. Guest frames 8,520–9,480 in
the opening barracks averaged 36.28 FPS on the ARM7 baseline and 42.02 FPS
on the combined build (0.61× and 0.70× of 59.94 Hz). Each of the eight
120-frame intervals was faster on the combined build. These are measurements
of the opening scene.

### RGDS geometry experiment

Add `-DARMY_ANDROID_USA_GEOMETRY=ON` to the combined build above. The build
checks the exact emitted instructions for four vertex packets, three
color loops and the triangle normal calculation before specializing a private copy of the USA translation. A
changed instruction sequence stops this optional build. Disable the option
to compile the original translation while reviewing a new version.

The vertex path checks RAM records and an aligned store queue before
committing one packet. It keeps each original PREF and the guest register
state at that point. The color loops batch complete iterations that finish
before the next scheduled event and leave the last iteration to guest code.
Overlapping buffers, watched stores and non-RAM accesses use the original
code. The graphics FIFO cache preserves device timing and mapping priority.

To compare guest registers, queue contents, color output, normal
accumulation and interrupt boundaries with the local translation on a Linux host, run
`python3 -B android/test_geometry.py "$USA_GEN_DIR/armymensh.cpp"`.
The test uses synthetic data. It does not need an attached handheld.

The test RGDS averaged **44.90 guest FPS** at 1× in the level 1 barracks
(frames 8,520–9,480). The combined build measured 41.68 in the fresh control
and 42.02 previously. All eight 120-frame intervals beat both controls.
The optimized run reached 74.9% of 59.94 Hz. These are guest timing
measurements in one scene, not a count of unique frames rendered.

The separate 9,600-frame replay matched the control's guest cycles and PC,
RAM, video RAM, sound RAM, WAV, scratch VMU, graphics registers and the
graphics command stream captured at or after frame 8,439. The playable
local APK is `dist/sarges-heroes-rgds-geometry.apk`.

### RGDS audio, geometry and Vulkan pass

Use the geometry build options above. The ARM7 interpreter now recognizes
three short loops in live sound RAM. It batches complete taken iterations
within the current time slice. Single-cycle execution remains the reference
for the runtime tests. No sound driver, sample rate or clock is replaced.

The USA geometry path accumulates a triangle normal at guest PC
`0x0c0203c8`. It keeps the original order of additions for shared vertices,
stack spills and guest cycle count. Android ARM64 also processes two rows
of each SH-4 matrix transform together with double intermediates.

With strip batching enabled, Vulkan now uploads 32 bytes per vertex instead
of 56 and reads colors as normalized bytes. It writes into the mapped buffer
for the current frame and reuses state for consecutive identical strips.
The same 4,222-polygon level 1 capture produced 700 draws and identical RGBA
pixels on the RGDS. Two control replays averaged 6.32 ms of CPU time per
frame and two optimized replays averaged 4.28 ms. These timings cover
renderer replay alone.

The playable local build is `dist/sarges-heroes-rgds-trio.apk`. One
on-screen run of the same 1× barracks test averaged 50.74 guest FPS
(84.7% of 59.94 Hz), up 13.0% from 44.90. All eight intervals improved,
with a range of 49.34–51.96 guest FPS. A separate 9,600-frame replay
matched the prior build's RAM, video RAM, sound RAM, recorded audio,
graphics commands, graphics registers and scratch VMU. Test performance
in combat and later levels separately.

### RGDS geometry submission

The same USA geometry option now specializes projection, face visibility
and strip submission. The build verifies the original code for each of
these blocks and the matrix helper. For strips of up to 34 vertices
destined for RAM, the runtime assembles packets together and preserves the
final contents of both store queues. The original path handles longer
strips, overlapping buffers, device destinations, watches and scheduled
interrupts that need to run inside the loop.

The runtime copies contiguous graphics DMA packets in groups. It stops at
list callbacks so a callback can still change the rest of the transfer.
The renderer decodes runs of textured vertices with packed colors and
skips horizontally separated surfaces when testing translucent overlap.

On the RGDS, a 9,600-frame replay matched the previous build's guest cycles,
PC, RAM, video RAM, sound RAM, audio, graphics commands, graphics registers
and scratch VMU. Two Vulkan replays per build produced identical pixels for
the 4,222-polygon capture. The headless route took 117.04 seconds versus
117.96 previously. The first on-screen submission build averaged 51.69 guest
FPS in the barracks.

### RGDS direct graphics transfers

The final build also batches complete 32-byte vertices sent directly to the
PowerVR FIFO. Both queues must map to the FIFO and the parser must be ready
for vertices. The scheduler must have no deadline through the final PREF.
Custom device hooks, other packet formats and list transitions keep their
individual writes. The scheduler advances to the cycle of the last PREF.

For the direct FIFO comparison, pass the Linux host test build directory
as a second argument to the geometry test. Build the runtime and bundled
libchdr with `-DCMAKE_CXX_FLAGS=-DDREAM_RAM_PAGES` for this test.
The command used here was
`python3 -B android/test_geometry.py build-android/return-gen/armymensh.cpp build-android/comparison/host-tests`.
It compares the stream, parser cursor, scheduler clock, guest registers
and both store queues with the original translated writes.

The playable local APK is `dist/sarges-heroes-rgds-fifo.apk`. The final
9,600-frame headless replay took 116.52 seconds and passed the same memory,
audio, graphics and scratch-save comparisons. On the RGDS at 1×, the Level 1
barracks interval from frame 8,520 to 9,480 averaged **52.64 guest FPS**
(87.8% of 59.94 Hz). The previous build measured 50.74 and 50.31 on two
runs. All eight 120-frame intervals beat both corresponding controls.
The final build had one timed run, with intervals ranging from 50.04 to
53.97 guest FPS. Combat and later levels remain unmeasured.

### RGDS matrix and ARM7 pass

The existing USA geometry option now checks and specializes a 4×4 matrix
product, a 3×3 affine product with translation, normal-vector normalization
and the positive integer division used to alternate triangle winding.
Each matrix shortcut completes one row. The original instructions handle
overlapping output, unusual stack layouts and interrupt deadlines inside
that row. The strip builder checks the ranges of entire vertex arrays when
possible and keeps per-record checks for arrays near a RAM boundary.

The ARM7 interpreter handles the final pass through three common audio
loops, including the branch that exits each loop. A branch starting before
the next sample tick may finish after it. Its remaining cycles carry into
the next slice. The runtime tests compare the results against one-cycle
execution across budgets from 1 to 150 cycles, including the next nine
single-cycle steps.

On a host replay, the general ARM decoder handled 11,146,358 instructions
in the final portion of the route, down from 14,174,615. These counts cover
PCs below 0x20000 after ARM instruction 380,000,000. Both runs executed
488,817,885 guest ARM instructions in total and produced identical audio
and sound RAM. The change in decoder work does not measure game speed.

The playable APK is `dist/sarges-heroes-rgds-duo.apk`. In the RGDS 1×
barracks run, guest frames 8,520–9,480 averaged **54.79 FPS** (91.4% of
59.94 Hz), up 4.1% from 52.64. All eight 120-frame intervals improved
against the corresponding interval of the previous run. The new intervals
ranged from 52.65 to 56.04 FPS. This is one run per build in one scene.
The remaining gap is about 1.57 ms per guest frame.

The 9,600-frame RGDS replay without rendering took 111.98 seconds versus
116.52. The guest cycles, PC, RAM, sound RAM, video RAM, graphics commands,
graphics registers, WAV and scratch VMU matched. The standalone ARM64
geometry checks also passed on the RGDS. A five-second CPU sample before
the timed interval still shows strip assembly and the surrounding guest
submission function as the largest remaining geometry costs.

### RGDS submission, translucency and SH-4 dispatch pass

The USA geometry patch can stage up to 64 vertex packets from consecutive
visible strips using the same material. It checks the source arrays, stack
index, FIFO destination and next device deadline before committing. The
guest still handles material changes, clipping, and the final outer loop
update. The optional host FIFO test above now also compares grouped strips
and checks that a short interrupt deadline rejects the batch.

Nine checked copy, fill and packet-header loops can run their prefixes
in bulk. The last iteration and any iteration reaching an interrupt poll
stay in translated code. The geometry test compares 9,216 cases against
the unmodified translation, including overlapping RAM aliases, store
queues and varying interrupt deadlines.

When Android guest returns are enabled, generated IRQ polls can return a
switched task's PC to the dispatcher without throwing through the guest
call stack. Nested interrupts and native boundaries keep their existing
handling. Interior resume addresses are cached only for translations
without overlays. Registration and interpreter changes flush that cache.

The shared translucent sorter packs triangle and dependency records into
contiguous buffers, swaps clipping scratch buffers and skips matching
depth planes. With 4,222 polygons and 700 draws, the RGDS Vulkan replay
produced identical RGBA output in two runs of each build. In old/new/new/old
order, rendering thread CPU time was 4.249, 3.996, 3.993 and 4.264 ms
per frame. These timings cover a single captured scene.

The playable APK is `dist/sarges-heroes-rgds-pace.apk`. The 9,600-frame
headless replay on the RGDS took 110.00 seconds, down from 111.98. The
two builds matched on guest cycles, PC, device counters, RAM, sound RAM,
video RAM, graphics commands and registers, WAV and scratch VMU.

At 1× in the Level 1 barracks (guest frames 8,520–9,480), the previous
build measured 54.79 and 54.09 guest FPS. This build measured 56.67 and
56.92. Pooling the elapsed times gives **56.80 guest FPS**, up 4.3% from
54.43. Both new runs beat both controls in seven of eight corresponding
120-frame intervals. The result is 94.8% of 59.94 Hz with 0.92 ms per
guest frame left to recover. These are guest clock measurements from a
stationary scene. The first 1,200 guest frames averaged only about 30.2 Hz
in both new runs. Combat and later missions remain unmeasured.

The five-second CPU sample before the first timed interval still shows
individual strip assembly, the surrounding submission loop and the ARM7
interpreter among the largest CPU costs. The scripted app used separate
settings and VMU files. After both runs the regular APK was installed over
it and its SHA-256 checked against the local build.

### RGDS ARM7 instruction handling and geometry buffer bounds

The ARM7 can finish an immediate compare or decrement together with an
adjacent EQ, NE, MI or PL branch if the branch starts within the current
sample. It carries the remaining cycles into the next sample. Common
literal and register-relative RAM loads, MOV immediates and unconditional
branches also have short paths. Single-cycle runs still use the general
decoder for these instructions. The runtime tests compare PC, registers,
flags and instruction count at slice boundaries, including overflow and
unaligned loads.

The host route executed 488,817,885 guest ARM instructions in each build.
For PCs below 0x20000 after instruction 380,000,000, calls to the general
decoder dropped from 11,146,358 to 5,316,061. WAV and sound RAM matched.
These counts describe the sampled portion of the driver, not elapsed time.

The old strip code required space for all 65,536 possible positions, even
for a model using only a few of them. On the RGDS diagnostic route the
position test blocked 7,583,164 attempts, and no strip groups committed.
The new code computes the usable range up to the RAM boundary or pending
stack write and checks each vertex index and the final lookahead. A failed
lookahead leaves the preceding strip's register values intact. The same
route now submitted 5,825,227 strips in 1,699,843 batches. The 9,600-frame
RGDS comparison matched cycles, PC, device counters, RAM, sound RAM,
video RAM, graphics commands and registers, WAV and the scratch VMU.
Only the headless diagnostic executables included the submission counters.

The playable APK is `dist/sarges-heroes-rgds-tune.apk`. Its installed
SHA-256 matched the local build after both scripted runs. The test builds
used separate VMU and settings files. At 1×, guest frames 8,520–9,480
in the Level 1 barracks averaged **58.71 and 59.12 guest FPS**. Pooled
across both runs this is 58.92, up 3.7% from 56.80. Both runs beat both
controls in six of eight corresponding 120-frame intervals. At 98.3% of
59.94 Hz the remaining gap is about 0.29 ms per guest frame.

The first 1,200 guest frames averaged 29.87 and 29.76 Hz, slightly below
the previous 30.17 and 30.21. This interval includes the opening videos.
The stationary barracks results do not establish full speed in combat or
later missions. The five-second profile before the timed window still
shows the outer strip routine, ARM7 execution and group assembly among the
most expensive functions. The diagnostic also recorded 223,020 individual
strip fallbacks at the final position lookahead. A future comparison could
resolve that two-byte flag separately when it falls outside the contiguous
position buffer, retaining memory alias and scheduler checks.

### RGDS duplicate presentation, register saves and strip setup

The Android build enables `ARMY_ANDROID_SKIP_DUPLICATES` by default. Use
`-DARMY_ANDROID_SKIP_DUPLICATES=OFF` for a presentation control. When
a direct Vulkan presentation succeeds, the compositor can keep the same
image for up to two additional guest ticks. A new render or render target
invalidates reuse. CPU framebuffers, readback, menus, overlays, the FPS
counter, interpolation and scheduled captures retain normal presentation.
Input, audio and guest time continue on every tick. Leave the FPS counter
off when comparing the cost of duplicate presentation.

With `ARMY_ANDROID_USA_GEOMETRY`, the private translation groups consecutive
stack saves or restores of at least three words. The current USA translation
has 3,059 such runs. Each uses one contiguous RAM check and retains the
individual memory accesses when the range crosses a mirror, hits a device
or requires watched writes. The strip code can resolve the final two-byte
visibility flag in another valid RAM mirror and reuse a material lookup
before returning to the translated header copy.

The geometry test expands the emitted stack helpers and checks every
transfer against the original code. It compares each register layout
against scalar memory operations and tests material switches, mirrored
lookahead, stack aliasing and scheduler deadlines against the generated
instructions.

On the RGDS the 9,600-tick replay matched the prior build's PC, cycle
count, device counters, main RAM, sound RAM, WAV, graphics commands,
video RAM, register dumps and scratch VMU. All 61 register layouts passed
the ARM64 comparison. The Linux host also passed the generated-instruction
comparisons with address and undefined-behavior sanitizers enabled.

For the 1× Vulkan test, the control is the earlier scripted route with
duplicate presentation enabled outside ticks 9,481–11,400. During that
middle interval the control used experimental image reuse. The test
build uses the new code for the whole route. All benchmark runs use
separate settings and saves. Rates from per-tick samples omit a small
amount of logging time. An additional monotonic clock reading every
120 ticks checks the new build against elapsed time. Full game speed
is 59.94 guest ticks per second. Level 1 normally draws a fresh image
on every other tick while standing in the barracks.

| Level 1 route at 1× | Earlier per-tick Hz | New per-tick Hz | New elapsed Hz |
| --- | ---: | ---: | ---: |
| Opening videos, ticks 121–1,200 | 28.98 | 29.47 | 29.45 |
| Level intro, 4,801–6,480 | 52.75 | 55.18 | 55.09 |
| Barracks control intervals, 8,521–9,480 and 11,401–12,360 | 58.84 | 60.06 | 59.95 |
| Walk, turns and fire, 12,361–13,920 | 55.58 | 59.14 | 59.03 |

Across all 3,840 barracks ticks, the elapsed rate was 59.945 Hz.
All 32 consecutive 120-tick intervals were between 59.69 and 60.21 Hz.
For the two control intervals the 95th percentile gap between new draws
fell from 38.11 to 33.91 ms. On ticks without a draw the average time
spent presenting fell from 1.77 to 0.005 ms.

The three movement inputs on their own averaged 55.35 and 59.30 Hz
in the per-tick samples. Over the full movement and turning route, the
slowest 120 ticks still averaged 54.66 Hz by elapsed time. The final
capture shows the fire and mission failure animation. The intro dipped
to 45.10 Hz. These are single scripted comparisons on one RGDS, with
no sustained combat or later mission coverage. The regular playable
`dist/sarges-heroes-rgds-stride.apk` replaced the timing build. Its
installed SHA-256 matched the local APK.

### RGDS cutscene and effects profiling

Two Level 1 profiles isolated the first camera sequence and the explosion
beside the tank. In the first sample, translucent ordering accounted for
5.56% of process CPU samples. Voice mixing, guest RAM accesses, model
projection and strip submission also took substantial time. The later fire
sequence exercised the same systems. Profiles use CPU sampling and are
kept separate from the elapsed-time comparison.

* The optimized Android guest build schedules instructions for Cortex-A55
  while retaining the ARM64 ISA baseline. Floating-point contraction stays
  off. Math operations can omit updates to host errno. The RAM page path
  puts store queue checks and device writes outside the common store.
* The US geometry pass batches projection until a count, memory boundary
  or guest interrupt deadline intervenes. ARM64 tinting handles eight colors
  at a time and retains the scalar tail and final guest register state.
* The scheduler scans armed timers in id order and still visits timers above
  id 63. The audio mixer checks tracing once per sample and avoids decoder
  calls until a channel advances by a whole sample.
* When Android strip batching and autosort are active, the renderer can sort
  large translucent lists concurrently with vertex packing and opaque draws.
  It waits for the result before the first blended draw. Vulkan commands stay
  on the render thread. Constant-depth strips already ordered back to front
  can skip triangle clipping.

The 9,600-tick RGDS replay matched the preceding build's guest state,
RAM, rendered command stream, video RAM and registers, sound RAM, WAV
and scratch VMU. The run without rendering took 92.31 seconds compared
with 103.66 seconds previously. Host runs passed 87 runtime, 101 renderer
and 14 translator cases, plus sanitized generated-instruction comparisons.
The geometry comparisons also ran on ARM64. Additional local comparisons
matched the preceding sort order for 2,500 randomized lists and a reference
timer model for 300,000 operations.


A narrower sample of the old build during the explosion (ticks 5,641–5,760)
attributed 19.7% of game-thread samples to the AICA mixer. In a local
replay at sample 4,178,950, 39 of 41 active channels had total level 255
and no active filter. The final mixer skips interpolation and output gain
only when both stereo and DSP sends are fully muted and the filter is off.
It advances the envelope, decoder, phase and oscillator normally. Tracing
retains the original mix path. A separate 9,600-tick host comparison with
the final mixer produced identical audio, sound RAM and VMU files.

On the RGDS, two Vulkan replays per renderer produced byte-identical
640×480 output for both captures. The first contained 5,046 polygons
including 169 translucent strips. The explosion contained 5,259 polygons
including 621 translucent strips. The latter averaged 18.20 ms per replay
on the preceding renderer and 17.06 ms with parallel sorting. These are
isolated replay times, separate from the live game's elapsed rate.

The following 1× RGDS results use the same fixed RTC and controller inputs,
with elapsed time measured every 120 guest ticks. Each column is one run.
The first build includes CPU, geometry, rendering and voice stepping changes.
The final one adds the fully muted channel shortcut.

| Scene | Previous Hz | First build Hz | Final Hz | Final slowest 120 ticks (Hz) |
| --- | ---: | ---: | ---: | ---: |
| Opening videos | 29.45 | 32.73 | 32.58 | 28.96 |
| Level 1 intro | 55.09 | 56.60 | 57.18 | 49.65 |
| Explosion beside the tank | 50.21 | 52.12 | 54.24 | 49.65 |
| Transition into play | 57.29 | 59.15 | 59.38 | 57.30 |
| Stationary barracks | 59.95 | 59.95 | 59.95 | 59.86 |
| Walking, turns and fire | 59.03 | 59.94 | 59.95 | 59.88 |
| Fire and mission failure | 57.62 | 59.91 | 59.95 | 59.88 |

The intro contains 1,117 render submissions in each run. Gaps between
draws exceeding 40 ms decreased from 115 to 78. The explosion is still
the slowest part of this intro. Its heaviest 120 ticks average about
20.1 ms per tick against the 16.68 ms full-speed budget. The walking
route ends at the fire and mission failure animation. These measurements
do not cover sustained combat, later levels or long sessions. Guest Hz
measures game speed, with 59.94 Hz the target. Fresh image cadence varies
with the scene.

### RGDS Spy Blue road and draw submission

The opening road in Level 2 is a useful CPU stress test. During a live
profile, the prominent game functions included projection, vertex lighting,
normal accumulation and triangle strip submission. A separate timed route
showed about 13.0 ms of guest-side work on the main thread, 2.8 ms of
rendering CPU time and 1.0 ms of presentation CPU time per tick on the
previous APK. Combined Vulkan fence waits averaged 0.016 ms. These are
averages for ticks 8,281 through 10,440 and exclude worker CPU time. Driver
costs can also occur outside fence waits. This test does not isolate mountain
meshes from the other objects and effects visible along the road.

Android enables `ARMY_ANDROID_DRAW_WORKER` by default. After decoding the
display list, applying port hooks and preparing textures on the main thread,
the Vulkan draw can run concurrently with the guest. Only one frame can be
outstanding. The guest snapshots the write target before resuming and waits
for the result before presenting, reusing the decoder or leaving gameplay.
Interpolated frames, writeback, readback and frames below 2,048 vertices use
the synchronous path. Set `-DARMY_ANDROID_DRAW_WORKER=OFF` to force that path.
The Android strip renderer also reuses a thread for ordering large translucent
lists. Both workers follow the submitting thread's floating-point mode.

The RGDS prototype enables `-DARMY_ANDROID_PERFORMANCE_LOG=ON`. This optional
setting adds a summary every 120 guest ticks to the last game log and the
local Android log under `SargePerf`. The app does not upload these data.
`guest_hz` measures emulated time against elapsed time and `main_ms` counts
scheduled main-thread CPU time per tick. Draw, vertex and polygon counts are
totals for that interval. `peak_vertices` is the largest individual submission.
Pausing the application can extend an interval. Export the log from the Play
screen before launching another session, which starts a fresh log.

The timing builds used 1× resolution, the USA CHD, separate VMUs and settings,
RTC seed 1000000 and the in-game password validator to select Spy Blue. The
controller route dismissed the objectives at tick 7,920, walked forward at
8,160–8,231 and 9,120–9,499, then turned right at 9,660–9,713. Elapsed time
was sampled every 120 ticks. The values below are guest Hz, with 59.94 as
the full-speed target. Each column is a single run.

| Section | Previous | Draw worker | Both workers |
| --- | ---: | ---: | ---: |
| Intro, 4,800–6,240 | 59.95 | 59.95 | 59.95 |
| Intro, 6,240–7,680 | 59.09 | 59.24 | 59.60 |
| Stationary on road | 55.03 | 57.85 | 57.79 |
| Walk forward | 50.80 | 55.69 | 55.75 |
| After right turn | 51.19 | 54.78 | 55.17 |
| Road overall, 8,280–10,440 | 52.82 | 56.27 | 56.38 |
| Slowest 120 ticks on road | 49.72 | 52.59 | 52.23 |

All three runs matched on the number of draws at every guest tick,
including 2,111 draws in the full road interval. The test covers the
Level 2 opening and the first section of the road. The separate Level 1
playthrough below covers the ending.

The final run averaged 5,728 vertices and 1,402 polygons per draw when
stationary. After turning it averaged 7,110 vertices and 1,800 polygons.
Even the slower parts of the road used very little time in GPU fence waits.
The largest improvement came from overlapping draw submission and guest
execution. The difference from reusing the sorting worker was small enough
to need repeated runs to distinguish it from run-to-run variation.

On the RGDS, 640×480 RGBA replays matched byte-for-byte for the Spy Blue
objectives screen, Level 1 intro and tank explosion. Each capture ran in
previous/new/new/previous order. All 205 host tests passed, including three
worker tests. The regular build is `dist/sarges-heroes-rgds-ridge.apk`.


### Level 1 ending on the RGDS

A manual playthrough of the ridge build reached Mission Successful. The 12
consecutive 120-tick windows ending in the closing cinematic (phase 1, ticks
13,920 through 15,240) averaged 59.42 guest Hz. Phase is sampled at each
window's end, so the first window can include the tail of gameplay. Eleven
windows reached at least 58.83 Hz. The window ending at 15,000 dropped to
56.11 Hz with 98 draws, 393,500 vertices and 13.96 ms of main-thread CPU
time per tick. The busiest window by total geometry reached 60.05 Hz with
120 draws and 1,106,363 vertices. The counters do not identify the precise
shot or exclude shorter stalls within each window.

The player noticed slowdown only when Grimm spoke to Sarge. This is
consistent with the single slower interval near the indoor shot. The
following two intervals recovered to 59.44 and 60.10 Hz. No slowdown was
reported during boarding or departure on this run.

The live CPU sample began during the indoor closing shot, after the dip.
Matching monotonic timestamps isolated 1,202 game-thread samples before
tick 15,240. The subsequent transition and results screen were excluded.
The sample cannot establish what caused the slower window. There is no
matching timed run of this scene on the preceding APK.

### Spy Blue roadside crates, manual RGDS profile

At the start of Level 2, Sarge stood beside the green crate and smaller
brown box, facing the tree on the right side of the road. The ridge build
averaged 58.83 guest Hz over 3,600 ticks before sampling and 58.62 Hz over
2,520 ticks afterward. The combined rate was 58.74 Hz with a slowest
120-tick window of 55.33 Hz. These intervals exclude the profiler and
capture period. Every window contained 120 draws. The scene averaged
6,569 vertices and 1,654 polygons per draw and used 15.19 ms of scheduled
main-thread CPU time per tick.

Of 12,932 main-thread CPU samples, selected projection, normal and strip
submission functions accounted for 18.1%, the ARM7 for 4.9% and the mixer
for 3.5%. Inlined RAM load, store and page helpers accounted for 15.5%
by leaf location, overlapping those function totals. Three Android
AudioFlinger readings showed zero underruns for the game's 44.1 kHz
track. This cannot rule out an empty SDL input queue. The roughly 2%
guest speed deficit exceeds the sink's 0.5% playback correction range.

### RGDS projection, memory and presentation

The USA ARM64 projection loop widens the shared transform matrix once per
uninterrupted vertex run. The original double-precision operation order and
float stores are unchanged. Normal accumulation pairs X and Y and updates Z
separately so the last vertex never requires a fourth float. The guest still
processes repeated indices in order.

A test build combined RAM page permissions and access width in one
limit comparison. The follow-up kept the original page pointer lookup.
Both handle multi-byte accesses crossing the end of physical RAM through
the address decoder byte by byte, including when the journal is active.

`ARMY_ANDROID_ASYNC_PRESENT` defaults on when the draw worker and duplicate
frame reuse are enabled. The guest thread acquires the window image. For
ordinary direct frames, the existing worker records the final pass and
submits and presents that image. The next draw, presentation or shutdown
waits for the result. A failed present triggers swapchain recreation on
the guest thread. Menu, overlay, capture, FPS counter, interpolation and
readback paths stay synchronous. Use `-DARMY_ANDROID_ASYNC_PRESENT=OFF`
to isolate this change.

For optional profile-guided linking, keep the exact unstripped library from
the profiled build. Collect simpleperf report-sample text from that APK.
For example, from the port root, with the matching files in the build folder,

~~~sh
python3 android/order_profile.py build-android/profile/libmain.so \
  build-android/profile/level1.txt build-android/profile/level2.txt \
  -o build-android/profile/order.txt
cmake -S android -B build-android \
  -DARMY_ANDROID_FUNCTION_ORDER="$PWD/build-android/profile/order.txt"
cmake --build build-android --target main
~~~

The script maps file addresses to symbols using `nm`, then ranks functions
by sample density. The order file is a local linker input. Keep it and the
profiles outside the APK. Clear the CMake setting with
`-DARMY_ANDROID_FUNCTION_ORDER=` to use the default link order. This is
function placement only. It does not change floating-point precision or
require a profiling runtime on the player's device.

#### Spy Blue repeat measurements at 1×

These runs used the road route above and the same instrumented inputs.
The earlier baseline is the previous draw and sort worker result. The
fresh baseline repeats that APK. The limit lookup column used the new
geometry, function order and presentation worker with the experimental
RAM comparison. Both final runs kept those three changes and restored
the original page lookup. The translated object reused for the first
final run matched a fresh build byte for byte. All rates are guest Hz.

| Section | Earlier baseline | Fresh baseline | Limit lookup | Final run 1 | Final run 2 |
| --- | ---: | ---: | ---: | ---: | ---: |
| Opening video, 240–1,200 | 31.91 | 31.23 | 31.70 | 33.40 | 32.86 |
| Level 2 intro, 4,800–6,240 | 59.95 | 59.94 | 59.95 | 59.95 | 59.95 |
| Level 2 intro, 6,240–7,680 | 59.60 | 59.50 | 59.56 | 59.75 | 59.62 |
| Stationary on road | 57.79 | 58.44 | 58.29 | 59.07 | 59.49 |
| Walk forward | 55.75 | 55.86 | 56.77 | 57.40 | 56.13 |
| After right turn | 55.17 | 56.31 | 55.46 | 57.84 | 54.07 |
| Road overall | 56.38 | 57.14 | 56.90 | 58.35 | 56.81 |
| Slowest 120 ticks on road | 52.23 | 54.06 | 52.50 | 56.74 | 43.01 |

Across the two baseline and two final road runs, elapsed time per guest
tick fell from 17.62 to 17.37 ms (56.75 to 57.57 Hz). The target is
16.68 ms. Main-thread presentation CPU time fell from 1.11 to 0.21 ms
per tick, with work moving to the render worker. Total main-thread CPU
time fell from 15.25 to 14.73 ms. These timings exclude CPU time on the
worker. Two runs per build give limited evidence for the overall gain.

The median 120-tick road windows were 58.12 and 58.15 Hz on the final
build. The second run dipped to 43.01 Hz at ticks 9,841–9,960, then
recovered to 56.11 Hz. The capture near tick 9,800 finished during that
dip. Main-thread CPU time reached 18.40 ms per tick, with combined
Vulkan fence waits of about 0.02 ms. Android reported 10% charge after
the dip. The evidence does not identify its cause. A useful next control
is to repeat this route on a charged device without screen captures.
Opening movie playback remains slow.

Draw counts matched the baseline on all 10,440 ticks. The 18 road
windows also matched in total vertices, polygons and peak vertices.
The 9,600-tick Level 1 replay matched the reference PC, cycles, device
counters, RAM, sound RAM, WAV, display list, video memory, registers and
test VMU. All 206 host tests and the standalone ARM64 geometry checks
passed. The regular test APK is `dist/sarges-heroes-rgds-crest.apk`.

#### USA movie playback and guest CPU checks

The local test APK is `dist/sarges-heroes-rgds-reel.apk`. It uses the same
USA CHD import, VMU and 1× settings as the preceding build. The changes
are part of the existing `ARMY_ANDROID_USA_GEOMETRY` option.

The movie decoder now processes complete 8×8 blocks for prediction,
residuals and table lookups. Its two transform passes retain double
intermediates and the guest rounding order. ARM64 reuses the matrix
coefficients and converts four output samples at a time. Each queue
flush remains in the original instruction stream. Gameplay also uses
checked 64-byte matrix transfers and a shorter setup for the X/Z
rectangle test in the Level 2 profile.

The generator checks each source block against a digest. Unexpected
memory layouts and interrupt deadlines fall back to the translated
instructions. The tests compare the original blocks and helpers,
including scratch registers, IRQ boundaries, overlapping RAM aliases,
signed lookup indices and nonfinite conversion inputs.

The headless Linux checks used the USA GDI with a fixed RTC seed and
the private Android translation. The opening video (960 ticks), Level 1
(9,600 ticks) and Spy Blue road (10,441 ticks) matched the preceding
build in guest cycles, PC, interrupts, device counters, full guest RAM,
audio RAM, WAV, video RAM, video registers and test VMU. Display list
captures also matched at ticks 8,439 in Level 1 and 9,800 in Spy Blue.
The host suites passed 206 tests. The block comparisons passed on Linux
with ASan and UBSan and in an ARM64 standalone executable under QEMU.

The following medians measure game-thread CPU time in milliseconds on
one pinned x86-64 host core. Two ABBA sequences gave four runs per build.
Each run used the same Level 2 password, movement and camera inputs.

| Guest tick interval | Previous | Candidate | CPU time saved |
| --- | ---: | ---: | ---: |
| Opening video, 240–1,200 | 1,528.5 | 1,178.0 | 22.9% |
| Spy Blue road, 8,280–10,440 | 1,524.8 | 1,493.3 | 2.1% |

The small road result is tentative. The headless runs exclude Vulkan,
audio playback and Android scheduling.

#### RGDS comparison on a charged device, December 15, 2026

At 1× and the 60 FPS setting, the handheld ran the same USA CHD and
scripted Spy Blue route four times in the order shown. Each benchmark
used a separate test VMU from the player's normal save. Screenshots were
disabled. Android reported thermal status 0 after each run. The table
shows guest Hz, with full speed at about 59.94 Hz.

| Section | Previous 1 | Updated 1 | Updated 2 | Previous 2 |
| --- | ---: | ---: | ---: | ---: |
| Opening video | 33.01 | 43.17 | 42.75 | 32.74 |
| Level 2 intro, first half | 59.95 | 59.95 | 59.95 | 59.95 |
| Level 2 intro, second half | 59.68 | 59.89 | 59.85 | 59.76 |
| Stationary on road | 59.00 | 59.07 | 59.15 | 58.97 |
| Walking forward | 57.17 | 57.43 | 57.79 | 57.99 |
| After the right turn | 56.99 | 57.04 | 57.43 | 56.69 |
| Road overall | 57.88 | 58.07 | 58.34 | 58.04 |
| Slowest 120 ticks on road | 54.30 | 55.57 | 54.38 | 54.99 |

Pooling elapsed time across both runs of each build, the opening video
(ticks 240–1,200) improved from 32.87 to 42.95 Hz. Time per guest tick
fell from 30.42 to 23.28 ms. Main-thread CPU time fell from 28.66 to
21.79 ms, while rendering CPU time stayed near 2.7 ms. The movie still
runs below full speed.

Road speed (ticks 8,280–10,440) moved from 57.96 to 58.20 Hz, a small
difference relative to run variation. The updated build averaged 17.18 ms
per tick against a 16.68 ms budget. Its slowest 120-tick window in both
runs was 9,961–10,080 after the right turn. That window took 18.00 and
18.39 ms per tick. Main-thread CPU time was 15.84 and 15.89 ms, including
about 0.94 ms rendering and 0.22 ms presenting. Measured Vulkan fence
waits were about 0.02 ms. The remaining elapsed time needs separate
scheduling and worker measurements. The earlier 43 Hz dip did not recur.

Draw counts matched at every one of the 10,440 ticks across all four runs.
All 18 road windows matched for vertex, polygon, draw and peak vertex
counts. The standalone ARM64 block checks passed directly on the RGDS.
The regular updated APK was installed over the previous build and verified
at the picker. Audio sync and subjective smoothness still need a playtest.

### RG DS scheduling and presentation, December 15, 2026

The RG DS has four similar cores. On the Spy Blue road after the turn,
the guest was runnable but waiting for CPU time for 1.36 ms per tick.
Waiting directly for the draw and present jobs cost only 0.11 and 0.01 ms.
With the guest on core 3 and the render worker and sorter on cores 0–2,
the guest's scheduling delay fell to 0.59 ms and its involuntary switches
fell from 10.6 to 3.7 per tick. These measurements come from two diagnostic
runs with per-thread timing. The benchmarks below omit those diagnostics.

`ARMY_ANDROID_RGDS_PLACEMENT` defaults to ON for builds with
`ARMY_ANDROID_SINGLE_THREAD` and `ARMY_ANDROID_DRAW_WORKER`. It requires
the exact Android model `RG DS` and both threads to start with CPUs 0–3.
The render worker starts before the guest changes its mask. If the guest
request fails, the worker tries to restore its old mask. On shutdown the
worker joins and the SDL thread restores its mask. Audio and Android system
policy are unchanged. Set `-DARMY_ANDROID_RGDS_PLACEMENT=OFF` for a control.

Tests used a charged handheld, 1×, 60 FPS, isolated saves, identical scripted
inputs and no screenshots. Rates are guest ticks per wall-clock second.
The target is 59.94 Hz. Each row pools elapsed time across two runs.
The worst column is the slowest aligned 120-tick stretch on the road in
either run. Long ticks count intervals over 20 ms across 4,320 road ticks.

| Configuration | Movie | Level 2 intro | Road | After turn | Worst | Long ticks |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Previous CPU and movie changes | 42.95 | 59.91 | 58.20 | 57.23 | 54.38 | 248 |
| Separate guest and render cores | 43.81 | 59.94 | 59.65 | 59.42 | 58.74 | 89 |
| Separate cores plus worker image acquisition | 44.61 | 59.94 | 59.86 | 59.79 | 58.33 | 90 |
| Separate cores plus mailbox | 44.49 | 59.94 | 59.92 | 59.88 | 59.29 | 96 |

The two Vulkan acquisition experiments ran between the two placement-only
runs. Moving acquisition onto the worker shifted some waits to the next
draw and raised the 99th percentile road interval from 21.78 to 22.62 ms.
Keep acquisition on the SDL thread. The previous CPU and movie baseline
comes from the earlier charged runs on the same route.

For `ARMY_ANDROID_RGDS_MAILBOX=ON` the same model and four-core check
selects Vulkan mailbox presentation. It can replace a queued image when a
newer one is ready, so guest rate alone does not measure unique images
displayed. Unsupported surfaces fall back to FIFO. Set the option to OFF
to retain thread placement with the old display queue.

The two mailbox runs reached 59.90 and 59.95 Hz on the road. The slowest
120-tick windows were 59.29 and 59.41 Hz. This configuration gave the
best sustained rate and no road ticks above 33.37 ms, though there were
seven more ticks over 20 ms than with placement alone. It does not
eliminate all hitches. Opening videos still need work. Neither the end
of Level 1 nor the whole campaign has been timed with this change.

The diagnostic builds used separate VMUs and settings. Every one of the
10,440 scripted ticks matched the prior render count and all 18 road
summaries matched for draws, polygons, vertices and peak vertices. These
checks do not establish pixel equivalence, audio sync or input feel.

One cold start aborted in `freopen` before the game ran. Android fdsan
reported that another thread owned descriptor 1. The Android entry point
now opens the private log once and uses `dup2` to replace each output
descriptor atomically. It leaves the existing streams alone if opening
the log fails.

Five isolated cold starts exited cleanly after 100 ticks each. Both
output descriptors pointed at the same nonempty test log on every run.
The regular mailbox APK was installed in place and its SHA-256 matched
the local package at the Play screen. No benchmark input script or
test VMU is used by the regular APK.

### RG DS manual check after thread placement and mailbox presentation

On December 15 the player reported smooth gameplay through Levels 1 and 2
and a smooth Level 3 opening cinematic. They heard a slight audio slowdown
when Grimm spoke in the helicopter at the end of Level 1.

The regular APK logged 416 consecutive 120-tick windows through tick
49,920. Phase is sampled at the end of a window, so transition windows
can include a neighboring scene. Gameplay windows averaged 59.93 Hz in
Level 1 (197 windows) and 59.95 Hz in Level 2 (83 windows). The Level 2
ending averaged 59.94 Hz. The opening of Level 3 was confirmed by the
player. The log does not mark the exact start of that cinematic.

The Level 1 ending averaged 59.82 Hz. The slowest interval ended at tick
29,520, two windows before the end, in the same relative position as the
earlier 56.11 Hz dip. It reached 58.95 Hz with 105 draws, 409,350 vertices
and 13.06 ms of main-thread CPU time per tick. The next two windows
recovered to 59.87 and 59.96 Hz. Android recorded underruns for the app's
audio track across the session, without scene timestamps. The counters
cannot establish whether an underrun coincided with dialogue. For a future
retest, record queued audio samples and changes in dropped and underrun
counts alongside guest ticks during phase 1 before changing buffer sizes.

### RG DS dialogue buffer and movie decoding, December 15, 2026

With RG DS thread placement supported, the playback device now starts
after 4,096 stereo frames have accumulated. This raises the target from
about 70 to 93 ms. The recovery controller still limits playback speed
correction to ±0.5%. Other devices keep the original startup behavior.
With Android performance logging enabled, each 120-tick audio line
reports current queue depth and the minimum before a block since the
last line. The low counter counts observations with at most 16 frames
left, since SDL can retain a few resampler frames when playback runs dry.
Empty observations and dropped stereo frames are separate cumulative
counts. None of these counters directly measures speaker output.

The USA guest build adds four checked motion compensation paths, batches
a counter loop up to the next interrupt poll and propagates task returns
through the guest runner, including the relocated scheduler stubs. In a
960-tick host replay, 894 C++ throws from those stubs fell to zero.
Native and tracing boundaries keep their original fallback. The ARM64
linear YUV converter handles 1,024-wide movie textures with a 640-texel
pitch, checking the last full row against available VRAM.

The 960- and 9,600-tick host replays matched the prior build for guest
state, audio RAM, WAV, video RAM and registers, and VMU. The longer replay
also matched the captured display list and its VRAM and registers. All
207 host tests passed. The guest helper comparisons ran on the host and
under AArch64 emulation. The vector conversion matched the scalar formula
for all 16,777,216 YUV triples in both luma positions, plus the overlapping
row layout. The SDL dummy driver retained audio over a simulated 60 ms
stall after priming. The manual follow-up is recorded below.

The scripted 10,440-tick RG DS run used a separate VMU and settings file.
All per-tick draw counts and common geometry windows matched the mailbox
baseline. The two Level 2 intro intervals (4,800–6,240 and 6,240–7,680)
and the road (8,280–10,440) each averaged 59.945 guest Hz. The lowest
120-tick road window reached 59.36 Hz. There were no new near-empty audio
observations, empty queues or dropped samples across these intervals.
The movie did drain the queue, which recovered before the Level 2 intro.

The opening movie (ticks 240–1,200) improved from 44.53 and 44.45 Hz on
the previous build to 51.91 and 50.92 Hz, about 16% higher average guest
speed. The worst 120-tick windows still reached only 40.12 and 39.58 Hz.
The second run used the picker to select Modern and confirmed the player
one camera received the setting. The regular APK was installed in place
and verified at the Play screen with Classic selected.

### Follow-up on Grimm's dialogue

The player finished Level 1 with Modern controls and heard one brief
burst of static on “well done”. The retained timing log showed adjacent
120-tick windows at 57.86 and 58.91 Hz ending at ticks 16,320 and 16,440.
That amounts to about 107 ms of lost time. The Android track recorded
zero underruns. The previous app queue log had already been replaced on
restart, and the exact line was not timestamped.

The dialogue test APK raises the RG DS queue target from 4,096 to 5,632
frames (128 ms) only during mission phase 1. The sink approaches and
leaves the target at its usual ±0.5% limit. The gameplay target remains
4,096. Performance builds now mirror the audio lines to Android logcat
under SargeAudio. Read them alongside SargePerf using the same PID.

A simulated playback clock replayed the 12 timing windows with five
callback sizes and four start offsets. Both targets survived evenly
distributed delays. Concentrating the delays at the start of the two
slow windows depleted the old queue in the 1,024-frame callback test.
The new target left at least 923 frames across these tests. This is a
stress test, not proof of the cause. The installed dialogue APK still
needs a listening check at the end of Level 1.

### Classic playthrough and ending diagnostics

The player reported that Classic worked well and Grimm's dialogue was
much better, with one possible brief stutter. The interval ending
at tick 15,240 ran at 55.64 guest Hz with 14.46 ms of main-thread CPU per
tick. The audio queue minimum fell to seven frames and the near-empty
count rose from 44 to 55. No zero queue reads or dropped blocks were
recorded. The exact line and cause of the stall remain unconfirmed.

The three-layout build keeps the 4,096 and 5,632 frame targets. During
mission phase 1 the Android performance log reports the slowest guest
tick in each 120-tick window, its elapsed time and main-thread CPU time,
and the number of intervals above 25 ms. Compare SargeEnding with
SargeAudio and SargePerf by process ID and tick. A large wall/CPU gap
can include pacing, scheduling or other waits.

### Nintendo playthrough and Level 1 ending recovery

During the Nintendo playthrough the player heard a remaining slowdown.
The interval ending at tick 8,880 ran at 58.27 Hz. At tick 9,120 the rate
reached 56.15 Hz, with 30 intervals over 25 ms and a worst interval of
32.69 ms including 20.37 ms of main-thread CPU. The audio queue reached
seven stereo frames and the near-empty count rose from 57 to 72 over two
windows. There were no recorded zero reads or dropped blocks. This points
to a series of late frames. The log cannot isolate a particular guest
routine or distinguish scheduling delay from all other waits.

For the RG DS only, mission 1 phase 1 now uses a 9,216-frame target and
a maximum SDL rate correction of 0.8%. The 209 ms target adds about
81 ms to the previous ending target. Other mission endings still target
128 ms and gameplay still targets 93 ms, both with a 0.5% rate cap.
The higher queue limit remains while any excess audio drains. The USA
level number follows the phase at 0x8c18ed20, confirmed as 1 in the
Level 1 replay at tick 9,600.

When the ordinary rate clock discards a delay of 50 to 150 ms during
this ending, the game can reclaim it from future sleeps, up to 1/32
of a guest frame per tick. It never reclaims more than the lost time.
Pauses, longer delays, a full queue and scene changes clear the adjustment.
No guest render or audio samples are skipped by the recovery logic.

Run the host regressions from the port directory with

~~~sh
c++ -std=c++20 -O2 -Idreamcomp/engine/runtime/include android/test_rgds_audio.cpp -o build-android/test-rgds-audio
build-android/test-rgds-audio
~~~

On-device stress tests drove the SDL sink with silent PCM and simulated
work intervals based on the recorded cluster. Each test scheduled four
31.5 ms ticks, followed about 3.6 seconds later by 30 alternating pairs
of 27.38 and 10.45 ms ticks, then ten 18.7 ms ticks. The timing within
a window is synthetic. The first run used the old policy first and the
second used it last. The previous policy reached seven frames both times
and counted 19 and 20 near-empty blocks. The new policy reached minima
of 669 and 855 frames with zero near-empty blocks and zero dropped frames.
The second test included the mission state transition out of the ending.
A heavier host simulation with one more millisecond on each long tick
could still exhaust the queue. Check the actual scene for stutter and
audio sync before treating this as resolved. The signed game APK was
installed in place with Nintendo selected. No test input or simulated
timing is part of that APK.

### Level 1 recovery playtest, December 15, 2026

The player reported no audible slowdown during the helicopter scene on
the RG DS recovery build. The installed APK matched the local package.
All 13 consecutive 120-tick windows ending in phase 1 (ticks 13,440 to
14,880) used the 9,216-frame target. From the last gameplay window through
the first results window, the near-empty count stayed at 335. There were
no empty reads or dropped audio frames.

The window ending at tick 14,520 still dipped to 57.03 guest Hz. Its
minimum queue was 3,922 stereo frames (89 ms), compared with seven frames
in the previous playthrough's slow interval. The next two windows ran at
62.11 and 60.62 guest Hz as the clock recovered. Keep this configuration
as the current baseline. This playtest confirms the listening result for
one run. Dialogue sync was not separately assessed.

### RG DS opening video, December 15, 2026

The USA decoder now processes complete rows up to the next interrupt
and lets the translated loop handle the interrupt itself. Three integer
division routines use native division for checked nonnegative inputs.
The original instructions handle other cases. The fast path preserves
the intermediate remainder and the SH-4 status bits.

On Android ARM64, the PowerVR converter interleaves the luma and chroma
tiles with NEON. The 1,024 × 512 movie texture has a pitch of 640 texels.
Neighboring rows share source pixels. Converting each distinct pair
directly into Vulkan staging takes 328,064 texels per upload instead of
524,288. Two copy regions reconstruct the full texture. Texture dumps,
replacements and unsupported layouts retain the normal path.

All 209 host tests passed. Linux and emulated ARM64 comparisons covered
interrupt boundaries and 98,304 division cases each. The ARM64 converter
matched the scalar reference for 32,768 macroblocks, including the order
and addresses of writes. The color conversion matched all 16,777,216
YUV triples in both luma positions. The entire overlapping surface
matched the full decoder. Host replays at 960 and 9,600 ticks matched
the previous guest state, video RAM and registers, audio RAM, WAV and
VMU. The longer replay also matched the captured display list and
associated video memory.

In separate on-device checks, the previous full upload and the compact
upload produced byte-identical RG DS screenshots at ticks 410 and 880.
The screenshot builds paused at those ticks and were excluded from timing.

| Opening videos, ticks 240–1,200 | Previous build | Updated build |
| --- | --- | --- |
| Average guest Hz | 51.39, 51.38 | 56.36, 57.32 |
| Slowest 120 ticks, guest Hz | 39.33, 39.68 | 43.80, 46.23 |
| Main-thread CPU, ms per tick | 18.65, 18.73 | 16.79, 16.61 |
| Rendering CPU, ms per tick | 2.04, 2.03 | 0.73, 0.71 |

These are guest timing rates. The video itself can repeat frames.
The two baseline runs bracketed a separate pair of tests of just the
row and upload changes (56.15 and 56.47 Hz). The two final runs include
the division and macroblock changes. Most of the measured improvement
came from the upload change. The additional changes have a small combined
effect relative to run-to-run variation.

The transition at ticks 600–720 remains below full speed. In a separate
host replay, the interrupt mask save and restore functions at 0x0c127c3c
and 0x0c127c54 each ran around 30 times per tick during ticks 240–600.
They each ran about 7,200 times per tick during two short bursts around
ticks 695–703 and 709–723. No sectors were read during the first burst.
The second included disc reads. These counts use approximate tick
boundaries from the guest cycle counter. Investigate why the movie
service loop repeats before attempting to batch any of these calls.

The short device run recorded 107 near-empty audio observations during
ticks 240–1,200, down from 400 and 408 in the two baseline runs. All
three reported zero empty reads and zero dropped frames there. These
counters cannot confirm what was audible. The long run's rolling log
no longer contained the opening audio samples.

The 10,440-tick run matched the prior route's draw counts at every tick
and all common geometry windows. The Level 2 intro averaged 59.945 guest
Hz and the road averaged 59.897 Hz, with a low of 59.206 Hz over 120
ticks. Neither segment recorded new near-empty observations, empty reads
or drops. All timing builds used isolated settings and VMUs. The regular
signed APK is `dist/sarges-heroes-rgds-cinema.apk`. Its SHA-256 matched
the APK installed on the RG DS. The Play screen showed Classic controls.

### RG DS developer logo audio, December 15, 2026

The player still heard brief choppy sections on the cinema build. The
largest dip in that session was 46.44 guest Hz between ticks 600 and 720.
A separate comparison paired each queue reading with the next 512-frame
stereo block. Some low readings occur during complete silence between
clips. Other readings coincided with sound during the starts and fades.

For these two logos only, the RG DS now targets 5,632 stereo frames
(128 ms) and can refill once before the first note if at least four
silent blocks have played into the queue and no earlier tail remains.
If the reserve falls below 58 ms, a waveform-matched overlap extends
the outgoing sound by 9–15 ms, or 17–23 ms below 35 ms. Both channels
use one offset. Each original block is still played in full. History
is reset on clip changes. The SargeAudio log field `extended` counts
extra stereo frames sent to SDL. It is cumulative across the run.

The logo check uses the active player handle, movie ID and filename in
phase zero. ID and filename alone remain set on the title screen. The
regular gameplay and Level 1 ending targets are unchanged.

~~~sh
c++ -std=c++20 -O2 -Idreamcomp/engine/audio/include android/test_clip_buffer.cpp -o build-android/test-clip-buffer
build-android/test-clip-buffer
~~~

The overlap and boundary checks passed with address and undefined behavior
sanitizers. The mission audio tests, the simulated helicopter timing test
and all 209 host tests passed. A trial using only refilling and clock
recovery lost one 512-frame block and was discarded.

Two instrumented cinema runs bracketed the two final runs, each with
an isolated VMU. From ticks 180–1,400 the cinema build logged 50 and
100 readings at or below 16 frames for nonzero PCM blocks while the
device was playing. The new runs logged zero in both cases. Minimum
queues for those blocks were 1,035 and 514 frames. No audio frames were
dropped. The new runs added a total of 496 and 486 ms of sound across
the two logos as the guest fell behind. The amount of stretching varies
from block to block.

Opening video speed averaged 57.30 and 57.41 guest Hz. The transition
still dipped to about 47 Hz. Draw counts and common geometry windows
matched the cinema route. This change addresses audible gaps while
the underlying guest polling cost remains.

A separate run pressed Start at ticks 280 and 440. Both logos exited,
the target returned to 4,096 by tick 447 and no frames were dropped.
The installed regular package matched `dist/sarges-heroes-rgds-cadence.apk`
by SHA-256. The handheld was left on Play with Classic controls.

The player confirmed that the developer logos sounded good on the
regular cadence build. In that run the game recorded no empty reads
or dropped audio frames through tick 2,040. Near-empty readings rose
during startup and the transition between logos, then stayed at 54
from tick 840 onward. The buffer target returned to 4,096 by tick 1,440.
Keep this build as the RG DS audio baseline. Picture sync was not
measured separately.
