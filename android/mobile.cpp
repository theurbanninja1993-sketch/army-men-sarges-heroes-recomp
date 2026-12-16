// UI callbacks only publish input and a settings draft. All rendering,
// controller remapping and live settings changes stay on the guest thread.
#include "mobile_input.h"
#include "rgds_controls.h"
#include "dream/runtime/host_ext.h"
#include "dreamcomp/port.h"
#include "dreamcomp/settings.h"
#include <jni.h>
#include <android/log.h>
#include <map>
#include <string>

namespace dreamcomp { void apply_android_settings(); }

namespace army::mobile {
namespace {
std::atomic<bool> ready{false};
enum State { Idle, Saving, Applied, Failed, Quit };
std::atomic<int> state{Idle};
std::map<std::string, std::string> draft;
std::string value(JNIEnv* env, jstring s) {
    const char* chars = env->GetStringUTFChars(s, nullptr);
    if (!chars) return {};
    std::string result(chars);
    env->ReleaseStringUTFChars(s, chars);
    return result;
}

void remap(RgdsLayout layout) {
    if (layout == RgdsLayout::Default) return;
    const auto map = rgds_mapping(layout);
    configure_rgds_controls(layout);
    const auto guid = SDL_StringToGUID("0500f3dc4b48000001110000ffff3f00");
    SDL_JoystickID* ids = SDL_GetGamepads(nullptr);
    for (auto* id = ids; id && *id; ++id) {
        const auto found = SDL_GetGamepadGUIDForID(*id);
        if (!SDL_memcmp(&found, &guid, sizeof guid)) SDL_SetGamepadMapping(*id, map.c_str());
    }
    SDL_free(ids);
}

struct Mobile final : dream::host::Extension {
    const char* name() const override { return "Android settings"; }
    bool wants_overlay() override { return true; }
    bool guest_paused() override { return paused; }
    void on_start(dream::System&) override {
        paused = false;
        state = Idle;
        current = {};
        ready = true;
    }
    void on_stop(dream::System&, const char*) override { ready = false; touch.reset(); }
    void on_paused_tick() override {
        if (state == Quit) {
            if (auto& quit = dream::host::host_controls().quit) quit();
            return;
        }
        if (state != Saving) return;
        auto& live = dreamcomp::settings();
        // Preserve unrelated keys and keep launch-only switches out of the file.
        dreamcomp::Settings saved;
        saved.load(live.file());
        for (const auto& [k, v] : draft) saved.set(k, v);
        if (!saved.save()) { state = Failed; return; }
        for (const auto& [k, v] : draft) live.set(k, v);
        if (draft.count("android_layout")) remap(rgds_layout(draft.at("android_layout")));
        dreamcomp::apply_android_settings();
        __android_log_print(ANDROID_LOG_INFO, "SargeSettings", "Applied scale=%d aspect=%s volume=%d touch=%s",
            live.get_int("scale", 1), live.get("aspect", "expanded").c_str(),
            live.get_int("volume", 100), live.get("touch_controls", "auto").c_str());
        state = Applied;
    }
} mobile;
dream::host::Register registration(mobile);
}

#define GAME_JNI(result, name) extern "C" JNIEXPORT result JNICALL Java_org_dreamcomp_armymensh_Game_##name

GAME_JNI(jboolean, nativeReady)(JNIEnv*, jclass) { return ready; }
GAME_JNI(void, nativeTouch)(JNIEnv*, jclass, jint mask, jfloat x, jfloat y, jfloat rx, jfloat ry) {
    if (mask < 0 || paused) touch.reset();
    else touch.update(static_cast<unsigned>(mask), x, y, rx, ry);
}
GAME_JNI(void, nativePauseGame)(JNIEnv*, jclass, jboolean show) {
    touch.reset();
    if (show) state = Idle;
    paused = show;
}
GAME_JNI(jstring, nativeGet)(JNIEnv* env, jclass, jstring key, jstring fallback) {
    auto v = dreamcomp::settings().get(value(env, key), value(env, fallback));
    return env->NewStringUTF(v.c_str());
}
GAME_JNI(void, nativeSave)(JNIEnv* env, jclass, jobjectArray items) {
    if (!paused || state == Saving) return;
    draft.clear();
    const int n = env->GetArrayLength(items);
    for (int i = 0; i + 1 < n; i += 2) {
        auto k = static_cast<jstring>(env->GetObjectArrayElement(items, i));
        auto v = static_cast<jstring>(env->GetObjectArrayElement(items, i + 1));
        draft[value(env, k)] = value(env, v);
        env->DeleteLocalRef(k);
        env->DeleteLocalRef(v);
    }
    state = Saving;
}
GAME_JNI(jint, nativeStatus)(JNIEnv*, jclass) { return state.load(); }
GAME_JNI(void, nativeExit)(JNIEnv*, jclass) { state = Quit; }
} // namespace army::mobile
