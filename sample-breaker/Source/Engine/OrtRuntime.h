#pragma once

#include <juce_core/juce_core.h>
#include <onnxruntime_c_api.h>

namespace sb
{
/** Loads ONNX Runtime dynamically from Sample-Breaker's own runtime folder.

    We never link against onnxruntime.lib: the DLL is renamed (sb_onnxruntime.dll)
    and loaded by full path, so it can't clash with another copy that the host
    (e.g. FL Studio) may already have loaded. Only the stable C API is used, at a
    fixed API version, so any ORT build >= 1.16 works.
*/
class OrtRuntime
{
public:
    static OrtRuntime& get();

    /** Loads the library (once) and creates the environment if needed. */
    bool ensureLoaded (juce::String& error);

    /** Each plugin instance holds a reference; when the last one goes away the ORT
        environment is released in a normal context (not at DLL unload / host exit). */
    void retain();
    void release();

    const OrtApi* api() const noexcept   { return ortApi; }
    OrtEnv* env() const noexcept         { return ortEnv; }
    bool gpuAvailable() const noexcept   { return appendDml != nullptr; }

    /** Turns an OrtStatus into a message and releases it. Returns true if status was OK. */
    bool check (OrtStatus* status, juce::String& error) const;

    using AppendDmlFn = OrtStatus* (ORT_API_CALL*) (OrtSessionOptions*, int deviceId);
    AppendDmlFn appendDml = nullptr;

    static constexpr uint32_t apiVersion = 16;

private:
    OrtRuntime() = default;

    juce::CriticalSection lock;
    int users = 0;
    bool attempted = false, loaded = false;
    juce::String loadError;
    void* libHandle = nullptr;
    const OrtApi* ortApi = nullptr;
    OrtEnv* ortEnv = nullptr;
};

/** Small RAII holder for ORT objects. */
template <typename T, void (ORT_API_CALL* OrtApi::*Release) (T*)>
struct OrtPtr
{
    OrtPtr() = default;
    explicit OrtPtr (T* p) : ptr (p) {}
    ~OrtPtr() { reset(); }
    OrtPtr (const OrtPtr&) = delete;
    OrtPtr& operator= (const OrtPtr&) = delete;
    OrtPtr (OrtPtr&& o) noexcept : ptr (o.ptr) { o.ptr = nullptr; }
    OrtPtr& operator= (OrtPtr&& o) noexcept { if (this != &o) { reset(); ptr = o.ptr; o.ptr = nullptr; } return *this; }

    void reset (T* p = nullptr)
    {
        if (ptr != nullptr)
            (OrtRuntime::get().api()->*Release) (ptr);
        ptr = p;
    }
    T* get() const noexcept { return ptr; }
    T** out() noexcept { reset(); return &ptr; }
    explicit operator bool() const noexcept { return ptr != nullptr; }

    T* ptr = nullptr;
};

using OrtSessionPtr        = OrtPtr<OrtSession, &OrtApi::ReleaseSession>;
using OrtSessionOptionsPtr = OrtPtr<OrtSessionOptions, &OrtApi::ReleaseSessionOptions>;
using OrtValuePtr          = OrtPtr<OrtValue, &OrtApi::ReleaseValue>;
using OrtMemoryInfoPtr     = OrtPtr<OrtMemoryInfo, &OrtApi::ReleaseMemoryInfo>;
} // namespace sb
