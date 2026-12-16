#include <SDL.h>
#include <jni.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <pthread.h>
#include <unistd.h>
extern "C" {
#include "input.h"
#ifdef HR_AUDIO
void hr_audio_pause(int paused);
void hr_audio_shutdown(void);
#endif
int void_host_main(const char *, const char *, int);
void void_log_flush(void);
void hr_set_main_tid(int32_t);
void hr_set_window(void *, void (*)(void));
uint32_t hr_test_d3d11_bridge(void *, int (*)(void));
}

namespace {
std::atomic<bool> mouse_capture_requested{false};

struct Session {
    const char *game, *data;
    std::atomic<bool> done{false};
    int code = 0;
};

void *run_game(void *ptr) {
    auto &session = *static_cast<Session *>(ptr);
    hr_set_main_tid(gettid());
    session.code = void_host_main(session.game, session.data, 0);
#ifdef HR_AUDIO
    hr_audio_shutdown();
#endif
    void_log_flush();
    session.done.store(true);
    return nullptr;
}

int virtual_key(SDL_Keycode k) {
    if (k >= SDLK_a && k <= SDLK_z) return 'A' + k - SDLK_a;
    if (k >= SDLK_0 && k <= SDLK_9) return k;
    if (k >= SDLK_F1 && k <= SDLK_F12) return 112 + k - SDLK_F1;
    switch (k) {
        case SDLK_BACKQUOTE: return 192;
        case SDLK_LEFT: return 37;
        case SDLK_UP: return 38;
        case SDLK_RIGHT: return 39;
        case SDLK_DOWN: return 40;
        case SDLK_LSHIFT: case SDLK_RSHIFT: return 16;
        case SDLK_LCTRL: case SDLK_RCTRL: return 17;
        case SDLK_LALT: case SDLK_RALT: return 18;
        case SDLK_KP_ENTER: return 13;
        case SDLK_TAB: case SDLK_BACKSPACE: case SDLK_ESCAPE:
        case SDLK_RETURN: case SDLK_SPACE: return k;
        default: return 0;
    }
}

struct Controls {
    bool held[256]{}, buttons[3]{};
    bool moving = false;
    SDL_FingerID stick{};
    float x{}, y{};
    void key(int vk, bool down) {
        if (vk && held[vk] != down) {
            held[vk] = down;
            void_input_key(vk, down);
        }
    }
    void reset() {
        for (int i=1; i<256; ++i) key(i, false);
        for (int i=0; i<3; ++i) if (buttons[i]) {
            void_input_mouse_button(i, 0);
            buttons[i] = false;
        }
        moving = false;
    }
    void handle(const SDL_Event &e) {
        switch (e.type) {
            case SDL_WINDOWEVENT:
                if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST) reset();
                break;
            case SDL_KEYDOWN: case SDL_KEYUP:
                key(virtual_key(e.key.keysym.sym), e.type == SDL_KEYDOWN);
                break;
            case SDL_MOUSEMOTION:
                if (e.motion.which != SDL_TOUCH_MOUSEID)
                    void_input_mouse_move(e.motion.xrel, e.motion.yrel);
                break;
            case SDL_MOUSEWHEEL: void_input_mouse_wheel(e.wheel.y * 120); break;
            case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEBUTTONUP: {
                if (e.button.which == SDL_TOUCH_MOUSEID) break;
                int b = e.button.button == SDL_BUTTON_LEFT ? 0 : e.button.button == SDL_BUTTON_RIGHT ? 1 :
                        e.button.button == SDL_BUTTON_MIDDLE ? 2 : -1;
                if (b >= 0) {
                    buttons[b] = e.type == SDL_MOUSEBUTTONDOWN;
                    void_input_mouse_button(b, buttons[b]);
                }
                break;
            }
            case SDL_FINGERDOWN: case SDL_FINGERMOTION: case SDL_FINGERUP: {
                auto &f = e.tfinger;
                if (e.type == SDL_FINGERDOWN && f.x < 0.43f && !moving) {
                    moving = true; stick = f.fingerId; x = f.x; y = f.y;
                }
                if (moving && stick == f.fingerId) {
                    moving = e.type != SDL_FINGERUP;
                    key('W', moving && f.y < y - .045f);
                    key('S', moving && f.y > y + .045f);
                    key('A', moving && f.x < x - .03f);
                    key('D', moving && f.x > x + .03f);
                } else if (e.type == SDL_FINGERMOTION) {
                    void_input_mouse_move(int(f.dx * 1280), int(f.dy * 720));
                }
                break;
            }
        }
    }
};

int next_frame() {
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT || e.type == SDL_FINGERUP ||
            (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE)) return 0;
    }
    SDL_Delay(16);
    return 1;
}

