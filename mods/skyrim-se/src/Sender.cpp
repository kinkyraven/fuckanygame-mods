#include "Sender.h"

#include "Rules.hpp"
#include "fag_stim.hpp"

#include <memory>
#include <atomic>

namespace sexmods {
namespace {

    // Never deleted. At exit Windows has already killed the worker, perhaps while
    // it held the queue's lock, and the destructor would wait on that lock forever.
    std::atomic<fag::StimSender*> g_sender = nullptr;

}  // namespace

void StartSender() noexcept {
    try {
        auto sender = std::make_unique<fag::StimSender>(std::string(kSlug), std::vector<std::string>(kTags.begin(), kTags.end()));
        sender->start();
        g_sender.store(sender.release(), std::memory_order_release);
    } catch (...) {
        // A failed network worker leaves the game running without output.
    }
}

void Send(std::string_view line) noexcept {
    if (auto* sender = g_sender.load(std::memory_order_acquire)) sender->send(line);
}

}  // namespace sexmods
