#pragma once
#include <algorithm>
namespace army::ios {
// A transition can temporarily report portrait bounds on a landscape device.
inline float displayAspect(int width, int height) {
    if (width <= 0 || height <= 0) return 4.f/3.f;
    return std::clamp(static_cast<float>(std::max(width, height)) / std::min(width, height),
                      4.f/3.f, 16.f/9.f);
}
}
