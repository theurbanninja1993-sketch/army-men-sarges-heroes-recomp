#include "app/Display.h"
#include <cassert>
int main() {
    using army::ios::displayAspect;
    for (auto size : {810, 1620}) {
        assert(displayAspect(size * 4 / 3, size) == 4.f/3.f);
        assert(displayAspect(size, size * 4 / 3) == 4.f/3.f);
    }
    assert(displayAspect(0, 0) == 4.f/3.f);
    assert(displayAspect(2360, 1640) == 2360.f/1640.f);
    assert(displayAspect(1640, 2360) == 2360.f/1640.f);
    assert(displayAspect(1920, 1080) == 16.f/9.f);
    assert(displayAspect(2556, 1179) == 16.f/9.f);
}
