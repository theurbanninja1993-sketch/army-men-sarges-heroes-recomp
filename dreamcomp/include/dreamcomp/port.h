// What a port tells dreamcomp about its game. One registration per executable, from the port's
// own sources:
//
//     static const dreamcomp::PortInfo kInfo = [] {
//         dreamcomp::PortInfo p;
//         p.id = "soulcalibur";
//         p.title = "Soulcalibur";
//         p.widescreen = &apply_widescreen;
//         return p;
//     }();
//     static dreamcomp::RegisterPort reg(kInfo);
//
// Every field is optional except id/title; a missing capability simply hides that option.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace dream {
class System;
}

namespace dreamcomp {

class Settings;

struct PortInfo {
    const char* id = nullptr;     // settings folder name, e.g. "soulcalibur"
    const char* title = nullptr;  // shown in the window title and menus
    bool mouse_camera = false;   // expose native mouse mode and sensitivity in Controls
    const char* controller_help = nullptr;  // optional description of this port's modes
    bool modern_facing = false;  // offer alternative Modern fire and aim directions
    bool controller_camera = false;  // expose Classic / Modern controller modes
    // Additional revisions selectable in the launcher, routed before the runtime boots.
    struct DiscVariant { const char* boot_sha1; const char* label; };
    std::vector<DiscVariant> launcher_disc_variants;
    void (*prepare_launch)(std::vector<std::string>& args) = nullptr;
    unsigned players = 4;         // player cards in the Controls tab (1..4, Maple ports A-D)

    // Widescreen. Called every vblank on the guest thread with the target aspect ratio (4/3 means
    // off: restore the original), so it can re-assert values the game recomputes. `anamorphic`
    // means the game still renders into its 640x480 framebuffer with a horizontally squeezed
    // view: the engine then draws into a render target of the target's shape (--render-aspect),
    // which undoes the squeeze at full horizontal resolution. `max_aspect` caps what the port has
    // been verified with.
    void (*widescreen)(dream::System& sys, float aspect) = nullptr;
    bool widescreen_anamorphic = true;
    bool pillarbox_2d = false;  // retain original proportions for entirely flat menu/video frames
    float max_aspect = 32.0f / 9.0f;

    // Widescreen HUD correction (anamorphic ports). The game draws its 2D HUD in 640x480 screen
    // space, so the horizontal stretch that widens the 3D view also widens the HUD. Primitives
    // the rule matches are scaled back around the screen centre: the HUD keeps its original 4:3
    // layout and proportions, centred. Measured per game (docs/HUD.md); off when !enabled.
    // The rule: a sprite (PCW para type 5) drawn at a single depth is HUD when another sprite in
    // the same frame shares that exact depth (2D layers are drawn at a common 1/w; 3D particles
    // each have their own), or when its depth is at least `overlay_z` (a fixed overlay layer).
    struct HudRule {
        bool enabled = false;
        unsigned min_shared = 2;      // sprites at one depth for that depth to count as a 2D layer
        float overlay_z = 1000.0f;    // 1/w at or above this is always a 2D overlay
        float full_width = 600.0f;    // wider than this: a fade or flash covering the screen; left
        // Flat polygons too, not only sprites (dreamcomp): some 2D screens draw their pieces as
        // ordinary polygons at one depth (Soulcalibur's character select portraits).
        bool polygons = false;
        // A depth whose flat pieces together cover more than this share of the 640x480 screen is
        // a backdrop (tiled full-screen art, e.g. Soulcalibur's attract-mode character intros),
        // not HUD; it is left to fill the widened picture (dreamcomp).
        float backdrop_cover = 0.6f;
    };
    HudRule hud;
    // Relative to the game config directory; executable revisions may use different textures.
    const char* hud_overrides_file = "hud_overrides.ini";

    // Anything else the port wants each vblank (cheats, debug overlays...).
    void (*on_vblank)(dream::System& sys, Settings& settings) = nullptr;
    // On the guest thread after the in-game settings menu applies a draft.
    void (*on_settings_changed)(Settings& settings) = nullptr;
    // Once, before the first guest instruction.
    void (*on_start)(dream::System& sys, Settings& settings) = nullptr;
};

const PortInfo* port();
Settings& settings();

struct RegisterPort {
    explicit RegisterPort(const PortInfo& info);
};

}  // namespace dreamcomp
