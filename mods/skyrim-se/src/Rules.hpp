// Turns verified game facts into FAG variables and events.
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
    inline constexpr double kMinDamage = 1;  // fallback health sampling noise threshold
    inline constexpr Ms kMergeMs = 8;
    inline constexpr double kFrontDegrees = 60;
    inline constexpr double kBackDegrees = 120;
    inline constexpr Ms kMagicWindowMs = 150;
    inline constexpr Ms kFallWindowMs = 300;
    inline constexpr float kLowHitRadius = 55;
    inline constexpr Ms kDotWindowMs = 500;
    inline constexpr Ms kTickMs = 100;
    inline constexpr Ms kGameWatchdogMs = 250;
    inline constexpr Ms kOptionalFreshMs = 500;
    inline constexpr Ms kHealDedupeMs = 500;
}

inline constexpr std::string_view kSlug = "the-elder-scrolls-v-skyrim-special-edition";
inline const std::vector<std::string> kDeclarations = {
    "@var active 0 1",
    "@var speed 0 500",
    "@var in_combat 0 1",
    "@var burn_active 0 1",
    "@var frost_active 0 1",
    "@var shock_active 0 1",
    "@var poison_active 0 1",
    "@var sexlab_stage 0 128",
    "@var sexlab_stages 0 128",
    "@var device_vibration 0 1",
    "@event damage",
    "@event slash",
    "@event pierce",
    "@event blunt",
    "@event bite",
    "@event arrow",
    "@event burn",
    "@event frost",
    "@event shock",
    "@event poison",
    "@event explosion",
    "@event fall",
    "@event drowning",
    "@event front_hit",
    "@event back_hit",
    "@event groin_hit",
    "@event butt_hit",
    "@event heavy_hit",
    "@event hit_dealt",
    "@event power_hit_dealt",
    "@event kill",
    "@event jump",
    "@event healing",
};

// The four elements stay together for indexing ongoing damage.
enum class DamageType { Generic, Slash, Pierce, Blunt, Bite, Arrow, Burn, Frost, Shock, Poison, Explosion, Fall, Drowning };

// Who hurt the player. heading is degrees from the player's facing to the
// attacker, 0 ahead and 180 or -180 behind, and is empty when there is no attacker.
struct Attacker {
    std::optional<float> heading;
    std::string name;
};

// What HitData says about a physical hit.
struct Physical {
    DamageType type = DamageType::Generic;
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

// Not thread safe. The plugin calls every method under one lock: facts from the
// game's threads, poll() from the deadline worker.
class Rules {
public:
    using Clock = std::function<Ms()>;
    using Send = std::function<void(std::string)>;
    using Reset = std::function<void()>;

    Rules(Clock now, Send send, Reset reset);

    void tick(const Tick& tick);
    void damage(const Damage& damage);
    // A hostile fire, frost, shock or poison effect reached the player.
    void magic(DamageType element, const Attacker& caster);
    void landed();
    void jumped();
    void healed(std::uint32_t effect, std::uint32_t caster);
    void dealtHit(bool power);
    void killed();
    void scene(const SceneSnapshot& scene);
    void endScene(std::uint32_t threadId);
    void deviceVibration(const DeviceVibrationSnapshot& vibration);
    // A save loaded: stop everything and forget it.
    void reset();

    // When to flush a hit, expire state or repeat an inactive snapshot.
    std::optional<Ms> nextDeadline() const;
    void poll();

private:
    // Group damage callbacks for one impact and allow a late cause to arrive.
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
        bool running = false;
    };

    struct Magic {
        DamageType element = DamageType::Generic;
        Attacker caster;
        Ms at = 0;
    };

    void drop(const Damage& damage);
    void addHit(const Damage& damage, const Physical& what, const Attacker& attacker, bool unexplained);
    void sendHit(const Hit& hit);
    void sendState();
    void deactivate();
    bool acceptingFacts();
    bool recentDrop(DamageType element) const;
    bool within(const std::optional<Ms>& since, Ms window) const;

    Clock now_;
    Send send_;
    Reset reset_;

    bool active_ = false;
    Ms nextReset_ = now_() + tune::kGameWatchdogMs;
    std::optional<float> lastHealth_;
    std::optional<float> lastMaxHealth_;
    double seenDamage_ = 0;  // reported through damage() since the last tick

    std::optional<Hit> merge_;
    std::optional<Magic> magic_;
    std::optional<DamageType> lastElement_;
    std::optional<Ms> landed_;
    std::array<Dot, 4> dots_;  // burn, frost, shock, poison

    std::optional<Ms> lastTick_;
    std::optional<Vec3> lastPosition_;
    double speed_ = 0;
    bool inCombat_ = false;
    struct Heal {
        std::uint32_t effect;
        std::uint32_t caster;
        Ms at;
    };
    std::optional<Heal> lastHeal_;

    std::optional<SceneSnapshot> scene_;
    std::optional<Ms> lastSceneSeen_;
    std::optional<Ms> lastDeviceSeen_;
};

inline constexpr auto kReset =
    "active=0\nspeed=0\nin_combat=0\nburn_active=0\nfrost_active=0\nshock_active=0\npoison_active=0\n"
    "sexlab_stage=0\nsexlab_stages=0\ndevice_vibration=0";

}  // namespace sexmods
