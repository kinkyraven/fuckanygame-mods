#include "fag_stim.hpp"
#include "Natives.hpp"
#include "Rules.hpp"
#include <RedLib.hpp>

#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>

namespace {
sexmods::Ms nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

class Bridge {
public:
    Bridge(RED4ext::v1::PluginHandle handle, const RED4ext::v1::Sdk* sdk)
        : handle_(handle), sdk_(sdk), sender_("cyberpunk-2077", {
            "@tag groin_hit Groin and butt hits", "@tag boosts Healing and boosts",
            "@tag head_hit Head hits", "@tag chest_hit Chest hits", "@tag belly_hit Belly hits",
            "@tag back_hit Back hits", "@tag arms_hit Arm hits", "@tag hands_hit Hand hits", "@tag legs_hit Leg hits"}),
          rules_(nowMs, [this](std::string line) { sender_.send(line); }) {
        sender_.start();
        worker_ = std::thread([this] { run(); });
    }

    ~Bridge() {
        {
            std::lock_guard lock(mutex_);
            closing_ = true;
            rules_.reset();
            // Also stop when initialization failed before the first state.
            sender_.send("~stop");
        }
        wake_.notify_one();
        if (worker_.joinable()) worker_.join();
    }

    template<class Action>
    void apply(Action action) noexcept {
        try {
            std::lock_guard lock(mutex_);
            if (closing_) return;
            try {
                action(rules_);
            } catch (...) {
                rules_.reset();
                sender_.send("~stop");
            }
        } catch (...) {
            sender_.send("~stop");
        }
        wake_.notify_one();
    }

    void log(std::string_view message) noexcept {
        try {
            const auto clean = sexmods::cleanLabel(message, 512);
            if (sdk_->logger && sdk_->logger->Debug) sdk_->logger->Debug(handle_, clean.c_str());
        } catch (...) {}
    }

private:
    void run() noexcept {
        try {
            std::unique_lock lock(mutex_);
            while (!closing_) {
                try { rules_.poll(); }
                catch (...) { rules_.reset(); sender_.send("~stop"); }
                if (const auto next = rules_.nextDeadline()) {
                    const auto wait = std::chrono::milliseconds(std::max<sexmods::Ms>(0, *next - nowMs()));
                    wake_.wait_for(lock, wait);
                } else wake_.wait(lock);
            }
        } catch (...) { sender_.send("~stop"); }
    }

    RED4ext::v1::PluginHandle handle_;
    const RED4ext::v1::Sdk* sdk_;
    fag::StimSender sender_;
    sexmods::Rules rules_;
    std::mutex mutex_;
    std::condition_variable wake_;
    bool closing_ = false;
    std::thread worker_;
};

std::mutex bridgeMutex;
std::unique_ptr<Bridge> bridge;

template<class Action>
void withBridge(Action action) noexcept {
    try {
        std::lock_guard lock(bridgeMutex);
        if (bridge) action(*bridge);
    } catch (...) {}
}
}

void SexModsHit(const Red::CString& type, float damage, float maxHealth, float facing, float height,
                const Red::CString& label, const Red::CString& location) {
    withBridge([&](Bridge& value) {
        value.apply([&](sexmods::Rules& rules) {
            if (const auto pain = sexmods::painType({type.c_str(), type.Length()})) {
                rules.hit({*pain, damage, maxHealth, facing, height, {label.c_str(), label.Length()},
                    sexmods::bodyPart({location.c_str(), location.Length()})});
            }
        });
    });
}

void SexModsBoost(const Red::CString& key) {
    withBridge([&](Bridge& value) {
        value.apply([&](sexmods::Rules& rules) {
            if (const auto boost = sexmods::boostType({key.c_str(), key.Length()})) rules.boost(*boost);
        });
    });
}

void SexModsDealt(float fraction, bool crit) {
    withBridge([&](Bridge& value) { value.apply([&](sexmods::Rules& rules) { rules.dealt(fraction, crit); }); });
}

void SexModsKill() {
    withBridge([](Bridge& value) { value.apply([](sexmods::Rules& rules) { rules.killed(); }); });
}

void SexModsShot() {
    withBridge([](Bridge& value) { value.apply([](sexmods::Rules& rules) { rules.shot(); }); });
}

void SexModsState(bool active, float speed, bool inCombat, std::int32_t dots) {
    withBridge([&](Bridge& value) {
        value.apply([&](sexmods::Rules& rules) { rules.state({active, speed, inCombat, static_cast<unsigned>(dots)}); });
    });
}

void SexModsFrame(bool active) {
    withBridge([&](Bridge& value) { value.apply([&](sexmods::Rules& rules) { rules.frame(active); }); });
}

void SexModsLog(const Red::CString& message) {
    withBridge([&](Bridge& value) { value.log({message.c_str(), message.Length()}); });
}

RTTI_DEFINE_GLOBALS({
    RTTI_FUNCTION(SexModsHit);
    RTTI_FUNCTION(SexModsBoost);
    RTTI_FUNCTION(SexModsDealt);
    RTTI_FUNCTION(SexModsKill);
    RTTI_FUNCTION(SexModsShot);
    RTTI_FUNCTION(SexModsState);
    RTTI_FUNCTION(SexModsFrame);
    RTTI_FUNCTION(SexModsLog);
});

namespace sexmods {
void startBridge(RED4ext::v1::PluginHandle handle, const RED4ext::v1::Sdk* sdk) {
    std::lock_guard lock(bridgeMutex);
    bridge = std::make_unique<Bridge>(handle, sdk);
}

void stopBridge() noexcept {
    try { std::lock_guard lock(bridgeMutex); bridge.reset(); }
    catch (...) {}
}
}
