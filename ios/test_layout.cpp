#include "app/PadLayout.h"
#include <cassert>

int main() {
    using namespace army::ios;
    using army::mobile::touch;
    using C = dream::render::PadControl;
    PadLayout pad;
    assert(PadLayout::key(true,1080,810) == "touch_layout_modern_compact");
    assert(PadLayout::key(false,844,390) == "touch_layout_classic_wide");
    for (auto [w,h] : {std::pair{1080.f,810.f}, {760.f,350.f}, {568.f,320.f}, {1180.f,820.f}}) {
        for (bool modern : {false,true}) for (int size : {80,100,115}) {
            pad.configure(w,h,true,modern,size,"default");
            assert(pad.zones.size() == (modern ? 12 : 10));
            for (auto& z : pad.zones) {
                assert(z.x >= z.r && z.x <= w-z.r && z.y >= z.r && z.y <= h-z.r);
                assert(pad.hit(z.x,z.y) == &z);
                assert(pad.commit(z));
            }
        }
    }
    pad.configure(1080,810,false,true,100,"junk|0,nan,1|22,1,1");
    assert(pad.zones.size() == 1 && pad.zones.front().id == Gear && pad.encode() == "default");
    pad.configure(1080,810,true,true,100,"default");
    auto& gear = pad.zones.front();
    assert(!pad.hit(540,405));
    pad.place(gear,540,405);
    assert(pad.commit(gear));
    auto code = pad.encode();
    pad.place(gear,pad.zones[1].x,pad.zones[1].y);
    assert(!pad.commit(gear) && pad.encode() == code);
    pad.configure(800,600,true,true,100,code);
    assert(pad.hit(400,300)->id == Gear);
    for (auto& z : pad.zones) {
        if (z.id == Move || z.id == Look || z.id == Cross || z.id == 10) {
            z.owner = 1;
            assert(!pad.hit(z.x,z.y));
            z.axis(z.x + (z.id == Move ? 2*z.r : 0), z.y - (z.id == Move ? 0 : 2*z.r));
        }
    }
    pad.send();
    auto s = touch.poll();
    assert(s.active && s.ry == -1 && !s.pad.right_bumper);
    for (C c : {C::Up, C::StickRight, C::RightTrigger}) assert(s.pad.controls[(unsigned)c] == 1);
    for (auto& z : pad.zones) if (z.id == 11) z.owner = 2;
    pad.send();
    assert(touch.poll().pad.right_bumper);
    for (auto& z : pad.zones) if (z.id == 11) z.owner = 0;
    pad.send();
    assert(!touch.poll().pad.right_bumper);
    pad.clear();
    assert(!touch.poll().active);
    std::puts("iOS touch layout, editing and simultaneous inputs passed");
}
