# iOS prototype

This experiment targets physical ARM64 devices running iOS or iPadOS 16 or
later. It uses the USA game configuration, a CHD imported through Files, and
a paired controller. The first run defaults to 1× resolution, 60 fps and
modern controls. Use the controller's Select or Back button for settings.
The VMU and last-run.txt are accessible in Files under On My iPad → Sarge’s
Heroes. Back up the VMU before uninstalling the app.

## Hosted Mac

The workflow on the ios-build-check branch builds the engine, UIKit launcher
and six handwritten port hooks, plus two standalone toolchain checks. It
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
ignored game/extracted/fs folder as described in BUILDING.md. Use a fresh
guest output directory when rebuilding. Run these commands at repository root,
replacing RUN_ID with the successful workflow run number.

```sh
gh run download RUN_ID -n ios-runtime -D build-ios/runtime
cmake -G Ninja -S dreamcomp/engine -B build-ios/host -DDREAM_BUILD_TESTS=OFF -DDREAM_WERROR=OFF -DDREAM_DEV_INTERPRETER=OFF -DDREAM_RENDERER=OFF
cmake --build build-ios/host --target dream-translate --parallel 3
mkdir -p build-ios/gen
build-ios/host/translator/dream-translate game --config game/armymensh.toml --out-dir build-ios/gen
python3 ios/guest.py build-ios/gen build-ios/guest
python3 ios/package.py build-ios/runtime build-ios/guest build-ios/ArmyMen.ipa
```

The guest compiler only uses the freestanding subset of the runtime headers.
The packager links the translated objects and the downloaded framework,
then checks the IPA structure and CRCs. Keep the local translation, objects,
IPA and disc private. The app still needs personal signing and provisioning
before it can run on a device. The build checks do not exercise runtime
graphics, sound, saving or controller input.
