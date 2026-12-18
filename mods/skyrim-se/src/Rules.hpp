// Turns facts about the player into Mod mode lines for Fuck Any Game.
// Pure C++: no Skyrim, no Windows, and time only through the injected clock.
// PLAN.md sections 5 to 11 are the spec.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace sexmods {

using Ms = std::int64_t;

// Every tuning constant. Speeds are game units a second.
namespace tune {
    // Pain one-shots. f is health lost over real max health.
    inline constexpr double kPainBase = 80;          // intensity = base + span * min(1, f / full)
    inline constexpr double kPainSpan = 20;
    inline constexpr double kFullDamage = 0.5;
    inline constexpr double kDurationMin = 0.15;     // seconds = min + span * min(1, f / full)
    inline constexpr double kDurationSpan = 0.45;
    inline constexpr double kArrowDuration = 0.15;
    inline constexpr double kMinDamage = 1;          // health points
    inline constexpr Ms kMergeMs = 8;
    inline constexpr Ms kPainGapMs = 50;
    inline constexpr Ms kStalePainMs = 250;
    inline constexpr double kFrontDegrees = 60;      // within is front
    inline constexpr double kBackDegrees = 120;      // beyond is back
    inline constexpr Ms kMagicWindowMs = 150;
    inline constexpr Ms kFallWindowMs = 300;
    inline constexpr float kLowHitRadius = 55;       // hit position to the nearest skeleton node

    // Elemental streams.
    inline constexpr Ms kDotWindowMs = 500;
    inline constexpr Ms kDotRefreshMs = 100;
    inline constexpr int kDotIntensity = 40;

    // Pleasure.
    inline constexpr Ms kTickMs = 100;
    inline constexpr Ms kGameWatchdogMs = 250;
    inline constexpr double kSprintSpeed = 500;      // [unverified] measure in game
    inline constexpr double kWalkDeadZone = 40;      // [unverified] measure in game
    inline constexpr double kMoveMax = 60;
    inline constexpr double kCombatFloor = 20;
    inline constexpr double kHeatPerHit = 15;
    inline constexpr double kHeatPerPowerHit = 25;
    inline constexpr double kHeatPerKill = 25;
    inline constexpr double kHeatMax = 100;
    inline constexpr double kHeatDecay = 20;         // a second
    inline constexpr double kHzMin = 0.5;            // hz = min + span * intensity / 100
    inline constexpr double kHzSpan = 1.5;
    inline constexpr Ms kPleasureGapMs = 100;
    inline constexpr Ms kPleasureStopMs = 1000;
    inline constexpr int kJumpIntensity = 50;
    inline constexpr double kJumpDuration = 0.4;

    inline constexpr Ms kOptionalFreshMs = 500;
    inline constexpr Ms kOptionalRefreshMs = 100;
    inline constexpr int kDeviceVibrationIntensity = 50;

    // Healing.
    inline constexpr int kHealIntensity = 60;
    inline constexpr double kHealDuration = 0.8;
    inline constexpr Ms kHealDedupeMs = 500;

    inline constexpr std::size_t kLabelMax = 60;     // characters
}

inline constexpr std::string_view kSlug = "the-elder-scrolls-v-skyrim-special-edition";

// The heartbeat's tag lines, also declared in mod.json.
inline constexpr std::array<std::string_view, 5> kTags = {
    "@tag groin_hit Groin and butt hits",
    "@tag heavy_hit Heavy hits",
    "@tag healing play=off Healing",
    "@tag sexlab SexLab",
    "@tag devious_devices Devious Devices",
};

// Burn to Poison are the elements, and stay together.
enum class Pain { Generic, Slash, Pierce, Blunt, Bite, Whip, Burn, Frost, Shock, Poison, Explosion, Crush };

// Who hurt the player. heading is degrees from the player's facing to the
// attacker, 0 ahead and 180 or -180 behind, and is empty when there is no attacker.
struct Attacker {
    std::optional<float> heading;
    std::string name;
};

// What HitData says about a physical hit.
struct Physical {
    Pain type = Pain::Generic;
    bool low = false;    // nearest to the pelvis
    bool heavy = false;  // power attack, sneak attack or crit
};

// A health drop, with physical set when HitData explains it.
struct Damage {
    float amount = 0;  // health lost, after blocking
    float maxHealth = 1;
    Attacker attacker;
    std::optional<Physical> physical;
    bool underwater = false;
};

