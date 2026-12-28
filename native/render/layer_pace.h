// How often a headset layer's picture goes up while it comes in strips. The headset's compositor takes the newest
// buffer once a refresh, and nothing says when in the refresh that is. One present a refresh therefore finds a buffer
// anything up to a refresh old there; two find one at most half that. A present costs a draw and a swap, though, and a
// headset that is short of time would hand over everything later for it: two only while they are cheap.
// No GL in it: tests/layer_pace_tests.cpp.
#pragma once

namespace kp {

class LayerPace {
public:
  static constexpr double kCheap = 0.14;    // of a refresh: a present that takes less of it may be made twice ...
  static constexpr double kDear = 0.24;     // ... until it takes more than this
  static constexpr double kAgainS = 10;     // then once, for this long at least
  static constexpr int kSettle = 60;        // presents, before its cost is believed

  // From one present to the next, s; hz: the headset's refresh rate (0: not known yet).
  double step(double hz) const { return 1 / (hz > 0 ? hz : 90.) / (_twice ? 2 : 1); }
  bool twice() const { return _twice; }

  // A present is made: it took the render thread `cost` s, until `now`.
  void made(double cost, double now, double hz) {
    const double part = cost * (hz > 0 ? hz : 90.);
    _seen = _seen < kSettle ? _seen + 1 : _seen;
    _cost += (part - _cost) / (_seen < 30 ? _seen : 30);
    if (_seen < kSettle) return;
    if (_twice && _cost > kDear) _twice = false, _once_until = now + kAgainS;
    else if (!_twice && _cost < kCheap && now >= _once_until) _twice = true;
  }

private:
  bool _twice = false;
  int _seen = 0;
  double _cost = 0;  // a present's, smoothed, as a part of a refresh
  double _once_until = 0;
};

}  // namespace kp
