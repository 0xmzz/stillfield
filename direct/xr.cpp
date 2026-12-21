#include "bridge.h"
#include "clarity.h"
#include "airflow.h"
#include "control_cursor.h"
#include "render_profile.h"
#include "film.h"
#ifndef STILLFIELD_FILMS
#define STILLFIELD_FILMS 0
#endif

#include <android/log.h>
#include <unistd.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <chrono>
#include <cstring>
#include <cstdio>
#include <string>
#include <vector>

#define XR_CHECK(call)                                                                                       \
  do {                                                                                                       \
    XrResult _r = (call);                                                                                    \
    if (XR_FAILED(_r)) {                                                                                     \
      char _e[96];                                                                                           \
      std::snprintf(_e, sizeof(_e), "%s (%d)", #call, (int)_r);                                              \
      __android_log_print(ANDROID_LOG_ERROR, "StillfieldXR", "%s", _e);                                      \
      still::event("error", _e);                                                                             \
      goto cleanup;                                                                                          \
    }                                                                                                        \
  } while (0)

namespace still {
namespace {
struct Egl {
  EGLDisplay display = EGL_NO_DISPLAY;
  EGLConfig config = nullptr;
  EGLContext context = EGL_NO_CONTEXT;
  EGLSurface surface = EGL_NO_SURFACE;
  bool open() {
    display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (display == EGL_NO_DISPLAY || !eglInitialize(display, nullptr, nullptr))
      return false;
    const EGLint attrs[] = {EGL_RENDERABLE_TYPE,
                            EGL_OPENGL_ES3_BIT,
                            EGL_SURFACE_TYPE,
                            EGL_PBUFFER_BIT,
                            EGL_RED_SIZE,
                            8,
                            EGL_GREEN_SIZE,
                            8,
                            EGL_BLUE_SIZE,
                            8,
                            EGL_ALPHA_SIZE,
                            8,
                            EGL_NONE};
    EGLint n = 0;
    if (!eglChooseConfig(display, attrs, &config, 1, &n) || !n)
      return false;
    const EGLint ctx[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    context = eglCreateContext(display, config, EGL_NO_CONTEXT, ctx);
    const EGLint pb[] = {EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE};
    surface = eglCreatePbufferSurface(display, config, pb);
    if (context == EGL_NO_CONTEXT || surface == EGL_NO_SURFACE)
      return false;
    return eglMakeCurrent(display, surface, surface, context) == EGL_TRUE;
  }
  void close() {
    if (display != EGL_NO_DISPLAY) {
      eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
      if (surface != EGL_NO_SURFACE)
        eglDestroySurface(display, surface);
      if (context != EGL_NO_CONTEXT)
        eglDestroyContext(display, context);
      eglTerminate(display);
    }
    display = EGL_NO_DISPLAY;
    surface = EGL_NO_SURFACE;
    context = EGL_NO_CONTEXT;
  }
};

struct Chain {
  bool canFoveate=false;
  XrSwapchain handle = XR_NULL_HANDLE;
  int32_t width = 0, height = 0, baseWidth = 0, baseHeight = 0;
  std::vector<XrSwapchainImageOpenGLESKHR> images;
};

struct Buttons {
  XrActionSet set = XR_NULL_HANDLE;
  XrAction select = XR_NULL_HANDLE;
  XrAction aimPose = XR_NULL_HANDLE;
  XrPath left = XR_NULL_PATH, right = XR_NULL_PATH;
  bool armed[2]{}, fromHand[2]{};
  bool openHand[2]{}, openTrigger[2]{};
  bool held[2]{false, false};
  XrTime downAt[2]{0, 0};
  bool holdSent[2]{false, false};
  bool toolPressReady[2]{false, false};
  float downX[2]{99, 99}, downY[2]{99, 99};
};

XrPosef identityPose() {
  XrPosef p{};
  p.orientation.w = 1.0f;
  return p;
}
XrQuaternionf inverseQ(const XrQuaternionf &q) { return {-q.x, -q.y, -q.z, q.w}; }
XrQuaternionf mulQ(const XrQuaternionf &a, const XrQuaternionf &b) {
  return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
          a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
XrVector3f rotateQ(const XrQuaternionf &q, const XrVector3f &v) {
  XrQuaternionf p{v.x, v.y, v.z, 0}, iq = inverseQ(q), r = mulQ(mulQ(q, p), iq);
  return {r.x, r.y, r.z};
}
XrPosef relativePose(const XrPosef &p, const XrPosef &origin) {
  XrQuaternionf iq = inverseQ(origin.orientation);
  XrVector3f d{p.position.x - origin.position.x, p.position.y - origin.position.y,
               p.position.z - origin.position.z};
  XrVector3f qd = rotateQ(iq, d);
  XrPosef out{};
  out.orientation = mulQ(iq, p.orientation);
  out.position = qd;
  return out;
}
XrVector3f relativePoint(const XrVector3f &p, const XrPosef &origin) {
  return rotateQ(inverseQ(origin.orientation),
                 {p.x - origin.position.x, p.y - origin.position.y, p.z - origin.position.z});
}
bool rayOnPlane(const XrPosef &raw, const XrPosef &origin, float *x, float *y) {
  const XrPosef p = relativePose(raw, origin);
  const XrVector3f d = rotateQ(p.orientation, {0, 0, -1});
  if (!std::isfinite(d.z) || d.z >= -.02f)
    return false;
  const float k = (-6.f - p.position.z) / d.z;
  const float px = p.position.x + d.x * k, py = p.position.y + d.y * k;
  if (!std::isfinite(px) || !std::isfinite(py))
    return false;
  *x = px;
  *y = py;
  return true;
}
bool pointsRayOnPlane(const XrVector3f &rawOrigin, const XrVector3f &rawTip, const XrPosef &origin,
                      float *x, float *y) {
  const XrVector3f p = relativePoint(rawOrigin, origin);
  const XrVector3f tip = relativePoint(rawTip, origin);
  XrVector3f d{tip.x - p.x, tip.y - p.y, tip.z - p.z};
  const float len = std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z);
  if (!std::isfinite(len) || len < .005f || d.z >= -.002f)
    return false;
  d.x /= len;
  d.y /= len;
  d.z /= len;
  if (d.z >= -.02f)
    return false;
  const float k = (-6.f - p.z) / d.z;
  const float px = p.x + d.x * k, py = p.y + d.y * k;
  if (!std::isfinite(px) || !std::isfinite(py))
    return false;
  *x = px;
  *y = py;
  return true;
}
bool hasExt(const std::vector<std::string> &ext, const char *n) {
  return std::find(ext.begin(), ext.end(), n) != ext.end();
}
// Permit the Quest compositor to vary shading only towards the edge of
// the eye buffers under load. Keep the centre at full sampling density.
// No eye tracking, system properties or changes to the boundary.
struct PeripheralRate {
  bool supported=false;
  PFN_xrCreateFoveationProfileFB create=nullptr;
  PFN_xrDestroyFoveationProfileFB destroy=nullptr;
  PFN_xrUpdateSwapchainFB update=nullptr;
  void extensions(const std::vector<std::string>& available,std::vector<const char*>& enabled){
    const char* names[]={XR_FB_SWAPCHAIN_UPDATE_STATE_EXTENSION_NAME,
                         XR_FB_SWAPCHAIN_UPDATE_STATE_OPENGL_ES_EXTENSION_NAME,
                         XR_FB_FOVEATION_EXTENSION_NAME,XR_FB_FOVEATION_CONFIGURATION_EXTENSION_NAME};
    for(auto name:names)if(!hasExt(available,name))return;
    const auto glExt=reinterpret_cast<const char*>(glGetString(GL_EXTENSIONS));
    if(!glExt||!std::strstr(glExt,"GL_QCOM_texture_foveated"))return;
    for(auto name:names)enabled.push_back(name);
    supported=true;
  }
  void load(XrInstance instance){
    if(!supported)return;
    xrGetInstanceProcAddr(instance,"xrCreateFoveationProfileFB",reinterpret_cast<PFN_xrVoidFunction*>(&create));
    xrGetInstanceProcAddr(instance,"xrDestroyFoveationProfileFB",reinterpret_cast<PFN_xrVoidFunction*>(&destroy));
    xrGetInstanceProcAddr(instance,"xrUpdateSwapchainFB",reinterpret_cast<PFN_xrVoidFunction*>(&update));
    supported=create&&destroy&&update;
  }
  void applyLevel(XrSession session,XrSwapchain chain,XrFoveationLevelFB levelValue)const{
    XrFoveationLevelProfileCreateInfoFB level{XR_TYPE_FOVEATION_LEVEL_PROFILE_CREATE_INFO_FB};
    level.level=levelValue;
    level.dynamic=XR_FOVEATION_DYNAMIC_LEVEL_ENABLED_FB;
    XrFoveationProfileCreateInfoFB info{XR_TYPE_FOVEATION_PROFILE_CREATE_INFO_FB,&level};
    XrFoveationProfileFB profile=XR_NULL_HANDLE;
    if(XR_FAILED(create(session,&info,&profile)))return;
    XrSwapchainStateFoveationFB state{XR_TYPE_SWAPCHAIN_STATE_FOVEATION_FB};
    state.profile=profile;
    XrResult r=update(chain,reinterpret_cast<XrSwapchainStateBaseHeaderFB*>(&state));
    destroy(profile);
    __android_log_print(ANDROID_LOG_INFO,"StillfieldXR","Adaptive peripheral shading result %d",int(r));
  }
  void apply(XrSession session,XrSwapchain chain)const{
    applyLevel(session,chain,XR_FOVEATION_LEVEL_LOW_FB);
  }
};
} // namespace

void runXR(JavaVM *vm, jobject activity, std::atomic<bool> &quit, std::atomic<bool> &resumed) {
  JNIEnv *env = nullptr;
  bool attached = false;
  if (!vm || vm->GetEnv((void **)&env, JNI_VERSION_1_6) != JNI_OK) {
    if (!vm || vm->AttachCurrentThread(&env, nullptr) != JNI_OK) {
      event("error", "jni");
      return;
    }
    attached = true;
  }
  Egl egl;
  XrInstance instance = XR_NULL_HANDLE;
  XrSession session = XR_NULL_HANDLE;
  XrSpace appSpace = XR_NULL_HANDLE, viewSpace = XR_NULL_HANDLE;
  XrSpace localFloor = XR_NULL_HANDLE;
  bool floorExt = false;
  PeripheralRate peripheral;
  bool refreshRateExt = false;
  PFN_xrRequestDisplayRefreshRateFB requestRefreshRate = nullptr;
  PFN_xrGetDisplayRefreshRateFB getRefreshRate = nullptr;
  float confirmedRefreshRate = 0.f;
  XrSpace aimSpace[2]{XR_NULL_HANDLE, XR_NULL_HANDLE};
  Buttons input;
  std::vector<Chain> chains;
  std::vector<XrViewConfigurationView> configs;
  std::vector<XrView> views;
  XrHandTrackerEXT hand[2]{XR_NULL_HANDLE, XR_NULL_HANDLE};
  PFN_xrCreateHandTrackerEXT createHand = nullptr;
  PFN_xrDestroyHandTrackerEXT destroyHand = nullptr;
  PFN_xrLocateHandJointsEXT locateHand = nullptr;
  bool handExt = false, handAimExt = false, running = false, focused = false, centered = false, scene = false,
       firstFrame = false;
  uint64_t campFrames = 0;
  std::chrono::steady_clock::time_point campFirstFrameTime{};
  CampClarity clarity;
  bool filterExt=false;
  int filmPart = -1;
  float filmAt = -1;
  XrSessionState state = XR_SESSION_STATE_UNKNOWN;
  XrPosef origin = identityPose(), hearthOrigin = identityPose();
  bool hearthPlaced = false;
  XrTime spaceChange = 0;
  AirColumn air;
  ControlCursor cursor;
  XrSystemGetInfo gi{XR_TYPE_SYSTEM_GET_INFO};
  gi.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
  XrSystemId system = XR_NULL_SYSTEM_ID;
  std::array<XrHandJointLocationEXT, XR_HAND_JOINT_COUNT_EXT> joints[2];
  // Hand tracking can miss a frame while the user is raising a hand. Keep the
  // last valid ray for a short grace period so the pointer does not blink out.
  float handLastX[2]{99.f, 99.f}, handLastY[2]{99.f, 99.f};
  XrTime handLastAt[2]{0, 0};
  bool handLastValid[2]{false, false};
  GLuint fbo = 0;

  {
    PFN_xrInitializeLoaderKHR init = nullptr;
    XR_CHECK(xrGetInstanceProcAddr(XR_NULL_HANDLE, "xrInitializeLoaderKHR",
                                   reinterpret_cast<PFN_xrVoidFunction *>(&init)));
    if (!init) {
      event("error", "Android XR loader missing");
      goto cleanup;
    }
    XrLoaderInitInfoAndroidKHR info{XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR, nullptr, vm, activity};
    XR_CHECK(init(reinterpret_cast<const XrLoaderInitInfoBaseHeaderKHR *>(&info)));
  }
  if (!egl.open()) {
    event("error", "egl");
    goto cleanup;
  }
  {
    uint32_t count = 0;
    XR_CHECK(xrEnumerateInstanceExtensionProperties(nullptr, 0, &count, nullptr));
    std::vector<XrExtensionProperties> ex(count, {XR_TYPE_EXTENSION_PROPERTIES});
    if (count)
      XR_CHECK(xrEnumerateInstanceExtensionProperties(nullptr, count, &count, ex.data()));
    std::vector<std::string> available;
    for (auto &e : ex)
      available.emplace_back(e.extensionName);
    if (!hasExt(available, XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME) ||
        !hasExt(available, XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME)) {
      event("error", "xr_extension");
      goto cleanup;
    }
    std::vector<const char *> enabled = {XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME,
                                         XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME};
    peripheral.extensions(available,enabled);
    filterExt=hasExt(available,XR_FB_COMPOSITION_LAYER_SETTINGS_EXTENSION_NAME);
    if(filterExt)enabled.push_back(XR_FB_COMPOSITION_LAYER_SETTINGS_EXTENSION_NAME);
    __android_log_print(ANDROID_LOG_INFO,"StillfieldXR","Campfire compositor sharpening %s",
                        filterExt?"available":"unsupported");
    refreshRateExt = hasExt(available, XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME);
    if (refreshRateExt)
      enabled.push_back(XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME);
    floorExt = hasExt(available, XR_EXT_LOCAL_FLOOR_EXTENSION_NAME);
    if (floorExt)
      enabled.push_back(XR_EXT_LOCAL_FLOOR_EXTENSION_NAME);
    handExt = hasExt(available, XR_EXT_HAND_TRACKING_EXTENSION_NAME);
    if (handExt)
      enabled.push_back(XR_EXT_HAND_TRACKING_EXTENSION_NAME);
    handAimExt = handExt && hasExt(available, XR_FB_HAND_TRACKING_AIM_EXTENSION_NAME);
    if (handAimExt)
      enabled.push_back(XR_FB_HAND_TRACKING_AIM_EXTENSION_NAME);
    XrInstanceCreateInfoAndroidKHR android{XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR, nullptr, vm, activity};
    XrInstanceCreateInfo ci{XR_TYPE_INSTANCE_CREATE_INFO, &android};
    std::strncpy(ci.applicationInfo.applicationName, "Stillfield Direct", XR_MAX_APPLICATION_NAME_SIZE - 1);
    ci.applicationInfo.applicationVersion = 1;
    std::strncpy(ci.applicationInfo.engineName, "Stillfield", XR_MAX_ENGINE_NAME_SIZE - 1);
    ci.applicationInfo.engineVersion = 1;
    ci.applicationInfo.apiVersion = XR_MAKE_VERSION(1, 0, 0);
    ci.enabledExtensionCount = (uint32_t)enabled.size();
    ci.enabledExtensionNames = enabled.data();
    XR_CHECK(xrCreateInstance(&ci, &instance));
  }
  if (refreshRateExt) {
    xrGetInstanceProcAddr(instance, "xrRequestDisplayRefreshRateFB",
                          reinterpret_cast<PFN_xrVoidFunction *>(&requestRefreshRate));
    xrGetInstanceProcAddr(instance, "xrGetDisplayRefreshRateFB",
                          reinterpret_cast<PFN_xrVoidFunction *>(&getRefreshRate));
    refreshRateExt = requestRefreshRate && getRefreshRate;
  }
  peripheral.load(instance);
  XR_CHECK(xrGetSystem(instance, &gi, &system));
  {
    PFN_xrGetOpenGLESGraphicsRequirementsKHR req = nullptr;
    xrGetInstanceProcAddr(instance, "xrGetOpenGLESGraphicsRequirementsKHR", (PFN_xrVoidFunction *)&req);
    XrGraphicsRequirementsOpenGLESKHR gr{XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_ES_KHR};
    if (!req || XR_FAILED(req(instance, system, &gr))) {
      event("error", "xr_gles_requirements");
      goto cleanup;
    }
  }
  {
    XrGraphicsBindingOpenGLESAndroidKHR bind{XR_TYPE_GRAPHICS_BINDING_OPENGL_ES_ANDROID_KHR, nullptr,
                                             egl.display, egl.config, egl.context};
    XrSessionCreateInfo si{XR_TYPE_SESSION_CREATE_INFO, &bind};
    si.systemId = system;
    XR_CHECK(xrCreateSession(instance, &si, &session));
  }
  {
    XrReferenceSpaceCreateInfo ri{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
    ri.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
    ri.poseInReferenceSpace = identityPose();
    // LOCAL is the core seated space. Never request a room-scale STAGE.
    XR_CHECK(xrCreateReferenceSpace(session, &ri, &appSpace));
    // Optional height measurement only. Retain LOCAL for views and input.
    if (floorExt) {
      ri.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL_FLOOR_EXT;
      if (XR_FAILED(xrCreateReferenceSpace(session, &ri, &localFloor)))
        localFloor = XR_NULL_HANDLE;
    }
  }
  {
    XrReferenceSpaceCreateInfo ri{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
    ri.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW;
    ri.poseInReferenceSpace = identityPose();
    XR_CHECK(xrCreateReferenceSpace(session, &ri, &viewSpace));
  }
  {
    uint32_t n = 0;
    XR_CHECK(xrEnumerateViewConfigurationViews(instance, system, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 0,
                                               &n, nullptr));
    if (n != 2) {
      event("error", "Stereo views unavailable");
      goto cleanup;
    }
    configs.resize(n, {XR_TYPE_VIEW_CONFIGURATION_VIEW});
    XR_CHECK(xrEnumerateViewConfigurationViews(instance, system, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, n,
                                               &n, configs.data()));
    views.resize(n, {XR_TYPE_VIEW});
    uint32_t formats = 0;
    XR_CHECK(xrEnumerateSwapchainFormats(session, 0, &formats, nullptr));
    std::vector<int64_t> fs(formats);
    XR_CHECK(xrEnumerateSwapchainFormats(session, formats, &formats, fs.data()));
    int64_t chosen = GL_RGBA8;
    for (auto f : fs)
      if (f == GL_SRGB8_ALPHA8) {
        chosen = f;
        break;
      }
    bool srgb = chosen == GL_SRGB8_ALPHA8;
    const char* gpu = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
    const bool compact = compactRenderer(gpu);
    __android_log_print(ANDROID_LOG_INFO,"StillfieldXR",
                        "%s renderer profile on %s",compact?"compact":"full",
                        gpu?gpu:"Unknown GPU");
    for (auto &v : configs) {
      XrSwapchainCreateInfo sc{XR_TYPE_SWAPCHAIN_CREATE_INFO};
      sc.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
      sc.format = chosen;
      sc.sampleCount = 1;
      const auto baseSize=chooseEyeSize(compact,v.recommendedImageRectWidth,v.recommendedImageRectHeight,
                                         v.maxImageRectWidth,v.maxImageRectHeight);
      sc.width=baseSize.width;sc.height=baseSize.height;
      sc.faceCount = 1;
      sc.arraySize = 1;
      sc.mipCount = 1;
      Chain c;
      XrSwapchainCreateInfoFoveationFB ext{XR_TYPE_SWAPCHAIN_CREATE_INFO_FOVEATION_FB};
      ext.flags=XR_SWAPCHAIN_CREATE_FOVEATION_SCALED_BIN_BIT_FB;
      if(peripheral.supported)sc.next=&ext;
      XrResult created=xrCreateSwapchain(session,&sc,&c.handle);
      if(XR_FAILED(created)&&sc.next){
        sc.next=nullptr;
        created=xrCreateSwapchain(session,&sc,&c.handle);
      }
      if(XR_FAILED(created) && (sc.width!=v.recommendedImageRectWidth || sc.height!=v.recommendedImageRectHeight)){
        sc.width=v.recommendedImageRectWidth;
        sc.height=v.recommendedImageRectHeight;
        created=xrCreateSwapchain(session,&sc,&c.handle);
      }
      XR_CHECK(created);
      c.canFoveate=sc.next!=nullptr;
      if(c.canFoveate)peripheral.apply(session,c.handle);
      __android_log_print(ANDROID_LOG_INFO,"StillfieldXR","Eye %u x %u, recommended %u x %u",
                          sc.width,sc.height,v.recommendedImageRectWidth,v.recommendedImageRectHeight);
      c.width = sc.width;
      c.height = sc.height;
      // Even if only a larger runtime-recommended swapchain was accepted,
      // keep the compact viewport budget and submit its centered rectangle.
      c.baseWidth=std::min(c.width,int32_t(baseSize.width));
      c.baseHeight=std::min(c.height,int32_t(baseSize.height));
      uint32_t m = 0;
      XR_CHECK(xrEnumerateSwapchainImages(c.handle, 0, &m, nullptr));
      c.images.resize(m, {XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR});
      XR_CHECK(xrEnumerateSwapchainImages(c.handle, m, &m,
                                          reinterpret_cast<XrSwapchainImageBaseHeader *>(c.images.data())));
      chains.push_back(std::move(c));
    }
    scene = startScene(srgb,compact);
    if (!scene) {
      event("error", "scene");
      goto cleanup;
    }
    glGenFramebuffers(1, &fbo);
  }
  // Controller actions are always available. Hand tracking supplements them
  // when the runtime exposes XR_EXT_hand_tracking.
  {
    xrStringToPath(instance, "/user/hand/left", &input.left);
    xrStringToPath(instance, "/user/hand/right", &input.right);
    XrActionSetCreateInfo ai{XR_TYPE_ACTION_SET_CREATE_INFO};
    std::strcpy(ai.actionSetName, "stillfield");
    std::strcpy(ai.localizedActionSetName, "Stillfield");
    ai.priority = 0;
    XR_CHECK(xrCreateActionSet(instance, &ai, &input.set));
    XrPath subs[2] = {input.left, input.right};
    XrActionCreateInfo bi{XR_TYPE_ACTION_CREATE_INFO};
    std::strcpy(bi.actionName, "select");
    std::strcpy(bi.localizedActionName, "Select");
    bi.actionType = XR_ACTION_TYPE_FLOAT_INPUT;
    bi.countSubactionPaths = 2;
    bi.subactionPaths = subs;
    XR_CHECK(xrCreateAction(input.set, &bi, &input.select));
    XrActionCreateInfo pi{XR_TYPE_ACTION_CREATE_INFO};
    std::strcpy(pi.actionName, "aim_pose");
    std::strcpy(pi.localizedActionName, "Aim");
    pi.actionType = XR_ACTION_TYPE_POSE_INPUT;
    pi.countSubactionPaths = 2;
    pi.subactionPaths = subs;
    XR_CHECK(xrCreateAction(input.set, &pi, &input.aimPose));
    XrPath profile, leftSelect, rightSelect, leftAim, rightAim;
    XR_CHECK(xrStringToPath(instance, "/interaction_profiles/oculus/touch_controller", &profile));
    XR_CHECK(xrStringToPath(instance, "/user/hand/left/input/trigger/value", &leftSelect));
    XR_CHECK(xrStringToPath(instance, "/user/hand/right/input/trigger/value", &rightSelect));
    XR_CHECK(xrStringToPath(instance, "/user/hand/left/input/aim/pose", &leftAim));
    XR_CHECK(xrStringToPath(instance, "/user/hand/right/input/aim/pose", &rightAim));
    XrActionSuggestedBinding binds[4] = {{input.select, leftSelect}, {input.select, rightSelect},
                                         {input.aimPose, leftAim},  {input.aimPose, rightAim}};
    XrInteractionProfileSuggestedBinding sug{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
    sug.interactionProfile = profile;
    sug.countSuggestedBindings = 4;
    sug.suggestedBindings = binds;
    XR_CHECK(xrSuggestInteractionProfileBindings(instance, &sug));
    XrSessionActionSetsAttachInfo at{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
    at.countActionSets = 1;
    at.actionSets = &input.set;
    XR_CHECK(xrAttachSessionActionSets(session, &at));
    for (int i = 0; i < 2; i++) {
      XrActionSpaceCreateInfo si{XR_TYPE_ACTION_SPACE_CREATE_INFO};
      si.action = input.aimPose;
      si.subactionPath = i ? input.right : input.left;
      si.poseInActionSpace = identityPose();
      XR_CHECK(xrCreateActionSpace(session, &si, &aimSpace[i]));
    }
    if (handExt) {
      xrGetInstanceProcAddr(instance, "xrCreateHandTrackerEXT", (PFN_xrVoidFunction *)&createHand);
      xrGetInstanceProcAddr(instance, "xrDestroyHandTrackerEXT", (PFN_xrVoidFunction *)&destroyHand);
      xrGetInstanceProcAddr(instance, "xrLocateHandJointsEXT", (PFN_xrVoidFunction *)&locateHand);
      if (createHand && destroyHand && locateHand)
        for (int i = 0; i < 2; i++) {
          XrHandTrackerCreateInfoEXT hi{XR_TYPE_HAND_TRACKER_CREATE_INFO_EXT};
          hi.hand = i ? XR_HAND_RIGHT_EXT : XR_HAND_LEFT_EXT;
          hi.handJointSet = XR_HAND_JOINT_SET_DEFAULT_EXT;
          if (XR_FAILED(createHand(session, &hi, &hand[i])))
            hand[i] = XR_NULL_HANDLE;
        }
    }
  }
  __android_log_print(ANDROID_LOG_INFO,"StillfieldXR","Seated LOCAL, hand trackers %d/%d, aim extension %d",!!hand[0],!!hand[1],int(handAimExt));
  event("ready", "renderer");
  while (!quit.load()) {
    XrEventDataBuffer eb{XR_TYPE_EVENT_DATA_BUFFER};
    while (instance && xrPollEvent(instance, &eb) == XR_SUCCESS) {
      if (eb.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
        auto *e = reinterpret_cast<XrEventDataSessionStateChanged *>(&eb);
        state = e->state;
        __android_log_print(ANDROID_LOG_INFO, "StillfieldXR", "session state %d", int(state));
        if (state == XR_SESSION_STATE_READY && !running) {
          XrSessionBeginInfo bi{XR_TYPE_SESSION_BEGIN_INFO};
          bi.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
          XR_CHECK(xrBeginSession(session, &bi));
          running = true;
          if (refreshRateExt) {
            const XrResult requested = requestRefreshRate(session, 72.f);
            __android_log_print(ANDROID_LOG_INFO, "StillfieldXR",
                                "72 Hz request result %d", int(requested));
            if (XR_SUCCEEDED(requested) && XR_SUCCEEDED(getRefreshRate(session, &confirmedRefreshRate)))
              __android_log_print(ANDROID_LOG_INFO, "StillfieldXR",
                                  "display refresh readback %.2f Hz", confirmedRefreshRate);
          }
        }
        if (state == XR_SESSION_STATE_FOCUSED && !focused) {
          focused = true;
          centered = false;
          event("focus");
        }
        if (state != XR_SESSION_STATE_FOCUSED && focused) {
          focused = false;
          event("blur");
        }
        if (state == XR_SESSION_STATE_STOPPING && running) {
          XR_CHECK(xrEndSession(session));
          running = false;
        }
        if (state == XR_SESSION_STATE_LOSS_PENDING || state == XR_SESSION_STATE_EXITING)
          goto cleanup;
      } else if (eb.type == XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING)
        goto cleanup;
      else if (eb.type == XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING) {
        const auto *change = reinterpret_cast<const XrEventDataReferenceSpaceChangePending *>(&eb);
        if (change->referenceSpaceType == XR_REFERENCE_SPACE_TYPE_LOCAL)
          spaceChange = change->changeTime;
      }
      eb = {XR_TYPE_EVENT_DATA_BUFFER};
    }
    if ((!focused || !resumed.load()) && filmPart>=0) {
      endFilm(env, activity);
      filmPart=-1;
    }
    if (!running) {
      usleep(8000);
      continue;
    }
    XrFrameState fs{XR_TYPE_FRAME_STATE};
    XrFrameWaitInfo wi{XR_TYPE_FRAME_WAIT_INFO};
    XR_CHECK(xrWaitFrame(session, &wi, &fs));
    XrFrameBeginInfo fb{XR_TYPE_FRAME_BEGIN_INFO};
    XR_CHECK(xrBeginFrame(session, &fb));
    XrViewLocateInfo li{XR_TYPE_VIEW_LOCATE_INFO};
    li.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
    li.displayTime = fs.predictedDisplayTime;
    li.space = appSpace;
    XrViewState vs{XR_TYPE_VIEW_STATE};
    uint32_t vn = 0;
    XrSpaceLocation head{XR_TYPE_SPACE_LOCATION};
    if (fs.shouldRender && resumed.load()) {
      XR_CHECK(xrLocateViews(session, &li, &vs, (uint32_t)views.size(), &vn, views.data()));
      XR_CHECK(xrLocateSpace(viewSpace, appSpace, fs.predictedDisplayTime, &head));
    }
    constexpr auto validView = XR_VIEW_STATE_POSITION_VALID_BIT | XR_VIEW_STATE_ORIENTATION_VALID_BIT;
    constexpr auto validHead = XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
    bool render = vn == 2 && (vs.viewStateFlags & validView) == validView &&
                  (head.locationFlags & validHead) == validHead;
    Picture frame;
    XrPosef viewOrigin = origin, panel = origin;
    if (render) {
      if (spaceChange && fs.predictedDisplayTime >= spaceChange) {
        spaceChange = 0;
        centered = hearthPlaced = false;
      }
      bool requested = wantRecenter();
      if (!hearthPlaced || requested) {
        // Keep gravity upright, including when the headset starts tilted.
        // Transient system menus must never move a placed fire.
        const auto ahead = rotateQ(head.pose.orientation, {0,0,-1});
        const float a = .5f * std::atan2(-ahead.x,-ahead.z);
        hearthOrigin = {{0,std::sin(a),0,std::cos(a)},head.pose.position};
        XrSpaceLocation floor{XR_TYPE_SPACE_LOCATION};
        if (localFloor && XR_SUCCEEDED(xrLocateSpace(localFloor,appSpace,fs.predictedDisplayTime,&floor)) &&
            (floor.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT)) {
          float height = head.pose.position.y - floor.pose.position.y;
          if (height > .3f && height < 2.45f)
            hearthOrigin.position.y = floor.pose.position.y + .77f;
        }
        hearthPlaced = true;
      }
      if (!centered || requested) {
        origin = head.pose;
        cursor.reset();
        handLastValid[0]=handLastValid[1]=false;
        for(int i=0;i<2;++i){
          input.armed[i]=input.held[i]=false;
          input.toolPressReady[i]=false;
          input.openHand[i]=input.openTrigger[i]=false;
        }
        air.reset();
        centered = true;
      }
      frame = picture();
      viewOrigin = panel = origin;
      if (frame.camp && frame.skies < 0) {
        frame.seatUI = true;
        viewOrigin = hearthOrigin;
        viewOrigin.position.y = std::min(viewOrigin.position.y,head.pose.position.y+.63f);
        const auto h = relativePoint(head.pose.position,viewOrigin);
        const float x=h.x, z=h.z+2.24f, r=std::hypot(x,z);
        if (r > .025f) {
          frame.campFacing[0]=x/r;
          frame.campFacing[1]=z/r;
        }
        const float a=.5f*std::atan2(frame.campFacing[0],frame.campFacing[1]);
        panel = {mulQ(viewOrigin.orientation,{0,std::sin(a),0,std::cos(a)}),head.pose.position};
      }
    }
    // Sample only Touch and hands for selection. Head pose is never a pointer.
    if (render && focused) {
      XrActiveActionSet activeSet{input.set, XR_NULL_PATH};
      XrActionsSyncInfo sync{XR_TYPE_ACTIONS_SYNC_INFO};
      sync.countActiveActionSets = 1;
      sync.activeActionSets = &activeSet;
      bool syncOK = xrSyncActions(session, &sync) == XR_SUCCESS;
      int activePointer = input.held[0] ? 0 : (input.held[1] ? 1 : -1);
      if (input.held[0] && input.held[1]) {
        input.held[1] = false;
        input.armed[1] = false;
        input.toolPressReady[1] = false;
        activePointer = 0;
      }
      const double now=double(fs.predictedDisplayTime)*1.e-9;
      auto v3=[](XrVector3f p){return ControlCursor::V{p.x,p.y,p.z};};
      for (int handIndex = 0; handIndex < 2; handIndex++) {
        int i = handIndex;
        bool controllerPointer = false, handPointer = false;
        bool controllerDown = false, handDown = false;
        float controllerX = 99, controllerY = 99, handX = 99, handY = 99;
        XrActionStateGetInfo get{XR_TYPE_ACTION_STATE_GET_INFO};
        get.subactionPath = handIndex ? input.right : input.left;
        XrActionStateFloat bs{XR_TYPE_ACTION_STATE_FLOAT};
        get.action = input.select;
        if (syncOK && XR_SUCCEEDED(xrGetActionStateFloat(session, &get, &bs)) && bs.isActive)
          controllerDown = bs.currentState > (input.held[i] ? .35f : .65f);
        XrActionStatePose ps{XR_TYPE_ACTION_STATE_POSE};
        get.action = input.aimPose;
        if (syncOK && aimSpace[i] && XR_SUCCEEDED(xrGetActionStatePose(session, &get, &ps)) && ps.isActive) {
          XrSpaceLocation loc{XR_TYPE_SPACE_LOCATION};
          if (XR_SUCCEEDED(xrLocateSpace(aimSpace[i], appSpace, fs.predictedDisplayTime, &loc)) &&
              (loc.locationFlags & validHead) == validHead) {
            controllerPointer = rayOnPlane(loc.pose,panel,&controllerX,&controllerY);
            if(controllerPointer){
              auto direction=rotateQ(loc.pose.orientation,{0,0,-1});
              cursor.observe(now,i,false,v3(loc.pose.position),v3(direction),controllerX,controllerY,
                             bs.isActive && bs.currentState>.14f);
            }
          }
        }
        if (hand[handIndex] && locateHand) {
          joints[handIndex].fill({});
          XrHandJointsLocateInfoEXT ji{XR_TYPE_HAND_JOINTS_LOCATE_INFO_EXT};
          ji.baseSpace = appSpace;
          ji.time = fs.predictedDisplayTime;
          XrHandTrackingAimStateFB handAim{XR_TYPE_HAND_TRACKING_AIM_STATE_FB};
          XrHandJointLocationsEXT jl{XR_TYPE_HAND_JOINT_LOCATIONS_EXT};
          jl.next = handAimExt ? &handAim : nullptr;
          jl.isActive = XR_FALSE;
          jl.jointCount = XR_HAND_JOINT_COUNT_EXT;
          jl.jointLocations = joints[handIndex].data();
          if (XR_SUCCEEDED(locateHand(hand[handIndex], &ji, &jl)) && jl.isActive) {
            if(handAimExt&&(handAim.status&XR_HAND_TRACKING_AIM_SYSTEM_GESTURE_BIT_FB)){
              handLastValid[i]=false;
              cursor.forget(i,true);
              if(input.fromHand[i]){
                input.held[i]=false;
                input.toolPressReady[i]=false;
                if(activePointer==i)activePointer=-1;
              }
              input.armed[i]=false;
            }else{
            const bool aimValid = handAimExt &&
                                  (handAim.status & XR_HAND_TRACKING_AIM_VALID_BIT_FB) != 0 &&
                                  rayOnPlane(handAim.aimPose, panel, &handX, &handY);
            if (aimValid) {
              handPointer = true;
              handDown = (handAim.status & XR_HAND_TRACKING_AIM_INDEX_PINCHING_BIT_FB) != 0 ||
                         handAim.pinchStrengthIndex >= (input.held[i] ? .43f : .68f);
            } else {
              const auto &thumb = joints[handIndex][XR_HAND_JOINT_THUMB_TIP_EXT];
              const auto &index = joints[handIndex][XR_HAND_JOINT_INDEX_TIP_EXT];
              const auto &proximal = joints[handIndex][XR_HAND_JOINT_INDEX_PROXIMAL_EXT];
              const bool positions = (thumb.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) &&
                                     (index.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) &&
                                     (proximal.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT);
              if (positions) {
                const auto &a = thumb.pose.position;
                const auto &b = index.pose.position;
                float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
                float radius=input.held[i]?.038f:.026f;
                handDown = dx * dx + dy * dy + dz * dz < radius * radius;
                handPointer = pointsRayOnPlane(proximal.pose.position, b, panel, &handX, &handY);
              }
            }
            if (handPointer && std::isfinite(handX) && std::isfinite(handY)) {
              const float gap=float(fs.predictedDisplayTime-handLastAt[i])*1e-9f;
              if(handLastValid[i]&&gap>0&&gap<.09f){
                const float speed=std::hypot(handX-handLastX[i],handY-handLastY[i]);
                const float a=1.f-std::exp(-gap*(speed>.17f?91.f:34.f));
                handX=handLastX[i]+a*(handX-handLastX[i]);
                handY=handLastY[i]+a*(handY-handLastY[i]);
              }
              handLastX[i] = handX;
              handLastY[i] = handY;
              handLastAt[i] = fs.predictedDisplayTime;
              handLastValid[i] = true;
              // Measure physical hand movement separately from the smoothed
              // panel projection. The FB aim ray can move with the head.
              const auto &finger=joints[i][XR_HAND_JOINT_INDEX_TIP_EXT];
              const auto &base=joints[i][XR_HAND_JOINT_INDEX_PROXIMAL_EXT];
              if((finger.locationFlags&XR_SPACE_LOCATION_POSITION_VALID_BIT)&&
                 (base.locationFlags&XR_SPACE_LOCATION_POSITION_VALID_BIT)){
                auto a=base.pose.position,b=finger.pose.position;
                float dx=b.x-a.x,dy=b.y-a.y,dz=b.z-a.z;
                float len=std::sqrt(dx*dx+dy*dy+dz*dz);
                if(len>.015f)
                  cursor.observe(now,i,true,v3(b),{dx/len,dy/len,dz/len},handX,handY,handDown);
              }else if(aimValid){
                cursor.observe(now,i,true,v3(handAim.aimPose.position),
                               v3(rotateQ(handAim.aimPose.orientation,{0,0,-1})),handX,handY,handDown);
              }
            }
            }
          }
        }
        // A lost ray can fade visually but must never become a release.
        if(!handPointer && fs.predictedDisplayTime-handLastAt[i]>=180000000LL)
          handLastValid[i]=false;
        // A live controller cannot arm a hand that reappears already
        // pinching (or the reverse). Loss of trigger data cancels a hold.
        if(!handPointer || !handDown)input.openHand[i]=handPointer;
        controllerPointer=controllerPointer&&bs.isActive;
        if(!controllerPointer || !controllerDown)input.openTrigger[i]=controllerPointer;
        bool down = false, fromHand = false, tracked = false;
        float x = 99, y = 99;
        if (input.held[i] && input.fromHand[i]) {
          tracked = handPointer;
          down = handDown;
          fromHand = true;
          x = handX;
          y = handY;
        } else if (input.held[i]) {
          tracked = controllerPointer;
          down = controllerDown;
          x = controllerX;
          y = controllerY;
        } else if (handDown && handPointer) {
          tracked = true;
          down = true;
          fromHand = true;
          x = handX;
          y = handY;
        } else if (controllerDown && controllerPointer) {
          tracked = true;
          down = true;
          x = controllerX;
          y = controllerY;
        } else if (handPointer) {
          tracked = true;
          x = handX;
          y = handY;
        } else if (controllerPointer) {
          tracked = true;
          x = controllerX;
          y = controllerY;
        }
        if (activePointer >= 0 && activePointer != i && !input.held[i] && down) {
          // A second, already closed pinch must not click when the first opens.
          input.armed[i] = false;
          continue;
        }
        // Require an observed release before arming on first acquisition or after lost tracking.
        if (!tracked) {
          input.armed[i] = input.held[i] = false;
          input.fromHand[i] = false;
          input.toolPressReady[i] = false;
          if (activePointer == i)
            activePointer = -1;
          continue;
        }
        if (!input.armed[i]) {
          input.armed[i] = !down;
          continue;
        }
        if (down && !input.held[handIndex]) {
          if(!(fromHand?input.openHand[i]:input.openTrigger[i]))continue;
          input.held[handIndex] = true;
          input.fromHand[handIndex] = fromHand;
          input.holdSent[handIndex] = false;
          input.toolPressReady[handIndex] = !frame.fireside ||
              cursor.toolsReady(now,i,fromHand,x,y);
          input.downAt[handIndex] = fs.predictedDisplayTime;
          input.downX[handIndex] = x;
          input.downY[handIndex] = y;
          activePointer = handIndex;
          aim(x, y);
          event("down", handIndex ? "right" : "left");
        }
        if (down && input.held[handIndex] && !input.holdSent[handIndex] &&
            fs.predictedDisplayTime - input.downAt[handIndex] >= 800000000LL) {
          input.holdSent[handIndex] = true;
          aim(input.downX[handIndex], input.downY[handIndex]);
          if(input.toolPressReady[handIndex] && !frame.fireside)
            event("hold", handIndex ? "right" : "left");
        }
        if (!down && input.held[handIndex]) {
          const bool readyNow=!frame.fireside ||
              cursor.toolsReady(now,i,input.fromHand[i],x,y);
          if (!input.holdSent[i] && input.toolPressReady[i] && readyNow &&
              fs.predictedDisplayTime - input.downAt[i] >= 45000000LL) {
            aim(input.downX[i], input.downY[i]);
            event(input.fromHand[i] ? "pinch" : "tap", handIndex ? "right" : "left");
          }
          input.held[handIndex] = false;
          input.fromHand[handIndex] = false;
          input.toolPressReady[handIndex] = false;
          if (activePointer == handIndex)
            activePointer = -1;
        }
      }
      // Update both eyes in the same frame. The raw press coordinates
      // used by aim()/event() never come from the visual edge hint.
      const int owner=activePointer>=0?ControlCursor::slot(activePointer,input.fromHand[activePointer]):-1;
      const auto dot=cursor.display(now,frame.camp&&frame.fireside,owner,
                                   owner>=0?input.downX[activePointer]:99.f,
                                   owner>=0?input.downY[activePointer]:99.f);
      if(frame.cursorEnabled){
        frame.cursorX=dot.x;frame.cursorY=dot.y;frame.cursorAlpha=dot.opacity;
        frame.cursorToolsReady=frame.fireside&&dot.toolsReady;
      }
    } else {
      cursor.reset();
      for (int i = 0; i < 2; i++) {
        input.held[i] = input.armed[i] = false;
        input.toolPressReady[i] = false;
        input.openHand[i]=input.openTrigger[i]=false;
        handLastValid[i]=false;
        input.fromHand[i] = false;
      }
      aim(99,99);
    }
    std::array<XrCompositionLayerProjectionView, 2> pv{};
    XrCompositionLayerProjection layer{XR_TYPE_COMPOSITION_LAYER_PROJECTION};
    const bool isCamp=frame.camp && frame.skies<0;
    XrCompositionLayerSettingsFB settings{XR_TYPE_COMPOSITION_LAYER_SETTINGS_FB};
    if(filterExt && isCamp){
      settings.layerFlags=clarity.tier<2 ? XR_COMPOSITION_LAYER_SETTINGS_QUALITY_SHARPENING_BIT_FB
                                         : XR_COMPOSITION_LAYER_SETTINGS_NORMAL_SHARPENING_BIT_FB;
      layer.next=&settings; // lifetime extends through xrEndFrame
    }
    XrCompositionLayerBaseHeader *layers[1] = {reinterpret_cast<XrCompositionLayerBaseHeader *>(&layer)};
    XrFrameEndInfo fe{XR_TYPE_FRAME_END_INFO};
    fe.displayTime = fs.predictedDisplayTime;
    fe.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    if (!render || !focused) air.reset();
    if (render) {
      if (focused && frame.camp && frame.skies<0) {
        // AirColumn works in the seat's tangent plane. Rotate its velocity
        // samples back into the fixed hearth before advecting the gas.
        const auto local=relativePose(head.pose,panel);
        const auto forward=rotateQ(local.orientation,{0,0,-1});
        const auto offset=rotateQ(local.orientation,{0,-.10f,-.044f});
        const auto h=relativePoint(head.pose.position,viewOrigin);
        const float r=std::hypot(h.x,h.z+2.24f);
        frame.resetFire=air.last<0;
        air.step(frame.time,frame.fire[0],forward.x,forward.y,forward.z,frame.air,
                 offset.x,h.y+offset.y,r-2.24f+offset.z,frame.impact);
        for (int j=0;j<6;j+=2) {
          const float x=frame.air[j],z=frame.air[j+1];
          frame.air[j]=x*frame.campFacing[1]+z*frame.campFacing[0];
          frame.air[j+1]=z*frame.campFacing[1]-x*frame.campFacing[0];
        }
        frame.quench=air.quench;
      } else air.reset();
      // Latch the same clip, playback time and frame for the two eyes.
      const float scoreTime=frame.skies-frame.introSeconds;
      const bool liveFilm=frame.skies<0;
      const float filmClock=liveFilm?frame.filmAge:frame.skies;
      const int next=liveFilm ? frame.sereneClip : scoreTime>=60.f ? -1 :
                     scoreTime<0.f ? 0 : 1+static_cast<int>(scoreTime/20.f);
      if (focused && resumed.load() && next>=0 && (STILLFIELD_FILMS & (1<<next))) {
        if (next!=filmPart) {
          filmPart=next;
          filmAt=-1;
        }
        frame.film=updateFilm(env,activity,filmPart);
        if (frame.film) {
          if (filmAt<0) filmAt=filmClock;
          frame.filmMix=std::clamp((filmClock-filmAt)/(liveFilm?.58f:next==0?.36f:2.f),0.f,1.f);
          if(liveFilm)frame.filmMix*=std::clamp((frame.filmLength-filmClock)/1.15f,0.f,1.f);
        }
      } else if (filmPart>=0) {
        endFilm(env,activity);
        filmPart=-1;
      }
      for (uint32_t i = 0; i < 2; i++) {
        uint32_t idx = 0;
        Chain &c = chains[i];
        XrSwapchainImageAcquireInfo ac{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
        XR_CHECK(xrAcquireSwapchainImage(c.handle, &ac, &idx));
        XrSwapchainImageWaitInfo sw{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};
        sw.timeout = 50000000;
        XrResult result;
        do {
          result = xrWaitSwapchainImage(c.handle, &sw);
        } while (result == XR_TIMEOUT_EXPIRED && !quit.load());
        if (quit.load())
          goto cleanup;
        XR_CHECK(result);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, c.images[idx].image, 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
          event("error", "Incomplete eye buffer");
          goto cleanup;
        }
        const auto size=CampClarity::eye(c.baseWidth,c.baseHeight,isCamp?clarity.tier:0);
        const int renderWidth=size.w, renderHeight=size.h;
        frame.viewportX=(c.width-renderWidth)/2;
        frame.viewportY=(c.height-renderHeight)/2;
        glViewport(frame.viewportX,frame.viewportY,renderWidth,renderHeight);
        glClearColor(0.f, 0.f, 0.f, 1.f);
        glClear(GL_COLOR_BUFFER_BIT);
        if(frame.seatUI)frame.panelEye=relativePose(views[i].pose,panel);
        drawScene(frame, relativePose(views[i].pose, viewOrigin), views[i].fov, renderWidth, renderHeight);
        glFlush();
        XrSwapchainImageReleaseInfo rel{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
        XR_CHECK(xrReleaseSwapchainImage(c.handle, &rel));
        pv[i] = {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW};
        // The compositor takes unmodified LOCAL poses. Recenter only the drawn scene.
        pv[i].pose = views[i].pose;
        pv[i].fov = views[i].fov;
        pv[i].subImage = {c.handle, {{frame.viewportX,frame.viewportY}, {renderWidth,renderHeight}}, 0};
      }
      layer.space = appSpace;
      layer.viewCount = 2;
      layer.views = pv.data();
      fe.layerCount = 1;
      fe.layers = layers;
    }
    XR_CHECK(xrEndFrame(session, &fe));
    if (render && focused && frame.camp && frame.skies < 0) {
      // Measure real elapsed time between submissions. Predicted display
      // times can stay evenly spaced even when a GPU misses deadlines.
      const auto now=std::chrono::steady_clock::now();
      if (!campFrames) campFirstFrameTime=now;
      ++campFrames;
      if (campFrames==CampClarity::windows+1) {
        const double seconds=std::chrono::duration<double>(now-campFirstFrameTime).count();
        const double submittedHz=double(CampClarity::windows) / std::max(.000001,seconds);
        const double predictedHz = fs.predictedDisplayPeriod > 0
            ? 1.e9 / double(fs.predictedDisplayPeriod) : 0.;
        __android_log_print(ANDROID_LOG_INFO, "StillfieldXR",
                            "Campfire submitted stereo %llu frames %.2f Hz, predicted %.2f Hz",
                            static_cast<unsigned long long>(campFrames-1), submittedHz, predictedHz);
        const int previous=clarity.tier;
        // A missed frame can double the predicted period. Prefer the actual
        // display rate when the runtime provided it.
        const double target=confirmedRefreshRate>=60 ? confirmedRefreshRate : predictedHz;
        if(clarity.observe(submittedHz,target)){
          if((previous==0)!=(clarity.tier==0)){
            for(const auto &chain:chains)if(chain.canFoveate)
              peripheral.applyLevel(session,chain.handle,clarity.tier?
                  XR_FOVEATION_LEVEL_MEDIUM_FB:XR_FOVEATION_LEVEL_LOW_FB);
          }
          const auto size=CampClarity::eye(chains[0].baseWidth,chains[0].baseHeight,clarity.tier);
          __android_log_print(ANDROID_LOG_INFO,"StillfieldXR",
                              "Campfire detail %d, eye %d x %d",clarity.tier,size.w,size.h);
        }
        campFrames = 1;
        campFirstFrameTime = std::chrono::steady_clock::now();
      }
    } else {
      campFrames=0;
      clarity.interrupt();
    }
    if(render && focused && frame.camp && frame.skies<0 && campSceneReady())submittedCamp(frame);
    if (render && !firstFrame) {
      firstFrame = true;
      __android_log_print(ANDROID_LOG_INFO, "StillfieldXR", "first stereo frame submitted");
      event("ready", "frame");
    }
  }
cleanup:
  if (filmPart>=0) endFilm(env,activity);
  if (running && session)
    xrRequestExitSession(session);
  for (auto &s : chains)
    if (s.handle)
      xrDestroySwapchain(s.handle);
  for (auto &s : aimSpace)
    if (s)
      xrDestroySpace(s);
  if (input.set)
    xrDestroyActionSet(input.set);
  for (auto h : hand)
    if (h && destroyHand)
      destroyHand(h);
  if (viewSpace)
    xrDestroySpace(viewSpace);
  if (localFloor)
    xrDestroySpace(localFloor);
  if (appSpace)
    xrDestroySpace(appSpace);
  if (fbo)
    glDeleteFramebuffers(1, &fbo);
  if (session)
    xrDestroySession(session);
  if (scene)
    endScene();
  if (instance)
    xrDestroyInstance(instance);
  egl.close();
  event("end", "closed");
  if (attached)
    vm->DetachCurrentThread();
}
} // namespace still
