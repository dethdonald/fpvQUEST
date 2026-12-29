// From kepyur (native/quest), GPL-2.0, which has it from kestrel-gnd (platform/quest), by its author.
#include "quest/xr_screen.hpp"

#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <android/log.h>
#include <unistd.h>
#define XR_USE_PLATFORM_ANDROID
#define XR_USE_GRAPHICS_API_OPENGL_ES
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <memory>
#include <mutex>
#include <vector>

#include "eye_share.h"
#include "log.h"
#include "quest/hand_draw.hpp"
#include "quest/menu_gesture.hpp"
#include "quest/palm_menu.hpp"
#include "quest/panel_hand.hpp"
#include "quest/radio_hold.hpp"
#include "quest/refresh_rate.hpp"
#include "quest/screen_grab.hpp"
#include "quest/view_place.hpp"

// (the app's log too: the Quest's logcat keeps about a minute, and the session's states are wanted beside a stream fault)
#define LOG(...) KP_LOGI(__VA_ARGS__)

namespace quest {

namespace {
bool ok(XrResult r, const char* what) {
    if (XR_SUCCEEDED(r)) return true;
    LOG("xr: %s failed: %d", what, int(r));
    return false;
}
namespace pt = quest::pointer;
// (the renderer's clock: render/screen.h's now_s)
double steady_s() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
pt::V3 v3(const XrVector3f& v) { return {v.x, v.y, v.z}; }
pt::Q q4(const XrQuaternionf& q) { return {q.x, q.y, q.z, q.w}; }
}  // namespace

struct XrScreen::Impl {
    JavaVM* vm = nullptr;
    XrInstance instance = XR_NULL_HANDLE;
    XrSystemId system = XR_NULL_SYSTEM_ID;
    XrSession session = XR_NULL_HANDLE;
    XrSpace view = XR_NULL_HANDLE, local = XR_NULL_HANDLE;
    XrSessionState state = XR_SESSION_STATE_UNKNOWN;
    bool running = false, exiting = false;
    EGLDisplay egl_display = EGL_NO_DISPLAY;
    EGLConfig egl_config = nullptr;
    EGLContext egl_context = EGL_NO_CONTEXT;
    EGLSurface egl_surface = EGL_NO_SURFACE;
    XrSwapchain picture = XR_NULL_HANDLE, overlay = XR_NULL_HANDLE;
    jobject picture_surface = nullptr, overlay_surface = nullptr;   // global refs
    // The refresh rates the runtime offers (XR_FB_display_refresh_rate; none: it cannot be asked)
    // and the one last asked for.
    std::vector<float> rates;
    RefreshHold hold;
    PFN_xrRequestDisplayRefreshRateFB request_rate = nullptr;
    PFN_xrSetAndroidApplicationThreadKHR set_thread = nullptr;     // null: XR_KHR_android_thread_settings not offered
    PFN_xrPerfSettingsSetPerformanceLevelEXT set_perf = nullptr;   // null: XR_EXT_performance_settings not offered
    uint64_t frames = 0, rendered = 0;
    // From other threads.
    std::mutex view_m;
    View want;
    std::atomic<bool> menu_request{false}, record_request{false};
    std::atomic<bool> recentre{false};             // the right controller's B: the screen straight ahead again
    bool curve_available = false;
    kp::EyeShare* share = nullptr;
    std::atomic<int> video_fps{0};
    std::atomic<float> hz{0};
    // Where the pinned screen was put (LOCAL space): the head then. Put anew when pinning is switched on, and when
    // the wearer recentres the headset (LOCAL itself moves at recentred_at).
    bool anchored = false;
    Anchor anchor;
    XrTime recentred_at = 0;
    // The screen in the hands. The scene's thread alone.
    ScreenGrab grab;
    ScreenGrab::Mode held = ScreenGrab::Mode::None, told_mode = ScreenGrab::Mode::None;
    Placement told_at;
    bool tell = false;
    double told_t = 0;
    // The hands (XR_EXT_hand_tracking), left and right: both take hold of the screen, the left opens the menu window.
    PFN_xrCreateHandTrackerEXT create_hand = nullptr;
    PFN_xrLocateHandJointsEXT locate_hand = nullptr;
    PFN_xrDestroyHandTrackerEXT destroy_hand = nullptr;
    XrHandTrackerEXT hand[2] = {XR_NULL_HANDLE, XR_NULL_HANDLE};
    PalmMenu palm;
    RadioHold radio;
    // Bare hands alone (XR_EXT_hand_tracking_data_source): a hand that holds a Quest controller, which the runtime can
    // make up from the controller, is none.
    bool bare_only = false;
    HandCue cue;
    bool tell_cue = false;
    double bare_t = -1;                            // when a bare hand was last seen
    XrPath touch = XR_NULL_PATH, side[2] = {XR_NULL_PATH, XR_NULL_PATH};
    std::atomic<bool> controllers{false};
    // The app's settings at hand (panel_hand.hpp), and the screen as the last frame showed it.
    PanelHand panel;
    PanelHand::Rect panel_on;                      // (view_m's)
    std::atomic<bool> panel_closed{false};
    ShownScreen shown;
    bool shown_in_room = false;
    PanelHand::State panel_state = PanelHand::State::Off;
    float panel_u = 0, panel_v = 0;
    double panel_t = 0;
    bool tell_panel = false;
    // The hands as they are drawn over it all (LOCAL space): a swapchain of our own, both eyes side by side, made when
    // there is first a hand to show.
    HandLook looks[2];
    XrPosef head_at{};                             // ... and the head then
    double radio_t[2] = {0, 0};                    // when each was last off the radio
    std::unique_ptr<HandDraw> hand_draw;
    XrSwapchain hand_chain = XR_NULL_HANDLE;
    std::vector<XrSwapchainImageOpenGLESKHR> hand_images;
    int hand_w = 0, hand_h = 0;
    bool hand_tried = false;
    XrTime began_at = 0;                           // the first frame of the session as it runs now
    // The left controller's menu button.
    XrActionSet actions = XR_NULL_HANDLE;
    XrAction menu = XR_NULL_HANDLE, record = XR_NULL_HANDLE, centre = XR_NULL_HANDLE;
    bool buttons_ok = false;
    // Passthrough (XR_FB_passthrough), paused while the view does not want it.
    bool passthrough_available = false, passthrough_running = false;
    XrPassthroughFB passthrough = XR_NULL_HANDLE;
    XrPassthroughLayerFB passthrough_layer = XR_NULL_HANDLE;
    PFN_xrPassthroughStartFB pt_start = nullptr;
    PFN_xrPassthroughPauseFB pt_pause = nullptr;
    PFN_xrPassthroughLayerResumeFB pt_layer_resume = nullptr;
    PFN_xrPassthroughLayerPauseFB pt_layer_pause = nullptr;
    PFN_xrDestroyPassthroughFB pt_destroy = nullptr;
    PFN_xrDestroyPassthroughLayerFB pt_layer_destroy = nullptr;

