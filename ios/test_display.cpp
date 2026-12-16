#include "app/Display.h"
#include <cassert>

int main() {
    using army::ios::launchAspect;
    assert(launchAspect(1080, 810) == "4:3");
    assert(launchAspect(810, 1080) == "4:3");
    assert(launchAspect(2160, 1620) == "4:3");
    assert(launchAspect(1081, 810) == "4:3");
    assert(launchAspect(0, 0) == "4:3");
    assert(launchAspect(2360, 1640) == "2360:1640");
    assert(launchAspect(1640, 2360) == "2360:1640");
    assert(launchAspect(1920, 1080) == "1920:1080");
    assert(launchAspect(2556, 1179) == "2556:1179");
}
