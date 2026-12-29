// From kepyur (native/quest), GPL-2.0.
// The Quest's scene for com.fpvdroid.app.QuestXr: one thread makes the XrScreen and runs its frames;
// it tells QuestActivity when the layers' surfaces are there (onXrSurfaces), when the menu is asked
// for (onXrMenu), when a clip is (onXrRecord), where the hands have the screen (onXrGrab) and when the session is over (onXrEnded).
#include <android/log.h>
#include <jni.h>

#include <atomic>
#include <mutex>
#include <thread>

#include "eye_share.h"
#include "quest/xr_screen.hpp"

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "fpvdroid", __VA_ARGS__)

// jni/fpvdroid_jni.cpp: the picture layer's size and the headset's refresh rate, for the app's Screen
void quest_picture_layer(int w, int h);
void quest_display_hz(float hz);
kp::EyeShare& quest_eye_share();
int quest_picture_thread();

namespace {
JavaVM* g_vm = nullptr;
jobject g_activity = nullptr;   // global ref, the XR thread's
std::thread g_thread;
std::atomic<bool> g_stop{false}, g_passthrough{false}, g_curve{false};
std::mutex g_m;                            // g_screen and the view it is given
quest::XrScreen* g_screen = nullptr;       // while the XR thread runs it
quest::View g_view;
int g_fps = 0;

void call(JNIEnv* env, const char* name, const char* sig, jobject a = nullptr, jobject b = nullptr) {
    jclass c = env->GetObjectClass(g_activity);
    jmethodID m = env->GetMethodID(c, name, sig);
    if (m) env->CallVoidMethod(g_activity, m, a, b);
    if (env->ExceptionCheck()) { env->ExceptionDescribe(); env->ExceptionClear(); }
    env->DeleteLocalRef(c);
}

void tell_grab(JNIEnv* env, quest::ScreenGrab::Mode mode, const quest::Placement& at) {
    jclass c = env->GetObjectClass(g_activity);
    jmethodID m = env->GetMethodID(c, "onXrGrab", "(IFFFF)V");
    if (m) env->CallVoidMethod(g_activity, m, jint(mode), at.size_deg, at.distance_m, at.yaw, at.pitch);
    if (env->ExceptionCheck()) { env->ExceptionDescribe(); env->ExceptionClear(); }
    env->DeleteLocalRef(c);
}

void tell_cue(JNIEnv* env, const quest::HandCue& cue) {
    jclass c = env->GetObjectClass(g_activity);
    jmethodID m = env->GetMethodID(c, "onXrHands", "(IIII)V");
    if (m) env->CallVoidMethod(g_activity, m, jint(cue.palm), jint(cue.choice), jint(cue.near), jint(cue.done));
    if (env->ExceptionCheck()) { env->ExceptionDescribe(); env->ExceptionClear(); }
    env->DeleteLocalRef(c);
}

void tell_panel(JNIEnv* env, quest::PanelHand::State state, float u, float v) {
    jclass c = env->GetObjectClass(g_activity);
    jmethodID m = env->GetMethodID(c, "onXrPanel", "(IFF)V");
    if (m) env->CallVoidMethod(g_activity, m, jint(state), u, v);
    if (env->ExceptionCheck()) { env->ExceptionDescribe(); env->ExceptionClear(); }
    env->DeleteLocalRef(c);
}

void run() {
    JNIEnv* env = nullptr;
    if (g_vm->AttachCurrentThread(&env, nullptr) != JNI_OK) return;
    {
        quest::XrScreen screen;   // destroyed while still attached
        if (screen.init(g_vm, g_activity)) {
            {
                std::lock_guard<std::mutex> l(g_m);
                screen.set_view(g_view);
                screen.follow_video(g_fps);
                g_passthrough = screen.passthrough_available();
                g_curve = screen.curve_available();
                g_screen = &screen;
            }
            screen.share_eyes(&quest_eye_share());
            screen.urgent(quest_picture_thread());
            quest_picture_layer(2 * quest::kEyeW, quest::kEyeH);   // before the app hands the Surface to the Screen
            call(env, "onXrSurfaces", "(Landroid/view/Surface;Landroid/view/Surface;)V", screen.picture_surface(),
                 screen.overlay_surface());
            while (!g_stop && screen.frame()) {
                quest_display_hz(screen.refresh_hz());
                quest::HandCue cue;
                if (screen.take_cue(cue)) tell_cue(env, cue);
                if (screen.take_menu()) call(env, "onXrMenu", "()V");
                if (screen.take_record()) call(env, "onXrRecord", "()V");
                quest::ScreenGrab::Mode mode;
                quest::Placement at;
                if (screen.take_grab(mode, at)) tell_grab(env, mode, at);
                quest::PanelHand::State panel;
                float u, v;
                if (screen.take_panel(panel, u, v)) tell_panel(env, panel, u, v);
            }
            std::lock_guard<std::mutex> l(g_m);
            g_screen = nullptr;
        } else {
            LOG("xr: no scene on this headset");
        }
    }
    if (!g_stop) call(env, "onXrEnded", "()V");   // over by itself: the activity goes
    env->DeleteGlobalRef(g_activity);
    g_activity = nullptr;
    g_vm->DetachCurrentThread();
}
}  // namespace

