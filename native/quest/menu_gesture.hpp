// From kepyur (native/quest), GPL-2.0, which has it from kestrel-gnd (platform/quest), by its author.
#pragma once
// The hands' joints, in types without OpenXR. A pinch is measured from them: the runtime's aim state leaves its pinch
// bits at 0 on Horizon (2026-11-16). Metres, one space for everything. The gestures: palm_menu.hpp, screen_grab.hpp.

namespace quest::pointer {

struct V3 { float x = 0, y = 0, z = 0; };
struct Q { float x = 0, y = 0, z = 0, w = 1; };
struct Pose { Q q; V3 p; };

V3 rotate(Q q, V3 v);

struct GestureHand {
    bool valid = false;
    V3 thumb_tip, index_tip;
    Pose palm;
};

}  // namespace quest::pointer
