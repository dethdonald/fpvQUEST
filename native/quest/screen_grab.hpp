#pragma once
// Taking hold of the headset's screen with the hands: a pinch held by one hand moves it (and pushes it away or pulls
// it nearer), one held by both and drawn apart or together resizes it. Pure maths: no OpenXR (tests/quest_grab_test.cpp).
// Metres, radians, seconds.
#include "quest/menu_gesture.hpp"

namespace quest {

// Where the screen is, about the head (or, pinned, about where the head was): straight ahead is 0, 0.
struct Placement {
    float size_deg = 55;     // how wide the 16:9 screen is in the view
    float distance_m = 1.2f;
    float yaw = 0;           // + to the left
    float pitch = 0;         // + up
};

constexpr float kSizeMin = 20, kSizeMax = 100, kDistanceMin = 0.5f, kDistanceMax = 5;   // Headset.kt has these too
constexpr float kYawAhead = 0.61f, kPitchAhead = 0.52f;   // a screen that goes with the head: 35 and 30 degrees off
constexpr float kPitchRoom = 1.05f;                       // a pinned one goes all round, and 60 degrees up or down

// `p` within what a screen may be: `ahead`, near enough to straight ahead to be found by looking there.
Placement held_to(Placement p, bool ahead);

class ScreenGrab {
  public:
    enum class Mode { None, Move, Resize };
    // What there is to show before a hold: a hand raised where it could take one; pinched, and not held long enough yet.
    enum class Cue { None, Raised, Pinched };
    struct Hand {
        bool valid = false;
        bool barred = false;     // not valid because it is at something else (the palm's menu, the radio), not lost
        float gap = 1;           // thumb tip to index tip
        pointer::V3 in_view;     // the palm as the head sees it (VIEW space)
        pointer::V3 in_room;     // the palm from the head, the room's axes: y is up, whichever way the head leans
        float to_eyes = 0;       // the cosine between the way the palm faces and the way to the eyes
    };
    static constexpr float kPinchIn = 0.02f, kPinchOut = 0.035f;   // (tips that touch are 1 to 1.5 cm apart, joint to joint)
    static constexpr double kLost = 0.15;      // a hand the cameras lose for less than this has not let go
    static constexpr float kHold = 0.2f;       // a pinch this long takes hold: a passing one does nothing
    // Where a pinch may take hold. A pilot pinches the sticks of a transmitter held at the belly, for minutes: that is
    // more than this far under the eyes however far the head looks down.
    static constexpr float kLowest = 0.35f;
    static constexpr float kNearest = 0.2f;    // nearer the face than this is no reach for a screen
    static constexpr float kInView = 0.64f;    // the cosine of how far off straight ahead (50 degrees)
    static constexpr float kPalmAway = 0.5f;   // a palm turned to the eyes this much is the menu's (palm_menu.hpp; the right: Horizon's)
    static constexpr double kRaised = 0.35;    // a hand up this long is raised to do something
    static constexpr float kSnap = 0.035f;     // let go this near straight ahead (2 degrees), it is straight ahead

    // One frame at `t`. Moves `at` while the screen is held. `pinned`: it stands in the room, else it goes with the
    // head. Returns the hold there is after this frame; None at once when `allowed` is false.
    Mode update(const Hand (&seen)[2], bool pinned, bool allowed, double t, Placement& at);

    Cue cue() const { return cue_; }

  private:
    static bool meant(const Hand& h);   // where a pinch may take hold
    struct Pinch {
        bool closed = true, seen_open = false;   // a hand that turns up pinched has to open first
        bool ready = false;                      // closed where it may take hold, and not let go since
        double since = 0;
        double raised = -1;                      // open, where it could take hold, since then
    };
    void begin(Mode m, const Hand (&hands)[2], int hand, bool pinned, const Placement& at);
    Pinch pinch_[2];
    Hand last_seen_[2];
    double seen_t_[2] = {-1, -1};
    Cue cue_ = Cue::None;
    Mode mode_ = Mode::None;
    int hand_ = 0;               // Move: whose
    bool spent_ = false;         // a hold has ended with a hand still pinched: nothing until both are open
    bool pinned_ = false;
    double last_ = 0;
    Placement from_, to_;
    float yaw0_ = 0, pitch0_ = 0, reach0_ = 1, apart0_ = 1;
};

}  // namespace quest
