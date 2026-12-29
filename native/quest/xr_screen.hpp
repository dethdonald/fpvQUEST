// From kepyur (native/quest), GPL-2.0, which has it from kestrel-gnd (platform/quest), by its author.
#pragma once
// The Quest's screen: OpenXR, a 16:9 screen fixed to the head (VIEW space), as goggles show a picture, or left where
// it was put in the room (LOCAL space).
// Under, the picture: an Android-surface swapchain the app's Screen draws into (Native.setSurface), the left eye's
// screen in its left half and the right eye's in its right (ViewOpts::stereo), each eye shown its own. Clear where
// there is no picture (see_through). Over it, the overlay: another, which a VirtualDisplay showing the phone's
// own views draws into (QuestActivity). The compositor reads both itself: no frame of ours copies.
// On top, while there is one to see: the wearer's hands, the one thing this draws itself.
//
// One thread makes it and calls frame(); set_view, follow_video and take_menu from any thread.
#include <jni.h>

#include <memory>

#include "quest/panel_hand.hpp"
#include "quest/screen_grab.hpp"

namespace kp { class EyeShare; }

namespace quest {

struct View {
    bool passthrough = false;   // the room around the picture, else black
    bool pinned = false;        // the screen stays where it was put, else it goes with the head
    bool hands = true;          // the hands can move and resize the screen (ScreenGrab)
    bool show_hands = true;     // the hands drawn over it all (hand_draw.hpp)
    Placement at;
    float curve = 0;            // 0 flat .. 1 bent round the viewer (bend)
    float wide = 1, high = 1;   // the screen's sides, against the 16:9 that `at` gives it
    // Each eye's screen moved in its own plane (m), and its size: how the two pictures are lined up for the wearer.
    struct Eye { float right = 0, up = 0, scale = 1; } eye[2];
    float across = 1, down = 1;   // how much of the screen the picture takes (a 4:3 one: three quarters across)
};

// What the hands are at, to be shown: PalmMenu's stage and choice, ScreenGrab's cue, and the choice made just now
// (Choice::Nothing: none).
struct HandCue { int palm = 0, choice = 1, near = 0, done = 3; };

constexpr int kEyeW = 1920, kEyeH = 1080;   // an eye's screen, and the overlay

class XrScreen {
  public:
    XrScreen();
    ~XrScreen();   // on the thread that made it, attached to the JVM
    // OpenXR for the activity: false (logged) if it, or a surface swapchain, cannot be had.
    bool init(JavaVM* vm, jobject activity);
    // The two layers' Surfaces (global refs), made by init: 2 kEyeW x kEyeH, kEyeW x kEyeH.
    jobject picture_surface() const;
    jobject overlay_surface() const;
    // One frame: the runtime's events, then the layers. False once the session is over (the user
    // quit the app) or failed. Sleeps 10 ms while the session is not running (Home, headset off).
    bool frame();
    // Whose word it is whether the picture's left half is for both eyes (render/eye_share.h). Before the first frame.
    void share_eyes(kp::EyeShare* share);
    // The thread that draws the picture (its kernel id): the runtime is told that it, and the one that calls this, must
    // not be kept waiting. After init.
    void urgent(int picture_thread);
    // From the next frame. Newly pinned: where the head looks then.
    void set_view(const View& v);
    // The screen straight ahead again, as the right controller's B does; from any thread.
    void center();
    // The camera's rate (pictures a second, 0: not known): the headset's refresh follows it.
    void follow_video(int fps);
    // The headset's refresh rate now (0 before the first frame).
    float refresh_hz() const;
    // The left palm's menu (palm_menu.hpp), or the left controller's menu button:
    // true once per gesture or press.
    bool take_menu();
    // The hands have hold of the screen, or have just let go of it (mode None: `at` is where it stays, for the
    // settings), or it was brought back before a new pin: true about ten times a second at most, and at each end.
    bool take_grab(ScreenGrab::Mode& mode, Placement& at);
    // What the hands are at has changed.
    bool take_cue(HandCue& cue);
    // Where the app's settings at hand are on the screen (empty: none), and that they were closed; from any thread.
    void set_panel(PanelHand::Rect on);
    void close_panel();
    // A hand at them, where it points, or that they come or go: true at each change, and about 30 times a second as it moves.
    bool take_panel(PanelHand::State& state, float& u, float& v);
    // Quest controllers are in hand, and no bare hand has been seen for a while; from any thread.
    bool controllers_held() const;
    // The right controller's A button: true once per press.
    bool take_record();
    // Whether the screen can be curved (XR_KHR_composition_layer_cylinder); fixed once init has returned.
    bool curve_available() const;
    // Whether the headset has passthrough; fixed once init has returned.
    bool passthrough_available() const;

  private:
    struct Impl;
    std::unique_ptr<Impl> d_;
};

}  // namespace quest
