// How often a headset layer's strips go up (render/layer_pace.h): twice a refresh while that is cheap; and what it is
// worth: how old the newest line shown is when the compositor takes the picture, whenever in the refresh that is.
#include <algorithm>
#include <cmath>
#include <cstdio>

#include "layer_pace.h"

namespace {
int failed = 0;
void check(bool ok, const char *what) {
  if (ok) return;
  std::fprintf(stderr, "layer pace: %s\n", what);
  failed = 1;
}

struct Age { double mean = 0, worst = 0; };
// Strips every strip_s, presents `step` apart at the least that take `cost`, a compositor that takes the newest whole
// present once a refresh, its phase drifting as two clocks do.
Age age(double hz, double step, double cost, double strip_s) {
  const double period = 1 / hz * 1.00013;
  double presented = -1, take = period, in_hand = 0, up = 0, done = 0, next_up = 0;
  bool going = false;
  Age a;
  int n = 0;
  for (double t = 0; t < 60; t += 2e-5) {
    const double newest = std::floor(t / strip_s) * strip_s;
    if (going && t >= done) up = next_up, going = false, presented = t;
    if (!going && newest > in_hand && t >= presented + step) in_hand = next_up = newest, going = true, done = t + cost;
    if (t >= take) {
      take += period;
      if (t < 1) continue;
      const double old = t - up;
      a.mean += old, a.worst = std::max(a.worst, old), ++n;
    }
  }
  a.mean *= 1e3 / n, a.worst *= 1e3;
  return a;
}
}  // namespace

int main() {
  kp::LayerPace p;
  double t = 0;
  const auto run = [&](double cost, double s, double hz = 120) {
    for (const double end = t + s; t < end; t += p.step(hz)) p.made(cost, t, hz);
  };
  check(!p.twice() && std::fabs(p.step(120) - 1 / 120.) < 1e-9 && std::fabs(p.step(0) - 1 / 90.) < 1e-9, "once at first");
  run(0.0008, 0.2);
  check(!p.twice(), "not before the cost is known");
  run(0.0008, 1);
  check(p.twice() && std::fabs(p.step(120) - 1 / 240.) < 1e-9, "twice while it is cheap");
  p.made(0.008, t, 120);
  check(p.twice(), "one slow present is not the rule");
  run(0.0015, 2);
  check(p.twice(), "between the two: as it was");
  run(0.004, 1);
  check(!p.twice(), "dear: once");
  run(0.0008, 5);
  check(!p.twice(), "... for a while");
  run(0.0008, 7);
  check(p.twice(), "... and twice again");
  for (const double hz : {72., 90., 120.}) {
    const Age one = age(hz, 1 / hz, 0.0008, 0.0019), two = age(hz, 0.5 / hz, 0.0008, 0.0019);
    std::printf("%.0f Hz: newest line %.1f ms old on average, %.1f at worst; twice a refresh %.1f, %.1f\n", hz, one.mean, one.worst, two.mean, two.worst);
    check(two.mean < one.mean - 0.15e3 / hz && two.worst < one.worst - 0.3e3 / hz, "newer for it");
  }
  if (!failed) std::puts("layer pace: ok");
  return failed;
}
