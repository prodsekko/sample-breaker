#include "OrtRuntime.h"
#include "Paths.h"

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
#else
 #include <dlfcn.h>
#endif

namespace sb
{
OrtRuntime& OrtRuntime::get()
{
    // Intentionally leaked: ORT must outlive every session, and unloading it during
    // host shutdown is a classic source of crashes.
    static auto* instance = new OrtRuntime();
    return *instance;
}

bool OrtRuntime::check (OrtStatus* status, juce::String& error) const
{
    if (status == nullptr)
        return true;
    error = juce::String::fromUTF8 (ortApi->GetErrorMessage (status));
    ortApi->ReleaseStatus (status);
    return false;
}

namespace
{
    void* openLibrary (const juce::File& file)
    {
       #if JUCE_WINDOWS
        // LOAD_WITH_ALTERED_SEARCH_PATH: dependencies (DirectML.dll) are looked up
        // in the DLL's own folder first.
        return (void*) LoadLibraryExW (file.getFullPathName().toWideCharPointer(), nullptr,
                                       LOAD_WITH_ALTERED_SEARCH_PATH);
       #else
        return dlopen (file.getFullPathName().toRawUTF8(), RTLD_NOW | RTLD_LOCAL);
       #endif
    }

    void* findSymbol (void* lib, const char* name)
    {
       #if JUCE_WINDOWS
        return (void*) GetProcAddress ((HMODULE) lib, name);
       #else
        return dlsym (lib, name);
       #endif
    }

    juce::String lastSystemError()
    {
       #if JUCE_WINDOWS
        return juce::String::fromUTF8 ("código ") + juce::String ((int) GetLastError());
       #else
        auto* e = dlerror();
        return e != nullptr ? juce::String (e) : juce::String();
       #endif
    }

    juce::File findOrtLibrary (const juce::File& dir)
    {
       #if JUCE_WINDOWS
        for (auto name : { "sb_onnxruntime.dll", "onnxruntime.dll" })
       #elif JUCE_MAC
        for (auto name : { "libonnxruntime.dylib" })
       #else
        for (auto name : { "libonnxruntime.so", "libonnxruntime.so.1" })
       #endif
        {
            auto f = dir.getChildFile (name);
            if (f.existsAsFile())
                return f;
        }

       #if JUCE_LINUX
        // Dev convenience: any versioned .so in the folder.
        auto found = dir.findChildFiles (juce::File::findFiles, false, "libonnxruntime.so*");
        if (! found.isEmpty())
            return found.getFirst();
       #endif
        return {};
    }
}

void OrtRuntime::retain()
{
    const juce::ScopedLock sl (lock);
    ++users;
}

void OrtRuntime::release()
{
    const juce::ScopedLock sl (lock);
    if (--users <= 0)
    {
        users = 0;
        if (ortEnv != nullptr && ortApi != nullptr)
        {
            ortApi->ReleaseEnv (ortEnv);
            ortEnv = nullptr;
        }
    }
}

bool OrtRuntime::ensureLoaded (juce::String& error)
{
    const juce::ScopedLock sl (lock);

    if (attempted)
    {
        if (loaded && ortEnv == nullptr)
        {
            juce::String err;
            if (! check (ortApi->CreateEnv (ORT_LOGGING_LEVEL_WARNING, "SampleBreaker", &ortEnv), err))
            {
                error = "Error iniciando ONNX Runtime: " + err;
                return false;
            }
        }
        error = loadError;
        return loaded;
    }
    attempted = true;

    auto dir = Paths::runtimeDir();
    auto libFile = findOrtLibrary (dir);
    if (! libFile.existsAsFile())
    {
        loadError = "No se encuentra ONNX Runtime en " + dir.getFullPathName()
                  + ". Reinstala Sample-Breaker.";
        error = loadError;
        return false;
    }

   #if JUCE_WINDOWS
    // Pre-load our DirectML.dll by full path so ORT binds to the right version.
    auto dml = dir.getChildFile ("DirectML.dll");
    if (dml.existsAsFile())
        openLibrary (dml);
   #endif

    libHandle = openLibrary (libFile);
    if (libHandle == nullptr)
    {
        loadError = "No se pudo cargar ONNX Runtime (" + lastSystemError() + ").";
        error = loadError;
        return false;
    }

    using GetApiBaseFn = const OrtApiBase* (ORT_API_CALL*) ();
    auto getApiBase = (GetApiBaseFn) findSymbol (libHandle, "OrtGetApiBase");
    if (getApiBase == nullptr || getApiBase() == nullptr)
    {
        loadError = juce::String::fromUTF8 ("La librería ONNX Runtime no es válida.");
        error = loadError;
        return false;
    }

    ortApi = getApiBase()->GetApi (apiVersion);
    if (ortApi == nullptr)
    {
        loadError = juce::String::fromUTF8 ("Versión de ONNX Runtime demasiado antigua.");
        error = loadError;
        return false;
    }

    appendDml = (AppendDmlFn) findSymbol (libHandle, "OrtSessionOptionsAppendExecutionProvider_DML");

    juce::String err;
    if (! check (ortApi->CreateEnv (ORT_LOGGING_LEVEL_WARNING, "SampleBreaker", &ortEnv), err))
    {
        loadError = "Error iniciando ONNX Runtime: " + err;
        error = loadError;
        return false;
    }

    loaded = true;
    return true;
}
} // namespace sb
