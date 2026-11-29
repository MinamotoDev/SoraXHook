#include <sys/types.h>
#include "zygisk.hpp"
#include "carrier_table.hpp"
#include "config.hpp"
#include "art_symbols.hpp"
#include "hook_dex.hpp"
#include <android/log.h>
#include <dobby.h>
#include <lsplant.hpp>
#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#include <array>
#include <string>
#include <string_view>

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "SoraXHook", __VA_ARGS__)
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "SoraXHook", __VA_ARGS__)

namespace {
using namespace soraxhook;

struct CarrierValues {
    std::string code;
    std::string name;
    bool available = false;
};

// Explicit carrier_* settings override the country table for both network and
// SIM getters. Otherwise each side gets a representative carrier for its country.
CarrierValues ResolveCarrier(const Config& config, std::string_view country) {
    CarrierValues values;
    if (!config.carrier_mcc.empty()) {
        values.code = config.carrier_mcc + config.carrier_mnc;
        values.name = config.carrier_name.empty() ? "Mobile" : config.carrier_name;
        values.available = true;
        return values;
    }
    if (const auto profile = FindCarrier(country)) {
        values.code.assign(profile->mcc);
        values.code += profile->mnc;
        values.name.assign(profile->name);
        values.available = true;
    }
    return values;
}

bool Transfer(int fd, void* buffer, size_t length, bool sending) {
    auto* p = static_cast<char*>(buffer);
    while (length) {
        pollfd item{fd, static_cast<short>(sending ? POLLOUT : POLLIN), 0};
        int ready;
        do { ready = poll(&item, 1, 1500); } while (ready < 0 && errno == EINTR);
        if (ready <= 0) return false;
        const ssize_t count = sending ? send(fd, p, length, MSG_NOSIGNAL) : recv(fd, p, length, 0);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) return false;
        p += count;
        length -= static_cast<size_t>(count);
    }
    return true;
}

void Companion(int socket) {
    // /sdcard may not be mounted in the companion's namespace. Both alternatives
    // refer to the owner's same Documents directory, not separate configurations.
    constexpr std::array paths{
        kConfigPath,
        "/storage/emulated/0/Documents/MinamotoDev/SoraXHook/config.yaml",
        "/data/media/0/Documents/MinamotoDev/SoraXHook/config.yaml"};
    std::string content;
    unsigned char header[3] = {0, 0, 0};
    int fd = -1;
    for (const char* path : paths) {
        fd = open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
        if (fd >= 0) break;
    }
    if (fd >= 0) {
        std::array<char, 1024> buffer{};
        bool read_error = false;
        while (content.size() <= kMaxConfigBytes) {
            const ssize_t n = read(fd, buffer.data(), buffer.size());
            if (n < 0 && errno == EINTR) continue;
            if (n < 0) { read_error = true; break; }
            if (!n) break;
            content.append(buffer.data(), static_cast<size_t>(n));
        }
        close(fd);
        // status 0: no file, 1: content follows, 2: unreadable or oversized.
        if (!read_error && content.size() <= kMaxConfigBytes) {
            header[0] = 1;
            header[1] = static_cast<unsigned char>(content.size() & 0xff);
            header[2] = static_cast<unsigned char>(content.size() >> 8);
        } else {
            header[0] = 2;
        }
    }
    if (!Transfer(socket, header, sizeof(header), true)) return;
    if (header[0] == 1 && !content.empty()) {
        Transfer(socket, content.data(), content.size(), true);
    }
}

