#pragma once
// Whether the hands are on the drone's radio. Its sticks are pinched for minutes on end, and no pinch there is meant for
// the app. The headset does not see the radio, so it goes by how one is held: both hands under the eyes, side by side as
// far apart as a radio is wide, level with each other, and still. With a stick between thumb and finger (a pinch grip) in
// either, that is a radio at once, before any gesture can begin. A hand is free again once it has left its place
// there, so a pilot can take one off the radio for a gesture; put back, it is the radio's again.
// Pure maths: tests/quest_palm_test.cpp. Metres from the head, the room's axes.
#include <cmath>

#include "quest/screen_grab.hpp"

namespace quest {

class RadioHold {
  public:
    static constexpr float kUnder = 0.18f;                  // both this far under the eyes or more
    static constexpr float kApartMin = 0.07f, kApartMax = 0.34f;
    static constexpr float kLevel = 0.08f;                  // one no higher or farther than the other than this
    static constexpr float kStill = 0.04f;                  // each within this of where it was ...
    static constexpr double kFor = 1.0;                     // ... for this long
    // A pinch grip: the tips are a stick's thickness apart and more, on either side of what counts as a pinch.
    static constexpr float kStick = 0.045f;
    static constexpr double kForPinched = 0.05;             // (ScreenGrab::kHold is 0.2)
    static constexpr float kLeft = 0.13f;                   // this far from its place, a hand has left the radio
    // ... or this far, open and turned to the eyes: a radio at the chest is not far under where a palm is looked at.
    static constexpr float kLeftOpen = 0.07f;
    static constexpr double kGone = 1.0;                    // both off it for this long: it was put down

    // One frame. `holding`: the screen is in the hands. `palm`: the left is at the palm's menu, which the right has no
    // pinch in: with one there, the left's is on a stick too.
    void update(const ScreenGrab::Hand (&h)[2], bool holding, bool palm, double t) {
        bool any_on = false;
        for (int i = 0; i < 2; ++i) {
            if (!h[i].valid) continue;   // out of sight, as on a radio while the pilot looks ahead: as it was
            const float off = held_ ? far(h[i].in_room, at_[i]) : 0;
            // back on it nearer than where it left: a hand at the edge does not flicker between the two
            const bool shown = i == 0 && h[i].gap > kStick && h[i].to_eyes >= ScreenGrab::kPalmAway;
            if (palm && i == 0 && !on_[i]) continue;   // at the palm's menu: not taken from it for sliding past its place
            on_[i] = held_ && off < (on_[i] ? (shown ? kLeftOpen : kLeft) : kLeft / 2);
            if (on_[i]) follow(at_[i], h[i].in_room);
        }
        any_on = held_ && (on_[0] || on_[1]);
        if (any_on || !held_) off_since_ = t;
        else if (t - off_since_ >= kGone) held_ = false, since_ = -1;

        const bool stick[2] = {h[0].gap < kStick, h[1].gap < kStick};
        // (one hand known to be on the radio and the other at the palm's menu: just that, however near they are)
        const bool like = !holding && (!palm || (!held_ && stick[0] && stick[1])) && h[0].valid && h[1].valid && grip(h[0].in_room, h[1].in_room);
        if (!like) { since_ = -1; return; }
        if (since_ < 0 || far(h[0].in_room, from_[0]) > kStill || far(h[1].in_room, from_[1]) > kStill) {
            since_ = t;
            from_[0] = h[0].in_room, from_[1] = h[1].in_room;
        } else if (t - since_ >= (stick[0] || stick[1] ? kForPinched : kFor) && !(held_ && on_[0] && on_[1])) {
            held_ = on_[0] = on_[1] = true;
            at_[0] = h[0].in_room, at_[1] = h[1].in_room;
            off_since_ = t;
        }
    }
    bool on(int hand) const { return held_ && on_[hand]; }
    bool held() const { return held_ && (on_[0] || on_[1]); }

  private:
    static float far(pointer::V3 a, pointer::V3 b) {
        return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
    }
    static void follow(pointer::V3& a, pointer::V3 b) {   // slowly: a radio drifts, a hand leaving it does not take it along
        constexpr float k = 0.01f;
        a = {a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k, a.z + (b.z - a.z) * k};
    }
    static bool grip(pointer::V3 a, pointer::V3 b) {
        const float side = std::hypot(a.x - b.x, a.z - b.z);
        const float reach_a = std::hypot(a.x, a.z), reach_b = std::hypot(b.x, b.z);
        return a.y < -kUnder && b.y < -kUnder && side > kApartMin && side < kApartMax && std::fabs(a.y - b.y) < kLevel &&
               std::fabs(reach_a - reach_b) < kLevel;
    }
    bool held_ = false, on_[2] = {false, false};
    pointer::V3 at_[2], from_[2];
    double since_ = -1, off_since_ = 0;
};

}  // namespace quest
