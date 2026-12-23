// The headset's screen: its size, and where it is pinned (quest/view_place.hpp).
#include "quest/view_place.hpp"

#include <cassert>
#include <cstdio>
#include <initializer_list>

using namespace quest;
static bool near(float a, float b) { return std::fabs(a - b) < 1e-4f; }

int main() {
    assert(near(screen_width(90, 1), 2));
    assert(near(screen_width(55, 2), 2 * screen_width(55, 1)));   // as large in the view, however far
    const float h = std::sqrt(0.5f);
    // looking straight ahead: before the head, unturned
    Spot p = placed(anchor_of(1, 1.6f, 2, 0, 0, 0, 1), 1.5f);
    assert(near(p.x, 1) && near(p.y, 1.6f) && near(p.z, 0.5f) && near(p.qy, 0) && near(p.qw, 1));
    // turned a quarter to the left (+90 degrees about y): the screen is at -x, turned as the head is
    p = placed(anchor_of(0, 0, 0, 0, h, 0, h), 2);
    assert(near(p.x, -2) && near(p.z, 0) && near(p.qy, h) && near(p.qw, h));
    // to the right
    p = placed(anchor_of(0, 0, 0, 0, -h, 0, h), 2);
    assert(near(p.x, 2) && near(p.z, 0) && near(p.qy, -h));
    // looking 40 degrees down, or with the head on one side: upright all the same, at the height of the eyes
    const float a = 20 * 3.14159265f / 180;
    p = placed(anchor_of(0, 1.2f, 0, -std::sin(a), 0, 0, std::cos(a)), 1);
    assert(near(p.y, 1.2f) && near(p.z, -1) && near(p.qy, 0));
    p = placed(anchor_of(0, 1.2f, 0, 0, 0, std::sin(a), std::cos(a)), 1);
    assert(near(p.x, 0) && near(p.z, -1) && near(p.qy, 0));
    // moved in its own plane: what is right of a screen is right as it is looked at, wherever it stands
    Spot s = moved(spot(0, 0, 1), 0.1f, 0.2f, 0.5f);
    assert(near(s.x, 0.1f) && near(s.y, 0.2f) && near(s.z, -0.5f));
    s = moved(spot(3.14159265f / 2, 0, 2), 0.1f, 0, 0);   // on the left, looked at to the left: right is away, -z
    assert(near(s.x, -2) && near(s.z, -0.1f));
    s = moved(spot(0.7f, -0.4f, 2), 0, 0, 2);              // back by its distance: where it is seen from
    assert(near(s.x, 0) && near(s.y, 0) && near(s.z, 0));
    // bent right round: the axis at the viewer; half bent, twice as far; as wide along it
    assert(near(bend(1, 1.5f, 2).radius, 2) && near(bend(0.5f, 1.5f, 2).radius, 4));
    for (float c : {0.05f, 0.5f, 1.f}) assert(near(bend(c, 1.5f, 2).radius * bend(c, 1.5f, 2).angle, 1.5f));
    std::puts("quest view: ok");
}
