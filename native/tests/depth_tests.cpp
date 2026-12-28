// The headset's simple 3D (ViewOpts::depth, see_through) on an actual ES 3 context: what each eye is given, row by
// row, against depth_at; that a depth of 0 is the flat picture to the bit; that strips (draw_band) draw what a whole
// draw does; and that what no picture covers is clear.
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <vector>

#include "video_renderer.h"

namespace {
constexpr int kW = 3840, kH = 1080, kEye = kW / 2, kFw = 720, kFh = 484;

int failed = 0;
void check(bool ok, const char *what) {
  if (ok) return;
  std::fprintf(stderr, "depth: %s\n", what);
  failed = 1;
}

struct Target {
  GLuint fbo = 0, tex = 0;
  Target() {
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kW, kH, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
  }
  std::vector<uint8_t> read() {
    std::vector<uint8_t> px(size_t(kW) * kH * 4), out(px.size());
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glReadPixels(0, 0, kW, kH, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    for (int y = 0; y < kH; y++) std::memcpy(&out[size_t(y) * kW * 4], &px[size_t(kH - 1 - y) * kW * 4], size_t(kW) * 4);
    return out;
  }
};

// A picture with one bright upright bar in its middle, its brightness changing down the rows.
std::vector<uint8_t> bar_picture(int seed) {
  std::vector<uint8_t> p(size_t(kFw) * kFh * 4);
  for (int y = 0; y < kFh; y++)
    for (int x = 0; x < kFw; x++) {
      const uint8_t v = std::abs(x - kFw / 2) < 6 ? 250 : uint8_t(20 + (y + seed) % 30);
      std::memset(&p[(size_t(y) * kFw + x) * 4], v, 4);
    }
  return p;
}

// Where the bar is in an eye's half on row y (pixels from that half's left), as its centre of brightness.
double bar_at(const std::vector<uint8_t> &px, int eye, int y) {
  double sum = 0, at = 0;
  for (int x = 0; x < kEye; x++) {
    const int v = px[(size_t(y) * kW + eye * kEye + x) * 4];
    if (v > 120) sum += v, at += v * (x + 0.5);
  }
  return sum > 0 ? at / sum : -1;
}
uint8_t alpha(const std::vector<uint8_t> &px, int x, int y) { return px[(size_t(y) * kW + x) * 4 + 3]; }
}  // namespace

int main() {
  // the rule itself
  check(kp::depth_at(0) == 1 && kp::depth_at(0.3f) == 1, "the sky gets all of it");
  check(std::abs(kp::depth_at(1)) < 1e-6f, "the foot gets none");
  for (int i = 1; i <= 100; i++) check(kp::depth_at(i / 100.f) <= kp::depth_at((i - 1) / 100.f) + 1e-6f, "never farther lower down");

  const auto gpd = reinterpret_cast<PFNEGLGETPLATFORMDISPLAYEXTPROC>(eglGetProcAddress("eglGetPlatformDisplayEXT"));
  const EGLDisplay dpy = gpd ? gpd(EGL_PLATFORM_SURFACELESS_MESA, EGL_DEFAULT_DISPLAY, nullptr) : EGL_NO_DISPLAY;
  EGLConfig cfg;
  EGLint n = 0;
  const EGLint cfg_attr[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_NONE};
  const EGLint ctx_attr[] = {EGL_CONTEXT_MAJOR_VERSION, 3, EGL_NONE}, pb[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE};
  if (dpy == EGL_NO_DISPLAY || !eglInitialize(dpy, nullptr, nullptr) || !eglChooseConfig(dpy, cfg_attr, &cfg, 1, &n) || n < 1)
    return 77;
  eglBindAPI(EGL_OPENGL_ES_API);
  const EGLSurface surf = eglCreatePbufferSurface(dpy, cfg, pb);
  const EGLContext ctx = eglCreateContext(dpy, cfg, EGL_NO_CONTEXT, ctx_attr);
  if (ctx == EGL_NO_CONTEXT || !eglMakeCurrent(dpy, surf, surf, ctx)) return 77;

  kp::VideoRenderer r;
  if (!r.init()) return std::fprintf(stderr, "depth: no renderer\n"), 1;
  Target t;
  const auto first = bar_picture(0), second = bar_picture(13);
  r.upload(first.data(), kFw, kFh);
  kp::Scene scene;
  kp::ViewOpts flat;
  flat.stereo = true;
  flat.see_through = true;
  r.draw(t.fbo, kW, kH, flat, scene);
  const auto f = t.read();
  for (int y = 20; y < kH; y += 97) check(std::abs(bar_at(f, 0, y) - bar_at(f, 1, y)) < 0.01, "flat: the same in both eyes");
  check(alpha(f, 100, 500) == 0 && alpha(f, kEye + 100, 500) == 0, "beside the picture it is clear");
  check(alpha(f, kEye / 2, 500) == 255, "the picture is not");

  kp::ViewOpts deep = flat;
  deep.depth = 0.012f;
  r.draw(t.fbo, kW, kH, deep, scene);
  const auto d = t.read();
  const double pic_w = kH * 4.0 / 3;  // 4:3, as tall as the view
  for (int y = 20; y < kH - 4; y += 53) {
    const double want = deep.depth * kp::depth_at((y + 0.5f) / kH) * pic_w;
    // the left eye's moved left and the right eye's right: behind the screen, never before it
    check(std::abs((bar_at(f, 0, y) - bar_at(d, 0, y)) - want) < 0.6, "the left eye's row is moved left by depth_at's share");
    check(std::abs((bar_at(d, 1, y) - bar_at(f, 1, y)) - want) < 0.6, "the right eye's row is moved right by as much");
  }

  // strips: a picture that comes in four goes, each drawn alone, ends as the same picture drawn whole
  for (int i = 0; i < 4; i++) {
    const int lo = kFh * i / 4, hi = kFh * (i + 1) / 4;
    r.upload(second.data(), kFw, kFh, lo, hi);
    check(r.draw_band(t.fbo, kW, kH, deep, scene, lo, hi), "a strip can be drawn alone");
  }
  const auto strips = t.read();
  r.draw(t.fbo, kW, kH, deep, scene);
  const auto whole = t.read();
  size_t differ = 0;
  for (size_t i = 0; i < whole.size(); i += 4)  // (the picture's leaning edge is blended over itself by a strip)
    if (whole[i + 3] == 255 && std::abs(int(whole[i]) - int(strips[i])) > 1) differ++;
  check(differ == 0, "strips add up to the whole picture");

  // Look: neutral is the picture to the bit; each part of it does what it says, over the bars beside nothing
  r.draw(t.fbo, kW, kH, flat, scene);
  const auto plain = t.read();
  const auto with = [&](auto set) {
    kp::ViewOpts v = flat;
    set(v);
    r.draw(t.fbo, kW, kH, v, scene);
    return t.read();
  };
  const auto at = [&](const std::vector<uint8_t> &px, int x, int y) { return int(px[(size_t(y) * kW + x) * 4]); };
  const int mid = kEye / 2, left = (kEye - int(pic_w)) / 2;   // the bright bar; the picture's left edge
  check(with([](auto &) {}) == plain, "a neutral look changes nothing");
  // one half for both eyes: the left one to the bit, and what the right one would have been; with a look and
  // the grid too
  for (int k = 0; k < 3; k++) {
    const auto set = [k](auto &v) {
      if (k) v.look.brightness = 0.7f, v.look.vignette = 0.5f, v.look.mask = 0.03f;
      if (k == 2) v.pattern = kp::Pattern::Grid;
    };
    const auto two = with(set), one = with([&](auto &v) { set(v), v.one_eye = true; });
    bool left_same = true, right_same = true, right_empty = true;
    for (int y = 0; y < kH; y++) {
      const uint8_t *a = &two[size_t(y) * kW * 4], *b = &one[size_t(y) * kW * 4];
      left_same &= !std::memcmp(a, b, size_t(kEye) * 4);
      // (a look's sums fall a rounding apart in places: the halves' coordinates are not the same floats)
      for (int x = 0; x < kEye * 4; x++) right_same &= std::abs(int(a[size_t(kEye) * 4 + x]) - int(b[x])) <= (k ? 1 : 0);
      for (int x = kEye; x < kW; x++) right_empty &= b[x * 4 + 3] == 0;
    }
    check(left_same && right_same, "one half is what each eye was given");
    check(right_empty, "the other half is left out");
  }
  const auto half = with([](auto &v) { v.look.brightness = 0.5f; });
  check(std::abs(at(half, mid, 500) * 2 - at(plain, mid, 500)) <= 2, "half the brightness is half the light");
  const auto lift = with([](auto &v) { v.look.black = 0.1f; });
  check(std::abs(at(lift, mid + 200, 500) - at(plain, mid + 200, 500) - 25) <= 2, "black is lifted");
  const auto gam = with([](auto &v) { v.look.gamma = 1.5f; });
  check(at(gam, mid + 200, 500) > at(plain, mid + 200, 500) + 10, "more gamma: brighter greys");
  const auto con = with([](auto &v) { v.look.contrast = 0.5f; });
  check(at(con, mid, 500) < at(plain, mid, 500) - 30 && at(con, mid + 200, 500) > at(plain, mid + 200, 500) + 30, "less contrast");
  const auto cut = with([](auto &v) { v.look.mask = 0.1f; });
  for (int e : {0, 1}) {
    check(alpha(cut, e * kEye + left + int(pic_w * 0.09), 500) == 0 && alpha(cut, e * kEye + left + int(pic_w * 0.11), 500) == 255, "masked at the sides");
    check(alpha(cut, e * kEye + mid, int(kH * 0.09)) == 0 && alpha(cut, e * kEye + mid, int(kH * 0.11)) == 255, "... and above");
  }
  const auto wide_cut = with([](auto &v) { v.look.mask = 0.1f; v.fit = kp::Fit::Crop; });   // of what is seen, not of what is cut off
  check(alpha(wide_cut, int(kEye * 0.09), 500) == 0 && alpha(wide_cut, mid, int(kH * 0.09)) == 0 && alpha(wide_cut, mid, int(kH * 0.11)) == 255, "cropped: masked at the window");
  const auto vig = with([](auto &v) { v.look.vignette = 1; });
  check(at(vig, mid, 540) == at(plain, mid, 540) && at(vig, left + 20, 20) < 4 && alpha(vig, left + 20, 20) == 255, "the corners darkened, not cleared");
  const auto soft = with([](auto &v) { v.look.blur = 0.2f; });   // of the shorter side: 0.2 of the height, at every edge
  for (int e : {0, 1}) {
    const auto a = [&](double in) { return int(alpha(soft, e * kEye + left + int(in * kH), 540)); };
    check(a(0.002) < 3 && a(0.05) > a(0.03) && std::abs(a(0.1) - 128) < 6 && a(0.15) < a(0.19) && a(0.21) == 255, "the sides fade out");
    check(std::abs(int(alpha(soft, e * kEye + mid, int(kH * 0.1))) - 128) < 6 && alpha(soft, e * kEye + mid, int(kH * 0.21)) == 255, "... and the top");
  }
  check(std::abs(at(soft, mid, 108) * 2 - at(plain, mid, 108)) <= 6, "premultiplied: half there is half the light");
  check(at(soft, mid, 540) == at(plain, mid, 540), "the middle as it was");
  // the patterns: the same grid in both eyes; the cross in halves, neither eye's half in the other
  const auto grid = with([](auto &v) { v.pattern = kp::Pattern::Grid; });
  bool same = true;
  for (int y = 0; y < kH; y += 7)
    for (int x = 0; x < kEye; x += 3) same = same && std::abs(at(grid, x, y) - at(grid, kEye + x, y)) <= 1;
  check(same && at(grid, left + 1, 300) > 200 && at(grid, mid + 200, 550) < at(plain, mid + 200, 550), "the grid");
  const auto eyes = with([](auto &v) { v.pattern = kp::Pattern::Eyes; });
  const int dn = kH / 2 + 150, up = kH / 2 - 150;
  check(at(eyes, mid, up) > 200 && at(eyes, mid, dn) == 0 && at(eyes, kEye + mid, up) == 0 && at(eyes, kEye + mid, dn) > 200, "the upright halves");
  check(at(eyes, mid - 150, kH / 2) > 200 && at(eyes, mid + 150, kH / 2) == 0 && at(eyes, kEye + mid + 150, kH / 2) > 200 && at(eyes, kEye + mid - 150, kH / 2) == 0, "the level halves");
  check(alpha(eyes, 5, 5) == 255, "on black: the room does not show");
  r.upload(first.data(), kFw, kFh, 0, 100);
  kp::ViewOpts look = flat;
  look.pattern = kp::Pattern::Grid;
  r.draw(t.fbo, kW, kH, look, scene);
  check(!r.draw_band(t.fbo, kW, kH, look, scene, 0, 100), "no strips under a pattern");

  if (const GLenum e = glGetError(); e != GL_NO_ERROR) check(false, "a GL error");
  r.destroy();
  if (!failed) std::printf("depth: ok\n");
  return failed;
}
