#pragma once
#include <jni.h>
#include <GLES3/gl3.h>

namespace still {
// Called once per XR frame before either eye is drawn. Returns an ordinary
// GL_TEXTURE_2D containing the latest decoded frame, or zero when unavailable.
GLuint updateFilm(JNIEnv *env, jobject activity, int scene);
// Releases MediaPlayer, SurfaceTexture and GL objects on the XR GL thread.
void endFilm(JNIEnv *env, jobject activity);
}
