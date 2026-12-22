#pragma once
// Where the headset's screen is and how large: plain arithmetic, no OpenXR (tests/quest_view_test.cpp).
#include <cmath>

namespace quest {

// How wide (m) a flat screen `distance_m` away has to be to take `size_deg` of the view.
inline float screen_width(float size_deg, float distance_m) {
    return 2 * distance_m * std::tan(size_deg * 3.14159265f / 360);
}

// Where a pinned screen was put: the head's place (m), and which way it looked, turned about the upright axis alone, so
// that the screen stands upright at the height of the eyes however the head was tilted.
struct Anchor { float x = 0, y = 0, z = 0, yaw = 0; };

inline Anchor anchor_of(float x, float y, float z, float qx, float qy, float qz, float qw) {
    // the way the head looks: (0, 0, -1) turned by the quaternion, its shadow on the floor
    const float fx = -2 * (qx * qz + qw * qy), fz = -(1 - 2 * (qx * qx + qy * qy));
    return {x, y, z, std::atan2(-fx, -fz)};
}

// The screen's middle, and its turn as a quaternion about y (0, qy, 0, qw), facing back at the anchor.
struct Placed { float x, y, z, qy, qw; };

inline Placed placed(const Anchor& a, float distance_m) {
    return {a.x - std::sin(a.yaw) * distance_m, a.y, a.z - std::cos(a.yaw) * distance_m, std::sin(a.yaw / 2), std::cos(a.yaw / 2)};
}

}  // namespace quest
