#pragma once

#include "Rules.hpp"

namespace sexmods {

struct OptionalState {
    std::optional<SceneSnapshot> scene;
    Devices devices;
    int arousal = 0;  // 0 to 100
};

struct OptionalModCallbacks {
    void (*orgasm)() = nullptr;
    void (*edge)() = nullptr;
};

// Reads SexLab, SexLab P+, SexLab Aroused and Devious Devices when they are installed.
// Install, sample and reset on the main thread. The callbacks run on any thread.
void InstallOptionalMods(OptionalModCallbacks callbacks);
OptionalState SampleOptionalMods(RE::PlayerCharacter* player, Ms now);
void ResetOptionalMods();

// Whether this magic effect is the shock Devious Devices gives. Any thread.
bool IsDeviceShock(RE::FormID effect);

}  // namespace sexmods
