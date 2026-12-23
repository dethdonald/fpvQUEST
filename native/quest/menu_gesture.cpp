// From kepyur (native/quest), GPL-2.0, which has it from kestrel-gnd (platform/quest), by its author.
// The hands' maths (menu_gesture.hpp).
#include "quest/menu_gesture.hpp"

namespace quest::pointer {

namespace {
V3 add(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 scale(V3 a, float k) { return {a.x * k, a.y * k, a.z * k}; }
V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
}  // namespace

V3 rotate(Q q, V3 v) {
    // v + 2 q.xyz x (q.xyz x v + w v)
    const V3 u{q.x, q.y, q.z};
    const V3 t = add(cross(u, v), scale(v, q.w));
    return add(v, scale(cross(u, t), 2));
}

}  // namespace quest::pointer