int play(SDL_Window *window, const char *game, const char *data) {
    Session session{game, data};
    hr_set_window(window, nullptr);
    pthread_t thread;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    int err = pthread_attr_setstacksize(&attr, 64u << 20);
    if (!err) err = pthread_create(&thread, &attr, run_game, &session);
    pthread_attr_destroy(&attr);
    if (err) return 70;
    Controls controls;
    bool relative_requested = false;
    while (!session.done.load()) {
        bool relative = mouse_capture_requested.load(std::memory_order_relaxed)
            && (SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS);
        if (relative != relative_requested) {
            relative_requested = relative;
            if (SDL_SetRelativeMouseMode(relative ? SDL_TRUE : SDL_FALSE) != 0)
                SDL_LogWarn(SDL_LOG_CATEGORY_INPUT, "Mouse capture: %s", SDL_GetError());
        }
        SDL_Event e;
        if (!SDL_WaitEventTimeout(&e, 10)) continue;
        // Only this isolated process owns the running guest and its native surface.
        if (e.type == SDL_QUIT || (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_AC_BACK))
            _exit(0);
        if (e.type==SDL_APP_WILLENTERBACKGROUND || (e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_FOCUS_LOST)) {
            controls.reset();
#ifdef HR_AUDIO
            hr_audio_pause(1);
#endif
        } else if (e.type==SDL_APP_DIDENTERFOREGROUND || (e.type==SDL_WINDOWEVENT && e.window.event==SDL_WINDOWEVENT_FOCUS_GAINED)) {
#ifdef HR_AUDIO
            hr_audio_pause(0);
#endif
        }
        controls.handle(e);
    }
    if (relative_requested) SDL_SetRelativeMouseMode(SDL_FALSE);
    pthread_join(thread, nullptr);
    return session.code;
}
}

extern "C" __attribute__((visibility("default"))) int SDL_main(int argc, char **argv) {
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");
    if (SDL_Init(SDL_INIT_VIDEO) != 0) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "SDL", SDL_GetError(), nullptr);
        return 1;
    }
    const char* rw=std::getenv("HR_RENDER_WIDTH");
    const char* rh=std::getenv("HR_RENDER_HEIGHT");
    int w=rw?std::atoi(rw):0,h=rh?std::atoi(rh):0;
    if (argc!=3 || w<1024 || w>8192 || h<600 || h>8192) { w=1280; h=720; }
    SDL_Window *window = SDL_CreateWindow("Hard Reset Redux", SDL_WINDOWPOS_UNDEFINED,
        SDL_WINDOWPOS_UNDEFINED, w, h, SDL_WINDOW_VULKAN);
    int result = 1;
    if (window) {
        bool game = argc == 3;
        result = game ? play(window, argv[1], argv[2]) : int(hr_test_d3d11_bridge(window, next_frame));
        if (result) {
            char message[160];
            std::snprintf(message, sizeof message, "%s 0x%08x", game ? "Game exit" : "DXVK HRESULT", unsigned(result));
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s", message);
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Hard Reset Redux", message, window);
        }
        SDL_DestroyWindow(window);
    } else SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "SDL", SDL_GetError(), nullptr);
    SDL_Quit();
    return result;
}


extern "C" JNIEXPORT void JNICALL Java_com_dimobox_hrrecomp_DxvkCheckActivity_setMouseCapture(
        JNIEnv *, jclass, jboolean enabled) {
    mouse_capture_requested.store(enabled == JNI_TRUE, std::memory_order_relaxed);
}

extern "C" void hr_menu_mouse_warp(int x, int y);
extern "C" void hr_menu_mouse_button(int down);
extern "C" void hr_touch_lamp(void);
extern "C" JNIEXPORT void JNICALL Java_com_dimobox_hrrecomp_DxvkCheckActivity_input(
    JNIEnv *, jclass, jint code, jint x, jint y) {
    if (code == 265) { if (x) hr_touch_lamp(); }
    else if (code == 263) {
        hr_menu_mouse_warp(x, y);
    } else if (code == 264) hr_menu_mouse_button(x);
    else if (code == 256) void_input_mouse_move(x,y);
    else if (code == 257) void_input_mouse_button(0,x);
    else if (code == 258) void_input_mouse_button(1,x);
    else if (code == 259) void_input_mouse_wheel(x);
    else if (code>0 && code<256) void_input_key(code,x);
}
extern "C" int hr_level_controls();
extern "C" void hr_skip_loading_movie();
extern "C" int hr_take_movie(char *);
extern "C" void hr_select_lighting(int);
extern "C" int hr_gamepad_set(int,int,int,int,int,int,int,int);
extern "C" JNIEXPORT jboolean JNICALL Java_com_dimobox_hrrecomp_ControllerHints_nativeState(
    JNIEnv *, jclass, jint family, jint buttons, jint lt, jint rt, jint lx, jint ly, jint rx, jint ry) {
    return hr_gamepad_set(family,buttons,lt,rt,lx,ly,rx,ry) ? JNI_TRUE : JNI_FALSE;
}
extern "C" void hr_suspend_surface(int);
extern "C" JNIEXPORT void JNICALL Java_com_dimobox_hrrecomp_DxvkCheckActivity_suspendSurface(
    JNIEnv *, jclass, jboolean paused) { hr_suspend_surface(paused==JNI_TRUE); }
extern "C" JNIEXPORT void JNICALL Java_com_dimobox_hrrecomp_DxvkCheckActivity_setLighting(
    JNIEnv *, jclass, jint mode) { hr_select_lighting(mode); }
extern "C" JNIEXPORT void JNICALL Java_com_dimobox_hrrecomp_DxvkCheckActivity_skipLoadingMovie(
    JNIEnv *, jclass) { hr_skip_loading_movie(); }
extern "C" JNIEXPORT jint JNICALL Java_com_dimobox_hrrecomp_DxvkCheckActivity_scene(
    JNIEnv *, jclass) { return hr_level_controls(); }
extern "C" JNIEXPORT jstring JNICALL Java_com_dimobox_hrrecomp_DxvkCheckActivity_takeMovie(
    JNIEnv *env, jclass) {
    char name[96];
    return hr_take_movie(name) ? env->NewStringUTF(name) : nullptr;
}
