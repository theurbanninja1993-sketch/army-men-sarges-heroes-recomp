#pragma once
#include <cstdint>

// Addresses belong to executable profiles, not disc container formats.
namespace army::layout {
inline constexpr std::uint32_t player_camera_stride = 0x310;
// iOS keeps both versions in one process. Desktop and Android continue
// to choose their profile at compile time.
#if defined(DREAM_IOS_REGIONS)
inline bool european = false;
struct Address {
    std::uint32_t usa, pal;
    operator std::uint32_t() const { return european ? pal : usa; }
};
#define ARMY_LOCATION(name, usa, pal) inline constexpr Address name{usa, pal}
#elif defined(ARMY_PAL_EN60)
#define ARMY_LOCATION(name, usa, pal) inline constexpr std::uint32_t name = pal
#else
#define ARMY_LOCATION(name, usa, pal) inline constexpr std::uint32_t name = usa
#endif
ARMY_LOCATION(logo_status_caller, 0x0c073074, 0x0c073724);
ARMY_LOCATION(movie_state, 0x8c0f01e0, 0x8c0f0ab0);
ARMY_LOCATION(midway_filename, 0x8c0f0220, 0x8c0f0af0);
ARMY_LOCATION(saffire_filename, 0x8c0f022f, 0x8c0f0aff);
ARMY_LOCATION(newly_pressed_buttons, 0x8c1fdbf8, 0x8c1fe738);
ARMY_LOCATION(mission_phase, 0x8c18ed1c, 0x8c1a6174);
ARMY_LOCATION(menu_inhibit, 0x8c18e770, 0x8c1a5bc0);
ARMY_LOCATION(camera_update, 0x0c0572a8, 0x0c05b790);
ARMY_LOCATION(movement_heading, 0x0c055f4c, 0x0c05a434);
ARMY_LOCATION(follow_camera, 0x0c057964, 0x0c05be4c);
ARMY_LOCATION(aim_camera, 0x0c057da8, 0x0c05c290);
ARMY_LOCATION(projection_caller, 0x0c05720a, 0x0c05b6f2);
ARMY_LOCATION(frontend_screen, 0x8c0eb1d0, 0x8c0ce8d0);
ARMY_LOCATION(frontend_submenu, 0x8c1a53c0, 0x8c18f850);
ARMY_LOCATION(save_dialog, 0x8c1a3c28, 0x8c1a4968);
ARMY_LOCATION(extra_save_prompt, 0, 2);
ARMY_LOCATION(menu_help, 0x8c1a4df0, 0x8c18f270);
ARMY_LOCATION(active_player, 0x8c18cc70, 0x8c18d780);
ARMY_LOCATION(panel_table, 0x8c0cfda0, 0x8c0d3dc0);
ARMY_LOCATION(load_disabled, 0x8c1a5018, 0x8c18f4a8);
ARMY_LOCATION(main_row, 0x8c1a4de0, 0x8c18f260);
ARMY_LOCATION(options_row, 0x8c1a4de8, 0x8c18f268);
ARMY_LOCATION(password_buffer, 0x8c1a5338, 0x8c18f7c8);
ARMY_LOCATION(password_length, 0x8c1a5350, 0x8c18f7e0);
ARMY_LOCATION(password_row, 0x8c1a5358, 0x8c18f7e8);
ARMY_LOCATION(password_column, 0x8c1a5360, 0x8c18f7f0);
ARMY_LOCATION(password_result, 0x8c1a5348, 0x8c18f7d8);
ARMY_LOCATION(empty_message, 0x8c0ed6f3, 0x8c0d0e21);
#undef ARMY_LOCATION
}
