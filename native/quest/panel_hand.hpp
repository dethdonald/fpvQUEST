#pragma once
// The settings at hand (the app's QuickPanel, low on the screen): up from when the hands take hold of the screen until
// they have been away from it for a while. A hand points at what it covers, as the wearer sees it: along the line from
// the head through where thumb and index meet. A pinch that begins on the panel is the panel's until it opens, and
// takes no hold of the screen. Pure maths: tests/quest_panel_test.cpp. Metres, seconds.
#include <cmath>

#include "quest/screen_grab.hpp"
#include "quest/view_place.hpp"

namespace quest {

// The screen as it is shown: its middle and turn, its sides (m), and its bend's radius (0: flat).
struct ShownScreen { Spot at{}; float width = 0, height = 0, radius = 0; };

// Where the line from `from` through `past` meets the screen: 0..1 across from the left and down from the top (outside
// that beside it). False: it does not meet its plane, or its bend.
inline bool pointed_at(const ShownScreen& s, pointer::V3 from, pointer::V3 past, float& u, float& v) {
    if (!(s.width > 0) || !(s.height > 0)) return false;
    const pointer::Q back{-s.at.qx, -s.at.qy, -s.at.qz, s.at.qw};
    const pointer::V3 o = pointer::rotate(back, {from.x - s.at.x, from.y - s.at.y, from.z - s.at.z});
    const pointer::V3 d = pointer::rotate(back, {past.x - from.x, past.y - from.y, past.z - from.z});
    if (s.radius <= 0) {
        if (d.z > -1e-5f || o.z <= 0) return false;
        const float t = -o.z / d.z;
        u = (o.x + d.x * t) / s.width + 0.5f;
        v = 0.5f - (o.y + d.y * t) / s.height;
        return true;
    }
    // the bend's axis stands `radius` before its middle; of the two places a line meets it, the one ahead
    const float z = o.z - s.radius, a = d.x * d.x + d.z * d.z, b = o.x * d.x + z * d.z, c = o.x * o.x + z * z - s.radius * s.radius;
    const float under = b * b - a * c;
    if (a < 1e-9f || under < 0) return false;
    const float t = (-b + std::sqrt(under)) / a;
    const float x = o.x + d.x * t, deep = -(z + d.z * t);
    if (t <= 0 || deep <= 0) return false;
    u = std::atan2(x, deep) * s.radius / s.width + 0.5f;
    v = 0.5f - (o.y + d.y * t) / s.height;
    return true;
}

class PanelHand {
  public:
    struct Rect { float left = 0, top = 0, right = 0, bottom = 0; };   // of the screen, 0..1; empty: no panel there
    struct Hand {
        bool free = false;       // tracked, and at nothing else
        float gap = 1;           // thumb tip to index tip
        bool meets = false;      // it points at the screen, at u, v
        float u = 0, v = 0;
    };
    enum class State { Off, Up, Over, Pressed };   // Up: no hand at it; Over: one points at it
    static constexpr double kStays = 7;            // up this long after a hand last had to do with it
    static constexpr float kMargin = 0.02f;        // over it, this far beside it too
    static constexpr double kSmooth = 0.05;        // a hand's tremble taken out of where it points

    // One frame. `holding`: the hands have hold of the screen. `away`: they are on the radio, or there is no telling.
    void update(const Hand (&h)[2], const Rect& on, bool holding, bool away, double t) {
        const double dt = t - last_t_;
        last_t_ = t;
        if (holding) up_ = true, used_ = t;
        if (away || !(on.right > on.left)) up_ = false;
        if (!up_) at_ = -1, pressed_ = false;
        bool over[2] = {false, false};
        for (int i = 0; i < 2; ++i) {
            if (!h[i].free) {
                // the cameras lose a hand for a frame or two: a press is not over for that
                if (t - seen_[i] > ScreenGrab::kLost) closed_[i] = true, fresh_[i] = true;
                continue;
            }
            seen_[i] = t;
            const bool was = closed_[i];
            closed_[i] = h[i].gap < (was ? ScreenGrab::kPinchOut : ScreenGrab::kPinchIn);
            if (!closed_[i]) fresh_[i] = false;    // (a hand that turns up pinched has to open first)
            over[i] = h[i].meets && h[i].u > on.left - kMargin && h[i].u < on.right + kMargin && h[i].v > on.top - kMargin &&
                      h[i].v < on.bottom + kMargin;
            if (up_ && !holding && !pressed_ && over[i] && closed_[i] && !was && !fresh_[i]) take(i, h[i]), pressed_ = true;
        }
        if (up_ && !holding) {
            if (pressed_ && ((h[at_].free && !closed_[at_]) || t - seen_[at_] > ScreenGrab::kLost)) pressed_ = false;
            if (!pressed_ && at_ >= 0 && !over[at_] && (h[at_].free || t - seen_[at_] > ScreenGrab::kLost)) at_ = -1;
            for (int i = 0; i < 2 && at_ < 0; ++i)
                if (over[i]) take(i, h[i]);
            if (at_ >= 0) {
                used_ = t;
                if (h[at_].free && h[at_].meets) {
                    const float k = float(dt > 0 ? dt / (dt + kSmooth) : 0);
                    u_ += (h[at_].u - u_) * k, v_ += (h[at_].v - v_) * k;
                }
            }
            if (t - used_ > kStays) up_ = false, at_ = -1, pressed_ = false;
        } else {
            at_ = -1, pressed_ = false;
        }
    }
    void close() { up_ = false, at_ = -1, pressed_ = false; }
    // The hand is the panel's: no hold on the screen.
    bool has(int hand) const { return at_ == hand; }
    State state() const { return !up_ ? State::Off : at_ < 0 ? State::Up : pressed_ ? State::Pressed : State::Over; }
    float u() const { return u_; }
    float v() const { return v_; }

  private:
    void take(int i, const Hand& h) {
        if (at_ != i) u_ = h.u, v_ = h.v;
        at_ = i;
    }
    bool up_ = false, pressed_ = false;
    int at_ = -1;                // the hand at it
    bool closed_[2] = {true, true}, fresh_[2] = {true, true};
    double seen_[2] = {-1, -1}, used_ = 0, last_t_ = 0;
    float u_ = 0, v_ = 0;
};

}  // namespace quest
