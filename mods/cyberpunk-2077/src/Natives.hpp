#pragma once

#include <RED4ext/Common.hpp>
#include <RED4ext/Api/v1/Sdk.hpp>

namespace sexmods {
void startBridge(RED4ext::v1::PluginHandle handle, const RED4ext::v1::Sdk* sdk);
void stopBridge() noexcept;
}
