// The left palm's menu (palm_menu.hpp).
#include "quest/palm_menu.hpp"

#include <cmath>

namespace quest {

bool PalmMenu::update(const ScreenGrab::Hand& h, double t) {
    if (!h.valid) {
        // the cameras lose a hand for a frame or two: not the end of it. Lost for longer, nothing is chosen
        if (h.barred || t - seen_ > ScreenGrab::kLost) stage_ = Stage::Away, closed_ = true, seen_open_ = false, faced_ = -1;
        return false;
    }
    seen_ = t;
    const bool was = closed_;
    closed_ = h.gap < (was ? ScreenGrab::kPinchOut : ScreenGrab::kPinchIn);
    const pointer::V3 p = h.in_view;
    const float reach = std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z);
    const bool facing = h.to_eyes >= (stage_ == Stage::Away ? kFacing : kFacingKept) && reach > kNearest &&
                        -p.z > kInView * reach && h.in_room.y > -kLowest;
    if (!facing) faced_ = -1;
    else if (faced_ < 0) faced_ = t;

    if (busy()) {
        const float dx = p.x - from_.x, dy = p.y - from_.y;
        const auto past = [&](Choice c, float by) { return by > (choice_ == c ? kSlideKept : kSlide); };
        if (closed_) {   // (as the fingers part the hand moves: what was chosen before that is meant)
            choice_ = dy < -kCancel && -dy > std::fabs(dx) ? Choice::Nothing
                      : past(Choice::Record, dx)           ? Choice::Record
                      : past(Choice::Center, -dx)          ? Choice::Center
                                                           : Choice::Menu;
            if (t - since_ >= kOpen || choice_ != Choice::Menu) stage_ = Stage::Open;
            return false;
        }
        seen_open_ = true;
        stage_ = facing ? Stage::Ready : Stage::Away;
        return choice_ != Choice::Nothing && t - since_ >= kTap;
    }
    if (closed_) {
        if (!was && seen_open_ && facing) {
            stage_ = Stage::Pressed;
            choice_ = Choice::Menu;
            since_ = t;
            from_ = p;
        } else if (stage_ == Stage::Ready && !facing) {
            stage_ = Stage::Away;
        }
        return false;
    }
    seen_open_ = true;
    stage_ = facing && (stage_ == Stage::Ready || t - faced_ >= kDwell) ? Stage::Ready : Stage::Away;
    return false;
}

}  // namespace quest
