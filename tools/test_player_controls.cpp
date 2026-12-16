// Real port hooks over synthetic player cameras; no disc data or physical controllers.
#include "dream/runtime/system.h"
#include "dream/runtime/sh4/abi.h"
#include "dream/runtime/host_ext.h"
#include "dream/render/input.h"
#include "dreamcomp/port.h"
#include "dreamcomp/settings.h"
#include "dreamcomp/controller_mode.h"
#include "dreamcomp/hook.h"
#include "../src/game_layout.h"
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <vector>

namespace dreamcomp { Settings test_settings; Settings& settings() { return test_settings; } }
namespace dream::gen { bool dream_hook_entry_camera_update(dream::sh4::Ctx&, dream::Memory&);
bool dream_hook_entry_movement_heading(dream::sh4::Ctx&, dream::Memory&); }
void army_mouse_settings_changed(dreamcomp::Settings&);
static void check(bool yes, const char* message) {
    if (!yes) { std::fprintf(stderr,"FAIL: %s\n",message); std::exit(1); }
}
int main(int argc, char** argv) {
    check(argc == 2, "pass scratch settings path");
    auto& settings = dreamcomp::test_settings;
    settings.load(argv[1]);
    settings.set("modern_facing","fire_view");
    dream::System sys;
    auto& m = sys.memory;
    dream::host::Extension* extension = nullptr;
    for (auto* e : dream::host::extensions())
        if (std::string(e->name()) == "Army Men mouse camera") extension = e;
    check(extension != nullptr,"camera extension registered");
    constexpr std::uint32_t first = 0x8c300000, actor = 0x8c400018;
    auto camera = [&](unsigned p) { return first + p * army::layout::player_camera_stride; };
    auto angles = [&](unsigned p) { return actor + p * 0x400; };
    auto init = [&] {
        m.write32(army::layout::mission_phase,3);
        m.write32(army::layout::mission_phase+16,first);
        m.write8(army::layout::menu_inhibit,0);
        for (unsigned p=0;p<4;++p) {
            m.write32(camera(p)+0x64,1);
            m.write32(camera(p)+0xdc,army::layout::follow_camera);
            m.write32(camera(p)+0xa4,angles(p));
            m.write32(angles(p)-0x18+0x88,1);
            m.write32(angles(p)-0x18+0x30,6);
            dreamcomp::write_f32(m, camera(p)+0x10,10.f*(p+1));
            dreamcomp::write_f32(m, camera(p)+0xa8,10.f);
            dreamcomp::write_f32(m, angles(p)+4,10.f*(p+1));
        }
        extension->on_start(sys);
    };
    const std::array<std::array<bool,4>,4> modes{{
        {{false,false,false,false}}, {{true,true,true,true}},
        {{true,false,true,true}}, {{false,true,false,false}}
    }};
    for (unsigned scenario=0;scenario<modes.size();++scenario) {
        settings.set("controller_mode",scenario==1 || scenario==2 ? "modern":"classic");
        for (unsigned p=0;p<4;++p) settings.set(dreamcomp::controller_mode_key(p),"inherit");
        if (scenario==2) { settings.set("controller_mode_p2","classic");settings.set("controller_mode_p4","modern"); }
        if (scenario==3) settings.set("controller_mode_p2","modern");
        init();
        for (unsigned p=0;p<4;++p) extension->on_controller_camera_player(p,.5f,.25f,true);
        extension->on_vblank(sys);
        for (unsigned p : {3u,1u,0u,2u}) {
            dream::render::GamepadSample physical,logical;
            physical.controls[unsigned(dream::render::PadControl::RightTrigger)]=1;
            check(extension->map_controller_player(p,physical,logical)==modes[scenario][p],"each player's contextual map uses resolved mode");
            if (modes[scenario][p]) check(logical.controls[unsigned(dream::render::PadControl::X)]==1,"modern RT fires for every player");
            sys.ctx.r[4]=camera(p);
            dream::gen::dream_hook_entry_camera_update(sys.ctx,m);
            const auto yaw=dreamcomp::read_f32(m,camera(p)+0x10);
            check(std::abs(yaw-(10.f*(p+1)+(modes[scenario][p] ? .5f*180.f/59.94f:0.f)))<.001f,"only the owning modern camera turns");
            check(std::abs(yaw-dreamcomp::read_f32(m,angles(p)+4))<.001f,"actor heading stays with its camera");
            dream::gen::dream_hook_entry_camera_update(sys.ctx,m);
            check(dreamcomp::read_f32(m,camera(p)+0x10)==yaw,"second camera call cannot reuse motion");
        }
    }
    // Simulate the translated wrappers. Both substitutions must be visible to
    // the original code only, even when it hands off to another guest task.
    using C = dream::render::PadControl;
    static float observed;
    static std::uint32_t steering;
    const dream::sh4::FunctionEntry hooks[] = {
        {army::layout::camera_update, [](dream::sh4::Ctx& c, dream::Memory& mem) {
            check(!dream::gen::dream_hook_entry_camera_update(c,mem),"camera wrapper cannot recurse");
            observed=dreamcomp::read_f32(mem,mem.read32(c.r[4]+0xa4)+4);
        }},
        {army::layout::movement_heading, [](dream::sh4::Ctx& c, dream::Memory& mem) {
            check(!dream::gen::dream_hook_entry_movement_heading(c,mem),"steering wrapper cannot recurse");
            steering=mem.read32(c.r[5]+0x38);
        }}
    };
    dream::sh4::register_functions(hooks,2);
    settings.set("controller_mode","modern");
    for(unsigned p=0;p<4;++p) settings.set(dreamcomp::controller_mode_key(p),"inherit");
    init();
    extension->on_vblank(sys);
    sys.ctx.r[4]=camera(0);
    dream::gen::dream_hook_entry_camera_update(sys.ctx,m);
    dream::render::KeyboardSample keys{};
    dream::render::GamepadSample mapped{};
    keys.controls[unsigned(C::StickRight)]=1;
    check(extension->map_keyboard(keys,mapped),"Modern maps keyboard");
    check(mapped.controls[unsigned(C::StickUp)]==1 && mapped.controls[unsigned(C::RightTrigger)]==0,"D runs right without strafe");
    check(dream::gen::dream_hook_entry_camera_update(sys.ctx,m),"invoke native camera");
    check(observed==10 && std::abs(dreamcomp::read_f32(m,angles(0)+4)-100.f)<.001f,"restore side heading after orbit");
    sys.ctx.r[4]=angles(0)-0x18;sys.ctx.r[5]=0x8c600000;sys.ctx.r[6]=1;
    m.write32(sys.ctx.r[5]+0x38,0xabcdef12);
    check(dream::gen::dream_hook_entry_movement_heading(sys.ctx,m),"invoke native steering");
    check(steering==0x40004000 && m.read32(sys.ctx.r[5]+0x38)==0xabcdef12,"restore both steering samples");
    extension->on_controller_camera_player(0,1,0,true);
    extension->on_vblank(sys);
    sys.ctx.r[4]=camera(0);
    dream::gen::dream_hook_entry_camera_update(sys.ctx,m);
    check(observed>12 && observed<14 && std::abs(dreamcomp::read_f32(m,angles(0)+4)-100.f)<.001f,"look after release leaves heading alone");
    keys.controls[unsigned(C::X)]=1;
    extension->map_keyboard(keys,mapped);
    check(mapped.controls[unsigned(C::RightTrigger)]==1 && dreamcomp::read_f32(m,angles(0)+4)==observed,"firing faces view and enables strafe");
    // Apply each choice while already looking away from the character.
    for (std::string style : {"aim_view", "aim_sarge", "fire_view", "unknown"}) {
        init();
        extension->on_vblank(sys);
        sys.ctx.r[4]=camera(0);
        dream::gen::dream_hook_entry_camera_update(sys.ctx,m);
        keys={};
        keys.controls[unsigned(C::StickRight)]=1;
        extension->map_keyboard(keys,mapped);
        dream::gen::dream_hook_entry_camera_update(sys.ctx,m);
        settings.set("modern_facing",style);
        army_mouse_settings_changed(settings);
        const bool hip_aligned=style=="fire_view";
        auto heading=[&] { return dreamcomp::read_f32(m,angles(0)+4); };
        auto view=[&] { return dreamcomp::read_f32(m,camera(0)+0x10); };
        for (bool moving : {false,true}) {
            extension->on_vblank(sys);
            dream::render::GamepadSample pad{};
            pad.controls[unsigned(C::RightTrigger)]=1;
            if (moving) pad.controls[unsigned(C::StickRight)]=1;
            extension->map_controller(pad,mapped);
            dream::gen::dream_hook_entry_camera_update(sys.ctx,m);
            check(std::abs(heading()-(hip_aligned?10.f:100.f))<.001f && view()==10,"hip fire respects facing choice");
            check(mapped.controls[unsigned(C::X)]==1 && mapped.controls[unsigned(C::RightTrigger)]==(moving && hip_aligned),"strafe only with fire-to-view");
        }
        extension->on_vblank(sys);
        keys={};
        keys.aiming=true;
        keys.controls[unsigned(C::LeftTrigger)]=1;
        extension->map_keyboard(keys,mapped);
        const float expected=style=="aim_sarge"?100.f:10.f;
        check(std::abs(view()-expected)<.001f && heading()==view(),"enter aim aligns the selected side");
        m.write32(camera(0)+0x64,4);
        m.write32(camera(0)+0xdc,army::layout::aim_camera);
        extension->on_controller_camera_player(0,1,0,true);
        extension->on_vblank(sys);
        extension->map_keyboard(keys,mapped);
        dream::gen::dream_hook_entry_camera_update(sys.ctx,m);
        check(view()>expected+2 && heading()==view(),"look remains free while aiming");
    }
    // Recorded Level 1 states. The follow camera stays in mode 1 throughout.
    for (std::string style : {"aim_view","aim_sarge","fire_view"}) {
        settings.set("modern_facing",style);
        init();
        extension->on_vblank(sys);
        for (unsigned player : {1u,0u}) {
            sys.ctx.r[4]=camera(player);
            dream::gen::dream_hook_entry_camera_update(sys.ctx,m);
        }
        const auto sarge=angles(0)-0x18;
        m.write32(sarge+0x88,9);
        dream::render::GamepadSample pad{};
        pad.controls[unsigned(C::StickLeft)]=.6f;
        pad.controls[unsigned(C::StickDown)]=.8f;
        extension->map_controller(pad,mapped);
        check(mapped.controls[unsigned(C::StickUp)]==1,"equipping alone keeps 360 movement");
        const auto before=dreamcomp::read_f32(m,angles(0)+4);
        pad.controls[unsigned(C::RightTrigger)]=1;
        extension->map_controller(pad,mapped);
        check(dreamcomp::read_f32(m,angles(0)+4)==(style=="fire_view"?10.f:before),
              "first frame of marker input respects firing style");
        for (unsigned action : {23u,24u,25u}) {
            extension->on_vblank(sys);
            m.write32(sarge+0x30,action);
            dreamcomp::write_f32(m,angles(0)+4,37.f);
            pad.controls[unsigned(C::RightTrigger)]=action==25?0.f:1.f;
            extension->map_controller(pad,mapped);
            check(mapped.controls[unsigned(C::StickLeft)]==.6f && mapped.controls[unsigned(C::StickDown)]==.8f &&
                  mapped.controls[unsigned(C::StickUp)]==0 && mapped.controls[unsigned(C::RightTrigger)]==0 &&
                  mapped.controls[unsigned(C::X)]==pad.controls[unsigned(C::RightTrigger)],"marker preserves both axes and modern buttons");
            keys={};
            keys.controls[unsigned(C::StickRight)]=keys.controls[unsigned(C::StickUp)]=1;
            keys.controls[unsigned(C::X)]=pad.controls[unsigned(C::RightTrigger)];
            check(extension->map_keyboard(keys,mapped) && mapped.controls==keys.controls,"WASD passes through for marker");
            check(!dream::gen::dream_hook_entry_camera_update(sys.ctx,m) &&
                  dreamcomp::read_f32(m,angles(0)+4)==37.f,"marker follows native turn without a heading snap");
            sys.ctx.r[4]=sarge;
            check(!dream::gen::dream_hook_entry_movement_heading(sys.ctx,m),"marker skips free movement steering");
            sys.ctx.r[4]=camera(0);
            extension->map_controller_player(1,pad,mapped);
            check(mapped.controls[unsigned(C::StickUp)]==1 || mapped.controls[unsigned(C::RightTrigger)]==1,
                  "player one's marker leaves player two independent");
        }
        m.write32(sarge+0x30,6);
        extension->map_controller(pad,mapped);
        check(mapped.controls[unsigned(C::StickUp)]==1 && mapped.controls[unsigned(C::StickDown)]==0,
              "360 movement resumes after release");
    }
    settings.set("modern_facing","fire_view");
    // Mode changes, per-player release, and pause cannot leak another player's input.
    settings.set("controller_mode","modern");
    for(unsigned p=0;p<4;++p)settings.set(dreamcomp::controller_mode_key(p),"inherit");
    init();
    for(unsigned p=0;p<4;++p)extension->on_controller_camera_player(p,1,1,true);
    extension->on_controller_camera_player(1,0,0,false);
    extension->on_vblank(sys);
    sys.ctx.r[4]=camera(1);dream::gen::dream_hook_entry_camera_update(sys.ctx,m);
    check(dreamcomp::read_f32(m,camera(1)+0x10)==20,"disconnect clears only that player's motion");
    sys.ctx.r[4]=camera(2);dream::gen::dream_hook_entry_camera_update(sys.ctx,m);
    check(dreamcomp::read_f32(m,camera(2)+0x10)>30,"another player's motion survives disconnect");
    settings.set("controller_mode_p1","classic");army_mouse_settings_changed(settings);
    sys.ctx.r[4]=camera(0);dream::gen::dream_hook_entry_camera_update(sys.ctx,m);
    check(dreamcomp::read_f32(m,camera(0)+0x10)==10,"applying Classic clears accumulated motion");
    m.write8(army::layout::menu_inhibit,1);extension->on_vblank(sys);
    sys.ctx.r[4]=camera(3);dream::gen::dream_hook_entry_camera_update(sys.ctx,m);
    check(dreamcomp::read_f32(m,camera(3)+0x10)==40,"pause blocks every player's camera");
    // Persistence and fallback are exercised through the actual settings parser.
    check(settings.save(),"save override settings");
    dreamcomp::Settings loaded;loaded.load(argv[1]);
    check(!dreamcomp::controller_is_modern(loaded,0) && dreamcomp::controller_is_modern(loaded,3),"saved per-player overrides and inheritance reload");
    loaded.set("controller_mode","classic");
    check(!dreamcomp::controller_is_modern(loaded,3),"inherited mode follows main setting changes");
    loaded.set("controller_mode_p4","invalid");
    check(dreamcomp::controller_mode_override(loaded,3)=="inherit","unknown mode safely inherits main setting");
    std::puts("PASS: four-player inheritance, mappings, camera isolation, live changes, pause, release and persistence");
}
