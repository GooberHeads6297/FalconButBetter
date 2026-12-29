#pragma once

// What both JNI bridges need. Text crosses as UTF-8 bytes: JNI's own strings are "modified UTF-8", which an emoji (in a mod's description, in chat) is not.

#include <jni.h>

#include <string>

namespace falcon::jni {

inline std::string fromBytes(JNIEnv* env, jbyteArray bytes) {
    if (bytes == nullptr) return {};
    std::string out(static_cast<std::size_t>(env->GetArrayLength(bytes)), '\0');
    env->GetByteArrayRegion(bytes, 0, static_cast<jsize>(out.size()), reinterpret_cast<jbyte*>(out.data()));
    return out;
}

inline jbyteArray toBytes(JNIEnv* env, const std::string& text) {
    jbyteArray out = env->NewByteArray(static_cast<jsize>(text.size()));
    if (out != nullptr) env->SetByteArrayRegion(out, 0, static_cast<jsize>(text.size()), reinterpret_cast<const jbyte*>(text.data()));
    return out;
}

// The calling thread's way into Java, for as long as the object lives.
class Attached {
public:
    explicit Attached(JavaVM* vm) : vm_(vm) {
        if (vm_->GetEnv(reinterpret_cast<void**>(&env_), JNI_VERSION_1_6) == JNI_EDETACHED) {
            attached_ = vm_->AttachCurrentThread(&env_, nullptr) == JNI_OK;
        }
    }
    ~Attached() {
        if (env_ != nullptr && env_->ExceptionCheck()) env_->ExceptionClear();
        if (attached_) vm_->DetachCurrentThread();
    }
    Attached(const Attached&) = delete;
    Attached& operator=(const Attached&) = delete;
    [[nodiscard]] JNIEnv* env() const { return env_; }

private:
    JavaVM* vm_;
    JNIEnv* env_ = nullptr;
    bool attached_ = false;
};

// Calls a `void name(byte[])` of the activity.
inline void call(JavaVM* vm, jobject activity, const char* name, const std::string& text) {
    const Attached java(vm);
    JNIEnv* env = java.env();
    if (env == nullptr) return;
    jclass type = env->GetObjectClass(activity);
    if (jmethodID method = env->GetMethodID(type, name, "([B)V")) {
        jbyteArray bytes = toBytes(env, text);
        env->CallVoidMethod(activity, method, bytes);
        env->DeleteLocalRef(bytes);
    }
    env->DeleteLocalRef(type);
}

}  // namespace falcon::jni
