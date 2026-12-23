// The headset's two eyes and one picture. Where both are to see the same (no 3D, no Eyes pattern), the renderer draws the
// left half of the layer alone and the scene shows that half to both eyes: half the GPU's work, for the same pixels.
//
// The renderer's buffers and the scene's layers reach the compositor each in their own time, so a change goes over in
// steps, and no eye is ever given a half that has not been drawn:
//  - to one: the scene shares first, and only when it has for kSettle does the renderer leave the right half out;
//  - to two: the renderer draws both first, and only when it has for kSettle does the scene stop sharing.
#pragma once
#include <mutex>

namespace kp {

class EyeShare {
public:
  static constexpr double kSettle = 0.1;  // s: buffers and layers handed over before this are off the display

  // The renderer, before each draw: may it draw the left half alone? `same`: both eyes are to see the same.
  bool one(bool same) {
    std::lock_guard<std::mutex> l(_m);
    _same = same;
    const bool one = same && _settled;
    if (one) _two_since = -1;
    return one;
  }
  // ... and after it, once handed over: what one() had said, and when (s, of the steady clock, as below).
  void drawn(bool one, double now) {
    std::lock_guard<std::mutex> l(_m);
    if (!one && _two_since < 0) _two_since = now;
  }
  // The scene, each frame: is the left half for both eyes?
  bool share(double now) {
    std::lock_guard<std::mutex> l(_m);
    const bool share = _same || _two_since < 0 || now - _two_since < kSettle;
    if (!share) _shared_since = -1;
    else if (_shared_since < 0) _shared_since = now;
    _settled = share && now - _shared_since >= kSettle;
    return share;
  }

private:
  std::mutex _m;
  bool _same = false, _settled = false;
  double _two_since = -1;     // both halves drawn, every time, since then (-1: not the last time)
  double _shared_since = -1;  // the left half shown to both eyes since then (-1: not now)
};

}  // namespace kp
