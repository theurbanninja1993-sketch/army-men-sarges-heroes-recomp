#include "dreamcomp/hook.h"
#include "dreamcomp/port.h"
#include "dreamcomp/settings.h"
#include "dreamcomp/controller_mode.h"
#include "dream/runtime/host_ext.h"
#include "dream/runtime/system.h"
#include "dream/runtime/sh4/abi.h"
#include "widescreen.h"
#include "controller_controls.h"
#include "game_layout.h"
#if defined(DREAM_IOS_PANEL) || defined(DREAM_ANDROID_PANEL)
#include "mobile_input.h"
#endif

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <utility>

namespace {
float pending_x = 0, pending_y = 0;
float sensitivity = 0.12f, aim_sensitivity = 0.12f;
ArmyFacing modern_facing = ArmyFacing::AimToView;
struct ControllerInput {
    bool modern = false;
    bool free_view = false;
    bool aim_held = false;
    ArmyMove move{};
    std::uint32_t camera = 0;
    std::uint64_t seen = 0;
    float view_yaw = 0;
    float stick_x = 0, stick_y = 0, pending_x = 0, pending_y = 0;
    std::uint64_t consumed_frame = 0;
};
std::array<ControllerInput, 4> controllers;
void clear_stick(ControllerInput& input, bool reset_view = true) {
    if (reset_view) { input.free_view = false; input.camera = 0; }
    input.move = {};
    input.aim_held = false;
    input.stick_x = input.stick_y = input.pending_x = input.pending_y = 0;
}
int camera_player(dream::Memory& memory, std::uint32_t camera) {
    const auto first = memory.read32(army::layout::mission_phase + 16) & 0x1fffffffu;
    const auto address = camera & 0x1fffffffu;
    if (first < 0x0c000000u || first > 0x0cfff000u || address < first) return -1;
    const auto offset = address - first;
    if (offset % army::layout::player_camera_stride != 0) return -1;
    const auto player = offset / army::layout::player_camera_stride;
    return player < controllers.size() ? static_cast<int>(player) : -1;
}
bool gameplay_camera = false, gameplay_input = false, native_menu_blocked = false;
std::uint64_t gameplay_camera_frame = 0;
bool enabled = true, invert_y = false;
bool vertical = true, reset_pitch = false;
std::uint64_t frame = 0;
std::uint64_t pending_frame = 0;

float wrap(float degrees) {
    degrees = std::fmod(degrees, 360.0f);
    return degrees < 0 ? degrees + 360.0f : degrees;
}
float signed_angle(float degrees) {
    return std::remainder(degrees, 360.0f);
}

#if defined(DREAM_IOS_PANEL) || defined(DREAM_ANDROID_PANEL)
bool modern_touch = false;
#endif

// SDL already gates physical right-stick samples by controller profile.
// A Modern touch stick can still drive player one with a Classic gamepad.
bool accepts_camera_stick(unsigned player) {
#if defined(DREAM_IOS_PANEL) || defined(DREAM_ANDROID_PANEL)
    if (player == 0 && modern_touch) return true;
#endif
    return controllers[player].modern;
}

// Only use the last validated follow camera while polling on the guest
// thread. Set the heading before the game consumes this frame's pad, so
// the first shot and the first step use the new direction.
dream::Memory* active_memory = nullptr;
// A guest task switch can skip an exit hook. Scope each substitution to
// the native call so no temporary heading escapes into another task.
// Re-entering the wrapper with its guard set runs the original body.
struct ScopedHook {
    bool running = false;
    bool invoke(dream::sh4::Ctx& c, dream::Memory& m, std::uint32_t function,
                std::uint32_t target, std::uint32_t value) {
        auto original = dream::sh4::find_function(function, &m);
        if (!original) return false;
        struct Restore {
            dream::Memory& memory;
            std::uint32_t address, saved;
            bool& running;
            ~Restore() { memory.write32(address, saved); running = false; }
        } restore{m, target, m.read32(target), running};
        running = true;
        m.write32(target, value);
        original(c, m);
        return true;
    }
};
thread_local ScopedHook orbit_target, movement_target;
void set_heading(dream::Memory& m, std::uint32_t angles, float degrees) {
    dreamcomp::write_f32(m, angles + 4, degrees);
    m.write16(angles + 0x60, static_cast<std::uint16_t>(
        static_cast<unsigned>(std::lround(degrees * (65536.f / 360.f))) & 0xffffu));
}
bool valid_angles(std::uint32_t angles) {
    const auto address = angles & 0x1fffffffu;
    return address >= 0x0c000000 && address <= 0x0cffff9e;
}

void record_move(unsigned player, ArmyMove move) {
    auto& in = controllers[player];
    if (!move.moving() && !move.firing && !move.aiming) return;
    const bool enter_aim = move.aiming && !in.aim_held && !in.move.aiming;
    in.free_view = true;
    in.move = move;
    if (!active_memory || !in.camera || frame - in.seen > 3) return;
    auto& m = *active_memory;
    if (camera_player(m, in.camera) != static_cast<int>(player) ||
        m.read32(in.camera + 0x64) != 1 ||
        (m.read32(in.camera + 0xdc) & 0x1fffffffu) != army::layout::follow_camera) return;
    const auto angles = m.read32(in.camera + 0xa4);
    if (!valid_angles(angles)) return;
    // Capture the heading before the native aim transition changes it.
    // Repeating this while held would fight right-stick or mouse motion.
    if (enter_aim && move.facing == ArmyFacing::AimToSarge) {
        const float heading = dreamcomp::read_f32(m, angles + 4);
        if (std::isfinite(heading)) {
            in.view_yaw = wrap(heading);
            dreamcomp::write_f32(m, in.camera + 0x10, in.view_yaw);
        }
    }
    if (move.moving() || move.aligned())
        set_heading(m, angles, wrap(in.view_yaw + move.offset()));
}

// Both regions keep the follow camera during the grenade sequence. The
// game consumes the stick as turn and range here, including during release.
bool grenade_sequence(dream::Memory& m, std::uint32_t angles, bool pressing = false) {
    const auto address = angles & 0x1fffffffu;
    if (address < 0x0c000018 || address > 0x0cffff8c) return false;
    const auto actor = angles - 0x18;
    if (m.read32(actor + 0x88) != 9) return false;
    const auto action = m.read32(actor + 0x30);
    return pressing || (action >= 23 && action <= 25);
}

bool native_marker_input(unsigned player, bool pressing) {
    auto& in = controllers[player];
    if (!active_memory || !in.camera || frame - in.seen > 3) return false;
    auto& m = *active_memory;
    if (camera_player(m, in.camera) != static_cast<int>(player) ||
        m.read32(in.camera + 0x64) != 1 ||
        (m.read32(in.camera + 0xdc) & 0x1fffffffu) != army::layout::follow_camera) return false;
    const auto angles = m.read32(in.camera + 0xa4);
    if (!grenade_sequence(m, angles, pressing)) return false;
    // Handle simultaneous fire + direction before the guest starts raising
    // the marker. Fire-to-view aligns once, then native turning owns yaw.
    if (pressing && modern_facing == ArmyFacing::FireToView && !grenade_sequence(m, angles))
        set_heading(m, angles, in.view_yaw);
    in.free_view = false;
    in.move = {};
    return true;
}

dream::render::GamepadSample map_modern_pad(unsigned player, const dream::render::GamepadSample& physical) {
    const bool fire = physical.controls[static_cast<unsigned>(dream::render::PadControl::RightTrigger)] > 0;
    ArmyMove move;
    auto logical = army_modern_controls(physical, &move, modern_facing, native_marker_input(player, fire));
    record_move(player, move);
    return logical;
}

void refresh_settings(dreamcomp::Settings& settings) {
    const auto facing = settings.get("modern_facing", "aim_view");
    modern_facing = facing == "fire_view" ? ArmyFacing::FireToView :
                    facing == "aim_sarge" ? ArmyFacing::AimToSarge : ArmyFacing::AimToView;
#if defined(DREAM_IOS_PANEL) || defined(DREAM_ANDROID_PANEL)
    const bool touch_mode = settings.get("touch_mode", "classic") == "modern";
    if (modern_touch != touch_mode) clear_stick(controllers[0]);
    modern_touch = touch_mode;
#endif
    for (unsigned player = 0; player < controllers.size(); ++player) {
        auto& input = controllers[player];
        const bool modern = dreamcomp::controller_is_modern(settings, player);
        if (modern != input.modern) clear_stick(input);
        input.modern = modern;
    }
    enabled = settings.get_bool("mouse_look", true);
    invert_y = settings.get_bool("mouse_invert_y", false);
    const bool next_vertical = settings.get_bool("mouse_vertical", true);
    if (vertical && !next_vertical) reset_pitch = true;
    vertical = next_vertical;
    sensitivity = settings.get_float("mouse_sensitivity", 0.12f);
    if (!std::isfinite(sensitivity)) sensitivity = 0.12f;
    sensitivity = std::clamp(sensitivity, 0.001f, 5.0f);
    // Migrate existing settings once, preserving the old feel in both modes.
    if (settings.get("mouse_aim_sensitivity").empty())
        settings.set("mouse_aim_sensitivity", std::to_string(sensitivity));
    aim_sensitivity = settings.get_float("mouse_aim_sensitivity", sensitivity);
    if (!std::isfinite(aim_sensitivity)) aim_sensitivity = sensitivity;
    aim_sensitivity = std::clamp(aim_sensitivity, 0.001f, 5.0f);
}

struct MouseCamera final : dream::host::Extension {
    const char* name() const override { return "Army Men mouse camera"; }
    bool wants_mouse_motion() override { return true; }
    bool wants_keyboard_strafe() override { return true; }
    bool controller_camera_enabled() override { return controller_camera_enabled_player(0); }
    bool controller_camera_enabled_player(unsigned player) override {
        return player < controllers.size() && controllers[player].modern && !native_menu_blocked;
    }
    bool map_keyboard(const dream::render::KeyboardSample& physical,
                      dream::render::GamepadSample& logical) override {
        if (native_menu_blocked || !gameplay_input) return false;
        if (!controllers[0].modern) {
            if (!physical.aiming) return false;
            logical = army_aim_keyboard(physical);
            return true;
        }
        const bool fire = physical.controls[static_cast<unsigned>(dream::render::PadControl::X)] > 0;
        if (native_marker_input(0, fire)) {
            logical.controls = physical.controls;
            return true;
        }
        if (physical.aiming) logical = army_aim_keyboard(physical);
        else logical.controls = physical.controls;
        record_move(0, army_free_move(logical, modern_facing));
        return true;
    }
    bool map_controller(const dream::render::GamepadSample& physical,
                        dream::render::GamepadSample& logical) override {
        return map_controller_player(0, physical, logical);
    }
    bool map_controller_player(unsigned player, const dream::render::GamepadSample& physical,
                               dream::render::GamepadSample& logical) override {
        if (!controller_camera_enabled_player(player) || !gameplay_input) return false;
        logical = map_modern_pad(player, physical);
        return true;
    }
    void on_controller_camera(float x, float y, bool active) override {
        on_controller_camera_player(0, x, y, active);
    }
    void on_controller_camera_player(unsigned player, float x, float y, bool active) override {
        if (player >= controllers.size()) return;
        auto& input = controllers[player];
        active = active && accepts_camera_stick(player);
        input.stick_x = active && std::isfinite(x) ? std::clamp(x, -1.0f, 1.0f) : 0;
        input.stick_y = active && std::isfinite(y) ? std::clamp(y, -1.0f, 1.0f) : 0;
        if (active && (input.stick_x != 0 || input.stick_y != 0)) input.free_view = true;
        if (!active) input.pending_x = input.pending_y = 0;
    }
    void on_mouse_motion(float dx, float dy, bool active) override {
        if (!active) {
            pending_x = pending_y = 0;
            return;
        }
        if (controllers[0].modern && (dx != 0 || dy != 0)) controllers[0].free_view = true;
        pending_x += dx;
        pending_y += dy;
        if (dx != 0 || dy != 0) pending_frame = frame;
    }
    void on_stop(dream::System&, const char*) override {
        active_memory = nullptr;
        if (std::getenv("ARMY_TRACE_CONTROLLER"))
            std::printf("controller context: frame=%llu last_gameplay_camera=%llu gameplay=%u menu_blocked=%u\n",
                        static_cast<unsigned long long>(frame),
                        static_cast<unsigned long long>(gameplay_camera_frame), gameplay_camera, native_menu_blocked);
    }
    void on_start(dream::System& sys) override {
        active_memory = &sys.memory;
        gameplay_input = false;
        controllers = {};
        refresh_settings(dreamcomp::settings());
        pending_x = pending_y = 0;
    }
    void on_vblank(dream::System& sys) override {
        frame = sys.spg.frames();
        // Input profiles follow mission/menu state, independently of camera cadence.
        // Reverting to stock trigger ramping on a skipped camera tick drops held aim.
        gameplay_input = sys.memory.read32(army::layout::mission_phase) == 3;
        // fn_0c0364ba inhibits gameplay input while native menus are active,
        // including a short release debounce. The camera still updates while paused.
        native_menu_blocked = sys.memory.read8(army::layout::menu_inhibit) != 0;
        for (unsigned player = 0; player < controllers.size(); ++player) {
            auto& input = controllers[player];
            input.aim_held = input.move.aiming;
            input.move = {};
            // Legacy diagnostic remains player one; numbered variants exercise other players.
            const auto key = "ARMY_TEST_STICK_P" + std::to_string(player + 1);
            const char* test = std::getenv(key.c_str());
            if (!test && player == 0) test = std::getenv("ARMY_TEST_STICK");
            if (test) {
                unsigned long long from = 0, to = 0;
                float x = 0, y = 0;
                if (std::sscanf(test, "%llu:%llu:%f:%f", &from, &to, &x, &y) == 4)
                    on_controller_camera_player(player, x, y, frame >= from && frame < to);
            }
            if (native_menu_blocked || !gameplay_input) {
                clear_stick(input, !gameplay_input);
                continue;
            }
            if (frame - input.consumed_frame > 2) input.pending_x = input.pending_y = 0;
            if (accepts_camera_stick(player)) {
                input.pending_x += input.stick_x * (180.0f / 59.94f);
                input.pending_y += input.stick_y * (90.0f / 59.94f);
            }
        }
        // Gameplay updates at 30 Hz while input is sampled at 60 Hz. Keep both samples
        // until the next camera update, but do not carry motion across a cinematic.
        if (frame - pending_frame > 2) pending_x = pending_y = 0;
        // Reproduce a physical mouse sample without a window, once at the specified guest frame.
        if (const char* test = std::getenv("ARMY_TEST_MOUSE")) {
            unsigned long long at = 0;
            float x = 0, y = 0;
            if (std::sscanf(test, "%llu:%f:%f", &at, &x, &y) == 3 && frame == at &&
                std::isfinite(x) && std::isfinite(y)) {
                pending_x = x;
                pending_y = y;
                pending_frame = frame;
            }
        }
    }
};
MouseCamera mouse_camera;
dream::host::Register register_mouse_camera(mouse_camera);
}  // namespace

