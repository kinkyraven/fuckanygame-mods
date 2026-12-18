#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace sexmods {

using Ms = std::int64_t;

namespace tune {
inline constexpr Ms kMergeMs = 8;
inline constexpr Ms kPainGapMs = 50;
inline constexpr Ms kPleasureGapMs = 100;
inline constexpr Ms kStatusRefreshMs = 250;
inline constexpr Ms kGameWatchdogMs = 250;
inline constexpr Ms kStalePainMs = 250;
inline constexpr Ms kPleasureStopMs = 1000;
inline constexpr Ms kBoostDedupeMs = 500;
inline constexpr double kLowMin = 0.75;
inline constexpr double kLowMax = 1.05;
}

enum class Pain { Pierce, Slash, Blunt, Whip, Burn, Shock, Poison, Explosion, Crush };
enum class Boost { Heal, Booster, Sandevistan, Berserk, Revive };
enum class BodyPart { Body, Head, Chest, Belly, Arms, Hands, Legs };

std::optional<Pain> painType(std::string_view value);
std::optional<Boost> boostType(std::string_view value);
BodyPart bodyPart(std::string_view value);
std::string cleanLabel(std::string_view raw, std::size_t max = 60);

struct Hit {
    Pain type = Pain::Pierce;
    double damage = 0;
    double maxHealth = 0;
    double facing = 0;
    double height = -1;
    std::string label;
    BodyPart part = BodyPart::Body;
};

struct State {
    bool active = false;
    double speed = 0;
    bool inCombat = false;
    unsigned dots = 0;
};

// Game facts and deadline polling share the bridge's lock. No game objects are
// retained, and only state() refreshes streams from the game thread.
class Rules {
public:
    using Clock = std::function<Ms()>;
    using Send = std::function<void(std::string)>;
    Rules(Clock now, Send send, bool lowHitsCalibrated = false);

    void state(const State& state);
    void frame(bool active);
    void hit(const Hit& hit);
    void boost(Boost key);
    void dealt(double fraction, bool critical);
    void shot();
    void killed();
    void reset();
    void poll();
    std::optional<Ms> nextDeadline() const;

private:
    struct Pending {
        Hit biggest;
        double total = 0;
        Ms first = 0;
    };
    void deactivate();
    bool acceptingFacts();
    void decayHeat();
    void pleasure();
    void sendHit(const Pending& hit);
    Ms hitDeadline() const;

    Clock now_;
    Send send_;
    bool lowHitsCalibrated_;
    bool active_ = false;
    State current_;
    std::optional<Ms> lastFrame_;
    std::optional<Ms> heatAt_;
    double heat_ = 0;
    std::optional<Pending> merging_;
    std::optional<Pending> pending_;
    std::optional<Ms> lastPain_;
    std::optional<Ms> lastPleasure_;
    std::optional<Ms> zeroSince_;
    bool pleasureRunning_ = false;
    unsigned dots_ = 0;
    std::array<std::optional<Ms>, 4> lastDot_{};
    std::array<std::optional<Ms>, 5> lastBoost_{};
};

}
