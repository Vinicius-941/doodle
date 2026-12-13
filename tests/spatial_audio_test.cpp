#include "spatial_audio.h"

#include <cassert>
#include <cmath>

static bool near(float a, float b) { return std::abs(a - b) < 1e-5f; }

int main() {
    const auto left = spatialStereoPan(-1.0);
    assert(near(left.left, 1.41421356f) && near(left.right, 0.0f));

    const auto center = spatialStereoPan(0.0);
    assert(near(center.left, 1.0f) && near(center.right, 1.0f));
    assert(near(center.left * center.left + center.right * center.right, 2.0f));

    const auto right = spatialStereoPan(1.0);
    assert(near(right.left, 0.0f) && near(right.right, 1.41421356f));

    // Out-of-range positions remain stable instead of producing invalid gains.
    const auto clamped = spatialStereoPan(3.0);
    assert(near(clamped.left, right.left) && near(clamped.right, right.right));
}
