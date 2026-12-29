// The wearer's hands over the picture (hand_draw.hpp).
#include "quest/hand_draw.hpp"

#include <GLES3/gl3.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

#include "log.h"
#include "quest/screen_grab.hpp"

namespace quest {

namespace {
using pointer::V3;

// One bone: a ball at each end and the cone between them.
struct Bone { float a[4], b[4], tint[2], strength; };   // x, y, z, radius; how much of the pinch's colour

const char* const kVertex = R"(#version 300 es
layout(location = 0) in vec4 ball;       // on a unit ball about the bone's own z; w: which end
layout(location = 1) in vec4 from;
layout(location = 2) in vec4 to;
layout(location = 3) in vec3 look;
uniform mat4 clip;
uniform vec3 eye;
out vec3 normal;
out vec3 away;
out float tint;
out float strength;
void main() {
    vec3 z = to.xyz - from.xyz;
    float len = length(z);
    z = len > 1e-5 ? z / len : vec3(0.0, 0.0, 1.0);
    vec3 x = normalize(cross(abs(z.y) < 0.9 ? vec3(0.0, 1.0, 0.0) : vec3(1.0, 0.0, 0.0), z));
    normal = x * ball.x + cross(z, x) * ball.y + z * ball.z;
    vec4 end = mix(from, to, ball.w);
    vec3 at = end.xyz + normal * end.w;
    away = eye - at;
    tint = mix(look.x, look.y, ball.w);
    strength = look.z;
    gl_Position = clip * vec4(at, 1.0);
}
)";
// Bright at the edge and faint in the middle: the picture is seen through a hand. The nearest surface alone is kept
// (the depth test), so bones that overlap do not add up.
const char* const kFragment = R"(#version 300 es
precision highp float;
in vec3 normal;
in vec3 away;
in float tint;
in float strength;
uniform vec3 eye;
uniform vec4 window;    // half its sides, m (x, y: 0, everywhere), the bend's radius (0: flat)
uniform mat3 screen;    // the screen's axes: right, up, and out of it to the wearer
uniform vec3 origin;    // its middle
out vec4 colour;
// How much of this is over the picture, as the eye sees it (panel_hand.hpp, pointed_at).
float over() {
    if (window.x <= 0.0) return 1.0;
    vec3 o = (eye - origin) * screen, d = -normalize(away) * screen;
    vec2 at;
    if (window.z <= 0.0) {
        if (d.z > -1e-5) return 0.0;
        at = o.xy - d.xy * (o.z / d.z);
    } else {
        float z = o.z - window.z, a = dot(d.xz, d.xz), b = o.x * d.x + z * d.z, c = o.x * o.x + z * z - window.z * window.z;
        float under = b * b - a * c;
        if (under < 0.0 || a < 1e-9) return 0.0;
        float t = (sqrt(under) - b) / a, deep = -(z + d.z * t);
        if (t <= 0.0 || deep <= 0.0) return 0.0;
        at = vec2(atan(o.x + d.x * t, deep) * window.z, o.y + d.y * t);
    }
    vec2 in_by = window.xy - abs(at);
    return clamp(min(in_by.x, in_by.y) / 0.01 + 1.0, 0.0, 1.0);
}
void main() {
    float rim = 1.0 - clamp(dot(normalize(normal), normalize(away)), 0.0, 1.0);
    float alpha = (mix(0.28, 0.85, rim * rim) + 0.35 * tint) * strength;
    alpha = min(alpha, 0.95) * over();
    colour = vec4(mix(vec3(0.74, 0.82, 0.93), vec3(0.047, 0.716, 0.456), tint) * alpha, alpha);
}
)";

GLuint shader(GLenum kind, const char* text) {
    const GLuint s = glCreateShader(kind);
    glShaderSource(s, 1, &text, nullptr);
    glCompileShader(s);
    GLint good = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &good);
    if (good) return s;
    char why[512] = "";
    glGetShaderInfoLog(s, sizeof why, nullptr, why);
    KP_LOGI("xr: hands' shader: %s", why);
    glDeleteShader(s);
    return 0;
}

// The joints that are joined (XrHandJointEXT: palm, wrist, thumb 2-5, and five each for index, middle, ring, little).
constexpr int kJoined[][2] = {{1, 2}, {2, 3}, {3, 4}, {4, 5},
    {1, 6}, {6, 7}, {7, 8}, {8, 9}, {9, 10}, {1, 11}, {11, 12}, {12, 13}, {13, 14}, {14, 15},
    {1, 16}, {16, 17}, {17, 18}, {18, 19}, {19, 20}, {1, 21}, {21, 22}, {22, 23}, {23, 24}, {24, 25},
    {7, 12}, {12, 17}, {17, 22}, {3, 7}};   // (the last: across the knuckles, and from the thumb)
