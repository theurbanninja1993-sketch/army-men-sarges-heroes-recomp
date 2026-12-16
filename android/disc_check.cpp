// Identify the executable, not the CHD filename or the product label. Do this
// before replacing an existing import and before running the PAL loader.
#include "dream/runtime/gdrom/disc.h"
#include "dream/runtime/sha1.h"
#include <filesystem>
#include <string>
#include <vector>
#include <cstdint>

namespace army::mobile {
std::string disc_region(const std::filesystem::path& path) {
    std::string error;
    auto disc = dream::gdrom::open_disc(path, error);
    if (!disc) return "Unable to read this CHD. Check the file and try again.";
    std::vector<std::uint8_t> bytes;
    auto hash = [&](const char* name) -> std::string {
        if (!dream::gdrom::read_root_file(*disc, name, bytes)) return {};
        return dream::sha1_hex(bytes.data(), bytes.size());
    };
    const auto boot = hash("");
    if (boot.empty()) return "No Dreamcast boot file found in this image.";
    if (boot == "51384b12a9de6d9a44caecaadafd29dca86807cf" ||
        boot == "5f49f40a0a30fe240d8868025201326b266e369b") return "USA";
    if (boot != "7e1288a58f26eedf76cc7bdbaeb53a72a9332fbc")
        return "Unsupported disc revision. Boot SHA-1 " + boot;
    if (hash("KLINK/KLINKENGLISH60HZ.BIN") != "7e81e3336ab4d5dd6c7094f00e388ef4d9d12192" ||
        hash("GINXFER.BIN") != "08e56771a4b0ff8dd6cf2896902e94fed7402fd0")
        return "PAL disc is missing the expected English 60 Hz game or transfer file.";
    return "PAL";
}
} // namespace army::mobile

#ifdef __ANDROID__
#include <jni.h>
extern "C" JNIEXPORT jstring JNICALL
Java_org_dreamcomp_armymensh_Picker_checkDisc(JNIEnv* env, jclass, jstring file) {
    const char* path = env->GetStringUTFChars(file, nullptr);
    if (!path) return nullptr;
    std::string result;
    try {
        result = army::mobile::disc_region(path);
    } catch (const std::exception&) {
        result = "Could not verify this disc image.";
    }
    env->ReleaseStringUTFChars(file, path);
    return env->NewStringUTF(result.c_str());
}
#endif
