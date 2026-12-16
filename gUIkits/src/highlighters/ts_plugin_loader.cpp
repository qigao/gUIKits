/*
 * gUIkits - Tree-sitter Plugin Loader
 */

#include <gUIkits/ts_plugin.h>
#include <string>
#include <memory>
#include <mutex>
#include <utility>
#include <unordered_map>
#include <filesystem>

#ifdef _WIN32
#include <windows.h>
#define PLUGIN_LOAD(path) LoadLibraryExW(path, nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_DEFAULT_DIRS)
#define PLUGIN_SYM(handle, name) (void*)GetProcAddress((HMODULE)handle, name)
#define PLUGIN_UNLOAD(handle) FreeLibrary((HMODULE)handle)
#define PLUGIN_EXT ".dll"
typedef HMODULE PluginHandle;
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#include <limits.h>
#include <dlfcn.h>
#define PLUGIN_LOAD(path) dlopen(path, RTLD_LAZY | RTLD_LOCAL)
#define PLUGIN_SYM(handle, name) dlsym(handle, name)
#define PLUGIN_UNLOAD(handle) dlclose(handle)
// CMake SHARED plugins on macOS use .dylib.
#define PLUGIN_EXT ".dylib"
typedef void* PluginHandle;
#else
#include <limits.h>
#include <unistd.h>
#include <dlfcn.h>
#define PLUGIN_LOAD(path) dlopen(path, RTLD_LAZY | RTLD_LOCAL)
#define PLUGIN_SYM(handle, name) dlsym(handle, name)
#define PLUGIN_UNLOAD(handle) dlclose(handle)
#define PLUGIN_EXT ".so"
typedef void* PluginHandle;
#endif

namespace gUIkits {

// Each registered plugin is one bounded DSO owner. A highlighter receives
// an aliasing shared_ptr lease so its TSPluginInfo and functions cannot outlive
// the library when unload_all_ts_plugins() clears the registry.
struct LoadedPlugin {
    std::string name;
    const TSPluginInfo* info = nullptr;
    PluginHandle handle = nullptr;
    ~LoadedPlugin() {
        if (handle) PLUGIN_UNLOAD(handle);
    }
};

static std::mutex& plugin_mutex() {
    static std::mutex m;
    return m;
}

static std::unordered_map<std::string, std::shared_ptr<LoadedPlugin>>&
get_plugin_map() {
    static std::unordered_map<std::string, std::shared_ptr<LoadedPlugin>> map;
    return map;
}

static bool& default_plugins_initialized() {
    static bool initialized = false;
    return initialized;
}

static std::filesystem::path executable_dir() {
#ifdef _WIN32
    std::wstring buffer(MAX_PATH, L'\0');
    for (;;) {
        DWORD len = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (len == 0) return {};
        if (len < buffer.size()) {
            buffer.resize(len);
            return std::filesystem::path(buffer).parent_path();
        }
        if (buffer.size() >= 32768u) return {};
        buffer.resize(buffer.size() * 2u);
    }
#elif defined(__APPLE__)
    uint32_t size = 0;
    _NSGetExecutablePath(nullptr, &size);
    std::string buffer(size, '\0');
    if (_NSGetExecutablePath(buffer.data(), &size) != 0) return {};
    return std::filesystem::path(buffer.c_str()).parent_path();
#else
    char buffer[PATH_MAX];
    ssize_t len = readlink("/proc/self/exe", buffer, sizeof(buffer) - 1);
    if (len <= 0) return {};
    buffer[len] = '\0';
    return std::filesystem::path(buffer).parent_path();
#endif
}

static bool load_ts_plugin_file(const std::filesystem::path& path) {
    std::error_code abs_error;
    const auto resolved = std::filesystem::absolute(path, abs_error);
    const auto& load_path = abs_error ? path : resolved;
    // Allocate the owner before loading the DSO so a bad_alloc cannot leak
    // a library handle between PLUGIN_LOAD and shared_ptr construction.
    auto plugin = std::make_shared<LoadedPlugin>();
    plugin->handle = PLUGIN_LOAD(load_path.c_str());
    if (!plugin->handle) return false;
    auto get_info = (const TSPluginInfo* (*)())PLUGIN_SYM(
        plugin->handle, "ts_plugin_info");
    if (!get_info) return false;
    const TSPluginInfo* info = get_info();
    if (!info || !info->name || !info->highlight || !info->free_result)
        return false;
    plugin->name = info->name;
    plugin->info = info;
    {
        std::lock_guard<std::mutex> lock(plugin_mutex());
        auto& map = get_plugin_map();
        if (map.find(plugin->name) != map.end())
            return true; // temporary additional dlopen lease is released
        map.emplace(plugin->name, std::move(plugin));
    }
    return true;
}

bool load_ts_plugin(const std::string& path) {
    return load_ts_plugin_file(std::filesystem::path(path));
}

static void load_plugins_from_dir(const std::filesystem::path& dir) {
    namespace fs = std::filesystem;
    const auto plugin_prefix = fs::path("ts-lang-").native();
    std::error_code error;
    for (fs::directory_iterator it(dir, fs::directory_options::skip_permission_denied, error), end;
         it != end && !error; it.increment(error)) {
        const auto& path = it->path();
        if (path.filename().native().rfind(plugin_prefix, 0) != 0) continue;

        // macOS accepts the CMake SHARED .dylib and MODULE .so forms.
        const bool supported_extension =
            path.extension() == PLUGIN_EXT
#ifdef __APPLE__
            || path.extension() == ".so"
#endif
            ;
        std::error_code type_error;
        if (supported_extension && it->is_regular_file(type_error)) {
            load_ts_plugin_file(path);
        }
    }
}

void load_ts_plugins_from_dir(const std::string& dir) {
    load_plugins_from_dir(std::filesystem::path(dir));
}

void load_default_ts_plugins() {
    {
        std::lock_guard<std::mutex> lock(plugin_mutex());
        if (default_plugins_initialized()) return;
        default_plugins_initialized() = true;
    }
    // Load only from the executable directory; never auto-load native DSOs
    // from the current working directory.
    const std::filesystem::path exe_dir = executable_dir();
    if (!exe_dir.empty()) {
        load_plugins_from_dir(exe_dir);
    }
}

std::shared_ptr<const TSPluginInfo> acquire_ts_plugin(
    const std::string& name) {
    std::lock_guard<std::mutex> lock(plugin_mutex());
    const auto it = get_plugin_map().find(name);
    if (it == get_plugin_map().end()) return {};
    // Alias the owning DSO lease without allocating or copying plugin code.
    return std::shared_ptr<const TSPluginInfo>(it->second, it->second->info);
}

void unload_all_ts_plugins() {
    // Remove discovery references immediately. A cached/in-flight
    // TreeSitterHighlighter keeps the DSO alive until its last lease ends.
    // Close outside the registry lock to avoid plugin destructor reentry.
    std::unordered_map<std::string, std::shared_ptr<LoadedPlugin>> retired;
    {
        std::lock_guard<std::mutex> lock(plugin_mutex());
        default_plugins_initialized() = true;
        retired.swap(get_plugin_map());
    }
    retired.clear();
}

} // namespace gUIkits
