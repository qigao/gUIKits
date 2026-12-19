#pragma once

#include <jni.h>
#include <memory>
#include <stdexcept>

namespace gUIkits::mobile {

// A CFlow worker may not yet belong to the VM. Never share JNIEnv across threads.
class AndroidThread {
public:
    explicit AndroidThread(JavaVM *vm) : vm_(vm) {
        const auto rc = vm_->GetEnv(reinterpret_cast<void **>(&env_), JNI_VERSION_1_6);
        if (rc == JNI_EDETACHED)
            attached_ = vm_->AttachCurrentThread(&env_, nullptr) == JNI_OK;
    }
    ~AndroidThread() {
        if (attached_) vm_->DetachCurrentThread();
    }
    AndroidThread(const AndroidThread &) = delete;
    AndroidThread &operator=(const AndroidThread &) = delete;
    JNIEnv *get() const { return env_; }

private:
    JavaVM *vm_;
    JNIEnv *env_ = nullptr;
    bool attached_ = false;
};

// The Java Runnable must only capture process data or weak screen references.
class AndroidRunnable {
public:
    AndroidRunnable(JNIEnv *env, jobject runnable) {
        if (!runnable || env->GetJavaVM(&vm_) != JNI_OK)
            throw std::invalid_argument("Missing Android runnable");
        const auto cls = env->GetObjectClass(runnable);
        if (cls) method_ = env->GetMethodID(cls, "run", "()V");
        if (!method_ || !(object_ = env->NewGlobalRef(runnable)))
            throw std::runtime_error("Cannot retain Android runnable");
    }
    AndroidRunnable(const AndroidRunnable &) = delete;
    AndroidRunnable &operator=(const AndroidRunnable &) = delete;
    ~AndroidRunnable() {
        AndroidThread thread(vm_);
        if (auto *env = thread.get()) env->DeleteGlobalRef(object_);
    }

    void run() const {
        AndroidThread thread(vm_);
        auto *env = thread.get();
        if (!env) throw std::runtime_error("Cannot attach Android worker");
        env->CallVoidMethod(object_, method_);
        if (env->ExceptionCheck()) {
            env->ExceptionDescribe();
            env->ExceptionClear();
            throw std::runtime_error("Android worker callback failed");
        }
    }

private:
    JavaVM *vm_ = nullptr;
    jobject object_ = nullptr;
    jmethodID method_ = nullptr;
};

inline auto android_runnable(JNIEnv *env, jobject runnable) {
    return [job = std::make_shared<AndroidRunnable>(env, runnable)] { job->run(); };
}

} // namespace gUIkits::mobile
