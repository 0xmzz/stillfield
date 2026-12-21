#include "bridge.h"
#include "journey.h"
#include <android/bitmap.h>
#include <android/log.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>

namespace still {
using Clock = std::chrono::steady_clock;
static std::mutex visualLock;
static Picture state;
static std::atomic<bool> closing{false}, foreground{false}, running{false}, recenter{false}, pointer{false};
static std::atomic<float> pointerX{99}, pointerY{99};
static std::atomic<int> nightMode{0};
static JavaVM *machine = nullptr;
static jobject owner = nullptr;
static jmethodID dispatch = nullptr;
static Clock::time_point began;
static Clock::time_point skiesStart,filmStart;
static Journey journey;
static Clock::time_point latestSignal;
// Sample the last successfully submitted stereo pair, after smoothing. The
// JS input and the XR submission get timestamps from the same native clock.
static std::atomic<bool> watching{false};
static std::atomic<float> firePan{0.f};
static jlong submitted[7]={};
static jlong micros(){
  return std::chrono::duration_cast<std::chrono::microseconds>(Clock::now().time_since_epoch()).count();
}
void submittedCamp(const Picture &frame){
  // Only the rendered gust's footprint goes to audio. No head pose
  // crosses JNI and no additional telemetry is required.
  firePan.store(std::clamp(frame.impact[0]/.31f,-1.f,1.f),std::memory_order_relaxed);
  if(!watching.load(std::memory_order_relaxed))return;
  const jlong stamp=micros();
  std::lock_guard<std::mutex> guard(visualLock);
  submitted[0]=stamp;
  submitted[1]=std::lround(10000*std::hypot(frame.air[2],frame.air[3]));
  submitted[2]=std::lround(10000*frame.fuel[1]);
  submitted[3]=std::lround(10000*frame.fuel[2]);
  // Only the actual displacement field and gather strength, never head pose or pulse.
  submitted[4]=std::lround(10000*frame.air[2]);
  submitted[5]=std::lround(10000*frame.air[3]);
  submitted[6]=std::lround(10000*frame.drawIn);
}
static float value(float v, float lo = 0, float hi = 1) {
  return std::isfinite(v) ? std::clamp(v, lo, hi) : 0;
}

struct Image {
  std::mutex lock;
  int width = 0, height = 0;
  bool dirty = false;
  std::vector<uint8_t> bytes;
  bool put(JNIEnv *env, jobject bitmap) {
    AndroidBitmapInfo info{};
    void *data = nullptr;
    if (!bitmap || AndroidBitmap_getInfo(env, bitmap, &info) != ANDROID_BITMAP_RESULT_SUCCESS ||
        info.format != ANDROID_BITMAP_FORMAT_RGBA_8888 || info.width > 4096 || info.height > 4096 ||
        AndroidBitmap_lockPixels(env, bitmap, &data) != ANDROID_BITMAP_RESULT_SUCCESS)
      return false;
    {
      std::lock_guard<std::mutex> guard(lock);
      width = info.width;
      height = info.height;
      bytes.resize(4 * width * height);
      if (info.stride == 4 * info.width)
        std::memcpy(bytes.data(), data, bytes.size());
      else
        for (int y = 0; y < height; y++)
          std::memcpy(bytes.data() + y * width * 4, static_cast<uint8_t *>(data) + y * info.stride,
                      width * 4);
      dirty = true;
    }
    AndroidBitmap_unlockPixels(env, bitmap);
    return true;
  }
  bool upload(bool always) {
    std::lock_guard<std::mutex> guard(lock);
    if (bytes.empty() || (!always && !dirty))
      return false;
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, bytes.data());
    dirty = false;
    return true;
  }
};
static Image lake, hud;
// Only the render thread reads these. A new UI texture can arrive between eyes.
static bool hudPending = true;
static Picture smooth;
static float lastFrame = -1;
bool uploadLake() { return lake.upload(true); }
bool uploadHud() {
  if (!hudPending)
    return false;
  hudPending = false;
  return hud.upload(false);
}
bool wantRecenter() { return recenter.exchange(false); }
void aim(float x, float y) {
  pointerX = x;
  pointerY = y;
}
Picture picture() {
  std::lock_guard<std::mutex> guard(visualLock);
  Picture p = state;
  if(p.skies>=0) p.skies=std::chrono::duration<float>(Clock::now()-skiesStart).count();
  const auto now=Clock::now();
  if(p.sereneClip>=0){
    p.filmAge=std::chrono::duration<float>(now-filmStart).count();
    if(p.filmAge>=p.filmLength || p.skies>=0)state.sereneClip=p.sereneClip=-1;
  }
  p.time = std::chrono::duration<float>(now - began).count();
  if(journey.choice!=Journey::off && p.skies<0) {
    p.camp=journey.choice==Journey::camp;
    p.liveSeconds=journey.elapsed(p.time);
    journey.weights(p.time,p.worlds);
  }
  if(p.liveSeconds<0 || now-latestSignal>std::chrono::milliseconds(400)){
    p.flow=p.pulse=p.energy=p.rate=p.depth=p.bloom=0;
    p.opening=.38f;
    for(float &v:p.fire)v=0;
    for(float &v:p.fuel)v=0;
    p.drawIn=p.emberSoft=p.rustle=0;
    p.coalFade=p.coalBeat=0;
  }
  hudPending = true;
  float dt = std::clamp(p.time - lastFrame, 0.f, .1f);
  auto follow = [&](float from, float to, float rate) {
    return lastFrame < 0 ? to : from + (to - from) * (-std::expm1(-dt * rate));
  };
  p.still = follow(smooth.still, p.still, 2.35f);
  p.returning = follow(smooth.returning, p.returning, 2.35f);
  p.lift = follow(smooth.lift, p.lift, 7.f);
  p.drop = follow(smooth.drop, p.drop, 7.f);
  p.warm = follow(smooth.warm, p.warm, 3.2f);
  p.level = follow(smooth.level, p.level, 19.f);
  p.fill = follow(smooth.fill, p.fill, 21.f);
  p.pan = follow(smooth.pan, p.pan, 8.f);
  p.opening=follow(smooth.opening,p.opening,10.f);
  p.flow=follow(smooth.flow,p.flow,12.f);
  p.pulse=follow(smooth.pulse,p.pulse,16.f);
  p.energy=follow(smooth.energy,p.energy,32.f);
  p.rate=follow(smooth.rate,p.rate,16.f);
  p.depth=follow(smooth.depth,p.depth,22.f);
  p.bloom=follow(smooth.bloom,p.bloom,25.f);
  for(int i=0;i<4;i++){
    p.fire[i]=p.camp?follow(smooth.fire[i],p.fire[i],i==0?72.f:i==3?.62f:18.f):0.f;
  }
  for(int i=0;i<3;i++)p.fuel[i]=p.camp?follow(smooth.fuel[i],p.fuel[i],12.f):0.f;
  p.drawIn=p.camp?follow(smooth.drawIn,p.drawIn,32.f):0.f;
  p.emberSoft=p.camp?follow(smooth.emberSoft,p.emberSoft,6.f):0.f;
  p.rustle=p.camp?follow(smooth.rustle,p.rustle,48.f):0.f;
  p.coalFade=p.camp?follow(smooth.coalFade,p.coalFade,14.f):0.f;
  p.coalBeat=p.camp?follow(smooth.coalBeat,p.coalBeat,35.f):0.f;
  // Integrate speed once per stereo pair. Only drifting details see this
  // clock. A tempo change can't jump the horizon, timeline or film.
  const float speed=.20f+p.energy*(.58f+2.42f*p.rate)+.44f*p.depth+.38f*p.bloom;
  p.drift=smooth.drift+dt*speed;
  lastFrame = p.time;
  smooth = p;
  p.night = nightMode.load();
  // Rendering consumes the current XR sample. The atomic coordinates
  // are reserved for input events, which may have captured an earlier press.
  p.cursorEnabled = pointer.load();
  return p;
}
void event(const char *name, const char *detail) {
  if (closing || !owner || !dispatch)
    return;
  JNIEnv *env = nullptr;
  bool attach = machine->GetEnv(reinterpret_cast<void **>(&env), JNI_VERSION_1_6) != JNI_OK;
  if (attach && machine->AttachCurrentThread(&env, nullptr) != JNI_OK)
    return;
  jstring n = env->NewStringUTF(name), d = env->NewStringUTF(detail ? detail : "");
  env->CallVoidMethod(owner, dispatch, n, d, pointerX.load(), pointerY.load());
  env->DeleteLocalRef(n);
  env->DeleteLocalRef(d);
  if (env->ExceptionCheck()) {
    env->ExceptionDescribe();
    env->ExceptionClear();
  }
  if (attach)
    machine->DetachCurrentThread();
}
#define METHOD(t, n) extern "C" JNIEXPORT t JNICALL Java_dev_stillfield_direct_LakeActivity_##n
METHOD(void, watchXR)(JNIEnv *, jobject, jboolean on){
  std::lock_guard<std::mutex> guard(visualLock);
  watching=on;
  for(auto &x:submitted)x=0;
}
METHOD(jboolean, beginXR)(JNIEnv *env, jobject self, jobject image, jobject initialHud) {
  if (running.exchange(true))
    return JNI_FALSE;
  if (!lake.put(env, image) || !hud.put(env, initialHud)) {
    running = false;
    return JNI_FALSE;
  }
  closing = false;
  foreground = false;
  recenter = false;
  pointer = false;
  aim(99,99);
  lastFrame = -1;
  hudPending = true;
  {
    std::lock_guard<std::mutex> guard(visualLock);
    state = Picture{};
    journey=Journey{};
    smooth=Picture{};
  }
  began = Clock::now();
  env->GetJavaVM(&machine);
  owner = env->NewGlobalRef(self);
  dispatch =
      env->GetMethodID(env->GetObjectClass(self), "onXrEvent", "(Ljava/lang/String;Ljava/lang/String;FF)V");
  std::thread([]() {
    try {
      runXR(machine, owner, closing, foreground);
    } catch (const std::exception &e) {
      event("error", e.what());
    } catch (...) {
      event("error", "Native session failed");
    }
    event("finished");
    JNIEnv *end = nullptr;
    if (machine->AttachCurrentThread(&end, nullptr) == JNI_OK) {
      end->DeleteGlobalRef(owner);
      owner = nullptr;
      machine->DetachCurrentThread();
    }
    running = false;
  }).detach();
  return JNI_TRUE;
}
METHOD(void, foregroundXR)(JNIEnv *, jobject, jboolean yes) { foreground = yes; }
METHOD(void, stopXR)(JNIEnv *, jobject) {
  closing = true;
  foreground = false;
}
METHOD(void, centerXR)(JNIEnv *, jobject) { recenter = true; }
METHOD(void, worldXR)(JNIEnv *, jobject, jint mode) {
  std::lock_guard<std::mutex> guard(visualLock);
  journey.select(mode,std::chrono::duration<double>(Clock::now()-began).count());
}
METHOD(void, emberTideXR)(JNIEnv *, jobject, jboolean enabled) {
  // This changes only the Campfire scenery material. Journey, breath phase,
  // fire clock, audio and tracking state remain untouched.
  std::lock_guard<std::mutex> guard(visualLock);
  state.emberTide = enabled == JNI_TRUE;
  __android_log_print(ANDROID_LOG_INFO, "StillfieldScene", "Campfire scenery: %s",
                      state.emberTide ? "Ember Tide" : "Campfire");
}
METHOD(jfloat, responseXR)(JNIEnv *env, jobject, jfloat open, jfloat flow, jfloat pulse,
                          jfloat energy, jfloat rate, jfloat depth, jfloat bloom,
                          jfloat wind, jfloat heat, jfloat ignition, jfloat growth,
                          jfloat bed, jfloat dusk, jfloat glow,jfloat drawIn,jfloat soft,jfloat rustle,
                          jfloat fade,jfloat beat,jlongArray trace) {
  std::lock_guard<std::mutex> guard(visualLock);
  latestSignal=Clock::now();
  state.opening=value(open);
  state.flow=value(flow,-1,1);
  state.pulse=value(pulse);
  state.energy=value(energy);
  state.rate=value(rate);
  state.depth=value(depth);
  state.bloom=value(bloom);
  state.fire[0]=value(wind);state.fire[1]=value(heat);
  state.fire[2]=value(ignition);state.fire[3]=value(growth);
  state.fuel[0]=value(bed);state.fuel[1]=value(dusk);state.fuel[2]=value(glow);
  state.drawIn=value(drawIn);state.emberSoft=value(soft);
  state.rustle=value(rustle);
  state.coalFade=value(fade);state.coalBeat=value(beat);
  if(trace && watching){
    const jlong entry[]={micros(),submitted[0],submitted[1],submitted[2],submitted[3],submitted[4],submitted[5],submitted[6]};
    env->SetLongArrayRegion(trace,0,8,entry);
  }
  return journey.choice==Journey::camp ? firePan.load(std::memory_order_relaxed) : 0.f;
}
METHOD(void, sereneXR)(JNIEnv *, jobject, jint clip,jint durationMs) {
  std::lock_guard<std::mutex> guard(visualLock);
  filmStart=Clock::now();
  state.sereneClip=(clip>=0 && clip<4 && durationMs>0) ? clip : -1;
  state.filmLength=durationMs*.001f;
}
METHOD(void, skiesXR)(JNIEnv *, jobject, jint introMs) {
  std::lock_guard<std::mutex> guard(visualLock);
  state.sereneClip=-1;
  skiesStart = Clock::now();
  state.introSeconds = introMs > 0 ? introMs * .001f : 0.f;
  state.skies = introMs >= 0 ? 0.f : -1.f;
}
METHOD(void, paintXR)(JNIEnv *env, jobject, jobject image, jboolean show, jboolean showPointer, jint night, jboolean gauge, jboolean fireside, jboolean tracker) {
  if (show && image)
    hud.put(env, image);
  pointer = showPointer;
  nightMode = night;
  std::lock_guard<std::mutex> guard(visualLock);
  state.hud = show;
  state.gauge = gauge;
  state.fireside = fireside;
  state.campTracker = tracker;
}
METHOD(void, animateXR)
(JNIEnv *, jobject, jfloat fill, jfloat level, jfloat rest, jfloat back, jfloat warm, jfloat lift,
 jfloat drop, jfloat pan) {
  std::lock_guard<std::mutex> guard(visualLock);
  state.fill = value(fill);
  state.level = value(level);
  state.still = value(rest);
  state.returning = value(back);
  state.warm = value(warm);
  state.lift = value(lift);
  state.drop = value(drop);
  state.pan = value(pan, -1, 1);
}
} // namespace still