    bool make_egl();
    bool make_session();
    bool make_surfaces(JNIEnv* env);
    void make_hands();
    void make_actions();
    void make_passthrough();
    void handle_events();
    void hand_frame(XrTime t, View& v);
    bool make_hand_layer();
    bool draw_hands(XrTime t, const View& v, XrCompositionLayerProjectionView (&views)[2]);
    void button_frame();
    double frame_t = 0;   // this frame's time, s
    bool place(XrTime t, View& v);
};

XrScreen::XrScreen() : d_(new Impl) {}

XrScreen::~XrScreen() {
    Impl& d = *d_;
    JNIEnv* env = nullptr;
    if (d.vm && d.vm->GetEnv((void**)&env, JNI_VERSION_1_6) == JNI_OK) {
        if (d.picture_surface) env->DeleteGlobalRef(d.picture_surface);
        if (d.overlay_surface) env->DeleteGlobalRef(d.overlay_surface);
    }
    for (XrHandTrackerEXT h : d.hand)
        if (h && d.destroy_hand) d.destroy_hand(h);
    if (d.passthrough_layer && d.pt_layer_destroy) d.pt_layer_destroy(d.passthrough_layer);
    if (d.passthrough && d.pt_destroy) d.pt_destroy(d.passthrough);
    d.hand_draw.reset();   // (with the context it was made in)
    if (d.hand_chain) xrDestroySwapchain(d.hand_chain);
    if (d.picture) xrDestroySwapchain(d.picture);
    if (d.overlay) xrDestroySwapchain(d.overlay);
    if (d.actions) xrDestroyActionSet(d.actions);
    if (d.view) xrDestroySpace(d.view);
    if (d.local) xrDestroySpace(d.local);
    if (d.session) xrDestroySession(d.session);
    if (d.instance) xrDestroyInstance(d.instance);
    if (d.egl_display != EGL_NO_DISPLAY) {
        eglMakeCurrent(d.egl_display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (d.egl_surface != EGL_NO_SURFACE) eglDestroySurface(d.egl_display, d.egl_surface);
        if (d.egl_context != EGL_NO_CONTEXT) eglDestroyContext(d.egl_display, d.egl_context);
        eglTerminate(d.egl_display);
    }
}

// The session needs a GLES binding: the picture and the overlay are surfaces, but the hands are drawn here.
bool XrScreen::Impl::make_egl() {
    egl_display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (!eglInitialize(egl_display, nullptr, nullptr)) return false;
    const EGLint attrs[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT,
                            EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE};
    EGLint n = 0;
    if (!eglChooseConfig(egl_display, attrs, &egl_config, 1, &n) || n < 1) return false;
    const EGLint ctx[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    egl_context = eglCreateContext(egl_display, egl_config, EGL_NO_CONTEXT, ctx);
    const EGLint pb[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE};
    egl_surface = eglCreatePbufferSurface(egl_display, egl_config, pb);
    return egl_context != EGL_NO_CONTEXT && egl_surface != EGL_NO_SURFACE &&
           eglMakeCurrent(egl_display, egl_surface, egl_surface, egl_context);
}

bool XrScreen::init(JavaVM* vm, jobject activity) {
    Impl& d = *d_;
    d.vm = vm;
    JNIEnv* env = nullptr;
    if (vm->GetEnv((void**)&env, JNI_VERSION_1_6) != JNI_OK) { LOG("xr: init off the JVM"); return false; }
    PFN_xrInitializeLoaderKHR init_loader = nullptr;
    xrGetInstanceProcAddr(XR_NULL_HANDLE, "xrInitializeLoaderKHR", (PFN_xrVoidFunction*)&init_loader);
    if (!init_loader) { LOG("xr: no xrInitializeLoaderKHR"); return false; }
    XrLoaderInitInfoAndroidKHR li{XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR};
    li.applicationVM = vm;
    li.applicationContext = activity;
    if (!ok(init_loader((const XrLoaderInitInfoBaseHeaderKHR*)&li), "loader init")) return false;

    uint32_t n_ext = 0;
    xrEnumerateInstanceExtensionProperties(nullptr, 0, &n_ext, nullptr);
    std::vector<XrExtensionProperties> have(n_ext, XrExtensionProperties{XR_TYPE_EXTENSION_PROPERTIES});
    xrEnumerateInstanceExtensionProperties(nullptr, n_ext, &n_ext, have.data());
    auto has = [&](const char* name) {
        return std::any_of(have.begin(), have.end(), [&](const auto& e) { return !strcmp(e.extensionName, name); });
    };
    // Both layers are surfaces the compositor turns over: without these two there is no picture.
    if (!has(XR_KHR_ANDROID_SURFACE_SWAPCHAIN_EXTENSION_NAME) || !has(XR_FB_COMPOSITION_LAYER_IMAGE_LAYOUT_EXTENSION_NAME)) {
        LOG("xr: no surface swapchains or image layout: no picture on this runtime");
        return false;
    }
    std::vector<const char*> exts = {XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME, XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME,
                                     XR_KHR_ANDROID_SURFACE_SWAPCHAIN_EXTENSION_NAME,
                                     XR_FB_COMPOSITION_LAYER_IMAGE_LAYOUT_EXTENSION_NAME};
    const bool hand_ext = has(XR_EXT_HAND_TRACKING_EXTENSION_NAME);
    if (hand_ext) exts.push_back(XR_EXT_HAND_TRACKING_EXTENSION_NAME);
    d.bare_only = hand_ext && has(XR_EXT_HAND_TRACKING_DATA_SOURCE_EXTENSION_NAME);
    if (d.bare_only) exts.push_back(XR_EXT_HAND_TRACKING_DATA_SOURCE_EXTENSION_NAME);
    d.passthrough_available = has(XR_FB_PASSTHROUGH_EXTENSION_NAME);
    if (d.passthrough_available) exts.push_back(XR_FB_PASSTHROUGH_EXTENSION_NAME);
    const bool rate_ext = has(XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME);
    if (rate_ext) exts.push_back(XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME);
    d.curve_available = has(XR_KHR_COMPOSITION_LAYER_CYLINDER_EXTENSION_NAME);
    if (d.curve_available) exts.push_back(XR_KHR_COMPOSITION_LAYER_CYLINDER_EXTENSION_NAME);
    const bool perf_ext = has(XR_EXT_PERFORMANCE_SETTINGS_EXTENSION_NAME);
    if (perf_ext) exts.push_back(XR_EXT_PERFORMANCE_SETTINGS_EXTENSION_NAME);
    const bool thread_ext = has(XR_KHR_ANDROID_THREAD_SETTINGS_EXTENSION_NAME);
    if (thread_ext) exts.push_back(XR_KHR_ANDROID_THREAD_SETTINGS_EXTENSION_NAME);
    LOG("xr: hand tracking %s%s, passthrough %s", hand_ext ? "available" : "NOT available", d.bare_only ? " (bare hands told from controllers)" : "",
        d.passthrough_available ? "available" : "NOT available");
    XrInstanceCreateInfoAndroidKHR ai{XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR};
    ai.applicationVM = vm;
    ai.applicationActivity = activity;
    XrInstanceCreateInfo ci{XR_TYPE_INSTANCE_CREATE_INFO};
    ci.next = &ai;
    strcpy(ci.applicationInfo.applicationName, "fpvQUEST");
    strcpy(ci.applicationInfo.engineName, "fpvdroid");
    ci.applicationInfo.apiVersion = XR_API_VERSION_1_0;
    ci.enabledExtensionCount = uint32_t(exts.size());
    ci.enabledExtensionNames = exts.data();
    if (!ok(xrCreateInstance(&ci, &d.instance), "create instance")) return false;
    if (perf_ext)
        xrGetInstanceProcAddr(d.instance, "xrPerfSettingsSetPerformanceLevelEXT", (PFN_xrVoidFunction*)&d.set_perf);
    if (thread_ext)
        xrGetInstanceProcAddr(d.instance, "xrSetAndroidApplicationThreadKHR", (PFN_xrVoidFunction*)&d.set_thread);
    LOG("xr: cpu level request %s", d.set_perf ? "available" : "NOT available");
    XrSystemGetInfo si{XR_TYPE_SYSTEM_GET_INFO};
    si.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    if (!ok(xrGetSystem(d.instance, &si, &d.system), "get system")) return false;
    if (!d.make_egl()) { LOG("xr: no EGL context"); return false; }
    if (!d.make_session()) return false;
    if (!d.make_surfaces(env)) return false;
    if (hand_ext) d.make_hands();
    d.make_actions();
    if (d.passthrough_available) d.make_passthrough();
    if (rate_ext) {
        PFN_xrEnumerateDisplayRefreshRatesFB list = nullptr;
        xrGetInstanceProcAddr(d.instance, "xrEnumerateDisplayRefreshRatesFB", (PFN_xrVoidFunction*)&list);
        xrGetInstanceProcAddr(d.instance, "xrRequestDisplayRefreshRateFB", (PFN_xrVoidFunction*)&d.request_rate);
        uint32_t n = 0;
        if (list && d.request_rate && XR_SUCCEEDED(list(d.session, 0, &n, nullptr))) {
            d.rates.resize(n);
            if (!ok(list(d.session, n, &n, d.rates.data()), "refresh rates")) d.rates.clear();
        }
    }
    char offered[128] = "";
    for (size_t i = 0, at = 0; i < d.rates.size() && at < sizeof offered; ++i)
        at += size_t(snprintf(offered + at, sizeof offered - at, " %.2f", d.rates[i]));
    LOG("xr: refresh rates offered:%s", d.rates.empty() ? " none (the headset's own is kept)" : offered);
    return true;
}

bool XrScreen::Impl::make_session() {
    PFN_xrGetOpenGLESGraphicsRequirementsKHR reqs_fn = nullptr;
    xrGetInstanceProcAddr(instance, "xrGetOpenGLESGraphicsRequirementsKHR", (PFN_xrVoidFunction*)&reqs_fn);
    XrGraphicsRequirementsOpenGLESKHR reqs{XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_ES_KHR};
    if (!reqs_fn || !ok(reqs_fn(instance, system, &reqs), "GLES requirements")) return false;
    XrGraphicsBindingOpenGLESAndroidKHR gb{XR_TYPE_GRAPHICS_BINDING_OPENGL_ES_ANDROID_KHR};
    gb.display = egl_display;
    gb.config = egl_config;
    gb.context = egl_context;
    XrSessionCreateInfo sc{XR_TYPE_SESSION_CREATE_INFO};
    sc.next = &gb;
    sc.systemId = system;
    if (!ok(xrCreateSession(instance, &sc, &session), "create session")) return false;
    XrReferenceSpaceCreateInfo rs{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
    rs.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW;
    rs.poseInReferenceSpace.orientation.w = 1;
    if (!ok(xrCreateReferenceSpace(session, &rs, &view), "VIEW space")) return false;
    rs.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
    if (!ok(xrCreateReferenceSpace(session, &rs, &local), "LOCAL space")) local = XR_NULL_HANDLE;   // never pinned then
    return true;
}

bool XrScreen::Impl::make_surfaces(JNIEnv* env) {
    PFN_xrCreateSwapchainAndroidSurfaceKHR create = nullptr;
    xrGetInstanceProcAddr(instance, "xrCreateSwapchainAndroidSurfaceKHR", (PFN_xrVoidFunction*)&create);
    // Meta's runtime takes only usage 0, format 0 and zero counts here; any other fails validation
    // with no word why (palianytsia's spike, 2026-10-31).
    XrSwapchainCreateInfo ci{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    const auto make = [&](XrSwapchain& chain, jobject& global, uint32_t w, uint32_t h) {
        ci.width = w;
        ci.height = h;
        jobject surface = nullptr;
        if (!create || !ok(create(session, &ci, &chain, &surface), "surface swapchain") || !surface) return false;
        // Meta's runtime returns a global reference it owns (deleting it as local aborts ART, 2026-11-30):
        // ours is a reference of our own.
        global = env->NewGlobalRef(surface);
        return true;
    };
    return make(picture, picture_surface, 2 * kEyeW, kEyeH) && make(overlay, overlay_surface, kEyeW, kEyeH);
}

void XrScreen::Impl::make_hands() {
    xrGetInstanceProcAddr(instance, "xrCreateHandTrackerEXT", (PFN_xrVoidFunction*)&create_hand);
    xrGetInstanceProcAddr(instance, "xrLocateHandJointsEXT", (PFN_xrVoidFunction*)&locate_hand);
    xrGetInstanceProcAddr(instance, "xrDestroyHandTrackerEXT", (PFN_xrVoidFunction*)&destroy_hand);
    XrHandTrackerCreateInfoEXT hc{XR_TYPE_HAND_TRACKER_CREATE_INFO_EXT};
    hc.handJointSet = XR_HAND_JOINT_SET_DEFAULT_EXT;
    XrHandTrackingDataSourceEXT bare = XR_HAND_TRACKING_DATA_SOURCE_UNOBSTRUCTED_EXT;
    XrHandTrackingDataSourceInfoEXT source{XR_TYPE_HAND_TRACKING_DATA_SOURCE_INFO_EXT};
    source.requestedDataSourceCount = 1;
    source.requestedDataSources = &bare;
    if (bare_only) hc.next = &source;
    for (int i = 0; i < 2; ++i) {
        hc.hand = i ? XR_HAND_RIGHT_EXT : XR_HAND_LEFT_EXT;
        if (!create_hand || !ok(create_hand(session, &hc, &hand[i]), "hand tracker")) hand[i] = XR_NULL_HANDLE;
    }
}

// The left controller's menu button (≡) and the right one's A and B, for when controllers are in hand.
void XrScreen::Impl::make_actions() {
    XrActionSetCreateInfo asi{XR_TYPE_ACTION_SET_CREATE_INFO};
    strcpy(asi.actionSetName, "fpvdroid");
    strcpy(asi.localizedActionSetName, "fpvDROID");
    if (!ok(xrCreateActionSet(instance, &asi, &actions), "action set")) return;
    const auto button = [&](XrAction& action, const char* name, const char* shown, const char* path, XrActionSuggestedBinding& b) {
        XrActionCreateInfo aci{XR_TYPE_ACTION_CREATE_INFO};
        aci.actionType = XR_ACTION_TYPE_BOOLEAN_INPUT;
        strcpy(aci.actionName, name);
        strcpy(aci.localizedActionName, shown);
        if (!ok(xrCreateAction(actions, &aci, &action), "button action")) return false;
        b.action = action;
        return ok(xrStringToPath(instance, path, &b.binding), "button path");
    };
    XrActionSuggestedBinding bindings[3];
    if (!button(menu, "menu", "Menu", "/user/hand/left/input/menu/click", bindings[0]) ||
        !button(record, "record", "Record", "/user/hand/right/input/a/click", bindings[1]) ||
        !button(centre, "centre", "Center the screen", "/user/hand/right/input/b/click", bindings[2]))
        return;
    XrInteractionProfileSuggestedBinding sb{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
    xrStringToPath(instance, "/interaction_profiles/oculus/touch_controller", &sb.interactionProfile);
    touch = sb.interactionProfile;
    xrStringToPath(instance, "/user/hand/left", &side[0]);
    xrStringToPath(instance, "/user/hand/right", &side[1]);
    sb.countSuggestedBindings = 3;
    sb.suggestedBindings = bindings;
    if (!ok(xrSuggestInteractionProfileBindings(instance, &sb), "button bindings")) return;
    XrSessionActionSetsAttachInfo at{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
    at.countActionSets = 1;
    at.actionSets = &actions;
    buttons_ok = ok(xrAttachSessionActionSets(session, &at), "attach actions");
}

void XrScreen::Impl::make_passthrough() {
    PFN_xrCreatePassthroughFB create = nullptr;
    PFN_xrCreatePassthroughLayerFB create_layer = nullptr;
    xrGetInstanceProcAddr(instance, "xrCreatePassthroughFB", (PFN_xrVoidFunction*)&create);
    xrGetInstanceProcAddr(instance, "xrCreatePassthroughLayerFB", (PFN_xrVoidFunction*)&create_layer);
    xrGetInstanceProcAddr(instance, "xrPassthroughStartFB", (PFN_xrVoidFunction*)&pt_start);
    xrGetInstanceProcAddr(instance, "xrPassthroughPauseFB", (PFN_xrVoidFunction*)&pt_pause);
    xrGetInstanceProcAddr(instance, "xrPassthroughLayerResumeFB", (PFN_xrVoidFunction*)&pt_layer_resume);
    xrGetInstanceProcAddr(instance, "xrPassthroughLayerPauseFB", (PFN_xrVoidFunction*)&pt_layer_pause);
    xrGetInstanceProcAddr(instance, "xrDestroyPassthroughFB", (PFN_xrVoidFunction*)&pt_destroy);
    xrGetInstanceProcAddr(instance, "xrDestroyPassthroughLayerFB", (PFN_xrVoidFunction*)&pt_layer_destroy);
    XrPassthroughCreateInfoFB pc{XR_TYPE_PASSTHROUGH_CREATE_INFO_FB};   // made paused
    XrPassthroughLayerCreateInfoFB lc{XR_TYPE_PASSTHROUGH_LAYER_CREATE_INFO_FB};
    lc.purpose = XR_PASSTHROUGH_LAYER_PURPOSE_RECONSTRUCTION_FB;
    passthrough_available = create && create_layer && pt_start && pt_pause && pt_layer_resume && pt_layer_pause &&
                            ok(create(session, &pc, &passthrough), "passthrough");
    if (passthrough_available) {
        lc.passthrough = passthrough;
        passthrough_available = ok(create_layer(session, &lc, &passthrough_layer), "passthrough layer");
    }
    if (!passthrough_available) LOG("xr: passthrough NOT available");
}

jobject XrScreen::picture_surface() const { return d_->picture_surface; }
jobject XrScreen::overlay_surface() const { return d_->overlay_surface; }

void XrScreen::follow_video(int fps) { d_->video_fps = fps; }
float XrScreen::refresh_hz() const { return d_->hz; }

void XrScreen::set_view(const View& v) {
    std::lock_guard<std::mutex> l(d_->view_m);
    d_->want = v;
}

bool XrScreen::take_grab(ScreenGrab::Mode& mode, Placement& at) {
    Impl& d = *d_;
    if (!d.tell) return false;
    d.tell = false;
    mode = d.told_mode;
    at = d.told_at;
    return true;
}

bool XrScreen::take_cue(HandCue& cue) {
    if (!d_->tell_cue) return false;
    d_->tell_cue = false;
    cue = d_->cue;
    return true;
}

void XrScreen::set_panel(PanelHand::Rect on) {
    std::lock_guard<std::mutex> l(d_->view_m);
    d_->panel_on = on;
}
void XrScreen::close_panel() { d_->panel_closed = true; }
bool XrScreen::take_panel(PanelHand::State& state, float& u, float& v) {
    if (!d_->tell_panel) return false;
    d_->tell_panel = false;
    state = d_->panel_state, u = d_->panel_u, v = d_->panel_v;
    return true;
}

bool XrScreen::controllers_held() const { return d_->controllers; }
bool XrScreen::take_record() { return d_->record_request.exchange(false); }
bool XrScreen::take_menu() { return d_->menu_request.exchange(false); }

void XrScreen::urgent(int picture_thread) {
    Impl& d = *d_;
    const bool a = d.set_thread && ok(d.set_thread(d.session, XR_ANDROID_THREAD_TYPE_APPLICATION_MAIN_KHR, uint32_t(gettid())), "scene's thread");
    const bool b = d.set_thread && picture_thread > 0 &&
                   ok(d.set_thread(d.session, XR_ANDROID_THREAD_TYPE_RENDERER_MAIN_KHR, uint32_t(picture_thread)), "picture's thread");
    LOG("xr: threads told to be urgent: the scene's %s, the picture's %s", a ? "yes" : "no", b ? "yes" : "no");
}

void XrScreen::share_eyes(kp::EyeShare* share) { d_->share = share; }
void XrScreen::center() { d_->recentre = true; }
bool XrScreen::curve_available() const { return d_->curve_available; }
bool XrScreen::passthrough_available() const { return d_->passthrough_available; }

void XrScreen::Impl::handle_events() {
    XrEventDataBuffer e{XR_TYPE_EVENT_DATA_BUFFER};
    while (xrPollEvent(instance, &e) == XR_SUCCESS) {
        if (e.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
            state = reinterpret_cast<XrEventDataSessionStateChanged&>(e).state;
            LOG("xr: session state %d", int(state));
            if (state == XR_SESSION_STATE_READY) {
                XrSessionBeginInfo bi{XR_TYPE_SESSION_BEGIN_INFO};
                bi.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
                running = ok(xrBeginSession(session, &bi), "begin session");
                hold = {};   // a session begun again is asked again
                began_at = 0;
                // Unasked, Horizon picks the CPU level by utilization and runs cpu3-5 at 1.38-1.92 GHz, 90-100 %
                // busy under the radio's threads (2.4 cores of the app's three): blocks dropped at each step down.
                if (running && set_perf)
                    ok(set_perf(session, XR_PERF_SETTINGS_DOMAIN_CPU_EXT, XR_PERF_SETTINGS_LEVEL_SUSTAINED_HIGH_EXT),
                       "cpu level sustained high");
            } else if (state == XR_SESSION_STATE_STOPPING) {
                xrEndSession(session);
                running = false;
            } else if (state == XR_SESSION_STATE_EXITING || state == XR_SESSION_STATE_LOSS_PENDING) {
                exiting = true;
            }
        } else if (e.type == XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING) {
            exiting = true;
        } else if (e.type == XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING) {
            const auto& c = reinterpret_cast<XrEventDataReferenceSpaceChangePending&>(e);
            if (c.referenceSpaceType == XR_REFERENCE_SPACE_TYPE_LOCAL) {
                recentred_at = c.changeTime;
                // Horizon's own recenter (the right palm pinched and held, or the Meta button) is for this screen too.
                // Not as the headset is put on, when the space can move by itself: where the screen was set stays then.
                if (began_at && c.changeTime - began_at > 5'000'000'000) recentre = true;
            }
        } else if (e.type == XR_TYPE_EVENT_DATA_DISPLAY_REFRESH_RATE_CHANGED_FB) {
            const auto& c = reinterpret_cast<XrEventDataDisplayRefreshRateChangedFB&>(e);
            LOG("xr: refresh %.2f -> %.2f Hz", c.fromDisplayRefreshRate, c.toDisplayRefreshRate);
        }
        e = XrEventDataBuffer{XR_TYPE_EVENT_DATA_BUFFER};
    }
}

// The hands, seen from the eyes (VIEW space): the left palm's menu, and both on the screen (`v` is where it is, and
// where they put it). None of it with a Quest controller in that hand, or while it is on the drone's radio. The runtime
// gives hands only while the session has input focus: none while Horizon's pointer is on the menu window.
void XrScreen::Impl::hand_frame(XrTime t, View& v) {
    pt::GestureHand in[2];
    for (int i = 0; i < 2; ++i) {
        looks[i].shown = false;
        XrHandJointLocationEXT joints[XR_HAND_JOINT_COUNT_EXT];
        XrHandJointLocationsEXT jl{XR_TYPE_HAND_JOINT_LOCATIONS_EXT};
        jl.jointCount = XR_HAND_JOINT_COUNT_EXT;
        jl.jointLocations = joints;
        XrHandJointsLocateInfoEXT li{XR_TYPE_HAND_JOINTS_LOCATE_INFO_EXT};
        li.baseSpace = view;
        li.time = t;
        XrHandTrackingDataSourceStateEXT source{XR_TYPE_HAND_TRACKING_DATA_SOURCE_STATE_EXT};
        if (bare_only) jl.next = &source;
        if (!hand[i] || !locate_hand || state != XR_SESSION_STATE_FOCUSED || XR_FAILED(locate_hand(hand[i], &li, &jl)) ||
            !jl.isActive || (bare_only && (!source.isActive || source.dataSource != XR_HAND_TRACKING_DATA_SOURCE_UNOBSTRUCTED_EXT)))
            continue;
        auto valid = [&](int j) {
            return (joints[j].locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) &&
                   (joints[j].locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT);
        };
        if (!valid(XR_HAND_JOINT_THUMB_TIP_EXT) || !valid(XR_HAND_JOINT_INDEX_TIP_EXT) || !valid(XR_HAND_JOINT_PALM_EXT)) continue;
        in[i].valid = true;
        in[i].thumb_tip = v3(joints[XR_HAND_JOINT_THUMB_TIP_EXT].pose.position);
        in[i].index_tip = v3(joints[XR_HAND_JOINT_INDEX_TIP_EXT].pose.position);
        in[i].palm = {q4(joints[XR_HAND_JOINT_PALM_EXT].pose.orientation), v3(joints[XR_HAND_JOINT_PALM_EXT].pose.position)};
        bool whole = true;
        for (int j = 0; j < kHandJoints; ++j) {
            whole &= (joints[j].locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) != 0;
            looks[i].joint[j] = v3(joints[j].pose.position);
            looks[i].radius[j] = joints[j].radius;
        }
        looks[i].shown = whole && v.show_hands;
    }
    // Which way is up, for the hands' height: not known, no hold.
    XrSpaceLocation head{XR_TYPE_SPACE_LOCATION};
    const bool level = local && (in[0].valid || in[1].valid) && XR_SUCCEEDED(xrLocateSpace(view, local, t, &head)) &&
                       (head.locationFlags & XR_SPACE_LOCATION_ORIENTATION_VALID_BIT);
    // Drawn in the room, not in the view: the compositor then keeps them in place as the head turns.
    const bool in_room = level && (head.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT);
    for (HandLook& look : looks) {
        look.shown &= in_room;
        head_at = head.pose;
        if (!look.shown) continue;
        const pt::V3 o = v3(head.pose.position);
        for (pt::V3& p : look.joint) {
            const pt::V3 r = pt::rotate(q4(head.pose.orientation), p);
            p = {r.x + o.x, r.y + o.y, r.z + o.z};
        }
    }
    ScreenGrab::Hand hands[2];
    for (int i = 0; i < 2; ++i) {
        if (!in[i].valid || !level) continue;
        const pt::V3 p = in[i].palm.p, a = in[i].thumb_tip, b = in[i].index_tip;
        const float far = std::max(1e-3f, std::sqrt(p.x * p.x + p.y * p.y + p.z * p.z));
        const pt::V3 faces = pt::rotate(in[i].palm.q, {0, -1, 0});
        hands[i].valid = true;
        hands[i].gap = std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
        hands[i].in_view = p;
        hands[i].in_room = pt::rotate(q4(head.pose.orientation), p);
        hands[i].to_eyes = -(faces.x * p.x + faces.y * p.y + faces.z * p.z) / far;
    }
    const double now = double(t) * 1e-9;
    if (hands[0].valid || hands[1].valid) bare_t = now;
    const bool was_radio = radio.held();
    radio.update(hands, held != ScreenGrab::Mode::None, palm.busy(), now);
    if (radio.held() != was_radio) LOG("xr: hands %s the radio", was_radio ? "off" : "on");
    const auto bar = [](ScreenGrab::Hand& h) { h = {}, h.barred = true; };
    for (int i = 0; i < 2; ++i) {
        // what is drawn says what is heard: closing fingers in the app's colour, and faint on the radio
        looks[i].pinch = radio.on(i) ? 0 : pinch_shown(hands[i].gap);
        looks[i].strength = radio.on(i) ? 0.3f : 1.f;
        // In flight the GPU is the video's: a hand that stays on the radio is not drawn.
        if (!radio.on(i)) radio_t[i] = now;
        else if (now - radio_t[i] > 1.5) looks[i].shown = false;
        if (radio.on(i)) bar(hands[i]);
    }
    // the palm's menu first; the hand at it does not hold the screen, nor the other way round
    ScreenGrab::Hand left = hands[0];
    if (held != ScreenGrab::Mode::None) bar(left);
    PalmMenu::Choice done = PalmMenu::Choice::Nothing;
    if (palm.update(left, now)) {
        done = palm.choice();
        if (done == PalmMenu::Choice::Menu) menu_request = true;
        if (done == PalmMenu::Choice::Record) record_request = true;
        if (done == PalmMenu::Choice::Center) recentre = true;
        LOG("xr: palm menu: %s", done == PalmMenu::Choice::Menu ? "menu" : done == PalmMenu::Choice::Record ? "record" : "center");
    }
    if (palm.busy()) bar(hands[0]);
    // the settings at hand: a hand at them does not hold the screen
    PanelHand::Rect on;
    {
        std::lock_guard<std::mutex> l(view_m);
        on = panel_on;
    }
    if (panel_closed.exchange(false)) panel.close();
    PanelHand::Hand at_panel[2];
    for (int i = 0; i < 2; ++i) {
        // (a palm turned to the eyes is the palm's menu's, or Horizon's)
        if (!hands[i].valid || (hands[i].to_eyes >= ScreenGrab::kPalmAway && !panel.has(i))) continue;
        const pt::V3 a = in[i].thumb_tip, b = in[i].index_tip;
        pt::V3 eyes, past{(a.x + b.x) / 2, (a.y + b.y) / 2, (a.z + b.z) / 2};
        if (shown_in_room) {
            eyes = v3(head.pose.position);
            past = pt::rotate(q4(head.pose.orientation), past);
            past = {past.x + eyes.x, past.y + eyes.y, past.z + eyes.z};
        }
        at_panel[i].free = true;
        at_panel[i].gap = hands[i].gap;
        at_panel[i].meets = pointed_at(shown, eyes, past, at_panel[i].u, at_panel[i].v);
    }
    panel.update(at_panel, on, held != ScreenGrab::Mode::None, radio.held() || state != XR_SESSION_STATE_FOCUSED || !v.hands, now);
    if (held == ScreenGrab::Mode::None)
        for (int i = 0; i < 2; ++i)
            if (panel.has(i)) bar(hands[i]);
    const bool moved_on = panel.state() >= PanelHand::State::Over && now - panel_t >= 1 / 30. &&
                          std::fabs(panel.u() - panel_u) + std::fabs(panel.v() - panel_v) > 0.001f;
    if (panel.state() != panel_state || moved_on) {
        panel_state = panel.state(), panel_u = panel.u(), panel_v = panel.v(), panel_t = now;
        tell_panel = true;
    }
    const ScreenGrab::Mode was = held;
    held = grab.update(hands, v.pinned, v.hands, now, v.at);
    if (held != was) LOG("xr: screen %s", held == ScreenGrab::Mode::Move ? "held" : held == ScreenGrab::Mode::Resize ? "held by both hands" : "let go");
    const HandCue seen{int(palm.stage()), int(palm.choice()), v.hands ? int(grab.cue()) : 0, int(done)};
    if (seen.palm != cue.palm || seen.choice != cue.choice || seen.near != cue.near || done != PalmMenu::Choice::Nothing) {
        cue = seen;
        tell_cue = true;
    }
    if (held != was || (held != ScreenGrab::Mode::None && now - told_t >= 0.1)) {
        tell = true;
        told_t = now;
        told_mode = held;
        told_at = v.at;
    }
}

bool XrScreen::Impl::make_hand_layer() {
    hand_tried = true;
    uint32_t n = 0;
    XrViewConfigurationView eyes[2] = {{XR_TYPE_VIEW_CONFIGURATION_VIEW}, {XR_TYPE_VIEW_CONFIGURATION_VIEW}};
    if (!ok(xrEnumerateViewConfigurationViews(instance, system, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 2, &n, eyes), "eye sizes") || n != 2)
        return false;
    std::vector<int64_t> formats;
    if (!ok(xrEnumerateSwapchainFormats(session, 0, &n, nullptr), "swapchain formats")) return false;
    formats.resize(n);
    if (!ok(xrEnumerateSwapchainFormats(session, n, &n, formats.data()), "swapchain formats")) return false;
    const auto offered = [&](int64_t f) { return std::find(formats.begin(), formats.end(), f) != formats.end(); };
    const int64_t format = offered(GL_SRGB8_ALPHA8) ? GL_SRGB8_ALPHA8 : GL_RGBA8;
    if (!offered(format)) { LOG("xr: hands: no swapchain format"); return false; }
    // Hands are smooth shapes, and the radio's threads want the headset cool: three fifths of the full size each way.
    hand_w = std::clamp(int(eyes[0].recommendedImageRectWidth) * 3 / 5, 512, 1400) & ~7;
    hand_h = std::clamp(int(eyes[0].recommendedImageRectHeight) * 3 / 5, 512, 1400) & ~7;
    XrSwapchainCreateInfo ci{XR_TYPE_SWAPCHAIN_CREATE_INFO};
    ci.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
    ci.format = format;
    ci.sampleCount = ci.faceCount = ci.arraySize = ci.mipCount = 1;
    ci.width = uint32_t(2 * hand_w);
    ci.height = uint32_t(hand_h);
    if (!ok(xrCreateSwapchain(session, &ci, &hand_chain), "hands' swapchain")) { hand_chain = XR_NULL_HANDLE; return false; }
    if (!ok(xrEnumerateSwapchainImages(hand_chain, 0, &n, nullptr), "hands' images")) return false;
    hand_images.assign(n, {XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR});
    if (!ok(xrEnumerateSwapchainImages(hand_chain, n, &n, (XrSwapchainImageBaseHeader*)hand_images.data()), "hands' images")) return false;
    auto draw = std::make_unique<HandDraw>();
    if (!draw->init(hand_w, hand_h, unsigned(format))) return false;
    hand_draw = std::move(draw);
    LOG("xr: hands drawn, %d x %d an eye", hand_w, hand_h);
    return true;
}

// The hands there are, into a picture of our own, as the eyes will see them at `t`. False: nothing to show.
bool XrScreen::Impl::draw_hands(XrTime t, const View& v, XrCompositionLayerProjectionView (&views)[2]) {
    if (!looks[0].shown && !looks[1].shown) return false;
    if (!hand_draw && (hand_tried || !make_hand_layer())) return false;
    XrViewLocateInfo li{XR_TYPE_VIEW_LOCATE_INFO};
    li.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
    li.displayTime = t;
    li.space = local;
    XrViewState vs{XR_TYPE_VIEW_STATE};
    XrView eye[2] = {{XR_TYPE_VIEW}, {XR_TYPE_VIEW}};
    uint32_t n = 0;
    constexpr XrViewStateFlags kKnown = XR_VIEW_STATE_POSITION_VALID_BIT | XR_VIEW_STATE_ORIENTATION_VALID_BIT;
    if (XR_FAILED(xrLocateViews(session, &li, &vs, 2, &n, eye)) || n != 2 || (vs.viewStateFlags & kKnown) != kKnown) return false;
    uint32_t image = 0;
    if (XR_FAILED(xrAcquireSwapchainImage(hand_chain, nullptr, &image))) return false;
    XrSwapchainImageWaitInfo wi{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
    wi.timeout = XR_INFINITE_DURATION;
    const bool ready = XR_SUCCEEDED(xrWaitSwapchainImage(hand_chain, &wi));
    if (ready) {
        EyeLook as[2];
        for (int e = 0; e < 2; ++e) {
            const XrFovf& f = eye[e].fov;
            as[e] = {{q4(eye[e].pose.orientation), v3(eye[e].pose.position)}, std::tan(f.angleLeft), std::tan(f.angleRight),
                     std::tan(f.angleUp), std::tan(f.angleDown)};
        }
        // The room shows: beside the picture the wearer sees the hands themselves.
        HandWindow window{passthrough_running, shown, v.across, v.down};
        const XrVector3f& p = head_at.position;
        const XrQuaternionf& q = head_at.orientation;
        if (!shown_in_room) window.screen.at = seen_from(shown.at, p.x, p.y, p.z, q.x, q.y, q.z, q.w);
        hand_draw->draw(hand_images[image].image, as, looks, window);
        glFlush();
    }
    if (XR_FAILED(xrReleaseSwapchainImage(hand_chain, nullptr)) || !ready) return false;
    for (int e = 0; e < 2; ++e) {
        views[e] = {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW};
        views[e].pose = eye[e].pose;
        views[e].fov = eye[e].fov;
        views[e].subImage = {hand_chain, {{e * hand_w, 0}, {hand_w, hand_h}}, 0};
    }
    return true;
}

void XrScreen::Impl::button_frame() {
    if (!buttons_ok || state != XR_SESSION_STATE_FOCUSED) return;
    const XrActiveActionSet active{actions, XR_NULL_PATH};
    XrActionsSyncInfo si{XR_TYPE_ACTIONS_SYNC_INFO};
    si.countActiveActionSets = 1;
    si.activeActionSets = &active;
    if (XR_FAILED(xrSyncActions(session, &si))) return;
    if (frames % 45 == 0) {   // for what the app's tips are about
        bool held_any = false;
        for (XrPath hand_path : side) {
            XrInteractionProfileState ps{XR_TYPE_INTERACTION_PROFILE_STATE};
            held_any |= XR_SUCCEEDED(xrGetCurrentInteractionProfile(session, hand_path, &ps)) && touch && ps.interactionProfile == touch;
        }
        controllers = held_any && (bare_t < 0 || frame_t - bare_t > 2);
    }
    const auto pressed = [&](XrAction action) {
        XrActionStateGetInfo gi{XR_TYPE_ACTION_STATE_GET_INFO};
        gi.action = action;
        XrActionStateBoolean st{XR_TYPE_ACTION_STATE_BOOLEAN};
        return XR_SUCCEEDED(xrGetActionStateBoolean(session, &gi, &st)) && st.isActive && st.changedSinceLastSync && st.currentState;
    };
    if (pressed(menu)) {
        menu_request = true;
        LOG("xr: menu button");
    }
    if (pressed(record)) {
        record_request = true;
        LOG("xr: record button");
    }
    if (pressed(centre)) {
        recentre = true;
        LOG("xr: center button");
    }
}

// The pinned screen has a place in the room, or is given one: where the head is and looks at `t`. False while the
// headset does not know that (tracking lost): the screen goes with the head until it does.
bool XrScreen::Impl::place(XrTime t, View& v) {
    if (recentred_at && t >= recentred_at) {
        recentred_at = 0;
        anchored = false;
    }
    if (anchored) return true;
    if (!local) return false;
    XrSpaceLocation at{XR_TYPE_SPACE_LOCATION};
    constexpr XrSpaceLocationFlags kKnown = XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
    if (XR_FAILED(xrLocateSpace(view, local, t, &at)) || (at.locationFlags & kKnown) != kKnown) return false;
    anchor = anchor_of(at.pose.position.x, at.pose.position.y, at.pose.position.z, at.pose.orientation.x,
                       at.pose.orientation.y, at.pose.orientation.z, at.pose.orientation.w);
    LOG("xr: screen pinned");
    // A screen left beside or behind the wearer is brought back to where it is seen.
    const Placement seen = held_to(v.at, true);
    if (seen.yaw != v.at.yaw || seen.pitch != v.at.pitch) {
        v.at = seen;
        tell = true;
        told_mode = ScreenGrab::Mode::None;
        told_at = seen;
    }
    return anchored = true;
}

bool XrScreen::frame() {
    Impl& d = *d_;
    if (!d.session) return false;
    d.handle_events();
    if (d.exiting) return false;
    if (!d.running) { usleep(10000); return true; }
    XrFrameWaitInfo wi{XR_TYPE_FRAME_WAIT_INFO};
    XrFrameState fs{XR_TYPE_FRAME_STATE};
    if (!ok(xrWaitFrame(d.session, &wi, &fs), "wait frame")) return false;
    const float period_ms = float(fs.predictedDisplayPeriod) * 1e-6f;
    if (period_ms > 0) d.hz = 1000 / period_ms;
    XrFrameBeginInfo bi{XR_TYPE_FRAME_BEGIN_INFO};
    if (!ok(xrBeginFrame(d.session, &bi), "begin frame")) return false;

    const int fps = d.video_fps;
    // asked once: a refusal is logged, not repeated every frame
    const float want = d.hold.next(refresh_for(d.rates, fps), double(fs.predictedDisplayTime) * 1e-9);
    if (want > 0 && d.request_rate) {
        LOG("xr: refresh %.2f Hz asked for the video's %d fps", want, fps);
        ok(d.request_rate(d.session, want), "refresh rate request");
    }

    if (!d.began_at) d.began_at = fs.predictedDisplayTime;
    View v, given;
    {
        std::lock_guard<std::mutex> l(d.view_m);
        v = given = d.want;
    }
    d.frame_t = double(fs.predictedDisplayTime) * 1e-9;
    d.button_frame();
    v.at = held_to(v.at, !v.pinned);
    if (d.recentre.exchange(false)) {
        d.anchored = false;   // pinned: put anew, where the head looks now
        v.at.yaw = v.at.pitch = 0;
        d.tell = true;
        d.told_mode = ScreenGrab::Mode::None;
        d.told_at = v.at;
    }
    XrSpace space = d.view;
    if (!v.pinned) d.anchored = false;
    else if (d.place(fs.predictedDisplayTime, v)) space = d.local;
    d.hand_frame(fs.predictedDisplayTime, v);
    {
        std::lock_guard<std::mutex> l(d.view_m);   // unless the menu has said otherwise since
        if (std::memcmp(&d.want.at, &given.at, sizeof given.at) == 0) d.want.at = v.at;
    }
    const Spot s = space == d.local && d.local ? placed(d.anchor, v.at.distance_m, v.at.yaw, v.at.pitch)
                                               : spot(v.at.yaw, v.at.pitch, v.at.distance_m);
    const float width = screen_width(v.at.size_deg, v.at.distance_m) * v.wide;
    const float height = width / v.wide * v.high * kEyeH / kEyeW;
    d.shown = {s, width, height, d.curve_available && v.curve >= kFlat ? bend(v.curve, width, v.at.distance_m).radius : 0};
    d.shown_in_room = space == d.local && d.local;
    // A producer's surface holds its rows top down; the compositor reads them bottom up.
    XrCompositionLayerImageLayoutFB flip{XR_TYPE_COMPOSITION_LAYER_IMAGE_LAYOUT_FB};
    flip.flags = XR_COMPOSITION_LAYER_IMAGE_LAYOUT_VERTICAL_FLIP_BIT_FB;
    // One of the screens, flat or curved: the picture's and the overlay's, each eye's where that eye has it.
    XrCompositionLayerQuad flat[4];
    XrCompositionLayerCylinderKHR curved[4];
    const bool curve = d.curve_available && v.curve >= kFlat;
    const auto screen = [&](int i, int eye, XrEyeVisibility seen, XrSwapchain chain, int from, bool clear) {
        const View::Eye& e = v.eye[eye];
        // Clear beside the picture, and premultiplied, as Android's own composition is: no UNPREMULTIPLIED bit.
        const XrCompositionLayerFlags kFlags = clear ? XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT : 0;
        const XrSwapchainSubImage image{chain, {{from, 0}, {kEyeW, kEyeH}}, 0};
        const auto pose_of = [](const Spot& p) { return XrPosef{{p.qx, p.qy, p.qz, p.qw}, {p.x, p.y, p.z}}; };
        if (curve) {
            const Bend b = bend(v.curve, width * e.scale, v.at.distance_m);
            curved[i] = {XR_TYPE_COMPOSITION_LAYER_CYLINDER_KHR};
            curved[i].next = &flip;
            curved[i].layerFlags = kFlags;
            curved[i].space = space;
            curved[i].eyeVisibility = seen;
            curved[i].subImage = image;
            curved[i].pose = pose_of(moved(s, e.right, e.up, b.radius));   // its axis, that far before its middle
            curved[i].radius = b.radius;
            curved[i].centralAngle = b.angle;
            curved[i].aspectRatio = width / height;
            return (const XrCompositionLayerBaseHeader*)&curved[i];
        }
        flat[i] = {XR_TYPE_COMPOSITION_LAYER_QUAD};
        flat[i].next = &flip;
        flat[i].layerFlags = kFlags;
        flat[i].space = space;
        flat[i].eyeVisibility = seen;
        flat[i].subImage = image;
        flat[i].pose = pose_of(moved(s, e.right, e.up, 0));
        flat[i].size = {width * e.scale, height * e.scale};
        return (const XrCompositionLayerBaseHeader*)&flat[i];
    };

    // Passthrough behind it all, running only while wanted.
    const bool want_passthrough = d.passthrough_available && v.passthrough;
    if (want_passthrough != d.passthrough_running) {
        if (want_passthrough) {
            d.passthrough_running = ok(d.pt_start(d.passthrough), "passthrough start") &&
                                    ok(d.pt_layer_resume(d.passthrough_layer), "passthrough resume");
        } else {
            d.pt_layer_pause(d.passthrough_layer);
            d.pt_pause(d.passthrough);
            d.passthrough_running = false;
        }
        LOG("xr: passthrough %s", d.passthrough_running ? "on" : "off");
    }
    XrCompositionLayerPassthroughFB room{XR_TYPE_COMPOSITION_LAYER_PASSTHROUGH_FB};
    room.flags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
    room.layerHandle = d.passthrough_layer;

    const XrCompositionLayerBaseHeader* layers[6];
    XrCompositionLayerProjectionView hand_views[2];
    XrCompositionLayerProjection hand_layer{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
    uint32_t count = 0;
    if (fs.shouldRender) {
        if (d.passthrough_running) layers[count++] = (XrCompositionLayerBaseHeader*)&room;
        const View::Eye &l = v.eye[0], &r = v.eye[1];
        const bool alike = l.right == r.right && l.up == r.up && l.scale == r.scale;
        const bool shared = d.share && d.share->share(steady_s());
        // The picture. With no room behind it, what it leaves clear is black either way: not blended, the compositor
        // has nothing to read under it.
        const bool clear = d.passthrough_running;
        layers[count++] = screen(0, 0, shared && alike ? XR_EYE_VISIBILITY_BOTH : XR_EYE_VISIBILITY_LEFT, d.picture, 0, clear);
        if (!(shared && alike)) layers[count++] = screen(1, 1, XR_EYE_VISIBILITY_RIGHT, d.picture, shared ? 0 : kEyeW, clear);
        layers[count++] = screen(2, 0, alike ? XR_EYE_VISIBILITY_BOTH : XR_EYE_VISIBILITY_LEFT, d.overlay, 0, true);
        if (!alike) layers[count++] = screen(3, 1, XR_EYE_VISIBILITY_RIGHT, d.overlay, 0, true);
        if (d.draw_hands(fs.predictedDisplayTime, v, hand_views)) {
            hand_layer.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;   // premultiplied
            hand_layer.space = d.local;
            hand_layer.viewCount = 2;
            hand_layer.views = hand_views;
            layers[count++] = (XrCompositionLayerBaseHeader*)&hand_layer;
        }
        ++d.rendered;
    }
    XrFrameEndInfo ei{XR_TYPE_FRAME_END_INFO};
    ei.displayTime = fs.predictedDisplayTime;
    ei.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    ei.layerCount = count;
    ei.layers = layers;
    if (++d.frames % 360 == 1)
        LOG("xr: frame %llu, rendered %llu, layers %u, screen %.0f deg at %.1f m%s, %.2f Hz", (unsigned long long)d.frames,
            (unsigned long long)d.rendered, count, double(v.at.size_deg), double(v.at.distance_m), v.pinned ? ", pinned" : "",
            double(d.hz));
    return ok(xrEndFrame(d.session, &ei), "end frame");
}

}  // namespace quest
