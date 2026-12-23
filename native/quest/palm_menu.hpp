#pragma once
// The left palm's menu. The palm turned to the eyes and pinched is what Quest's own menus open with, and what Meta has
// apps open theirs with (the right palm is Horizon's). A short pinch opens the app's menu; one that is kept opens a row
// of three, and the hand slid to a side picks the one there: let go, and it is done. Nothing is done before the fingers
// part, so all of it can be backed out of (the hand lowered). Pure maths: tests/quest_palm_test.cpp.
#include "quest/screen_grab.hpp"

namespace quest {

class PalmMenu {
  public:
    enum class Stage { Away, Ready, Pressed, Open };   // Ready: the palm is seen; Pressed: pinched; Open: the row is up
    enum class Choice { Center, Menu, Record, Nothing };   // left, middle, right; and lowered
    static constexpr float kFacing = ScreenGrab::kPalmAway;   // the palm to the eyes (cosine) ...
    static constexpr float kFacingKept = 0.3f;                // ... and once seen, still
    static constexpr float kInView = 0.6f;     // looked at: within 53 degrees of straight ahead
    static constexpr float kLowest = 0.45f;    // under the eyes: a palm is looked at lower than a screen is reached for
    static constexpr float kNearest = 0.12f;
    static constexpr double kDwell = 0.2;      // the palm this long before it is said to be seen (a pinch need not wait)
    static constexpr double kTap = 0.08;       // a shorter pinch is a flicker, or a finger finding a stick (RadioHold)
    static constexpr double kOpen = 0.35;      // a pinch this long opens the row
    static constexpr float kSlide = 0.045f;    // to a side for its choice, m; back within kSlideKept for the middle
    static constexpr float kSlideKept = 0.03f;
    static constexpr float kCancel = 0.07f;    // lowered

    // One frame of the left hand at `t`. True on the one frame a choice was made (choice()).
    bool update(const ScreenGrab::Hand& left, double t);
    Stage stage() const { return stage_; }
    Choice choice() const { return choice_; }
    // The hand is the menu's: no hold on the screen.
    bool busy() const { return stage_ == Stage::Pressed || stage_ == Stage::Open; }

  private:
    Stage stage_ = Stage::Away;
    Choice choice_ = Choice::Menu;
    bool closed_ = true, seen_open_ = false;   // a hand that turns up pinched has to open first
    double seen_ = -1, faced_ = -1, since_ = 0;
    pointer::V3 from_;
};

}  // namespace quest
