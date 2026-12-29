// The wearer's hands over the picture (quest/hand_draw.hpp) on an actual ES 3 context: where a joint is, there is
// hand, in each eye where that eye sees it; clear beside it, premultiplied; the tips take the pinch's colour; a hand
// that is not shown leaves nothing. `kp_hand_draw_tests --ppm FILE` also writes the left eye's picture, over grey.
#include <EGL/egl.h>
#include <GLES3/gl3.h>

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

#include "quest/hand_draw.hpp"

using namespace quest;
using pointer::V3;

namespace {
constexpr int kW = 960, kH = 960;
constexpr unsigned kSrgb = GL_SRGB8_ALPHA8;

int failed = 0;
void check(bool ok, const char* what) {
    if (ok) return;
    std::fprintf(stderr, "hand draw: %s\n", what);
    failed = 1;
}

// An open hand upright at `at`, its back to the eyes; `side` 1 the right, -1 the left; `pinch`: thumb and index meet.
HandLook open_hand(V3 at, float side, bool pinch) {
    HandLook h;
    h.shown = true;
    const auto put = [&](int j, float x, float y, float z, float r) {
        h.joint[j] = {at.x + side * x, at.y + y, at.z + z};
        h.radius[j] = r;
    };
    put(0, 0, 0, 0, 0.02f);
    put(1, 0, -0.07f, 0, 0.02f);
    const float base[4] = {-0.028f, -0.008f, 0.012f, 0.030f}, reach[4] = {0.075f, 0.082f, 0.076f, 0.060f};
    for (int f = 0; f < 4; ++f) {
        const float lean = (base[f] + 0.002f) * 0.55f;
        put(6 + 5 * f, base[f] * 0.6f, -0.03f, 0, 0.014f);
        const float up[4] = {0, 0.5f, 0.78f, 1};
        for (int k = 0; k < 4; ++k) put(7 + 5 * f + k, base[f] + lean * up[k], 0.035f + reach[f] * up[k], 0, 0.011f - 0.0012f * float(k));
    }
    put(2, -0.022f, -0.045f, -0.005f, 0.014f);
    put(3, -0.045f, -0.015f, -0.012f, 0.012f);
    put(4, -0.062f, 0.012f, -0.018f, 0.011f);
    put(5, -0.072f, 0.036f, -0.022f, 0.009f);
    if (pinch) {
        put(8, -0.034f, 0.062f, -0.030f, 0.0095f);
        put(9, -0.042f, 0.056f, -0.050f, 0.009f);
        put(10, -0.048f, 0.040f, -0.060f, 0.008f);
        put(4, -0.058f, 0.010f, -0.038f, 0.011f);
        put(5, -0.052f, 0.030f, -0.056f, 0.009f);
    }
    const V3 a = h.joint[5], b = h.joint[10];
    h.pinch = pinch_shown(std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z)));
    return h;
}

struct Picture {
    std::vector<uint8_t> px = std::vector<uint8_t>(size_t(2 * kW) * kH * 4);
    const uint8_t* at(int eye, int x, int y) const { return &px[(size_t(y) * 2 * kW + size_t(eye * kW + x)) * 4]; }   // y up
};
// Where `p` is in that eye's half.
void seen(const EyeLook& e, V3 p, int& x, int& y) {
    const float dx = p.x - e.pose.p.x, dy = p.y - e.pose.p.y, dz = -(p.z - e.pose.p.z);
    x = int((dx / dz - e.left) / (e.right - e.left) * kW), y = int((dy / dz - e.down) / (e.up - e.down) * kH);
}
}  // namespace

