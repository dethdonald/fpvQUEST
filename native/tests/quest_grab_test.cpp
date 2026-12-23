// Moving and resizing the headset's screen by hand (quest/screen_grab.hpp).
#include "quest/screen_grab.hpp"
#include "quest/view_place.hpp"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <initializer_list>

using namespace quest;
using Mode = ScreenGrab::Mode;
using Hand = ScreenGrab::Hand;

static bool near(float a, float b, float e = 0.01f) { return std::fabs(a - b) < e; }

struct Rig {
    ScreenGrab grab;
    Hand h[2];
    bool pinned = false, allowed = true;
    double t = 0;
    Placement at;
    Mode run(double seconds) {
        Mode m = Mode::None;
        for (int i = 0; i < int(seconds * 90 + 0.5); ++i) m = grab.update(h, pinned, allowed, t += 1 / 90.0, at);
        return m;
    }
    // a hand at x, y, z before a level head, its palm to the screen
    void put(int i, float x, float y, float z, bool pinch) {
        h[i].valid = true;
        h[i].gap = pinch ? 0.01f : 0.06f;
        h[i].in_view = h[i].in_room = {x, y, z};
        h[i].to_eyes = -0.5f;
    }
};

static void one_hand_moves() {
    Rig r;
    r.put(1, 0.1f, -0.1f, -0.4f, false);
    assert(r.run(0.2) == Mode::None);
    r.put(1, 0.1f, -0.1f, -0.4f, true);
    assert(r.run(0.1) == Mode::None);   // a passing pinch
    assert(r.run(0.3) == Mode::Move);
    assert(near(r.at.yaw, 0) && near(r.at.distance_m, 1.2f));   // taking hold moves nothing
    // the same reach, 15 degrees to the left
    const float a = 0.2618f;
    r.put(1, 0.1f * std::cos(a) - 0.4f * std::sin(a), -0.1f, -0.4f * std::cos(a) - 0.1f * std::sin(a), true);
    assert(r.run(0.6) == Mode::Move);
    assert(near(r.at.yaw, a) && near(r.at.pitch, 0) && near(r.at.distance_m, 1.2f) && near(r.at.size_deg, 55, 0.1f));
    r.h[1].gap = 0.06f;
    const Placement p = r.at;
    assert(r.run(0.5) == Mode::None && r.at.yaw == p.yaw);   // let go: it stays
}

static void pushed_away_it_looks_smaller() {
    Rig r;
    r.put(0, 0, 0, -0.3f, false), r.run(0.1), r.put(0, 0, 0, -0.3f, true), r.run(0.3);
    r.put(0, 0, 0, -0.45f, true), r.run(0.8);
    assert(r.at.distance_m > 1.6f && r.at.size_deg < 45);
    assert(near(screen_width(r.at.size_deg, r.at.distance_m), screen_width(55, 1.2f), 0.02f));   // the same thing
}

static void two_hands_resize() {
    Rig r;
    for (int i : {0, 1}) r.put(i, i ? 0.1f : -0.1f, -0.05f, -0.4f, false);
    r.run(0.1);
    for (int i : {0, 1}) r.put(i, i ? 0.1f : -0.1f, -0.05f, -0.4f, true);
    assert(r.run(0.4) == Mode::Resize && near(r.at.size_deg, 55, 0.1f));
    for (int i : {0, 1}) r.put(i, i ? 0.15f : -0.15f, -0.05f, -0.4f, true);
    r.run(0.6);
    assert(near(screen_width(r.at.size_deg, 1), 1.5f * screen_width(55, 1), 0.01f));
    assert(near(r.at.distance_m, 1.2f) && r.at.yaw == 0);
    for (int i : {0, 1}) r.put(i, i ? 0.9f : -0.9f, -0.05f, -0.4f, true);
    r.run(1);
    assert(r.at.size_deg <= kSizeMax && near(r.at.size_deg, kSizeMax, 0.1f));
    for (int i : {0, 1}) r.put(i, i ? 0.01f : -0.01f, -0.05f, -0.4f, true);
    r.run(1);
    assert(r.at.size_deg >= kSizeMin && r.at.size_deg < 30);
    // one hand lets go: the other, still pinched, does not drag the screen off
    r.h[0].gap = 0.06f;
    const Placement p = r.at;
    r.put(1, 0.3f, 0.2f, -0.4f, true);
    assert(r.run(0.6) == Mode::None && r.at.yaw == p.yaw && r.at.size_deg == p.size_deg);
}

static void second_hand_joins_a_move() {
    Rig r;
    for (int i : {0, 1}) r.put(i, i ? 0.1f : -0.1f, 0, -0.4f, false);
    r.run(0.1);
    r.put(1, 0.1f, 0, -0.4f, true);
    assert(r.run(0.3) == Mode::Move);
    r.put(0, -0.1f, 0, -0.4f, true);
    assert(r.run(0.3) == Mode::Resize);
}

// A transmitter at the belly, its sticks pinched, the head looking straight down at it: in the middle of the view.
static void sticks_are_left_alone() {
    Rig r;
    for (bool pinch : {false, true, false, true})
        for (int i = 0; i < 2; ++i) {
            r.put(i, i ? 0.08f : -0.08f, 0, -0.5f, pinch);
            r.h[i].in_room = {i ? 0.08f : -0.08f, -0.42f, -0.27f};
            if (i) assert(r.run(3) == Mode::None);
        }
    // ... nor does a pinch begun there take hold when the hands come up
    for (int i : {0, 1}) r.put(i, i ? 0.1f : -0.1f, 0, -0.4f, true);
    assert(r.run(1) == Mode::None);
    assert(r.at.size_deg == 55 && r.at.yaw == 0);
}

