// The left palm's menu (quest/palm_menu.hpp), and hands on the drone's radio (quest/radio_hold.hpp).
#include "quest/palm_menu.hpp"
#include "quest/radio_hold.hpp"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <random>

using namespace quest;
using Stage = PalmMenu::Stage;
using Choice = PalmMenu::Choice;
using Hand = ScreenGrab::Hand;

static Hand hand(float x, float y, float z, bool pinch, float to_eyes) {
    Hand h;
    h.valid = true;
    h.gap = pinch ? 0.012f : 0.06f;
    h.in_view = h.in_room = {x, y, z};
    h.to_eyes = to_eyes;
    return h;
}

struct Rig {
    PalmMenu m;
    double t = 0;
    int chosen = 0;
    Choice last = Choice::Nothing;
    void run(double s, const Hand& h) {
        for (int i = 0; i < int(s * 90 + 0.5); ++i)
            if (m.update(h, t += 1 / 90.0)) ++chosen, last = m.choice();
    }
    // the palm looked at, a little under the eyes
    void palm(double s, bool pinch, float dx = 0, float dy = 0) { run(s, hand(-0.08f + dx, -0.2f + dy, -0.35f, pinch, 0.8f)); }
};

static void short_pinch_opens_the_menu() {
    for (double held : {0.05, 0.2, 0.34, 0.6, 3.0}) {   // kept long and not moved: the menu too
        Rig r;
        r.palm(0.3, false);
        assert(r.m.stage() == Stage::Ready);
        r.palm(held, true);
        assert(r.chosen == 0 && r.m.stage() == (held < 0.35 ? Stage::Pressed : Stage::Open));
        r.palm(0.1, false);
        assert(r.chosen == 1 && r.last == Choice::Menu);
    }
    Rig r;   // pinched at once, before the palm was said to be seen
    r.palm(0.05, false), r.palm(0.1, true), r.palm(0.1, false);
    assert(r.chosen == 1);
}

static void slid_to_a_side() {
    for (int side : {-1, 1}) {
        Rig r;
        r.palm(0.3, false), r.palm(0.4, true), r.palm(0.2, true, side * 0.06f);
        assert(r.m.choice() == (side < 0 ? Choice::Center : Choice::Record));
        r.palm(0.1, false, side * 0.02f);   // the hand springs back as the fingers part: still what was chosen
        assert(r.chosen == 1 && r.last == (side < 0 ? Choice::Center : Choice::Record));
        // thought better of
        r.palm(0.4, true), r.palm(0.1, true, side * 0.06f), r.palm(0.1, true), r.palm(0.1, false);
        assert(r.chosen == 2 && r.last == Choice::Menu);
    }
    Rig r;   // lowered: nothing
    r.palm(0.3, false), r.palm(0.4, true), r.palm(0.1, true, 0.02f, -0.1f);
    assert(r.m.choice() == Choice::Nothing);
    r.palm(0.1, false, 0.02f, -0.1f);
    assert(r.chosen == 0);
}

static void what_is_not_meant() {
    Rig r;   // the palm away
    r.run(0.3, hand(-0.1f, -0.1f, -0.4f, false, 0)), r.run(0.2, hand(-0.1f, -0.1f, -0.4f, true, 0)), r.run(0.2, hand(-0.1f, -0.1f, -0.4f, false, 0));
    assert(r.chosen == 0 && r.m.stage() == Stage::Away);
    r = {};   // in the lap; off to the side
    for (const auto& [x, y, z] : {std::tuple{-0.1f, -0.55f, -0.3f}, std::tuple{-0.5f, 0.f, -0.2f}})
        r.run(0.3, hand(x, y, z, false, 0.9f)), r.run(0.2, hand(x, y, z, true, 0.9f)), r.run(0.2, hand(x, y, z, false, 0.9f));
    assert(r.chosen == 0);
    r = {};   // turns up pinched
    r.palm(0.5, true), r.palm(0.1, false);
    assert(r.chosen == 0);
    r = {};   // lost for a moment: nothing of it; for longer: nothing chosen
    r.palm(0.3, false), r.palm(0.2, true), r.run(0.1, Hand{}), r.palm(0.1, true), r.palm(0.1, false);
    assert(r.chosen == 1);
    r.palm(0.2, true), r.run(0.3, Hand{}), r.palm(0.1, true), r.palm(0.1, false);
    assert(r.chosen == 1);
}