bool LoadConfig(int socket, Config& config) {
    unsigned char header[3];
    if (!Transfer(socket, header, sizeof(header), false)) {
        LOGE("Configuration IPC failed; using default us");
        return false;
    }
    const unsigned status = header[0];
    const size_t length = static_cast<size_t>(header[1]) | (static_cast<size_t>(header[2]) << 8);
    if (status == 0) { LOGI("Configuration missing; using default us"); return false; }
    if (status != 1 || length > kMaxConfigBytes) {
        LOGE("Configuration unreadable or oversized; using default us");
        return false;
    }
    std::string content(length, '\0');
    if (length && !Transfer(socket, content.data(), length, false)) {
        LOGE("Configuration IPC truncated; using default us");
        return false;
    }
    Config parsed = ParseConfig(content);
    if (!parsed.valid) { LOGE("Invalid configuration; using default us"); return false; }
    config = parsed;
    return true;
}

bool ClearException(JNIEnv* env, const char* stage) {
    if (!env->ExceptionCheck()) return false;
    env->ExceptionClear();
    LOGE("JNI failed: %s", stage);
    return true;
}

class LocalFrame {
public:
    LocalFrame(JNIEnv* env, jint capacity) : env_(env), active_(env->PushLocalFrame(capacity) >= 0) {
        if (!active_) env_->ExceptionClear();
    }
    ~LocalFrame() { if (active_) env_->PopLocalFrame(nullptr); }
    LocalFrame(const LocalFrame&) = delete;
    LocalFrame& operator=(const LocalFrame&) = delete;
    bool active() const { return active_; }
private:
    JNIEnv* env_;
    bool active_;
};

// Replace a String-returning TelephonyManager getter with a fixed value and
// verify the installed hook from inside the target process.
bool HookString(JNIEnv* env, jclass telephony, jclass callback_class, jmethodID ctor,
                jobject callback, const char* name, const char* signature,
                const std::string& value, bool int_arg, bool required) {
    // Keep each hook's temporaries bounded; LSPlant allocates several JNI
    // references while building its generated hooker class.
    LocalFrame frame(env, 64);
    if (!frame.active()) {
        LOGE("Cannot create JNI local frame for %s%s", name, signature);
        return false;
    }
    const jmethodID id = env->GetMethodID(telephony, name, signature);
    if (ClearException(env, name) || !id) {
        if (required) LOGE("Missing required method %s%s", name, signature);
        else LOGI("Skipping unavailable method %s%s", name, signature);
        return false;
    }
    const jobject target = env->ToReflectedMethod(telephony, id, JNI_FALSE);
    if (ClearException(env, "target reflection") || !target) return false;
    const jstring code = env->NewStringUTF(value.c_str());
    if (ClearException(env, "hook value") || !code) return false;
    const jobject hooker = env->NewObject(callback_class, ctor, code);
    if (ClearException(env, "hooker instance") || !hooker) return false;
    const jobject backup = lsplant::Hook(env, target, hooker, callback);
    if (ClearException(env, "LSPlant hook") || !backup) {
        LOGE("Hook installation failed: %s%s", name, signature);
        return false;
    }
    LOGI("Installed %s%s -> %s", name, signature, value.c_str());
    // The replacement never reads its fields, so an uninitialized receiver is
    // sufficient and avoids needing an Activity/Context before app startup.
    const jobject receiver = env->AllocObject(telephony);
    if (ClearException(env, "self-check receiver") || !receiver) return true;
    const auto actual = static_cast<jstring>(int_arg
        ? env->CallObjectMethod(receiver, id, 0)
        : env->CallObjectMethod(receiver, id));
    if (ClearException(env, "self-check invocation") || !actual) {
        LOGE("Self-check %s%s returned no value", name, signature);
        return true;
    }
    const char* actual_text = env->GetStringUTFChars(actual, nullptr);
    if (ClearException(env, "self-check result") || !actual_text) return true;
    if (value == actual_text) LOGI("Self-check %s%s -> %s: PASS", name, signature, actual_text);
    else LOGE("Self-check %s%s mismatch: expected=%s actual=%s", name, signature, value.c_str(), actual_text);
    env->ReleaseStringUTFChars(actual, actual_text);
    return true;
}

