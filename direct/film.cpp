#include "film.h"

#include <GLES2/gl2ext.h>
#include <android/log.h>

#include <array>
#include <cstddef>

namespace {

constexpr char kTag[] = "StillfieldFilm";
constexpr int kSceneCount = 4;
// Supersample the decoder surface into one shared wide texture. Both eyes
// sample it at headset resolution without allocating an 8K RGBA copy per eye.
constexpr int kWidth = 3360;
constexpr int kHeight = 1440;

GLuint g_externalTexture = 0;
GLuint g_outputTexture = 0;
GLuint g_framebuffer = 0;
GLuint g_vertexArray = 0;
GLuint g_vertexBuffer = 0;
GLuint g_program = 0;
GLint g_matrixLocation = -1;
int g_activeScene = -1;
int g_blockedScene = -1;
jlong g_lastTimestamp = -1;
bool g_ready = false;

jobject g_surfaceTexture = nullptr;
jmethodID g_updateTexImage = nullptr;
jmethodID g_getTransformMatrix = nullptr;
jmethodID g_getTimestamp = nullptr;

jfieldID g_filmField = nullptr;
jmethodID g_surfaceFor = nullptr;
jmethodID g_close = nullptr;
jmethodID g_failed = nullptr;
jmethodID g_consumeFrameAvailable = nullptr;

void logJniFailure(const char* operation) {
    __android_log_print(ANDROID_LOG_WARN, kTag, "JNI call failed: %s", operation);
}

bool clearJniException(JNIEnv* env, const char* operation) {
    if (env != nullptr && env->ExceptionCheck()) {
        env->ExceptionClear();
        logJniFailure(operation);
        return true;
    }
    return false;
}

bool glError(const char* operation) {
    const GLenum error = glGetError();
    if (error != GL_NO_ERROR) {
        __android_log_print(
            ANDROID_LOG_WARN,
            kTag,
            "GL call failed: %s (0x%x)",
            operation,
            static_cast<unsigned int>(error));
        return true;
    }
    return false;
}

void clearGlErrors() {
    while (glGetError() != GL_NO_ERROR) {
    }
}

GLuint compileShader(GLenum type, const char* source) {
    const GLuint shader = glCreateShader(type);
    if (shader == 0) {
        return 0;
    }

    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);

    GLint compiled = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (compiled != GL_TRUE) {
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

void freeGl() {
    if (g_framebuffer != 0) {
        glDeleteFramebuffers(1, &g_framebuffer);
    }
    if (g_vertexBuffer != 0) {
        glDeleteBuffers(1, &g_vertexBuffer);
    }
    if (g_vertexArray != 0) {
        glDeleteVertexArrays(1, &g_vertexArray);
    }
    if (g_program != 0) {
        glDeleteProgram(g_program);
    }
    if (g_outputTexture != 0) {
        glDeleteTextures(1, &g_outputTexture);
    }
    if (g_externalTexture != 0) {
        glDeleteTextures(1, &g_externalTexture);
    }

    g_framebuffer = 0;
    g_vertexBuffer = 0;
    g_vertexArray = 0;
    g_program = 0;
    g_outputTexture = 0;
    g_externalTexture = 0;
    g_matrixLocation = -1;
    g_ready = false;
    g_activeScene = -1;
    g_lastTimestamp = -1;
}

bool initGl() {
    clearGlErrors();

    static const char* vertexSource = R"GLSL(
        #version 300 es
        layout(location = 0) in vec2 aPosition;
        layout(location = 1) in vec2 aUv;
        uniform mat4 texMatrix;
        out vec2 vUv;
        void main() {
            gl_Position = vec4(aPosition, 0.0, 1.0);
            vUv = (texMatrix * vec4(aUv, 0.0, 1.0)).xy;
        }
    )GLSL";

    static const char* fragmentSource = R"GLSL(
        #version 300 es
        #extension GL_OES_EGL_image_external_essl3 : require
        precision highp float;
        uniform highp samplerExternalOES videoTexture;
        in vec2 vUv;
        out vec4 color;
        void main() {
            vec2 d = vec2(.25/3360.,.25/1440.);
            color = .25 * (texture(videoTexture,vUv+d) + texture(videoTexture,vUv-d)
                       + texture(videoTexture,vUv+vec2(d.x,-d.y))
                       + texture(videoTexture,vUv+vec2(-d.x,d.y)));
        }
    )GLSL";

    const GLuint vertexShader = compileShader(GL_VERTEX_SHADER, vertexSource);
    const GLuint fragmentShader = compileShader(GL_FRAGMENT_SHADER, fragmentSource);
    if (vertexShader == 0 || fragmentShader == 0) {
        if (vertexShader != 0) {
            glDeleteShader(vertexShader);
        }
        if (fragmentShader != 0) {
            glDeleteShader(fragmentShader);
        }
        return false;
    }

