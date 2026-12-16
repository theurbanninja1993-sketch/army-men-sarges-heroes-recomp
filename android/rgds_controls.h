#pragma once

#include <SDL3/SDL.h>
#include <string>
#include <string_view>

enum class RgdsLayout { Default, Classic, Modern, Nintendo };

inline RgdsLayout rgds_layout(std::string_view id) {
    if (id == "classic") return RgdsLayout::Classic;
    if (id == "modern") return RgdsLayout::Modern;
    if (id == "nintendo") return RgdsLayout::Nintendo;
    return RgdsLayout::Default;
}

// Exact Android GUID observed on the built-in retrogame_joypad (484b:1101).
// It advertises analog triggers, but the RG DS sends L2/R2 as buttons 15/16.
// Its printed A/B and X/Y are reversed relative to Dreamcast positions.
inline std::string rgds_mapping(RgdsLayout layout) {
    std::string map = "0500f3dc4b48000001110000ffff3f00,RG DS,";
    map += layout == RgdsLayout::Classic ? "a:b1,b:b0,x:b3,y:b2," : "a:b0,b:b1,x:b2,y:b3,";
    map += "back:b4,guide:b5,start:b6,leftstick:b7,rightstick:b8,"
           "leftshoulder:b9,rightshoulder:b10,dpup:b11,dpdown:b12,dpleft:b13,dpright:b14,"
           "leftx:a0,lefty:a1,rightx:a2,righty:a3,lefttrigger:b15,righttrigger:b16,";
    // Classic and Nintendo both use the original Dreamcast triggers. Modern keeps R1
    // independent for the strafe modifier and scoped quick zoom.
    map += layout == RgdsLayout::Modern ? "lefttrigger:b9," : "lefttrigger:b9,righttrigger:b10,";
    map += "platform:Android,";
    return map;
}

inline void configure_rgds_controls(RgdsLayout layout) {
    if (layout != RgdsLayout::Default)
        SDL_SetHint(SDL_HINT_GAMECONTROLLERCONFIG, rgds_mapping(layout).c_str());
}
