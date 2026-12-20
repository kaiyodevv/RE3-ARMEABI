// PocketTest: valida toolchain ARMv6, CPU, RAM e EGL/GLES 2.0 no Galaxy Pocket.
#include <jni.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <math.h>
#include <EGL/egl.h>
#include <GLES2/gl2.h>
#include <android/log.h>
#include <android_native_app_glue.h>
#include <cpu-features.h>

#define TAG "PocketTest"
#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, TAG, __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, TAG, __VA_ARGS__)

struct Engine {
    android_app* app;
    EGLDisplay display;
    EGLSurface surface;
    EGLContext context;
    GLuint program;
    GLint angleLoc;
    int width, height;
    int frames;
    double lastFpsTime;
    float t;
};

static double now() {
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec + ts.tv_nsec / 1e9;
}

static void logLong(const char* label, const char* s) {
    if (!s) { LOGI("%s: (null)", label); return; }
    size_t n = strlen(s);
    for (size_t i = 0; i < n; i += 700) {
        char buf[701];
        strncpy(buf, s + i, 700);
        buf[700] = 0;
        LOGI("%s: %s", label, buf);
    }
}

static void logSystemInfo() {
    AndroidCpuFamily fam = android_getCpuFamily();
    uint64_t f = android_getCpuFeatures();
    LOGI("CPU family=%d (1=ARM) features=0x%llx", (int)fam, (unsigned long long)f);
    if (fam == ANDROID_CPU_FAMILY_ARM) {
        LOGI("ARMv7=%d VFPv3=%d NEON=%d",
             (f & ANDROID_CPU_ARM_FEATURE_ARMv7) != 0,
             (f & ANDROID_CPU_ARM_FEATURE_VFPv3) != 0,
             (f & ANDROID_CPU_ARM_FEATURE_NEON) != 0);
    }
    LOGI("CPU count=%d", android_getCpuCount());

    FILE* fp = fopen("/proc/meminfo", "r");
    if (fp) {
        char line[128];
        int n = 0;
        while (fgets(line, sizeof(line), fp) && n < 4) {
            line[strcspn(line, "\n")] = 0;
            LOGI("meminfo: %s", line);
            n++;
        }
        fclose(fp);
    }
}

static GLuint compile(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, NULL);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetShaderInfoLog(s, sizeof(log), NULL, log);
        LOGE("shader error: %s", log);
    }
    return s;
}

static void initGL(Engine* e) {
    const char* vs =
        "attribute vec2 pos;\n"
        "uniform float angle;\n"
        "void main() {\n"
        "  float c = cos(angle), s = sin(angle);\n"
        "  gl_Position = vec4(c*pos.x - s*pos.y, s*pos.x + c*pos.y, 0.0, 1.0);\n"
        "}\n";
    const char* fs =
        "precision mediump float;\n"
        "void main() { gl_FragColor = vec4(1.0, 0.6, 0.1, 1.0); }\n";
    GLuint v = compile(GL_VERTEX_SHADER, vs);
    GLuint f = compile(GL_FRAGMENT_SHADER, fs);
    e->program = glCreateProgram();
    glAttachShader(e->program, v);
    glAttachShader(e->program, f);
    glBindAttribLocation(e->program, 0, "pos");
    glLinkProgram(e->program);
    GLint ok = 0;
    glGetProgramiv(e->program, GL_LINK_STATUS, &ok);
    LOGI("program link status=%d", ok);
    e->angleLoc = glGetUniformLocation(e->program, "angle");
}

