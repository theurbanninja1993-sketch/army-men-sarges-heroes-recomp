# iOS device build check

This experiment uses Xcode's iPhoneOS SDK to compile and link two unsigned
ARM64 executables targeting iOS 16 or later. The graphics probe uses SDL's
UIKit entry point and the engine's triangle shaders. The second executable
links Dreamcomp's boot code, settings, runtime, CHD reader, SDL audio and
Vulkan renderer without any generated game translation. The check verifies
the target platform, architecture and Vulkan entry point in both binaries.

On a Mac with Xcode, CMake, Ninja and glslc, run `bash ios/check.sh` from
the repository root. The script downloads checksum-pinned SDL sources and
the prebuilt MoltenVK iOS SDK, then builds in a fresh temporary directory.
The GitHub workflow runs on pushes to the `ios-build-check` branch and
retains only the build log for seven days. The default Intel Mac runner
cross-compiles for ARM64 using Xcode. It uses the shader compiler bundled
with the runner's Android NDK solely to generate portable SPIR-V shaders.

This does not create an installable app, run a simulator or test an iPad.
No disc, Apple credentials or signing key is needed. Keep all game files
and generated translations local.
