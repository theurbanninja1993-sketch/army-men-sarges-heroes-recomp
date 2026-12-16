#pragma once
#include "dream/runtime/sh4/abi.h"
#include "dream/runtime/gdrom/disc.h"
#include "dream/runtime/sha1.h"
#include "dreamcomp/port.h"
#include "game_layout.h"
#include "widescreen.h"
#include <filesystem>
#include <string>
#include <vector>

namespace army::ios {
inline std::string checkDisc(const std::filesystem::path& path) {
    using namespace dream;
    std::string error;
    auto disc = gdrom::open_disc(path, error);
    if (!disc) return "Could not open the CHD.";
    auto hash = [&](const char* file) {
        std::vector<std::uint8_t> bytes;
        if (!gdrom::read_root_file(*disc, file, bytes) || bytes.empty()) return std::string{};
        return sha1_hex(bytes.data(), bytes.size());
    };
    const auto boot = hash("");
    if (boot == "51384b12a9de6d9a44caecaadafd29dca86807cf" ||
        boot == "5f49f40a0a30fe240d8868025201326b266e369b") return "USA";
    if (boot != "7e1288a58f26eedf76cc7bdbaeb53a72a9332fbc")
        return "Unsupported disc. Choose a USA or European Dreamcast CHD.";
    if (hash("KLINK/KLINKENGLISH60HZ.BIN") != "7e81e3336ab4d5dd6c7094f00e388ef4d9d12192" ||
        hash("GINXFER.BIN") != "08e56771a4b0ff8dd6cf2896902e94fed7402fd0")
        return "This European image lacks the supported English 60 Hz files.";
    return "Europe";
}

inline void selectRegion(bool pal) {
    static const dreamcomp::PortInfo usa = *dreamcomp::port();
    static const dreamcomp::PortInfo europe = [] {
        auto p = usa;
        p.id = "armymensh_pal_en60";
        p.title = "Army Men: Sarge's Heroes (Europe, English 60 Hz)";
        p.hud_overrides_file = "hud_overrides_pal_en60.ini";
        return p;
    }();
    dreamcomp::RegisterPort selected(pal ? europe : usa);
    army::layout::european = pal;
    dream::sh4::select_pal_table(pal);
    army_reset_cameras();
}
}
