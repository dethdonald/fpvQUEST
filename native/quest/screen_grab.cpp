// Taking hold of the headset's screen with the hands (screen_grab.hpp).
#include "quest/screen_grab.hpp"

#include <algorithm>
#include <cmath>

#include "quest/view_place.hpp"

namespace quest {

namespace {
constexpr float kPi = 3.14159265f;
constexpr float kSettle = 0.05f;      // s: how fast the screen follows, enough to take the tremble out of a hand
constexpr float kReachSlack = 0.08f;  // a hand moved sideways swings on its arm: that much of a change of reach is none
constexpr float kReachGain = 1.5f;    // an arm's few tenths of a metre have to cover half a metre to five
constexpr float kApartMin = 0.05f;

float length(pointer::V3 v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }
float yaw_of(pointer::V3 v) { return std::atan2(-v.x, -v.z); }
float pitch_of(pointer::V3 v) { return std::atan2(v.y, std::sqrt(v.x * v.x + v.z * v.z)); }
float turn(float a) { return std::remainder(a, 2 * kPi); }
float apart(const ScreenGrab::Hand (&h)[2]) {
    return std::max(kApartMin, length({h[0].in_view.x - h[1].in_view.x, h[0].in_view.y - h[1].in_view.y,
                                       h[0].in_view.z - h[1].in_view.z}));
}
float degrees_for(float width, float distance) { return 360 / kPi * std::atan(width / (2 * distance)); }
}  // namespace

Placement held_to(Placement p, bool ahead) {
    const float y = ahead ? kYawAhead : kPi, u = ahead ? kPitchAhead : kPitchRoom;
    p.size_deg = std::clamp(p.size_deg, kSizeMin, kSizeMax);
    p.distance_m = std::clamp(p.distance_m, kDistanceMin, kDistanceMax);
    p.yaw = std::clamp(turn(p.yaw), -y, y);
    p.pitch = std::clamp(p.pitch, -u, u);
    return p;
}

void ScreenGrab::begin(Mode m, const Hand (&hands)[2], int hand, bool pinned, const Placement& at) {
    mode_ = m;
    hand_ = hand;
    pinned_ = pinned;
    from_ = to_ = at;
    const pointer::V3 v = pinned ? hands[hand].in_room : hands[hand].in_view;
    yaw0_ = yaw_of(v);
    pitch0_ = pitch_of(v);
    reach0_ = std::max(0.1f, length(v));
    apart0_ = apart(hands);
}

bool ScreenGrab::meant(const Hand& h) {
    const float reach = length(h.in_view);
    return reach > kNearest && -h.in_view.z > kInView * reach && h.in_room.y > -kLowest && h.to_eyes < kPalmAway;
}

ScreenGrab::Mode ScreenGrab::update(const Hand (&seen)[2], bool pinned, bool allowed, double t, Placement& at) {
    const float dt = std::clamp(float(t - last_), 0.f, 0.1f);
    last_ = t;
    cue_ = Cue::None;
    Hand hands[2];
    for (int i = 0; i < 2; ++i) {
        if (seen[i].valid) last_seen_[i] = seen[i], seen_t_[i] = t;
        else if (seen[i].barred) seen_t_[i] = -1;
        hands[i] = seen[i];
        if (!seen[i].valid && seen_t_[i] >= 0 && t - seen_t_[i] < kLost) hands[i] = last_seen_[i];   // lost for a moment
    }
    for (int i = 0; i < 2; ++i) {
        const Hand& h = hands[i];
        Pinch& p = pinch_[i];
        if (!h.valid) {
            p = {};
            continue;
        }
        const bool was = p.closed;
        p.closed = h.gap < (was ? kPinchOut : kPinchIn);
        if (!p.closed) {
            p.seen_open = true;
            p.ready = false;
            if (!meant(h)) p.raised = -1;
            else if (p.raised < 0) p.raised = t;
        } else if (!was && p.seen_open) {   // just closed: where, says whether it is meant for the screen
            p.ready = meant(h);
            p.since = t;
        }
    }
    const bool held[2] = {pinch_[0].closed && pinch_[0].ready, pinch_[1].closed && pinch_[1].ready};
    if (!allowed) {   // and nothing starts by itself when it is allowed again
        pinch_[0].ready = pinch_[1].ready = false;
        return mode_ = Mode::None;
    }
    if (!held[0] && !held[1]) spent_ = false;

    if (mode_ == Mode::Move && (!held[hand_] || pinned != pinned_)) mode_ = Mode::None, spent_ = true;
    if (mode_ == Mode::Resize && !(held[0] && held[1])) mode_ = Mode::None, spent_ = true;
    if (!spent_ && mode_ != Mode::Resize) {
        const auto long_enough = [&](int i) { return held[i] && t - pinch_[i].since >= kHold; };
        if (long_enough(0) && long_enough(1)) begin(Mode::Resize, hands, 0, pinned, at);   // also out of a move
        else if (mode_ == Mode::None && held[0] != held[1] && long_enough(held[0] ? 0 : 1))
            begin(Mode::Move, hands, held[0] ? 0 : 1, pinned, at);
    }
    if (mode_ == Mode::None) {
        for (const Pinch& p : pinch_) {
            if (p.closed && p.ready && !spent_ && t - p.since >= 0.07) cue_ = Cue::Pinched;
            else if (!p.closed && p.raised >= 0 && t - p.raised >= kRaised && cue_ == Cue::None) cue_ = Cue::Raised;
        }
        return mode_;
    }

    // Moved or resized as a thing in the room is: its width in metres is its own, and farther off it looks smaller.
    const float width = screen_width(from_.size_deg, from_.distance_m);
    to_ = from_;
    if (mode_ == Mode::Resize) {
        to_.size_deg = degrees_for(width * apart(hands) / apart0_, from_.distance_m);
    } else {
        const pointer::V3 v = pinned ? hands[hand_].in_room : hands[hand_].in_view;
        to_.yaw = from_.yaw + turn(yaw_of(v) - yaw0_);
        to_.pitch = from_.pitch + pitch_of(v) - pitch0_;
        float reach = std::log(std::max(0.1f, length(v)) / reach0_);
        reach = std::copysign(std::max(0.f, std::fabs(reach) - kReachSlack), reach);
        to_.distance_m = std::clamp(from_.distance_m * std::exp(kReachGain * reach), kDistanceMin, kDistanceMax);
        to_.size_deg = degrees_for(width, to_.distance_m);
    }
    if (mode_ == Mode::Move && !pinned && std::fabs(to_.yaw) < kSnap && std::fabs(to_.pitch) < kSnap) to_.yaw = to_.pitch = 0;
    to_ = held_to(to_, !pinned);
    const float k = 1 - std::exp(-dt / kSettle);
    at.size_deg += (to_.size_deg - at.size_deg) * k;
    at.distance_m += (to_.distance_m - at.distance_m) * k;
    at.yaw = turn(at.yaw + turn(to_.yaw - at.yaw) * k);
    at.pitch += (to_.pitch - at.pitch) * k;
    return mode_;
}

}  // namespace quest
