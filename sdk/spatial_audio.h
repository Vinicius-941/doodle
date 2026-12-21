// Portable equal-power stereo panning helper for world-space audio sources.
#pragma once

#include <algorithm>
#include <cmath>

struct SpatialStereoPan {
    float left;
    float right;
};

// side is the source direction projected onto the listener's right vector:
// -1 = fully left, 0 = centered, +1 = fully right.
inline SpatialStereoPan spatialStereoPan(double side) {
    constexpr double quarterPi = 0.78539816339744830962;
    const double bounded = std::clamp(side, -1.0, 1.0);
    constexpr double centerPreservingGain = 1.4142135623730950488;
    return {
        static_cast<float>(std::cos((bounded + 1.0) * quarterPi) * centerPreservingGain),
        static_cast<float>(std::sin((bounded + 1.0) * quarterPi) * centerPreservingGain),
    };
}