static int initDisplay(Engine* e) {
    e->display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    eglInitialize(e->display, 0, 0);

    const EGLint attribs[] = {
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT,
        EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
        EGL_RED_SIZE, 5, EGL_GREEN_SIZE, 6, EGL_BLUE_SIZE, 5,
        EGL_NONE
    };
    EGLConfig config;
    EGLint numConfigs = 0, format = 0;
    if (!eglChooseConfig(e->display, attribs, &config, 1, &numConfigs) || numConfigs < 1) {
        LOGE("eglChooseConfig falhou (sem config GLES2 RGB565)");
        return -1;
    }
    eglGetConfigAttrib(e->display, config, EGL_NATIVE_VISUAL_ID, &format);
    ANativeWindow_setBuffersGeometry(e->app->window, 0, 0, format);

    e->surface = eglCreateWindowSurface(e->display, config, e->app->window, NULL);
    const EGLint ctxAttribs[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
    e->context = eglCreateContext(e->display, config, EGL_NO_CONTEXT, ctxAttribs);
    if (eglMakeCurrent(e->display, e->surface, e->surface, e->context) == EGL_FALSE) {
        LOGE("eglMakeCurrent falhou");
        return -1;
    }
    eglQuerySurface(e->display, e->surface, EGL_WIDTH, &e->width);
    eglQuerySurface(e->display, e->surface, EGL_HEIGHT, &e->height);
    LOGI("surface %dx%d", e->width, e->height);
    LOGI("GL_VENDOR: %s", (const char*)glGetString(GL_VENDOR));
    LOGI("GL_RENDERER: %s", (const char*)glGetString(GL_RENDERER));
    LOGI("GL_VERSION: %s", (const char*)glGetString(GL_VERSION));
    logLong("GL_EXTENSIONS", (const char*)glGetString(GL_EXTENSIONS));
    GLint maxTex = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTex);
    LOGI("GL_MAX_TEXTURE_SIZE: %d", maxTex);

    initGL(e);
    glViewport(0, 0, e->width, e->height);
    e->frames = 0;
    e->lastFpsTime = now();
    return 0;
}

static void termDisplay(Engine* e) {
    if (e->display != EGL_NO_DISPLAY) {
        eglMakeCurrent(e->display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (e->context != EGL_NO_CONTEXT) eglDestroyContext(e->display, e->context);
        if (e->surface != EGL_NO_SURFACE) eglDestroySurface(e->display, e->surface);
        eglTerminate(e->display);
    }
    e->display = EGL_NO_DISPLAY;
    e->context = EGL_NO_CONTEXT;
    e->surface = EGL_NO_SURFACE;
}

static void drawFrame(Engine* e) {
    if (e->display == EGL_NO_DISPLAY) return;
    e->t += 0.02f;
    glClearColor(0.05f, 0.05f, 0.15f + 0.1f * sinf(e->t), 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    static const GLfloat tri[] = { 0.0f, 0.6f, -0.6f, -0.5f, 0.6f, -0.5f };
    glUseProgram(e->program);
    glUniform1f(e->angleLoc, e->t);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, tri);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    eglSwapBuffers(e->display, e->surface);

    e->frames++;
    double t = now();
    if (t - e->lastFpsTime >= 1.0) {
        LOGI("FPS: %.1f", e->frames / (t - e->lastFpsTime));
        e->frames = 0;
        e->lastFpsTime = t;
    }
}

static void onCmd(android_app* app, int32_t cmd) {
    Engine* e = (Engine*)app->userData;
    switch (cmd) {
        case APP_CMD_INIT_WINDOW:
            if (app->window) initDisplay(e);
            break;
        case APP_CMD_TERM_WINDOW:
            termDisplay(e);
            break;
    }
}

void android_main(android_app* app) {
    app_dummy();
    Engine e;
    memset(&e, 0, sizeof(e));
    e.app = app;
    e.display = EGL_NO_DISPLAY;
    e.context = EGL_NO_CONTEXT;
    e.surface = EGL_NO_SURFACE;
    app->userData = &e;
    app->onAppCmd = onCmd;

    LOGI("PocketTest iniciado");
    logSystemInfo();

    while (1) {
        int events;
        android_poll_source* source;
        while (ALooper_pollAll(e.display != EGL_NO_DISPLAY ? 0 : -1, NULL, &events, (void**)&source) >= 0) {
            if (source) source->process(app, source);
            if (app->destroyRequested) {
                termDisplay(&e);
                return;
            }
        }
        drawFrame(&e);
    }
}