struct Vec3 {
    float x = 0, y = 0, z = 0;
};

// The player's state, sampled every tune::kTickMs.
struct Tick {
    bool active = false;  // not paused, not in the main or loading menu, alive
    float health = 0;
    float maxHealth = 1;
    Vec3 position;
    bool inCombat = false;
    bool underwater = false;
    bool mounted = false;
};

// The optional bridge verifies the actual player and controller before sending these facts.
struct SceneSnapshot {
    std::uint32_t threadId = 0;
    bool playerPresent = false;
    bool playing = false;
    int stage = 0;
    int stageCount = 0;
};

struct DeviceVibrationSnapshot {
    bool player = false;
    bool active = false;
};

// Removes control characters and cuts to max characters, so a label can't
// break a line. Bytes that aren't UTF-8 become '?'.
std::string cleanLabel(std::string_view raw, std::size_t max = tune::kLabelMax);

// Not thread safe. The plugin calls every method under one lock: facts from the
// game's threads, poll() from the deadline worker.
class Rules {
public:
    using Clock = std::function<Ms()>;
    using Send = std::function<void(std::string)>;

    Rules(Clock now, Send send);

    void tick(const Tick& tick);
    void damage(const Damage& damage);
    // A hostile fire, frost, shock or poison effect reached the player.
    void magic(Pain element, const Attacker& caster);
    void landed();
    void jumped();
    void healed();
    void dealtHit(bool power);
    void killed();
    void scene(const SceneSnapshot& scene);
    void endScene(std::uint32_t threadId);
    void deviceVibration(const DeviceVibrationSnapshot& vibration);
    // A save loaded: stop everything and forget it.
    void reset();

    // When poll() next has something to send: a merged hit or a stream's stop.
    std::optional<Ms> nextDeadline() const;
    void poll();

private:
    // One strict 8 ms group, or the strongest completed group waiting for the gap.
    struct Hit {
        double amount = 0;
        double biggest = 0;
        float maxHealth = 1;
        Physical what;
        Attacker attacker;
        bool unexplained = false;  // no cause yet, so a late magic() or landed() may claim it
        Ms first = 0;
    };

    struct Dot {
        std::optional<Ms> lastDrop;
        std::optional<Ms> lastSent;
        bool running = false;
        bool hadToward = false;
        bool hadLabel = false;
    };

    struct Magic {
        Pain element = Pain::Generic;
        Attacker caster;
        Ms at = 0;
    };

    void drop(const Damage& damage);
    void addHit(const Damage& damage, const Physical& what, const Attacker& attacker, bool unexplained);
    void sendHit(const Hit& hit);
    void sendDot(Pain element, const Attacker& attacker);
    void sendPleasure(int intensity);
    void refreshOptional();
    void stopScene();
    void stopDeviceVibration();
    void deactivate();
    bool acceptingFacts();
    Ms hitDeadline() const;
    bool streaming(Pain element) const;
    bool within(const std::optional<Ms>& since, Ms window) const;

    Clock now_;
    Send send_;

    bool active_ = false;
    std::optional<float> lastHealth_;
    std::optional<float> lastMaxHealth_;
    double seenDamage_ = 0;  // reported through damage() since the last tick

    std::optional<Hit> merge_;
    std::optional<Hit> pending_;
    std::optional<Ms> lastPain_;
    std::optional<Magic> magic_;
    std::optional<Pain> lastElement_;
    std::optional<Ms> landed_;
    std::array<Dot, 4> dots_;  // burn, frost, shock, poison

    std::optional<Ms> lastTick_;
    std::optional<Vec3> lastPosition_;
    double heat_ = 0;
    bool pleasureRunning_ = false;
    std::optional<Ms> lastPleasure_;
    std::optional<Ms> zeroSince_;  // pleasure intensity has been 0 since
    std::optional<Ms> lastHeal_;

    std::optional<SceneSnapshot> scene_;
    std::optional<Ms> lastSceneSeen_;
    std::optional<Ms> lastSceneSent_;
    bool sceneRunning_ = false;
    std::optional<Ms> lastDeviceSeen_;
    std::optional<Ms> lastDeviceSent_;
    bool deviceActive_ = false;
    bool deviceRunning_ = false;
};

}  // namespace sexmods
