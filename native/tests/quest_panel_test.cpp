// The settings at hand (quest/panel_hand.hpp): where a hand points on the screen, and whose a pinch is.
#include "quest/panel_hand.hpp"

#include <cassert>
#include <cstdio>
#include <initializer_list>

using namespace quest;
using P = PanelHand;
using S = P::State;

namespace {
bool near(float a, float b, float by = 1e-3f) { return std::fabs(a - b) < by; }

void pointing() {
    const float w = 1.2f, h = 0.7f;
    float u, v;
    for (float yaw : {0.f, 0.4f, -2.f})
        for (float pitch : {0.f, -0.3f})
            for (float curve : {0.f, 0.5f, 1.f}) {
                ShownScreen s{spot(yaw, pitch, 1.4f), w, h, 0};
                if (curve > 0) s.radius = bend(curve, w, 1.4f).radius;
                assert(pointed_at(s, {}, {s.at.x * 0.3f, s.at.y * 0.3f, s.at.z * 0.3f}, u, v) && near(u, 0.5f) && near(v, 0.5f));
                // a place on it, right of the middle and low: what the eye sees there is what is pointed at
                const float du = 0.3f, dv = 0.35f, along = du * w;
                Spot q = s.at;
                if (s.radius > 0) {
                    const float a = along / s.radius;
                    q = moved(q, s.radius * std::sin(a), -dv * h, s.radius * (1 - std::cos(a)));
                } else {
                    q = moved(q, along, -dv * h, 0);
                }
                const pointer::V3 eye{0.05f, 0.02f, -0.03f};
                const pointer::V3 hand{eye.x + (q.x - eye.x) * 0.4f, eye.y + (q.y - eye.y) * 0.4f, eye.z + (q.z - eye.z) * 0.4f};
                assert(pointed_at(s, eye, hand, u, v) && near(u, 0.5f + du) && near(v, 0.5f + dv));
                assert(!pointed_at(s, {}, {-s.at.x, -s.at.y, -s.at.z}, u, v));   // away from it
            }
    assert(!pointed_at({}, {}, {0, 0, -1}, u, v));
}

struct Run {
    P p;
    double t = 10;
    P::Rect on{0.1f, 0.7f, 0.9f, 0.97f};
    P::Hand h[2];
    bool holding = false, away = false;
    S go(double s) {
        for (const double end = t + s; t < end; t += 1. / 72) p.update(h, on, holding, away, t);
        return p.state();
    }
};
P::Hand at(float u, float v, float gap = 0.08f) { return {true, gap, true, u, v}; }

void taking() {
    Run r;
    r.h[1] = at(0.5f, 0.8f);
    assert(r.go(1) == S::Off);                       // no panel until the screen has been in the hands
    r.h[1].gap = 0.01f, r.holding = true;
    assert(r.go(1) == S::Up && !r.p.has(1));         // up, and not to be touched while they hold it
    r.holding = false;
    assert(r.go(0.3) == S::Over);                    // let go and still closed: no press of the panel's
    r.h[1].gap = 0.08f;
    assert(r.go(0.2) == S::Over && r.p.has(1) && near(r.p.u(), 0.5f) && near(r.p.v(), 0.8f));
    r.h[1].gap = 0.01f;
    assert(r.go(0.1) == S::Pressed);
    r.h[1].u = 0.7f, r.h[1].v = 0.3f;                // slid off it: still its own
    assert(r.go(0.5) == S::Pressed && r.p.has(1) && near(r.p.u(), 0.7f));
    r.h[1].free = false;
    assert(r.go(0.1) == S::Pressed);                 // lost for a moment
    assert(r.go(0.3) == S::Up);                      // lost
    r.h[1] = at(0.5f, 0.8f, 0.01f);
    assert(r.go(0.2) == S::Over);                    // turned up pinched: it opens first
    r.h[1] = at(0.5f, 0.3f);
    assert(r.go(0.2) == S::Up && !r.p.has(1));       // beside the panel: free to take the screen
    r.h[1].gap = 0.01f;
    r.go(0.1);
    r.h[1].v = 0.8f;
    assert(r.go(0.2) == S::Over);                    // pinched beside it and moved onto it: no press
    r.h[1] = {};
    assert(r.go(P::kStays - 0.5) == S::Up);
    assert(r.go(1) == S::Off);                       // nobody at it
}

void leaving() {
    Run r;
    r.holding = true;
    r.go(0.3);
    r.holding = false;
    r.h[0] = at(0.3f, 0.8f), r.h[1] = at(0.6f, 0.8f);
    assert(r.go(0.2) == S::Over);
    const int one = r.p.has(0) ? 0 : 1;
    r.h[1 - one].gap = 0.01f;                        // the other hand pinches: it has the panel
    assert(r.go(0.1) == S::Pressed && r.p.has(1 - one));
    r.away = true;                                   // on the radio
    assert(r.go(0.05) == S::Off);
    r.away = false;
    assert(r.go(0.5) == S::Off);
    r.holding = true;
    assert(r.go(0.1) == S::Up);
    r.p.close();
    assert(r.p.state() == S::Off);
    r.on = {};
    assert(r.go(0.1) == S::Off);                     // the app has none
}
}  // namespace

int main() {
    pointing();
    taking();
    leaving();
    std::puts("quest panel: ok");
}
