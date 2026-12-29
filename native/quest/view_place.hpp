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

// The screen's middle `distance_m` off, `yaw` to the left and `pitch` up of straight ahead (radians), and its turn as a
// quaternion: level, and facing back at where it is seen from.
struct Spot { float x, y, z, qx, qy, qz, qw; };

inline Spot spot(float yaw, float pitch, float distance_m) {
    const float cp = std::cos(pitch), sy = std::sin(yaw / 2), cy = std::cos(yaw / 2), sx = std::sin(pitch / 2), cx = std::cos(pitch / 2);
    return {-std::sin(yaw) * cp * distance_m, std::sin(pitch) * distance_m, -std::cos(yaw) * cp * distance_m,
            cy * sx, sy * cx, -sy * sx, cy * cx};
}

// The same about a pinned screen's anchor.
inline Spot placed(const Anchor& a, float distance_m, float yaw = 0, float pitch = 0) {
    Spot s = spot(a.yaw + yaw, pitch, distance_m);
    s.x += a.x, s.y += a.y, s.z += a.z;
    return s;
}

// `s` moved in its own plane, `right` and `up`, and `back` out of it toward where it is seen from (m).
inline Spot moved(Spot s, float right, float up, float back) {
    // the axes the quaternion turns x, y and z to
    const float x = s.qx, y = s.qy, z = s.qz, w = s.qw;
    s.x += right * (1 - 2 * (y * y + z * z)) + up * 2 * (x * y - w * z) + back * 2 * (x * z + w * y);
    s.y += right * 2 * (x * y + w * z) + up * (1 - 2 * (x * x + z * z)) + back * 2 * (y * z - w * x);
    s.z += right * 2 * (x * z - w * y) + up * 2 * (y * z + w * x) + back * (1 - 2 * (x * x + y * y));
    return s;
}

// `s`, given in the axes of a head at `x`, `y`, `z` turned by the quaternion `q`, in the space the head is in.
inline Spot seen_from(const Spot& s, float x, float y, float z, float qx, float qy, float qz, float qw) {
    const float tx = 2 * (qy * s.z - qz * s.y), ty = 2 * (qz * s.x - qx * s.z), tz = 2 * (qx * s.y - qy * s.x);
    return {x + s.x + qw * tx + qy * tz - qz * ty, y + s.y + qw * ty + qz * tx - qx * tz, z + s.z + qw * tz + qx * ty - qy * tx,
            qw * s.qx + qx * s.qw + qy * s.qz - qz * s.qy, qw * s.qy - qx * s.qz + qy * s.qw + qz * s.qx,
            qw * s.qz + qx * s.qy - qy * s.qx + qz * s.qw, qw * s.qw - qx * s.qx - qy * s.qy - qz * s.qz};
}

// A screen bent about an upright axis: `curve` 0 is flat, 1 bent round the viewer, every part of it as far as its
// middle. As wide along the bend as the flat one. Under kFlat there is no telling it from flat, and it is.
constexpr float kFlat = 0.03f;
struct Bend { float radius, angle; };
inline Bend bend(float curve, float width, float distance_m) {
    const float radius = distance_m / std::fmin(curve, 1.f);
    return {radius, width / radius};
}

}  // namespace quest
