#pragma once
#include <atomic>
#include <cstdint>
#include <jni.h>
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#define XR_USE_PLATFORM_ANDROID
#define XR_USE_GRAPHICS_API_OPENGL_ES
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

namespace still {
// Activity is a JNI global reference owned by the caller for the entire call.
// runXR runs on a dedicated thread, attaches to JavaVM, and returns after cleanup.
void runXR(JavaVM *vm, jobject activity, std::atomic<bool> &quit, std::atomic<bool> &resumed);
// Called by runXR. "down" marks onset, "tap"/"pinch" a short release,
// "hold" a long press. Other events cover lifecycle and diagnostics.
void event(const char *name, const char *detail = "");
bool wantRecenter();
void aim(float x, float y);
// Called once per frame before rendering. View pose is relative to the initial
// centered head pose, not raw world space. Same reference for the two eyes.
struct Picture {
  int viewportX = 0, viewportY = 0;
  float liveSeconds = -1, worlds[3] = {}, opening = .38f, flow = 0, pulse = 0;
  float energy = 0, rate = 0, depth = 0, bloom = 0, drift = 0;
  bool camp = false;
  bool fireside = false;
  // Campfire scenery style. This is deliberately separate from camp so the
  // user can change the look without restarting the breathing journey.
  bool emberTide = false;
  bool campTracker = false;
  bool resetFire = false;
  float campFacing[2] = {0,1}; // shared horizontal direction from pit to head
  bool seatUI = false;
  XrPosef panelEye{}; // render and hit-test in the same seat-relative frame
  float fire[4] = {}; // gust, heat, ignition, light from completed sets
  float fuel[3] = {}; // combustion front, quiet, return
  float drawIn = 0, emberSoft = 0, rustle = 0;
  float air[8] = {}; // base XZ, middle XZ, tip XZ, middle and tip lift
  float impact[4] = {0,.42f,0,0}; // jet center, height, residual heat, coal position
  float quench = 0; // fraction of open flame stripped by sustained airflow
  float coalFade=0,coalBeat=0;
  float skies = -1, introSeconds = 0, filmMix = 0;
  int sereneClip = -1;
  float filmAge = 0, filmLength = 0;
  GLuint film = 0;
  float time = 0, fill = 0, level = 0, still = 0, returning = 0, warm = 0, lift = 0, drop = 0, pan = 0;
  int night = 0; // 0 color, 1 red, 2 warm
  bool hud = true, gauge = false;
  bool cursorEnabled = false;
  float cursorX = 99, cursorY = 99, cursorAlpha = 0;
  bool cursorToolsReady = false;
};
Picture picture();
bool campSceneReady();
void submittedCamp(const Picture &frame);
// Renderer calls these on GL thread. lake is opaque RGBA8, HUD is premultiplied
// RGBA8 with transparent background. Both have top-left origin. Returns true if
// new pixels were uploaded by glTexImage2D on the current GL_TEXTURE_2D binding.
bool uploadLake();
bool uploadHud();
// Renderer implementation in scene.cpp. xr.cpp binds per-eye color framebuffer
// with no depth; GL_RGBA8 or GL_SRGB8_ALPHA8. Draw with head-relative pose.
bool startScene(bool srgb,bool compact);
void drawScene(const Picture &state, const XrPosef &eye, const XrFovf &fov, int width, int height);
void endScene();
} // namespace still
