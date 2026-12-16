#pragma once

#include <algorithm>
#include <string>

namespace army::ios {
// The app supports both landscape orientations. UIKit can still report
// portrait bounds during a transition, so use the long axis for width.
inline std::string launchAspect(int width, int height) {
    if (width <= 0 || height <= 0)
        return "4:3";
    const int w = std::max(width, height);
    const int h = std::min(width, height);
    // Dreamcomp treats only the literal "4:3" as original. A near-4:3
    // numeric ratio otherwise falls back to Expanded's 16:9 default.
    if (static_cast<float>(w) / h <= 4.0f / 3.0f + 0.01f)
        return "4:3";
    // Dreamcomp applies the port's 16:9 limit to wider displays.
    return std::to_string(w) + ":" + std::to_string(h);
}
} // namespace army::ios
