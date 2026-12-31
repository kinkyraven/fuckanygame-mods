// Turns verified game facts into FAG variables and events.
#pragma once

#include "Scene.hpp"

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
    inline constexpr Ms kMotionTickMs = 33;  // during sex or riding, fast enough to follow each thrust or stride
    inline constexpr Ms kGameWatchdogMs = 250;
    inline constexpr Ms kSceneWatchdogMs = 1000;  // a hitch while an animation loads must not interrupt sex
    inline constexpr double kRidingSpeed = 20;    // slower is a horse shifting its feet
    inline constexpr Ms kHealDedupeMs = 500;
    inline constexpr Ms kOrgasmDedupeMs = 1500;  // SexLab and Devious Devices can report the same one
    inline constexpr Ms kDeviceShockDedupeMs = 250;  // one shock can apply several effects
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
    "@var vibration_strength 0 100",
    "@var plug_vaginal 0 1",
    "@var plug_anal 0 1",
    "@var piercings 0 1",
    "@var sex 0 1",
    "@var victim 0 1",
    "@var enjoyment 0 100",
    "@var vaginal 0 1",
    "@var anal 0 1",
    "@var penetrated 0 1",
    "@var oral 0 1",
    "@var penis 0 1",
    "@var penis_vaginal 0 1",
    "@var penis_anal 0 1",
    "@var penis_oral 0 1",
    "@var penis_hand 0 1",
    "@var licked 0 1",
    "@var fingered 0 1",
    "@var grinding 0 1",
    "@var thrust_depth 0 100",
    "@var thrust_rate 0 10",
    "@var thrust_tempo 0 100",
    "@var hit_back 0 1",
    "@var arousal 0 100",
    "@var casting 0 1",
    "@var casting_fire 0 1",
    "@var casting_frost 0 1",
    "@var casting_shock 0 1",
    "@var casting_healing 0 1",
    "@var riding 0 1",
    "@var ride_speed 0 1000",
    "@var ride_bounce 0 100",
    "@var ride_tempo 0 100",
    "@event damage",
    "@event slash",
    "@event pierce",
    "@event blunt",
    "@event bite",
    "@event arrow",
    "@event whip",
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
    "@event crit",
    "@event hit_dealt",
    "@event power_hit_dealt",
    "@event kill",
    "@event jump",
    "@event healing",
    "@event orgasm",
    "@event edge",
    "@event device_shock",
    "@event cast",
};

// The four elements stay together for indexing ongoing damage.
enum class DamageType { Generic, Slash, Pierce, Blunt, Bite, Arrow, Whip, Burn, Frost, Shock, Poison, Explosion, Fall, Drowning };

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
    bool crit = false;   // critical strike only, always heavy too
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

// The SexLab scene the player is in.
struct SceneSnapshot {
    std::uint32_t threadId = 0;
    int stage = 0;
    int stageCount = 0;  // 0 when SexLab does not say, as in P+
    Contacts contacts;
    Thrust thrust;
    bool victim = false;
    int enjoyment = 0;  // 0 to 100
    int orgasms = 0;    // the player's own, since the scene began
};

// Worn Devious Devices.
struct Devices {
    double vibration = 0;  // 0 to 1
    bool plugVaginal = false;
    bool plugAnal = false;
    bool piercings = false;
};

// Spells the player is charging, holding ready or releasing, in either hand.
struct Casting {
    bool any = false;
    bool fire = false;
    bool frost = false;
    bool shock = false;
    bool healing = false;
};

// The player's state, sampled every tune::kTickMs, or kMotionTickMs during sex or riding.
struct Tick {
    bool active = false;  // not paused, not in the main or loading menu, alive
    float health = 0;
    float maxHealth = 1;
    Vec3 position;  // the mount's while riding
    bool inCombat = false;
    bool underwater = false;
    bool mounted = false;
    Thrust gait;  // the saddle under the player, deepest at the bottom of each stride
    Casting casting;
    int arousal = 0;  // SexLab Aroused, 0 to 100
    std::optional<SceneSnapshot> scene;
    Devices devices;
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
    void orgasm();
    void edge();
    void deviceShock();
    void cast();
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
    Ms watchdog() const;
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
    struct Place {
        Ms at;
        Vec3 position;
    };
    std::optional<Place> speedFrom_;
    double speed_ = 0;
    bool mounted_ = false;
    Thrust gait_;
    Casting casting_;
    int arousal_ = 0;
    bool inCombat_ = false;
    struct Heal {
        std::uint32_t effect;
        std::uint32_t caster;
        Ms at;
    };
    std::optional<Heal> lastHeal_;

    std::optional<SceneSnapshot> scene_;
    Devices devices_;
    bool hitBack_ = false;  // the last hit came from behind
    std::optional<Ms> lastOrgasm_;
    std::optional<Ms> lastDeviceShock_;
};

// Every variable at zero.
inline const std::string kReset = [] {
    std::string values;
    for (std::string_view line : kDeclarations) {
        if (!line.starts_with("@var ")) continue;
        line.remove_prefix(5);
        if (!values.empty()) values += '\n';
        values += line.substr(0, line.find(' '));
        values += "=0";
    }
    return values;
}();

}  // namespace sexmods
