# The device executable and its translated code link locally. Keep the engine's
# guest entry points visible even when the generic boot path does not use them.
set_target_properties(dream_runtime PROPERTIES CXX_VISIBILITY_PRESET default)
set(boot "${DREAM_ROOT}/runtime/boot/boot_main.cpp")
set_source_files_properties("${boot}" PROPERTIES COMPILE_DEFINITIONS main=army_boot_main)
add_library(ArmyEngine SHARED Launcher.mm Mobile.mm TouchView.mm ../../src/pal_boot.cpp "${boot}"
  ../fast/usa_movie.cpp ../fast/usa_transfers.cpp ../fast/usa_calculations.cpp
  ../fast/usa_submission.cpp ../fast/usa_normals.cpp ../fast/usa_wait.cpp
  ../../src/armymensh.cpp ../../src/mouse_camera.cpp ../../src/widescreen.cpp
  ../../src/snow_intro_audio.cpp ../../src/startup_logos.cpp)
set_target_properties(ArmyEngine PROPERTIES
  PREFIX "" SUFFIX "" LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/check"
  BUILD_WITH_INSTALL_NAME_DIR TRUE INSTALL_NAME_DIR "@rpath/ArmyEngine.framework"
  OBJCXX_STANDARD 20 OBJCXX_STANDARD_REQUIRED YES)
target_compile_features(ArmyEngine PRIVATE cxx_std_20)
target_include_directories(ArmyEngine PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${CMAKE_CURRENT_SOURCE_DIR}/../../src")
target_compile_definitions(ArmyEngine PRIVATE DREAM_IOS_PANEL DREAM_WITH_RENDERER DREAM_WITH_AUDIO
  DREAMCOMP_PORT_ID="armymensh")
target_compile_options(ArmyEngine PRIVATE -fno-math-errno -ffp-contract=off -frounding-math
  "$<$<COMPILE_LANGUAGE:OBJCXX>:-fobjc-arc>")
target_link_options(ArmyEngine PRIVATE "LINKER:-force_load,$<TARGET_FILE:dream_runtime>")
target_link_libraries(ArmyEngine PRIVATE dreamcomp_core dream::translator dream::audio
  dream::render_vk "-framework UniformTypeIdentifiers" "-framework GameController")