bool Install(JNIEnv* env, const Config& config) {
    // Resolve the callback before initializing ART hooks. The embedded dex buffer
    // and module must remain loaded throughout the lifetime of the hooked process.
    const jclass cl = env->FindClass("java/lang/ClassLoader");
    if (ClearException(env, "ClassLoader") || !cl) return false;
    const jmethodID get_system = env->GetStaticMethodID(cl, "getSystemClassLoader", "()Ljava/lang/ClassLoader;");
    if (ClearException(env, "getSystemClassLoader") || !get_system) return false;
    const jobject parent = env->CallStaticObjectMethod(cl, get_system);
    if (ClearException(env, "system class loader")) return false;
    const jobject bytes = env->NewDirectByteBuffer(const_cast<unsigned char*>(kHookDex), sizeof(kHookDex));
    if (ClearException(env, "dex buffer") || !bytes) return false;
    const jclass dex_loader = env->FindClass("dalvik/system/InMemoryDexClassLoader");
    if (ClearException(env, "InMemoryDexClassLoader") || !dex_loader) return false;
    const jmethodID loader_ctor = env->GetMethodID(dex_loader, "<init>", "(Ljava/nio/ByteBuffer;Ljava/lang/ClassLoader;)V");
    if (ClearException(env, "dex loader constructor") || !loader_ctor) return false;
    const jobject loader = env->NewObject(dex_loader, loader_ctor, bytes, parent);
    if (ClearException(env, "dex load") || !loader) return false;
    const jmethodID load_class = env->GetMethodID(cl, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;");
    if (ClearException(env, "loadClass") || !load_class) return false;
    const jstring callback_name = env->NewStringUTF("dev.minamoto.soraxhook.CountryHook");
    if (ClearException(env, "callback name") || !callback_name) return false;
    const auto callback_class = static_cast<jclass>(env->CallObjectMethod(loader, load_class, callback_name));
    if (ClearException(env, "callback class") || !callback_class) return false;
    const jmethodID ctor = env->GetMethodID(callback_class, "<init>", "(Ljava/lang/String;)V");
    if (ClearException(env, "callback constructor") || !ctor) return false;
    const jmethodID callback_id = env->GetMethodID(callback_class, "replace", "([Ljava/lang/Object;)Ljava/lang/Object;");
    if (ClearException(env, "callback method") || !callback_id) return false;
    const jobject callback = env->ToReflectedMethod(callback_class, callback_id, JNI_FALSE);
    if (ClearException(env, "callback reflection") || !callback) return false;
    const jclass telephony = env->FindClass("android/telephony/TelephonyManager");
    if (ClearException(env, "TelephonyManager") || !telephony) return false;
    ArtSymbols art;
    if (!art.valid()) { LOGE("Cannot read loaded libart ELF"); return false; }
    LOGI("ART compressed symbols: %s", art.has_debug_data() ? "decoded" : "absent or unreadable");
    lsplant::InitInfo info{};
    info.inline_hooker = [](void* address, void* replacement) -> void* {
            dobby_dummy_func_t backup = nullptr;
            return DobbyHook(address, reinterpret_cast<dobby_dummy_func_t>(replacement), &backup) == 0
                ? reinterpret_cast<void*>(backup) : nullptr;
        };
    info.inline_unhooker = [](void* address) { return DobbyDestroy(address) == 0; };
    info.art_symbol_resolver = [&art](std::string_view name) { return art.Find(name); };
    info.art_symbol_prefix_resolver = [&art](std::string_view name) { return art.Find(name, true); };
    if (!lsplant::Init(env, info)) {
        ClearException(env, "LSPlant init");
        LOGE("LSPlant initialization failed");
        return false;
    }
    static jobject loader_ref = env->NewGlobalRef(loader);
    if (ClearException(env, "loader reference") || !loader_ref) return false;
    bool installed = false;
    installed |= HookString(env, telephony, callback_class, ctor, callback,
                            "getNetworkCountryIso", "()Ljava/lang/String;",
                            config.network_country, false, true);
    // API 30+ has the slot-indexed overload; hook it too so callers that skip
    // the no-argument method still see the configured country.
    installed |= HookString(env, telephony, callback_class, ctor, callback,
                            "getNetworkCountryIso", "(I)Ljava/lang/String;",
                            config.network_country, true, false);
    installed |= HookString(env, telephony, callback_class, ctor, callback,
                            "getSimCountryIso", "()Ljava/lang/String;",
                            config.sim_country, false, true);
    if (config.spoof_carrier) {
        const CarrierValues network_carrier = ResolveCarrier(config, config.network_country);
        const CarrierValues sim_carrier = ResolveCarrier(config, config.sim_country);
        if (network_carrier.available) {
            installed |= HookString(env, telephony, callback_class, ctor, callback,
                                    "getNetworkOperator", "()Ljava/lang/String;",
                                    network_carrier.code, false, false);
            installed |= HookString(env, telephony, callback_class, ctor, callback,
                                    "getNetworkOperatorName", "()Ljava/lang/String;",
                                    network_carrier.name, false, false);
        } else {
            LOGI("No carrier profile for network country %s; network operator getters untouched",
                 config.network_country.c_str());
        }
        if (sim_carrier.available) {
            installed |= HookString(env, telephony, callback_class, ctor, callback,
                                    "getSimOperator", "()Ljava/lang/String;",
                                    sim_carrier.code, false, false);
            installed |= HookString(env, telephony, callback_class, ctor, callback,
                                    "getSimOperatorName", "()Ljava/lang/String;",
                                    sim_carrier.name, false, false);
        } else {
            LOGI("No carrier profile for SIM country %s; SIM operator getters untouched",
                 config.sim_country.c_str());
        }
    } else {
        LOGI("Carrier spoofing disabled");
    }
    if (!installed) LOGE("No hook was installed");
    return installed;
}

class Module final : public zygisk::ModuleBase {
public:
    void onLoad(zygisk::Api* api, JNIEnv* env) override { api_ = api; env_ = env; }
    void preAppSpecialize(zygisk::AppSpecializeArgs* args) override {
        if (!args->nice_name || !args->app_data_dir) { Unload(); return; }
        const char* process = env_->GetStringUTFChars(args->nice_name, nullptr);
        if (ClearException(env_, "process name") || !process) { Unload(); return; }
        const char* dir = env_->GetStringUTFChars(args->app_data_dir, nullptr);
        if (!ClearException(env_, "app data dir") && dir) {
            target_ = IsTarget(process, dir);
            env_->ReleaseStringUTFChars(args->app_data_dir, dir);
        }
        env_->ReleaseStringUTFChars(args->nice_name, process);
        if (!target_) { Unload(); return; }
        LOGI("Target process selected: pid=%d", getpid());
        Config config = DefaultConfig();
        const int socket = api_->connectCompanion();
        if (socket >= 0) {
            LoadConfig(socket, config);
            close(socket);
        } else {
            LOGE("Companion unavailable; using default us");
        }
        config_ = config;
    }
    void postAppSpecialize(const zygisk::AppSpecializeArgs*) override {
        if (!target_) return;
        if (env_->PushLocalFrame(256) < 0) { ClearException(env_, "local frame"); return; }
        Install(env_, config_);
        env_->PopLocalFrame(nullptr);
        // Do not unload: LSPlant/Dobby callbacks reside in this shared library,
        // including partially initialized hooks after an initialization failure.
    }
    void preServerSpecialize(zygisk::ServerSpecializeArgs*) override { Unload(); }
private:
    void Unload() { api_->setOption(zygisk::Option::DLCLOSE_MODULE_LIBRARY); }
    zygisk::Api* api_ = nullptr;
    JNIEnv* env_ = nullptr;
    bool target_ = false;
    Config config_ = DefaultConfig();
};
}
REGISTER_ZYGISK_MODULE(Module)
REGISTER_ZYGISK_COMPANION(Companion)
