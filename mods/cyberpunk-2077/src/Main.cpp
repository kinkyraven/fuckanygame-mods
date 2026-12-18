#include "Natives.hpp"

#include <RED4ext/RED4ext.hpp>
#include <RedLib.hpp>
#include <array>
#include <filesystem>

RED4EXT_C_EXPORT bool RED4EXT_CALL Main(RED4ext::v1::PluginHandle handle, RED4ext::v1::EMainReason reason,
                                       const RED4ext::v1::Sdk* sdk) {
    if (reason == RED4ext::v1::EMainReason::Unload) {
        sexmods::stopBridge();
        return true;
    }
    if (reason != RED4ext::v1::EMainReason::Load) return true;
    if (!sdk || !sdk->scripts || !sdk->scripts->Add) return false;
    bool callbacksPublished = false;
    try {
        std::array<wchar_t, 32768> file{};
        const auto length = GetModuleFileNameW(handle, file.data(), static_cast<DWORD>(file.size()));
        if (length == 0 || length >= file.size()) return false;
        const auto scripts = std::filesystem::path(std::wstring_view(file.data(), length)).parent_path() / L"scripts";
        for (const auto name : {L"Natives.reds", L"Tracker.reds", L"Hooks.reds"}) {
            if (!std::filesystem::is_regular_file(scripts / name)) return false;
        }
        sexmods::startBridge(handle, sdk);
        if (!sdk->scripts->Add(handle, scripts.c_str())) {
            sexmods::stopBridge();
            return false;
        }
        if (sdk->logger && sdk->logger->Info) sdk->logger->Info(handle, "SexMods bridge started.");
        // RTTI callbacks cannot be removed. Finish fallible initialization first,
        // and retain the DLL if publication fails after storing a callback.
        callbacksPublished = true;
        Red::TypeInfoRegistrar::RegisterDiscovered();
        return true;
    } catch (...) {
        sexmods::stopBridge();
        try {
            if (sdk->logger && sdk->logger->Error) sdk->logger->Error(handle, "SexMods initialization failed.");
        } catch (...) {}
        return callbacksPublished;
    }
}

RED4EXT_C_EXPORT void RED4EXT_CALL Query(RED4ext::v1::PluginInfo* info) {
    info->name = L"SexMods";
    info->author = L"KinkyRaven";
    info->version = RED4EXT_V1_SEMVER(SEXMODS_VERSION_MAJOR, SEXMODS_VERSION_MINOR, SEXMODS_VERSION_PATCH);
    info->runtime = RED4EXT_V1_RUNTIME_VERSION_INDEPENDENT;
    info->sdk = RED4EXT_V1_SDK_VERSION_CURRENT;
}

RED4EXT_C_EXPORT std::uint32_t RED4EXT_CALL Supports() { return RED4EXT_API_VERSION_1; }