#if defined(DREAM_IOS_PANEL) || defined(DREAM_ANDROID_PANEL)
dream::render::GamepadSample army::mobile::map_touch(const dream::render::GamepadSample& raw) {
    if (!gameplay_input || native_menu_blocked) return raw;
    if (!modern_touch) {
        if (army::mobile::current.active) controllers[0].free_view = false;
        return raw;
    }
    return map_modern_pad(0, raw);
}
#endif

void army_mouse_settings_changed(dreamcomp::Settings& settings) {
    refresh_settings(settings);
}

DC_HOOK_ENTRY(camera_update) {
    if (orbit_target.running) return false;
    army_camera_aspect(m, c.r[4]);
    const auto camera = c.r[4];
    const int player = camera_player(m, camera);
    if (player < 0) return false;
    auto& input = controllers[static_cast<unsigned>(player)];
    if (native_menu_blocked) {
        if (player == 0) pending_x = pending_y = 0;
        clear_stick(input, !gameplay_input);
        return false;
    }
    const auto callback = m.read32(camera + 0xdc) & 0x1fffffffu;
    const auto mode = m.read32(camera + 0x64);
    const bool valid_camera = (mode == 1 && callback == army::layout::follow_camera) ||
                              (mode == 4 && callback == army::layout::aim_camera);
    if (player == 0) {
        gameplay_camera = valid_camera;
        if (valid_camera) gameplay_camera_frame = frame;
    }
    if (!valid_camera || !gameplay_input) {
        input.camera = 0;
        input.free_view = false;
        input.pending_x = input.pending_y = 0;
        input.consumed_frame = frame;
        return false;
    }
    const float current_view = dreamcomp::read_f32(m, camera + 0x10);
    if (!std::isfinite(current_view)) return false;
    // Mouse and right-stick events can re-enable free view after pad polling.
    // Let their deltas turn the native camera along with the marker instead.
    if (mode == 1 && input.free_view && grenade_sequence(m, m.read32(camera + 0xa4)))
        input.free_view = false;
    if (!input.free_view || input.camera != camera || frame - input.seen > 4)
        input.view_yaw = current_view;
    input.camera = camera;
    input.seen = frame;
    const bool mouse_player = player == 0;
    if ((!mouse_player || !enabled || (pending_x == 0 && pending_y == 0 && !reset_pitch)) &&
        input.pending_x == 0 && input.pending_y == 0 && !input.free_view) return false;
    if (mouse_player && reset_pitch) {
        dreamcomp::write_f32(m, camera + (mode == 4 ? 0xc : 0xa8), mode == 4 ? 0.0f : 10.0f);
        reset_pitch = false;
    }
    const float dx = mouse_player && enabled ? std::exchange(pending_x, 0.0f) : 0;
    const float dy = mouse_player && enabled ? std::exchange(pending_y, 0.0f) : 0;
    const float stick_yaw = std::exchange(input.pending_x, 0.0f);
    const float stick_pitch = std::exchange(input.pending_y, 0.0f);
    input.consumed_frame = frame;
    const auto angles = m.read32(camera + 0xa4);
    if (!valid_angles(angles)) return false;

    const float yaw = dreamcomp::read_f32(m, angles + 4);
    const float camera_yaw = dreamcomp::read_f32(m, camera + 0x10);
    if (!std::isfinite(yaw) || !std::isfinite(camera_yaw)) return false;
    const float mouse_speed = mode == 4 ? aim_sensitivity : sensitivity;
    const float yaw_delta = dx * mouse_speed + stick_yaw;
    const float pitch_delta = (vertical ? dy * mouse_speed * (invert_y ? -1.0f : 1.0f) : 0.0f) + stick_pitch;
    const float view = wrap((input.free_view ? input.view_yaw : camera_yaw) + yaw_delta);
    input.view_yaw = view;
    if (!input.free_view) set_heading(m, angles, wrap(yaw + yaw_delta));
    else if (mode == 4 || input.move.aligned()) set_heading(m, angles, view);
    else if (input.move.moving()) set_heading(m, angles, wrap(view + input.move.offset()));
    if (mode == 4) {
        const float camera_pitch = signed_angle(dreamcomp::read_f32(m, camera + 0xc));
        dreamcomp::write_f32(m, camera + 0xc, std::clamp(camera_pitch + pitch_delta, -75.0f, 75.0f));
    } else {
        // Follow mode uses this pitch offset both for its orbit and its smoothing target.
        // Changing the actor's pitch instead makes those two calculations disagree.
        const float offset = signed_angle(dreamcomp::read_f32(m, camera + 0xa8));
        dreamcomp::write_f32(m, camera + 0xa8, std::clamp(offset + pitch_delta, -65.0f, 75.0f));
    }
    dreamcomp::write_f32(m, camera + 0x10, view);
    if (std::getenv("ARMY_TRACE_CAMERA"))
        std::printf("mouse camera frame=%llu player=%u mode=%u dx=%g dy=%g yaw=%g pitch=%g\n",
                    static_cast<unsigned long long>(frame), static_cast<unsigned>(player + 1), mode, dx, dy,
                    dreamcomp::read_f32(m, angles + 4), dreamcomp::read_f32(m, camera + 0xc));
    if (input.free_view && mode == 1) {
        // The stock follow orbit reads the actor's float yaw. Substitute the
        // view only while computing the orbit, leaving the model and heading intact.
        return orbit_target.invoke(c, m, army::layout::camera_update, angles + 4,
                                   std::bit_cast<std::uint32_t>(view));
    }
    return false;
}