constexpr int kBones = int(sizeof kJoined / sizeof kJoined[0]);

float tint_of(int joint) {   // the thumb's end and the index's
    return joint == 5 || joint == 10 ? 1.f : joint == 4 || joint == 9 ? 0.6f : 0.f;
}
}  // namespace

float pinch_shown(float gap) {
    constexpr float kNear = 0.06f;
    return std::clamp((kNear - gap) / (kNear - ScreenGrab::kPinchIn), 0.f, 1.f);
}

HandDraw::~HandDraw() {
    if (!program_) return;
    glDeleteProgram(program_);
    glDeleteVertexArrays(1, &vao_);
    glDeleteBuffers(3, buffers_);
    glDeleteRenderbuffers(1, &colour_);
    glDeleteRenderbuffers(1, &depth_);
    glDeleteFramebuffers(1, &many_);
    glDeleteFramebuffers(1, &one_);
}

bool HandDraw::init(int w, int h, unsigned format) {
    w_ = w, h_ = h;
    const GLuint v = shader(GL_VERTEX_SHADER, kVertex), f = shader(GL_FRAGMENT_SHADER, kFragment);
    if (!v || !f) return false;
    program_ = glCreateProgram();
    glAttachShader(program_, v);
    glAttachShader(program_, f);
    glLinkProgram(program_);
    glDeleteShader(v);
    glDeleteShader(f);
    GLint good = 0;
    glGetProgramiv(program_, GL_LINK_STATUS, &good);
    u_clip_ = glGetUniformLocation(program_, "clip");
    u_eye_ = glGetUniformLocation(program_, "eye");
    u_window_ = glGetUniformLocation(program_, "window");
    u_screen_ = glGetUniformLocation(program_, "screen");
    u_origin_ = glGetUniformLocation(program_, "origin");

    // A ball about z, cut at its waist: the far half goes to the bone's other end.
    constexpr int kRound = 16, kHalf = 5;
    std::vector<float> ball;
    std::vector<GLushort> index;
    for (int end = 0; end < 2; ++end)
        for (int i = 0; i <= kHalf; ++i) {
            const float lat = 1.5707963f * float(end ? i : i - kHalf) / kHalf;
            for (int j = 0; j < kRound; ++j) {
                const float lon = 6.2831853f * float(j) / kRound;
                ball.insert(ball.end(), {std::cos(lat) * std::cos(lon), std::cos(lat) * std::sin(lon), std::sin(lat), float(end)});
            }
        }
    for (int i = 0; i < 2 * kHalf + 1; ++i)
        for (int j = 0; j < kRound; ++j) {
            const int a = i * kRound + j, b = i * kRound + (j + 1) % kRound, c = a + kRound, d = b + kRound;
            for (int k : {a, b, c, b, d, c}) index.push_back(GLushort(k));
        }
    indices_ = int(index.size());
    glGenVertexArrays(1, &vao_);
    glGenBuffers(3, buffers_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, buffers_[0]);
    glBufferData(GL_ARRAY_BUFFER, GLsizeiptr(ball.size() * sizeof(float)), ball.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, 0, nullptr);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, buffers_[1]);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr(index.size() * sizeof(GLushort)), index.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, buffers_[2]);
    glBufferData(GL_ARRAY_BUFFER, 2 * kBones * sizeof(Bone), nullptr, GL_DYNAMIC_DRAW);
    glVertexAttribPointer(1, 4, GL_FLOAT, GL_FALSE, sizeof(Bone), (const void*)offsetof(Bone, a));
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(Bone), (const void*)offsetof(Bone, b));
    glVertexAttribPointer(3, 3, GL_FLOAT, GL_FALSE, sizeof(Bone), (const void*)offsetof(Bone, tint));
    for (GLuint i = 0; i < 4; ++i) {
        glEnableVertexAttribArray(i);
        if (i) glVertexAttribDivisor(i, 1);
    }
    glBindVertexArray(0);

    // Drawn with four samples a pixel, then resolved into the texture.
    glGenRenderbuffers(1, &colour_);
    glBindRenderbuffer(GL_RENDERBUFFER, colour_);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, format, 2 * w, h);
    glGenRenderbuffers(1, &depth_);
    glBindRenderbuffer(GL_RENDERBUFFER, depth_);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, GL_DEPTH_COMPONENT24, 2 * w, h);
    glGenFramebuffers(1, &many_);
    glGenFramebuffers(1, &one_);
    glBindFramebuffer(GL_FRAMEBUFFER, many_);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, colour_);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth_);
    const bool whole = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!good || !whole) KP_LOGI("xr: hands cannot be drawn: program %d, target %d", int(good), int(whole));
    return good && whole;
}