extern "C" {

JNIEXPORT jboolean JNICALL Java_com_fpvdroid_app_QuestXr_start(JNIEnv* env, jclass, jobject activity) {
    if (g_thread.joinable()) return JNI_FALSE;
    env->GetJavaVM(&g_vm);
    g_activity = env->NewGlobalRef(activity);
    g_stop = false;
    g_thread = std::thread(run);
    return JNI_TRUE;
}

JNIEXPORT void JNICALL Java_com_fpvdroid_app_QuestXr_stop(JNIEnv*, jclass) {
    g_stop = true;
    if (g_thread.joinable()) g_thread.join();
}

JNIEXPORT void JNICALL Java_com_fpvdroid_app_QuestXr_setView(JNIEnv* env, jclass, jboolean passthrough,
                                                             jboolean pinned, jboolean hands, jboolean show_hands, jfloat deg, jfloat m,
                                                             jfloat yaw, jfloat pitch, jfloat curve, jfloat wide,
                                                             jfloat high, jfloatArray eyes, jfloat across, jfloat down) {
    float e[6] = {0, 0, 1, 0, 0, 1};   // QuestXr.kt: right, up (m) and size, the left eye's and the right's
    if (eyes && env->GetArrayLength(eyes) == 6) env->GetFloatArrayRegion(eyes, 0, 6, e);
    std::lock_guard<std::mutex> l(g_m);
    g_view = {bool(passthrough), bool(pinned), bool(hands), bool(show_hands), {deg, m, yaw, pitch}, curve, wide, high,
              {{e[0], e[1], e[2]}, {e[3], e[4], e[5]}}, across, down};
    if (g_screen) g_screen->set_view(g_view);
}

JNIEXPORT void JNICALL Java_com_fpvdroid_app_QuestXr_center(JNIEnv*, jclass) {
    std::lock_guard<std::mutex> l(g_m);
    if (g_screen) g_screen->center();
}

JNIEXPORT void JNICALL Java_com_fpvdroid_app_QuestXr_setPanel(JNIEnv*, jclass, jfloat left, jfloat top, jfloat right, jfloat bottom) {
    std::lock_guard<std::mutex> l(g_m);
    if (g_screen) g_screen->set_panel({left, top, right, bottom});
}

JNIEXPORT void JNICALL Java_com_fpvdroid_app_QuestXr_closePanel(JNIEnv*, jclass) {
    std::lock_guard<std::mutex> l(g_m);
    if (g_screen) g_screen->close_panel();
}

JNIEXPORT void JNICALL Java_com_fpvdroid_app_QuestXr_followVideo(JNIEnv*, jclass, jint fps) {
    std::lock_guard<std::mutex> l(g_m);
    g_fps = fps;
    if (g_screen) g_screen->follow_video(fps);
}

JNIEXPORT jboolean JNICALL Java_com_fpvdroid_app_QuestXr_controllersHeld(JNIEnv*, jclass) {
    std::lock_guard<std::mutex> l(g_m);
    return g_screen && g_screen->controllers_held();
}

JNIEXPORT jboolean JNICALL Java_com_fpvdroid_app_QuestXr_passthroughAvailable(JNIEnv*, jclass) { return g_passthrough; }
JNIEXPORT jboolean JNICALL Java_com_fpvdroid_app_QuestXr_curveAvailable(JNIEnv*, jclass) { return g_curve; }

}  // extern "C"