DC_HOOK_ENTRY(movement_heading) {
    if (movement_target.running) return false;
    // Native forward movement compares the actor heading to camera yaw
    // plus the current stick angle and slows down while turning. Supply the
    // intended offset here so sideways and reverse runs retain full speed.
    if (!gameplay_input || native_menu_blocked || c.r[6] != 1) return false;
    const auto actor = c.r[4];
    const auto pad = c.r[5];
    if (!valid_angles(actor + 0x18) || !valid_angles(pad)) return false;
    for (auto& input : controllers) {
        if (!input.free_view || !input.camera || frame - input.seen > 3 ||
            m.read32(input.camera + 0x64) != 1 ||
            (m.read32(input.camera + 0xa4) & 0x1fffffffu) != ((actor + 0x18) & 0x1fffffffu)) continue;
        const float camera_yaw = dreamcomp::read_f32(m, input.camera + 0x10);
        if (!std::isfinite(camera_yaw)) break;
        const auto camera_angle = static_cast<unsigned>(std::lround(wrap(camera_yaw) * (65536.f / 360.f)));
        const auto relative = (m.read16(actor + 0x78) - camera_angle) & 0xffffu;
        // Keep the current and previous samples consistent for the native acceleration check.
        return movement_target.invoke(c, m, army::layout::movement_heading, pad + 0x38,
                                      relative | (relative << 16));
    }
    return false;
}
