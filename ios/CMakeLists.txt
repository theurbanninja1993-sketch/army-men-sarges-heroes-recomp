cmake_minimum_required(VERSION 3.24)
project(DreamcompIOSCheck LANGUAGES C CXX)
if(NOT CMAKE_SYSTEM_NAME STREQUAL "iOS")
  message(FATAL_ERROR "Use the iPhoneOS SDK. See ios/README.md.")
endif()

# Bypass the port's game translation step. Both binaries use only engine sources.
set(DREAMCOMP_FRONTEND OFF CACHE BOOL "")
set(DREAM_DEV_INTERPRETER OFF CACHE BOOL "")
set(DREAM_RENDERER ON CACHE BOOL "")
set(DREAM_BUILD_TESTS OFF CACHE BOOL "")
find_package(SDL3 CONFIG REQUIRED)
find_package(Vulkan REQUIRED)
# Both regions and every consumer of Memory must agree on the guest ABI.
add_compile_definitions(DREAM_RAM_PAGES DREAM_GUEST_RETURNS DREAM_IOS_FAST DREAM_IOS_REGIONS)
add_subdirectory(../dreamcomp dreamcomp EXCLUDE_FROM_ALL)
if(NOT TARGET dream_render_vk OR NOT TARGET dream_audio)
  message(FATAL_ERROR "Both the Vulkan renderer and SDL audio must be built")
endif()

# MoltenVK's static iOS slice needs these Apple frameworks. SDL looks up the
# Vulkan entry point with dlsym, so keep it visible in the executable.
target_link_libraries(dream_render_vk PUBLIC
  "-framework Metal" "-framework Foundation" "-framework QuartzCore"
  "-framework CoreGraphics" "-framework IOSurface" "-framework UIKit")
target_link_options(dream_render_vk INTERFACE "LINKER:-export_dynamic")

# Use SDL's UIKit entry point in the existing, self-contained triangle probe.
target_compile_options(dream_render_probe PRIVATE -include SDL3/SDL_main.h)

# Link the same boot path as a normal port, without any translated game units.
add_executable(dream_ios_boot_check ${DREAM_ROOT}/runtime/boot/boot_main.cpp)
target_link_libraries(dream_ios_boot_check PRIVATE
  dreamcomp_core dream::translator dream::audio dream::render_vk)
target_compile_definitions(dream_ios_boot_check PRIVATE DREAM_WITH_RENDERER DREAM_WITH_AUDIO)
dream_target_defaults(dream_ios_boot_check)

foreach(target dream_render_probe dream_ios_boot_check)
  set_target_properties(${target} PROPERTIES
    MACOSX_BUNDLE FALSE RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/check")
endforeach()
add_custom_target(ios_check DEPENDS dream_render_probe dream_ios_boot_check)

enable_language(OBJCXX)
add_subdirectory(app)
add_dependencies(ios_check ArmyEngine)