    g_program = glCreateProgram();
    glAttachShader(g_program, vertexShader);
    glAttachShader(g_program, fragmentShader);
    glLinkProgram(g_program);
    glDeleteShader(vertexShader);
    glDeleteShader(fragmentShader);

    GLint linked = GL_FALSE;
    glGetProgramiv(g_program, GL_LINK_STATUS, &linked);
    if (linked != GL_TRUE) {
        freeGl();
        return false;
    }

    g_matrixLocation = glGetUniformLocation(g_program, "texMatrix");
    const GLint samplerLocation = glGetUniformLocation(g_program, "videoTexture");
    if (g_matrixLocation < 0 || samplerLocation < 0) {
        freeGl();
        return false;
    }

    glGenTextures(1, &g_externalTexture);
    glBindTexture(GL_TEXTURE_EXTERNAL_OES, g_externalTexture);
    glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glGenTextures(1, &g_outputTexture);
    glBindTexture(GL_TEXTURE_2D, g_outputTexture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(
        GL_TEXTURE_2D,
        0,
        GL_RGBA8,
        kWidth,
        kHeight,
        0,
        GL_RGBA,
        GL_UNSIGNED_BYTE,
        nullptr);

    glGenFramebuffers(1, &g_framebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, g_framebuffer);
    glFramebufferTexture2D(
        GL_FRAMEBUFFER,
        GL_COLOR_ATTACHMENT0,
        GL_TEXTURE_2D,
        g_outputTexture,
        0);
    const GLenum framebufferStatus = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (framebufferStatus != GL_FRAMEBUFFER_COMPLETE) {
        freeGl();
        return false;
    }

    static const std::array<float, 16> quad = {
        -1.0f, -1.0f, 0.0f, 0.0f,
         1.0f, -1.0f, 1.0f, 0.0f,
        -1.0f,  1.0f, 0.0f, 1.0f,
         1.0f,  1.0f, 1.0f, 1.0f
    };

    glGenVertexArrays(1, &g_vertexArray);
    glGenBuffers(1, &g_vertexBuffer);
    glBindVertexArray(g_vertexArray);
    glBindBuffer(GL_ARRAY_BUFFER, g_vertexBuffer);
    glBufferData(
        GL_ARRAY_BUFFER,
        static_cast<GLsizeiptr>(quad.size() * sizeof(float)),
        quad.data(),
        GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(
        0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(
        1,
        2,
        GL_FLOAT,
        GL_FALSE,
        4 * sizeof(float),
        reinterpret_cast<const void*>(2 * sizeof(float)));

    glUseProgram(g_program);
    glUniform1i(samplerLocation, 0);

    if (glError("initialize film GL")) {
        freeGl();
        return false;
    }

    g_ready = true;
    return true;
}

bool resolveFilm(
    JNIEnv* env,
    jobject activity,
    jobject* filmOut) {
    if (env == nullptr || activity == nullptr || filmOut == nullptr) {
        return false;
    }

    if (g_filmField == nullptr) {
        const jclass activityClass = env->GetObjectClass(activity);
        if (clearJniException(env, "GetObjectClass(LakeActivity)")) {
            return false;
        }
        g_filmField = env->GetFieldID(
            activityClass,
            "film",
            "Ldev/stillfield/direct/FilmPlayer;");
        const bool failed = clearJniException(env, "GetFieldID(LakeActivity.film)");
        env->DeleteLocalRef(activityClass);
        if (failed || g_filmField == nullptr) {
            return false;
        }
    }

    const jobject film = env->GetObjectField(activity, g_filmField);
    if (clearJniException(env, "GetObjectField(LakeActivity.film)") || film == nullptr) {
        return false;
    }

    const jclass filmClass = env->GetObjectClass(film);
    if (clearJniException(env, "GetObjectClass(FilmPlayer)") || filmClass == nullptr) {
        env->DeleteLocalRef(film);
        return false;
    }

    if (g_surfaceFor == nullptr) {
        g_surfaceFor = env->GetMethodID(
            filmClass,
            "surfaceFor",
            "(II)Landroid/graphics/SurfaceTexture;");
    }
    if (g_close == nullptr) {
        g_close = env->GetMethodID(filmClass, "close", "()V");
    }
    if (g_failed == nullptr) {
        g_failed = env->GetMethodID(filmClass, "failed", "()Z");
    }
    if (g_consumeFrameAvailable == nullptr) {
        g_consumeFrameAvailable = env->GetMethodID(
            filmClass,
            "consumeFrameAvailable",
            "()Z");
    }

    const bool failed = clearJniException(env, "GetMethodID(FilmPlayer)");
    env->DeleteLocalRef(filmClass);
    if (failed
        || g_surfaceFor == nullptr
        || g_close == nullptr
        || g_failed == nullptr
        || g_consumeFrameAvailable == nullptr) {
        env->DeleteLocalRef(film);
        return false;
    }

    *filmOut = film;
    return true;
}

bool resolveSurfaceMethods(JNIEnv* env) {
    if (env == nullptr || g_surfaceTexture == nullptr) {
        return false;
    }

    const jclass surfaceClass = env->GetObjectClass(g_surfaceTexture);
    if (clearJniException(env, "GetObjectClass(SurfaceTexture)") || surfaceClass == nullptr) {
        return false;
    }

    g_updateTexImage = env->GetMethodID(surfaceClass, "updateTexImage", "()V");
    g_getTransformMatrix = env->GetMethodID(
        surfaceClass,
        "getTransformMatrix",
        "([F)V");
    g_getTimestamp = env->GetMethodID(surfaceClass, "getTimestamp", "()J");

    const bool failed = clearJniException(env, "GetMethodID(SurfaceTexture)");
    env->DeleteLocalRef(surfaceClass);
    if (failed
        || g_updateTexImage == nullptr
        || g_getTransformMatrix == nullptr
        || g_getTimestamp == nullptr) {
        return false;
    }
    return true;
}

void closeFilmPlayer(JNIEnv* env, jobject activity) {
    jobject film = nullptr;
    if (!resolveFilm(env, activity, &film)) {
        return;
    }
    env->CallVoidMethod(film, g_close);
    clearJniException(env, "FilmPlayer.close");
    env->DeleteLocalRef(film);
}

void freeSurface(JNIEnv* env, jobject activity) {
    closeFilmPlayer(env, activity);
    if (g_surfaceTexture != nullptr) {
        env->DeleteGlobalRef(g_surfaceTexture);
        g_surfaceTexture = nullptr;
    }
    g_updateTexImage = nullptr;
    g_getTransformMatrix = nullptr;
    g_getTimestamp = nullptr;
}

void blockScene(JNIEnv* env, jobject activity, int scene) {
    g_blockedScene = scene;
    freeSurface(env, activity);
    freeGl();
}

bool filmPlayerFailed(JNIEnv* env, jobject film) {
    const jboolean failed = env->CallBooleanMethod(film, g_failed);
    if (clearJniException(env, "FilmPlayer.failed")) {
        return true;
    }
    return failed == JNI_TRUE;
}

bool consumeFrameAvailable(JNIEnv* env, jobject film) {
    const jboolean available = env->CallBooleanMethod(
        film,
        g_consumeFrameAvailable);
    if (clearJniException(env, "FilmPlayer.consumeFrameAvailable")) {
        return false;
    }
    return available == JNI_TRUE;
}

}  // namespace

namespace still {

GLuint updateFilm(JNIEnv* env, jobject activity, int scene) {
    if (scene < 0) {
        endFilm(env, activity);
        return 0;
    }
    if (scene >= kSceneCount || env == nullptr || activity == nullptr) {
        return 0;
    }
    if (g_blockedScene == scene) {
        return 0;
    }

    jobject film = nullptr;
    if (!resolveFilm(env, activity, &film)) {
        return 0;
    }

    if (g_activeScene != scene) {
        if (g_activeScene >= 0) {
            freeSurface(env, activity);
            freeGl();
        }

        g_blockedScene = -1;
        if (!initGl()) {
            g_blockedScene = scene;
            env->DeleteLocalRef(film);
            return 0;
        }

        const jobject surfaceTexture = env->CallObjectMethod(
            film,
            g_surfaceFor,
            static_cast<jint>(scene),
            static_cast<jint>(g_externalTexture));
        if (clearJniException(env, "FilmPlayer.surfaceFor")
            || surfaceTexture == nullptr) {
            blockScene(env, activity, scene);
            env->DeleteLocalRef(film);
            return 0;
        }

        g_surfaceTexture = env->NewGlobalRef(surfaceTexture);
        env->DeleteLocalRef(surfaceTexture);
        if (clearJniException(env, "NewGlobalRef(SurfaceTexture)")
            || g_surfaceTexture == nullptr
            || !resolveSurfaceMethods(env)) {
            blockScene(env, activity, scene);
            env->DeleteLocalRef(film);
            return 0;
        }

        g_activeScene = scene;
        g_lastTimestamp = -1;
    }

    if (filmPlayerFailed(env, film)) {
        blockScene(env, activity, scene);
        env->DeleteLocalRef(film);
        return 0;
    }
    if (!consumeFrameAvailable(env, film)) {
        env->DeleteLocalRef(film);
        // The headset normally renders several times per video frame. Keep
        // showing the same image until its successor has actually arrived.
        return g_lastTimestamp < 0 ? 0 : g_outputTexture;
    }
    env->DeleteLocalRef(film);

    env->CallVoidMethod(g_surfaceTexture, g_updateTexImage);
    if (clearJniException(env, "SurfaceTexture.updateTexImage")) {
        blockScene(env, activity, scene);
        return 0;
    }

    const jlong timestamp = env->CallLongMethod(g_surfaceTexture, g_getTimestamp);
    if (clearJniException(env, "SurfaceTexture.getTimestamp")) {
        blockScene(env, activity, scene);
        return 0;
    }
    if (timestamp == g_lastTimestamp) {
        return g_outputTexture;
    }
    g_lastTimestamp = timestamp;

    const jfloatArray matrix = env->NewFloatArray(16);
    if (clearJniException(env, "NewFloatArray(transform)") || matrix == nullptr) {
        blockScene(env, activity, scene);
        return 0;
    }
    env->CallVoidMethod(g_surfaceTexture, g_getTransformMatrix, matrix);
    if (clearJniException(env, "SurfaceTexture.getTransformMatrix")) {
        env->DeleteLocalRef(matrix);
        blockScene(env, activity, scene);
        return 0;
    }

    std::array<jfloat, 16> transform{};
    env->GetFloatArrayRegion(matrix, 0, 16, transform.data());
    env->DeleteLocalRef(matrix);
    if (clearJniException(env, "GetFloatArrayRegion(transform)")) {
        blockScene(env, activity, scene);
        return 0;
    }

    GLint oldFramebuffer = 0;
    GLint oldProgram = 0;
    GLint oldVertexArray = 0;
    GLint oldArrayBuffer = 0;
    GLint oldActiveTexture = 0;
    GLint oldViewport[4] = {0, 0, 0, 0};
    GLint oldTexture2DUnit0 = 0;
    GLint oldExternalUnit0 = 0;

    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &oldFramebuffer);
    glGetIntegerv(GL_CURRENT_PROGRAM, &oldProgram);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &oldVertexArray);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &oldArrayBuffer);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &oldActiveTexture);
    glGetIntegerv(GL_VIEWPORT, oldViewport);

    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &oldTexture2DUnit0);
    glGetIntegerv(GL_TEXTURE_BINDING_EXTERNAL_OES, &oldExternalUnit0);

    const GLboolean blendEnabled = glIsEnabled(GL_BLEND);
    const GLboolean depthEnabled = glIsEnabled(GL_DEPTH_TEST);
    const GLboolean cullEnabled = glIsEnabled(GL_CULL_FACE);

    clearGlErrors();
    glBindFramebuffer(GL_FRAMEBUFFER, g_framebuffer);
    glViewport(0, 0, kWidth, kHeight);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_EXTERNAL_OES, g_externalTexture);
    glUseProgram(g_program);
    glBindVertexArray(g_vertexArray);
    glUniformMatrix4fv(g_matrixLocation, 1, GL_FALSE, transform.data());
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

    const bool drawFailed = glError("copy film frame");

    glBindVertexArray(static_cast<GLuint>(oldVertexArray));
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(oldArrayBuffer));
    glUseProgram(static_cast<GLuint>(oldProgram));
    glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(oldFramebuffer));
    glViewport(
        oldViewport[0],
        oldViewport[1],
        oldViewport[2],
        oldViewport[3]);

    if (blendEnabled == GL_TRUE) {
        glEnable(GL_BLEND);
    } else {
        glDisable(GL_BLEND);
    }
    if (depthEnabled == GL_TRUE) {
        glEnable(GL_DEPTH_TEST);
    } else {
        glDisable(GL_DEPTH_TEST);
    }
    if (cullEnabled == GL_TRUE) {
        glEnable(GL_CULL_FACE);
    } else {
        glDisable(GL_CULL_FACE);
    }

    // Texture bindings belong to texture unit zero; restore them before the
    // old active unit, otherwise the caller's active-unit state is corrupted.
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(oldTexture2DUnit0));
    glBindTexture(GL_TEXTURE_EXTERNAL_OES, static_cast<GLuint>(oldExternalUnit0));
    glActiveTexture(static_cast<GLenum>(oldActiveTexture));

    if (drawFailed) {
        blockScene(env, activity, scene);
        return 0;
    }
    return g_outputTexture;
}

void endFilm(JNIEnv* env, jobject activity) {
    if (env != nullptr && activity != nullptr) {
        freeSurface(env, activity);
    } else if (g_surfaceTexture != nullptr && env != nullptr) {
        env->DeleteGlobalRef(g_surfaceTexture);
        g_surfaceTexture = nullptr;
    }
    freeGl();
    g_blockedScene = -1;
}

}  // namespace still
