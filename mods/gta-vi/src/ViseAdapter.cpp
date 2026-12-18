#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <vise.hpp>

// VODKA loads native mods before mapping the title. Only VISE supplies the
// script-thread API. Respect VODKA's toggles by never loading a disabled DLL.
namespace {
vise_plugin_shutdown_fn stop = nullptr;
}

VISE_PLUGIN_ENTRY(const vise_host_api_v1* api, vise_plugin_info_v1* info) {
    if (stop) return VISE_ERR_ALREADY_REGISTERED;
    const vise::Host host(api);
    if (const auto err = host.check(); err != VISE_OK) return err;
    const auto mod = GetModuleHandleA(GTA_MOD_NAME ".dll");
    if (!mod) {
        host.log(VISE_LOG_WARN, "Enable " GTA_MOD_NAME ".dll in VODKA Mods");
        return VISE_ERR_UNAVAILABLE;
    }
    const auto init = reinterpret_cast<vise_plugin_entry_fn>(GetProcAddress(mod, "vise_plugin_init"));
    const auto shutdown = reinterpret_cast<vise_plugin_shutdown_fn>(GetProcAddress(mod, "vise_plugin_shutdown"));
    if (!init || !shutdown) return VISE_ERR_ABI_MISMATCH;
    const auto status = init(api, info);
    if (status == VISE_OK) stop = shutdown;
    return status;
}

VISE_PLUGIN_SHUTDOWN(const vise_host_api_v1* api) {
    if (stop) stop(api);
    stop = nullptr;
}
