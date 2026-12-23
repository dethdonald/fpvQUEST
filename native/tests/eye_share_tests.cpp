// The two eyes' shared picture (render/eye_share.h), against a compositor that may show any buffer and any layers
// handed over within the last 50 ms: no eye may be given a half that was not drawn, whatever is asked for and when.
#include "eye_share.h"

#include <cstdio>
#include <cstdlib>
#include <deque>
#include <random>

int main() {
  std::mt19937 rng(7);
  const auto upto = [&](double s) { return std::uniform_real_distribution<double>(0, s)(rng); };
  long ones = 0, twos = 0, unshared = 0, wrong = 0;
  for (int run = 0; run < 300; run++) {
    kp::EyeShare e;
    struct At { double t; bool on; };
    std::deque<At> buffers, layers;  // on: the left half alone; the left half for both
    double next_draw = 0, next_frame = 0, next_change = 0, next_pause = 1;
    const double draw = 1 / (30 + upto(90)), frame = 1 / (72 + upto(48));
    bool same = run % 2;
    for (double t = 0; t < 6; t += 0.0005) {
      if (t >= next_change) same = !same, next_change = t + (run % 3 ? upto(0.8) : upto(0.05));
      if (t >= next_pause) next_draw = t + upto(0.5), next_pause = t + 0.6 + upto(1);  // no frames for a while
      if (t >= next_draw) {
        const bool one = e.one(same);
        e.drawn(one, t);
        buffers.push_back({t, one});
        (one ? ones : twos)++;
        next_draw = t + draw;
      }
      if (t >= next_frame) {
        const bool s = e.share(t);
        layers.push_back({t, s});
        unshared += !s;
        next_frame = t + frame;
      }
      // what may be on the display: the newest of each, and any that was the newest within the last 50 ms
      for (auto *q : {&buffers, &layers})
        while (q->size() > 1 && (*q)[1].t < t - 0.05) q->pop_front();
      bool half = false, both = false;
      for (const At &b : buffers) half |= b.on;
      for (const At &l : layers) both |= !l.on;
      wrong += half && both;
    }
  }
  std::printf("eye share: %ld drawn once, %ld twice, %ld frames of two; %ld wrong\n", ones, twos, unshared, wrong);
  // settles where it should
  kp::EyeShare e;
  for (double t = 0; t < 1; t += 0.01) e.share(t), e.drawn(e.one(true), t);
  bool ok = e.one(true) && e.share(1);
  for (double t = 1; t < 2; t += 0.01) e.share(t), e.drawn(e.one(false), t);
  ok = ok && !e.one(false) && !e.share(2);
  // a single draw (nothing moving) is enough to bring the second eye in
  kp::EyeShare still;
  for (double t = 0; t < 1; t += 0.01) still.share(t), still.drawn(still.one(true), t);
  still.drawn(still.one(false), 1);
  ok = ok && still.share(1.05) && !still.share(1.2);
  if (!ok) std::printf("eye share: did not settle\n");
  return wrong || !ok || !ones || !twos || !unshared;
}
