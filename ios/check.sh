#!/usr/bin/env bash
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
work=$(mktemp -d "${TMPDIR:-/tmp}/dreamcomp-ios.XXXXXXXX")
cd "$work"
echo "Building in $work"
xcodebuild -version
xcrun --sdk iphoneos --show-sdk-version
glslc --version
xcrun --sdk macosx clang++ -std=c++20 "$here/test_display.cpp" -o test-display
./test-display
for test in mobile_input layout; do
  xcrun --sdk macosx clang++ -std=c++20 -I "$here/../dreamcomp/engine/render/include" \
    "$here/test_$test.cpp" -o "test-$test"
  "./test-$test"
done

fetch() {
  curl -fLsS --retry 3 "$1" -o "$2"
  echo "$3  $2" | shasum -a 256 -c -
  tar xf "$2"
}
fetch https://github.com/libsdl-org/SDL/releases/download/release-3.4.18/SDL3-3.4.18.tar.gz \
  SDL3.tar.gz 9c75cf16330322c217dedd2e0609f1124f1b54b8633e763467b4684d0f4334a3
fetch https://github.com/KhronosGroup/MoltenVK/releases/download/v1.4.2/MoltenVK-ios.tar \
  MoltenVK-ios.tar b5d947b1660e6e9fed40b9cd2387e160aaab9e80b775c0cef7e14059405178c1

flags=(-G Ninja -DCMAKE_SYSTEM_NAME=iOS -DCMAKE_OSX_SYSROOT=iphoneos
       -DCMAKE_OSX_ARCHITECTURES=arm64 -DCMAKE_OSX_DEPLOYMENT_TARGET=16.0
       -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY)
cmake -S SDL3-3.4.18 -B sdl-build "${flags[@]}" \
  -DCMAKE_INSTALL_PREFIX="$work/sdl" -DSDL_SHARED=OFF -DSDL_STATIC=ON \
  -DSDL_TEST_LIBRARY=OFF -DSDL_TESTS=OFF -DSDL_INSTALL=ON -DSDL_VULKAN=ON
cmake --build sdl-build --parallel 3
cmake --install sdl-build
sdl_config=$(find "$work/sdl" -name SDL3Config.cmake -print -quit)
test -f "$sdl_config"
mvk="$work/MoltenVK/MoltenVK"
cmake -S "$here" -B engine "${flags[@]}" \
  -DSDL3_DIR="$(dirname "$sdl_config")" -DDREAM_GLSLC="$(command -v glslc)" \
  -DVulkan_INCLUDE_DIR="$mvk/include" \
  -DVulkan_LIBRARY="$mvk/static/MoltenVK.xcframework/ios-arm64/libMoltenVK.a"
cmake --build engine --target ios_check --parallel 3 -- -k 6

for name in dream_render_probe dream_ios_boot_check; do
  file="engine/check/$name"
  arch=$(xcrun lipo -archs "$file")
  echo "$name architecture: $arch"
  test "$arch" = arm64
  xcrun vtool -show-build "$file" | tee "$name.platform"
  grep -Eiq 'platform[[:space:]]+ios[[:space:]]*$' "$name.platform"
  xcrun otool -L "$file"
  xcrun nm -gU "$file" > "$name.symbols"
  grep -E '[[:space:]]T[[:space:]]+_vkGetInstanceProcAddr$' "$name.symbols"
done
echo "Both ARM64 iOS binaries linked with MoltenVK. No game data, signing or execution."

engine=engine/check/ArmyEngine
test "$(xcrun lipo -archs "$engine")" = arm64
xcrun vtool -show-build "$engine" | grep -Eiq 'platform[[:space:]]+ios[[:space:]]*$'
xcrun otool -D "$engine" | grep -Fx '@rpath/ArmyEngine.framework/ArmyEngine'
xcrun nm -gU "$engine" > engine.exports
grep -E ' T _army_ios_run$' engine.exports
grep -E ' T _vkGetInstanceProcAddr$' engine.exports
grep -F '__ZN5dream3sh418register_functions' engine.exports
grep -F 'register_pal_functions' engine.exports
# Both native and guest calls cross this framework boundary.
for symbol in call_guest_indirect deliver_guest_irq batch_wait divide_steps; do
  grep -F "$symbol" engine.exports
done
# The handwritten DREAMCOMP_HOOK macros live in dream::gen too. Permit
# only those seven public hooks and reject every other generated symbol.
grep '__ZN5dream3gen' engine.exports > engine.hooks
test "$(wc -l < engine.hooks)" -eq 7
if grep -Ev '__ZN5dream3gen[0-9]+dream_hook_(entry|exit)_[a-z_]+ERNS_3sh43CtxERNS_6MemoryE$' engine.hooks; then
  echo 'Unexpected translated unit in the generic runtime' >&2
  exit 1
fi
if [[ -n "${IOS_ENGINE_OUT:-}" ]]; then
  mkdir -p "$IOS_ENGINE_OUT"
  cp "$engine" "$IOS_ENGINE_OUT/ArmyEngine"
  cp MoltenVK/LICENSE "$IOS_ENGINE_OUT/MoltenVK.txt"
  cp SDL3-3.4.18/LICENSE.txt "$IOS_ENGINE_OUT/SDL.txt"
  git -C "$here" rev-parse HEAD > "$IOS_ENGINE_OUT/revision.txt"
  shasum -a 256 "$IOS_ENGINE_OUT/ArmyEngine"
fi
