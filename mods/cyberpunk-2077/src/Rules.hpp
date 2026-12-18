#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace sexmods {

using Ms = std::int64_t;

namespace tune {
inline constexpr Ms kMergeMs = 8;
inline constexpr Ms kGameWatchdogMs = 250;
inline constexpr Ms kStateTimeoutMs = 1000;
inline constexpr Ms kBoostDedupeMs = 500;
inline constexpr double kLowMin = 0.75;
inline constexpr double kLowMax = 1.05;
}

enum class Damage { Pierce, Slash, Blunt, Whip, Burn, Shock, Poison, Explosion, Crush };
enum class Boost { Heal, Booster, Sandevistan, Berserk, Revive };
enum class BodyPart { Body, Head, Chest, Belly, Arms, Hands, Legs };

std::optional<Damage> damageType(std::string_view value);
std::optional<Boost> boostType(std::string_view value);
BodyPart bodyPart(std::string_view value);
std::string cleanLabel(std::string_view raw, std::size_t max = 60);

struct Hit {
    Damage type = Damage::Pierce;
    double damage = 0;
    double maxHealth = 0;
    double facing = 0;
    double height = -1;
    BodyPart part = BodyPart::Body;
};

struct State {
    bool active = false;
    float speed = 0;
    bool inCombat = false;
    unsigned dots = 0;
};

std::vector<std::string> declarations();
std::string statePayload(const State& state);

// Game facts and deadline polling share the bridge lock. Only fresh state
// reports can resume telemetry after a pause or a watchdog timeout.
class Rules {
public:
    using Clock = std::function<Ms()>;
    using Send = std::function<void(std::string)>;
    using Reset = std::function<void()>;
    Rules(Clock now, Send send, Reset reset, bool lowHitsCalibrated = false);

    void state(const State& state);
    void frame(bool active);
    void hit(const Hit& hit);
    void boost(Boost key);
    void dealt(float fraction, bool critical);
    void shot();
    void killed();
    void reset();
    void poll();
    Ms nextDeadline() const;

private:
    struct Pending {
        Hit biggest;
        double total = 0;
        Ms first = 0;
    };
    bool acceptingFacts();
    void sendHit(const Pending& hit);

    Clock now_;
    Send send_;
    Reset reset_;
    bool lowHitsCalibrated_;
    std::optional<Ms> lastFrame_;
    Ms stateDeadline_ = now_() + tune::kStateTimeoutMs;
    std::optional<Pending> pending_;
    std::array<std::optional<Ms>, 5> lastBoost_{};
};

}
