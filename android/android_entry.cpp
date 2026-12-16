#include <SDL3/SDL.h>
#include "rgds_controls.h"
#include "dreamcomp/settings.h"
#include <algorithm>
#ifdef ARMY_ANDROID_RGDS_MAILBOX
#include "thread_placement.h"
#endif
#include <cstdlib>
#include <cstdio>
#include <fcntl.h>
#include <unistd.h>
#include <string>
#include <vector>

int army_boot_main(int argc, char** argv);

// The USA runtime verifies the selected disc's boot executable against its TOML.
void army_prepare_variant(std::vector<std::string>&) {}

extern "C" SDL_DECLSPEC int SDL_main(int argc, char** argv) {
    if (argc < 2) return 2;
    const auto layout = argc >= 3 ? rgds_layout(argv[2]) : RgdsLayout::Default;
    // SDL overrides the manifest for resizable windows. Allow both landscape
    // directions while respecting the user's rotation lock.
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
    configure_rgds_controls(layout);
#ifdef ARMY_ANDROID_SINGLE_THREAD
    setenv("DREAM_SINGLE_THREAD", "1", 1);
#endif
#ifdef ARMY_ANDROID_BATCH_STRIPS
    setenv("DREAM_BATCH_STRIPS", "1", 1);
#endif
    setenv("XDG_CONFIG_HOME", argv[1], 1);
    std::string path(argv[1]);
    const auto log = path + "/last-run.txt";
    // freopen can leave fd 1 or 2 temporarily free. A concurrent Android
    // thread can take that number, causing fdsan to abort during startup.
    // Open once, then replace each descriptor atomically in the game process.
    const int fd = open(log.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_APPEND | O_CLOEXEC, 0600);
    if (fd >= 0) {
        if (dup2(fd, STDOUT_FILENO) >= 0) std::setvbuf(stdout, nullptr, _IONBF, 0);
        if (dup2(fd, STDERR_FILENO) >= 0) std::setvbuf(stderr, nullptr, _IONBF, 0);
        if (fd != STDOUT_FILENO && fd != STDERR_FILENO) close(fd);
    }
    dreamcomp::Settings saved;
    saved.load(path + "/settings.ini");
    const int scale = std::clamp(saved.get_int("scale", 1), 1, 8);
#ifdef ARMY_PAL_EN60
    // PAL's loader and executable share guest addresses. Handle ordinary
    // overlay tail jumps locally, as the Windows PAL runtime does, while
    // keeping the normal exception path for interrupts and task switches.
    setenv("DREAM_LOCAL_TAILS", "1", 1);
    const auto config = path + "/armymensh_pal_probe.toml";
    const auto image = path + "/game-pal.chd";
    const auto card = path + "/vmu_pal_a1.bin";
    std::fprintf(stderr, "Android PAL preview: English / 60 Hz\n");
#else
    const auto config = path + "/armymensh.toml";
    const auto image = path + "/game.chd";
    const auto card = path + "/vmu_a1.bin";
#endif
    std::vector<std::string> args = {"armymensh", "--no-launcher", "--window", "--fullscreen",
        "--config", config, "--disc", image,
        "--vmu", card, "--settings", path + "/settings.ini",
        "--set", "scale=" + std::to_string(scale), "--set", "fps=" + saved.get("fps", "60"),
        "--set", "fullscreen=true"};
#ifdef ARMY_ANDROID_RGDS_MAILBOX
    // Keep the guest clock at 59.94 Hz. Vulkan falls back to FIFO if this
    // surface cannot replace a queued image with a more recent one.
    if (dream::host::ThreadPlacement::supported())
        args.insert(args.end(), {"--present-mode", "mailbox"});
#endif
    if (layout != RgdsLayout::Default) {
        const bool modern = layout == RgdsLayout::Modern;
        args.insert(args.end(), {"--set", modern ? "controller_mode_p1=modern" : "controller_mode_p1=classic"});
    }
    std::vector<char*> raw;
    for (auto& arg : args) raw.push_back(arg.data());
    raw.push_back(nullptr);
    return army_boot_main(static_cast<int>(args.size()), raw.data());
}