void HandDraw::draw(unsigned texture, const EyeLook (&eyes)[2], const HandLook (&hands)[2], const HandWindow& window) {
    Bone bones[2 * kBones];
    int n = 0;
    for (const HandLook& h : hands) {
        if (!h.shown) continue;
        const auto end = [&](int j, float (&out)[4], bool thin) {
            const float r = h.radius[j] > 0 ? std::clamp(h.radius[j], 0.004f, 0.02f) : 0.008f;
            out[0] = h.joint[j].x, out[1] = h.joint[j].y, out[2] = h.joint[j].z, out[3] = thin ? 0.8f * r : r;
        };
        for (int i = 0; i < kBones; ++i) {
            Bone& b = bones[n++];
            const bool thin = i >= kBones - 4;
            end(kJoined[i][0], b.a, thin);
            end(kJoined[i][1], b.b, thin);
            b.tint[0] = tint_of(kJoined[i][0]) * h.pinch;
            b.tint[1] = tint_of(kJoined[i][1]) * h.pinch;
            b.strength = h.strength;
        }
    }
    glBindFramebuffer(GL_FRAMEBUFFER, many_);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (n) {
        glUseProgram(program_);
        const Spot& s = window.screen.at;
        const pointer::Q turn{s.qx, s.qy, s.qz, s.qw};
        const V3 sx = pointer::rotate(turn, {1, 0, 0}), sy = pointer::rotate(turn, {0, 1, 0}), sz = pointer::rotate(turn, {0, 0, 1});
        const float axes[9] = {sx.x, sx.y, sx.z, sy.x, sy.y, sy.z, sz.x, sz.y, sz.z};
        glUniform4f(u_window_, window.on ? window.screen.width * window.across / 2 : 0, window.on ? window.screen.height * window.down / 2 : 0,
                    window.screen.radius, 0);
        glUniformMatrix3fv(u_screen_, 1, GL_FALSE, axes);
        glUniform3f(u_origin_, s.x, s.y, s.z);
        glBindVertexArray(vao_);
        glBindBuffer(GL_ARRAY_BUFFER, buffers_[2]);
        glBufferData(GL_ARRAY_BUFFER, sizeof bones, nullptr, GL_DYNAMIC_DRAW);   // (not waiting for the last frame's)
        glBufferSubData(GL_ARRAY_BUFFER, 0, GLsizeiptr(size_t(n) * sizeof(Bone)), bones);
        for (int e = 0; e < 2; ++e) {
            const EyeLook& eye = eyes[e];
            // the eye's own axes in the hands' space, and from there its clip space
            const V3 x = pointer::rotate(eye.pose.q, {1, 0, 0}), y = pointer::rotate(eye.pose.q, {0, 1, 0}),
                     z = pointer::rotate(eye.pose.q, {0, 0, 1}), p = eye.pose.p;
            const auto row = [&](V3 a) { return std::array<float, 4>{a.x, a.y, a.z, -(a.x * p.x + a.y * p.y + a.z * p.z)}; };
            const std::array<float, 4> rx = row(x), ry = row(y), rz = row(z);
            constexpr float kNear = 0.03f, kFar = 5;
            const float wide = eye.right - eye.left, high = eye.up - eye.down;
            float m[16];
            for (size_t c = 0; c < 4; ++c) {   // by columns
                m[4 * c] = (2 * rx[c] + (eye.right + eye.left) * rz[c]) / wide;
                m[4 * c + 1] = (2 * ry[c] + (eye.up + eye.down) * rz[c]) / high;
                m[4 * c + 2] = -(kFar + kNear) / (kFar - kNear) * rz[c] - (c == 3 ? 2 * kFar * kNear / (kFar - kNear) : 0);
                m[4 * c + 3] = -rz[c];
            }
            glViewport(e * w_, 0, w_, h_);
            glUniformMatrix4fv(u_clip_, 1, GL_FALSE, m);
            glUniform3f(u_eye_, p.x, p.y, p.z);
            glDrawElementsInstanced(GL_TRIANGLES, indices_, GL_UNSIGNED_SHORT, nullptr, n);
        }
        glBindVertexArray(0);
    }
    const GLenum both[] = {GL_COLOR_ATTACHMENT0, GL_DEPTH_ATTACHMENT};
    glInvalidateFramebuffer(GL_FRAMEBUFFER, 1, both + 1);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, one_);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    glBlitFramebuffer(0, 0, 2 * w_, h_, 0, 0, 2 * w_, h_, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glInvalidateFramebuffer(GL_READ_FRAMEBUFFER, 1, both);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

}  // namespace quest
