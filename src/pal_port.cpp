// Experimental English60 port features, enabled only after their PAL layouts are measured.
#include "dreamcomp/port.h"
#include "dreamcomp/settings.h"
#include "widescreen.h"

void army_mouse_settings_changed(dreamcomp::Settings&);
namespace {
const dreamcomp::PortInfo info = [] {
    dreamcomp::PortInfo p;
    p.id = "armymensh_pal_en60";
    p.title = "Army Men: Sarge's Heroes (PAL English 60 Hz preview)";
    p.mouse_camera = true;
    p.controller_camera = true;
    p.modern_facing = true;
    p.widescreen = army_set_aspect;
    p.max_aspect = 16.0f / 9.0f;
    p.pillarbox_2d = true;
    p.hud.enabled = true;
    p.hud.polygons = true;
    p.hud_overrides_file = "hud_overrides_pal_en60.ini";
    p.controller_help = "Classic keeps the original controls. Modern moves with the left stick or WASD. "
                        "Look with the right stick or mouse. RT fires and LT aims. "
                        "X changes weapon, B goes prone and A jumps. While aiming, use D-pad up/down "
                        "to zoom and RB for quick zoom.";
    p.on_settings_changed = army_mouse_settings_changed;
    return p;
}();
dreamcomp::RegisterPort registration(info);
}
