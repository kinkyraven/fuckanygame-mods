#pragma once

#include <string_view>

namespace sexmods {

// The UDP sender has its own file so that Winsock's headers and CommonLib's never share one.

// Opens the socket and starts the heartbeat. Call once, before Send.
void StartSender() noexcept;

// Queues a line for Fuck Any Game. Never waits on the network.
void Send(std::string_view line) noexcept;

}  // namespace sexmods