// Each frame's pinch is the palm's or the screen's, never both and never neither, whichever way the palm is turned.
static void no_gap_between_the_gestures() {
    for (float c = -1; c <= 1; c += 0.01f) {
        PalmMenu m;
        ScreenGrab g;
        Placement at;
        double t = 0;
        bool palm = false, screen = false;
        for (int i = 0; i < 90; ++i) {
            Hand h[2] = {hand(-0.05f, -0.1f, -0.4f, i > 30, c), {}};
            m.update(h[0], t += 1 / 90.0);
            if (m.busy()) h[0] = {}, h[0].barred = true;
            palm |= m.busy();
            screen |= g.update(h, false, true, t, at) != ScreenGrab::Mode::None;
        }
        assert(palm != screen);
    }
}

struct Radio {
    RadioHold r;
    double t = 0;
    std::mt19937 rng{3};
    void run(double s, float lx, float ly, float lz, float rx, float ry, float rz, float shake = 0.004f, bool seen = true) {
        std::normal_distribution<float> n(0, shake);
        for (int i = 0; i < int(s * 90); ++i) {
            Hand h[2];
            if (seen) h[0] = hand(lx + n(rng), ly + n(rng), lz + n(rng), true, 0.6f), h[1] = hand(rx + n(rng), ry + n(rng), rz + n(rng), true, 0.6f);
            r.update(h, false, t += 1 / 90.0);
        }
    }
};

static void hands_on_the_radio() {
    for (float y : {-0.28f, -0.4f, -0.55f}) {   // at the chest, the belly, the lap
        Radio q;
        q.run(0.8, -0.1f, y, -0.3f, 0.1f, y, -0.3f);
        assert(!q.r.held());
        q.run(0.5, -0.1f, y, -0.3f, 0.1f, y, -0.3f);
        assert(q.r.on(0) && q.r.on(1));
        // out of the cameras' sight, and back: still
        q.run(20, 0, 0, 0, 0, 0, 0, 0, false);
        q.run(0.1, -0.09f, y, -0.31f, 0.11f, y, -0.3f);
        assert(q.r.on(0) && q.r.on(1));
        // the left taken off it for a gesture, and put back
        q.run(0.3, -0.08f, -0.12f, -0.38f, 0.1f, y, -0.3f);
        assert(!q.r.on(0) && q.r.on(1));
        q.run(0.2, -0.1f, y, -0.3f, 0.1f, y, -0.3f);
        assert(q.r.on(0) && q.r.on(1));
        // the radio put down
        q.run(1.3, -0.15f, 0, -0.4f, 0.15f, 0, -0.4f);
        assert(!q.r.held());
    }
}

static void hands_not_on_it() {
    Radio q;   // up before the screen, however still
    q.run(4, -0.12f, -0.1f, -0.4f, 0.12f, -0.1f, -0.4f);
    assert(!q.r.held());
    q = {};   // far apart; one above the other
    q.run(4, -0.3f, -0.35f, -0.3f, 0.3f, -0.35f, -0.3f);
    assert(!q.r.held());
    q.run(4, -0.1f, -0.25f, -0.3f, 0.1f, -0.45f, -0.3f);
    assert(!q.r.held());
    q = {};   // on the move
    for (int i = 0; i < 40; ++i) {
        const float d = i % 2 ? 0.05f : -0.05f;
        q.run(0.1, -0.1f + d, -0.35f, -0.3f, 0.1f + d, -0.35f, -0.3f);
    }
    assert(!q.r.held());
}

int main() {
    short_pinch_opens_the_menu();
    slid_to_a_side();
    what_is_not_meant();
    no_gap_between_the_gestures();
    hands_on_the_radio();
    hands_not_on_it();
    std::puts("quest palm: ok");
}