int main(int argc, char** argv) {
    const EGLDisplay d = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (!eglInitialize(d, nullptr, nullptr)) { std::puts("no EGL: skipped"); return 77; }
    const EGLint attrs[] = {EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_NONE};
    EGLConfig cfg;
    EGLint n = 0;
    if (!eglChooseConfig(d, attrs, &cfg, 1, &n) || n < 1) { std::puts("no ES 3: skipped"); return 77; }
    eglBindAPI(EGL_OPENGL_ES_API);
    const EGLint ctx[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    const EGLint pb[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE};
    const EGLContext c = eglCreateContext(d, cfg, EGL_NO_CONTEXT, ctx);
    const EGLSurface s = eglCreatePbufferSurface(d, cfg, pb);
    if (c == EGL_NO_CONTEXT || !eglMakeCurrent(d, s, s, c)) { std::puts("no ES 3 context: skipped"); return 77; }
    {
        HandDraw draw;
        if (!draw.init(kW, kH, kSrgb)) { std::fprintf(stderr, "hand draw: init\n"); return 1; }
        GLuint tex = 0, fbo = 0;
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexStorage2D(GL_TEXTURE_2D, 1, kSrgb, 2 * kW, kH);
        glGenFramebuffers(1, &fbo);
        EyeLook eyes[2];
        for (int e = 0; e < 2; ++e) {   // fields of view that are not symmetrical, as a headset's are not
            eyes[e].pose.p = {e ? 0.032f : -0.032f, 0, 0};
            eyes[e].left = e ? -0.9f : -1.1f, eyes[e].right = e ? 1.1f : 0.9f, eyes[e].up = 0.9f, eyes[e].down = -1.05f;
        }
        const auto run = [&](const HandLook& l, const HandLook& r, const HandWindow& window = {}) {
            const HandLook hands[2] = {l, r};
            draw.draw(tex, eyes, hands, window);
            Picture p;
            glBindFramebuffer(GL_FRAMEBUFFER, fbo);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0);
            glReadPixels(0, 0, 2 * kW, kH, GL_RGBA, GL_UNSIGNED_BYTE, p.px.data());
            return p;
        };
        const HandLook open = open_hand({-0.14f, -0.05f, -0.42f}, -1, false), shut = open_hand({0.14f, -0.05f, -0.42f}, 1, true);
        const Picture p = run(open, shut);
        check(glGetError() == GL_NO_ERROR, "a GL error");
        for (const HandLook* h : {&open, &shut})
            for (int e = 0; e < 2; ++e)
                for (int j = 0; j < kHandJoints; ++j) {
                    int x, y;
                    seen(eyes[e], h->joint[j], x, y);
                    if (p.at(e, x, y)[3] < 50) check(false, "a joint with no hand over it");
                }
        size_t covered = 0;
        for (size_t i = 0; i < p.px.size(); i += 4) covered += p.px[i + 3] > 0;
        check(covered > p.px.size() / 400 && covered < p.px.size() / 4 / 5, "hands of a hand's size");
        check(p.at(0, kW / 2, kH - 20)[3] == 0 && p.at(1, 4, 4)[3] == 0, "clear beside the hands");
        int x, y;
        seen(eyes[0], shut.joint[10], x, y);
        const uint8_t* tip = p.at(0, x, y);
        check(tip[1] > tip[0] + 60, "the pinched tip in the app's colour");
        seen(eyes[0], open.joint[10], x, y);
        tip = p.at(0, x, y);
        check(std::abs(tip[1] - tip[0]) < 40, "an open hand's tip is plain");
        check(pinch_shown(0.02f) == 1 && pinch_shown(0.1f) == 0 && pinch_shown(0.04f) > 0.4f, "how closed is shown");
        // fainter, and gone
        HandLook dim = open;
        dim.strength = 0.4f;
        const Picture q = run(dim, HandLook{});
        seen(eyes[0], open.joint[12], x, y);
        check(q.at(0, x, y)[3] < 0.5f * p.at(0, x, y)[3] && q.at(0, x, y)[3] > 0, "a hand whose gestures are ignored is faint");
        // with the room round the picture: over the picture alone, flat and bent, wherever the head is turned
        for (const float curve : {0.f, 0.8f})
            for (const float turn : {0.f, 0.5f}) {
                HandWindow w{true, {spot(0, 0, 1.2f), 1.2f, 0.7f, curve > 0 ? bend(curve, 1.2f, 1.2f).radius : 0}, 0.5f, 1};
                const float q[2] = {std::sin(turn / 2), std::cos(turn / 2)};
                w.screen.at = seen_from(w.screen.at, 0, 0, 0, 0, q[0], 0, q[1]);
                const Picture c = run(open, shut, w);
                int in = 0, out = 0, wrong = 0;
                for (const HandLook* h : {&open, &shut})
                    for (int e = 0; e < 2; ++e)
                        for (int j = 0; j < kHandJoints; ++j) {
                            float u, v;
                            const bool met = pointed_at(w.screen, eyes[e].pose.p, h->joint[j], u, v);
                            const float beside = met ? std::fabs(u - 0.5f) - 0.25f : 1;
                            if (std::fabs(beside) < 0.03f || std::fabs(std::fabs(v - 0.5f) - 0.5f) < 0.05f) continue;   // at its edge
                            const bool over = beside < 0 && std::fabs(v - 0.5f) < 0.5f;
                            seen(eyes[e], h->joint[j], x, y);
                            (over ? in : out)++;
                            wrong += over != (c.at(e, x, y)[3] > 40);
                        }
                check(wrong == 0 && in > 5 && out > 5, "over the picture alone");
            }
        const Picture none = run(HandLook{}, HandLook{});
        for (size_t i = 0; i < none.px.size(); ++i)
            if (none.px[i]) { check(false, "nothing left of hands not shown"); break; }
        if (argc == 3 && !std::strcmp(argv[1], "--ppm"))
            if (FILE* f = std::fopen(argv[2], "wb")) {
                std::fprintf(f, "P6\n%d %d\n255\n", kW, kH);
                for (int row = kH - 1; row >= 0; --row)
                    for (int col = 0; col < kW; ++col) {
                        const uint8_t* o = p.at(0, col, row);
                        const int under = 40 + 50 * ((col / 60 + row / 60) & 1);
                        for (int k = 0; k < 3; ++k) std::fputc(std::min(255, int(o[k]) + under * (255 - o[3]) / 255), f);
                    }
                std::fclose(f);
            }
        glDeleteTextures(1, &tex);
        glDeleteFramebuffers(1, &fbo);
    }
    if (!failed) std::puts("hand draw: ok");
    return failed;
}
