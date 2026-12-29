#pragma once
// The wearer's hands over the headset's picture, see-through: Horizon draws them over the menu window alone, and a
// gesture made out of sight is made blind. Each is its joints, joined by rounded bones; the tips of thumb and
// index take the app's colour as they close, full where a pinch counts. GLES 3, no OpenXR (tests/hand_draw_tests.cpp).
#include "quest/menu_gesture.hpp"
#include "quest/panel_hand.hpp"

namespace quest {

constexpr int kHandJoints = 26;   // XR_HAND_JOINT_COUNT_EXT, in its order

struct HandLook {
    bool shown = false;
    pointer::V3 joint[kHandJoints];   // the space the eyes are in, m
    float radius[kHandJoints] = {};
    float pinch = 0;                  // 0 open .. 1 pinched
    float strength = 1;               // fainter where the hand's gestures are ignored (on the radio)
};

struct EyeLook {
    pointer::Pose pose;
    float left = -1, right = 1, up = 1, down = -1;   // the tangents of its field of view
};

// Where alone the hands are drawn: over the picture (the screen, its middle `across` by `down` of it), in the space the
// eyes are in. With the room showing round the picture the wearer's own hands are seen there, and only the picture hides them.
struct HandWindow {
    bool on = false;
    ShownScreen screen;
    float across = 1, down = 1;
};

// How closed thumb and index are, for `gap` between their tips (m).
float pinch_shown(float gap);

class HandDraw {
  public:
    ~HandDraw();   // with the context it was made in current, or none
    // For textures 2 w x h of the sized `format`, the left eye's half first. False (logged): no hands are drawn.
    bool init(int w, int h, unsigned format);
    // Both eyes into `texture`, premultiplied, clear where no hand is.
    void draw(unsigned texture, const EyeLook (&eyes)[2], const HandLook (&hands)[2], const HandWindow& window = {});

  private:
    int w_ = 0, h_ = 0, indices_ = 0;
    unsigned program_ = 0, vao_ = 0, buffers_[3] = {}, colour_ = 0, depth_ = 0, many_ = 0, one_ = 0;
    int u_clip_ = -1, u_eye_ = -1, u_window_ = -1, u_screen_ = -1, u_origin_ = -1;
};

}  // namespace quest
