#pragma once

#include "Rules.hpp"

namespace sexmods {

struct OptionalModCallbacks {
    void (*scene)(const SceneSnapshot&) = nullptr;
    void (*endScene)(std::uint32_t) = nullptr;
    void (*deviceVibration)(const DeviceVibrationSnapshot&) = nullptr;
};

// All callbacks pass through Plugin.cpp's locked Fact path. Sampling and resets run on the main thread.
void InstallOptionalMods(OptionalModCallbacks callbacks);
void SampleOptionalMods(bool active, Ms now);
void ResetOptionalMods();

}  // namespace sexmods