static void what_takes_no_hold() {
    Rig r;   // a hand that turns up pinched
    r.put(1, 0, 0, -0.4f, true);
    assert(r.run(1) == Mode::None);
    r = {};  // the menu's gesture: the palm to the eyes
    r.put(0, 0, 0, -0.4f, false), r.run(0.1), r.put(0, 0, 0, -0.4f, true), r.h[0].to_eyes = 0.8f;
    assert(r.run(1) == Mode::None);
    r = {};  // off to the side
    r.put(1, 0.5f, 0, -0.2f, false), r.run(0.1), r.put(1, 0.5f, 0, -0.2f, true);
    assert(r.run(1) == Mode::None);
    r = {};  // switched off, and still held when it is switched on
    r.allowed = false;
    r.put(1, 0, 0, -0.4f, false), r.run(0.1), r.put(1, 0, 0, -0.4f, true);
    assert(r.run(1) == Mode::None);
    r.allowed = true;
    assert(r.run(1) == Mode::None);
    r = {};  // a hand lost in the middle of a move
    r.put(1, 0, 0, -0.4f, false), r.run(0.1), r.put(1, 0, 0, -0.4f, true);
    assert(r.run(0.5) == Mode::Move);
    r.h[1].valid = false;
    assert(r.run(0.1) == Mode::Move);   // ... for a moment: still held
    r.h[1].valid = true;
    assert(r.run(0.1) == Mode::Move);
    r.h[1].valid = false;
    assert(r.run(0.2) == Mode::None);
    r.put(1, 0.3f, 0, -0.4f, true);
    assert(r.run(1) == Mode::None && near(r.at.yaw, 0));
}

static void cues() {
    using Cue = ScreenGrab::Cue;
    Rig r;
    r.put(1, 0.1f, -0.1f, -0.4f, false);
    r.run(0.1);
    assert(r.grab.cue() == Cue::None);     // a hand on its way past
    r.run(0.4);
    assert(r.grab.cue() == Cue::Raised);
    r.put(1, 0.1f, -0.1f, -0.4f, true);
    r.run(0.05);
    assert(r.grab.cue() == Cue::Pinched);
    assert(r.run(0.3) == Mode::Move && r.grab.cue() == Cue::None);
    r = {};
    r.put(1, 0.1f, -0.5f, -0.3f, false);   // in the lap
    r.run(1);
    assert(r.grab.cue() == Cue::None);
}

static void near_the_middle_is_the_middle() {
    Rig r;
    r.at.yaw = 0.2f;
    r.put(1, 0, 0, -0.4f, false), r.run(0.1), r.put(1, 0, 0, -0.4f, true), r.run(0.3);
    r.put(1, 0.4f * std::sin(0.18f), 0, -0.4f * std::cos(0.18f), true), r.run(1);
    assert(near(r.at.yaw, 0, 0.001f));
}

static void limits() {
    Placement p{10, 9, 3, 2};
    p = held_to(p, true);
    assert(p.size_deg == kSizeMin && p.distance_m == kDistanceMax && p.yaw == kYawAhead && p.pitch == kPitchAhead);
    p = held_to({55, 1, 3, -2}, false);
    assert(near(p.yaw, 3) && p.pitch == -kPitchRoom);
    // pinned, it follows a hand right round behind and over the seam at 180 degrees
    Rig r;
    r.pinned = true;
    r.at.yaw = 3;
    r.put(1, 0, 0, -0.4f, false), r.run(0.1), r.put(1, 0, 0, -0.4f, true), r.run(0.3);
    r.h[1].in_room = {-0.4f * std::sin(0.4f), 0, -0.4f * std::cos(0.4f)};
    r.run(0.6);
    assert(near(r.at.yaw, 3.4f - 6.2832f));
}

// The screen's place: at its distance, facing back at where it is seen from.
static void placed_facing() {
    for (float yaw : {0.f, 0.5f, -2.f})
        for (float pitch : {0.f, 0.4f, -0.9f}) {
            const Spot s = spot(yaw, pitch, 2);
            assert(near(std::sqrt(s.x * s.x + s.y * s.y + s.z * s.z), 2));
            const pointer::V3 n = pointer::rotate({s.qx, s.qy, s.qz, s.qw}, {0, 0, 1});
            assert(near(n.x, -s.x / 2) && near(n.y, -s.y / 2) && near(n.z, -s.z / 2));
            const pointer::V3 side = pointer::rotate({s.qx, s.qy, s.qz, s.qw}, {1, 0, 0});
            assert(near(side.y, 0));   // level
        }
    assert(spot(0.3f, 0, 1).x < 0 && spot(0, 0.3f, 1).y > 0);   // + is left, + is up
}

int main() {
    one_hand_moves();
    pushed_away_it_looks_smaller();
    two_hands_resize();
    second_hand_joins_a_move();
    sticks_are_left_alone();
    what_takes_no_hold();
    cues();
    near_the_middle_is_the_middle();
    limits();
    placed_facing();
    std::puts("quest grab: ok");
}
