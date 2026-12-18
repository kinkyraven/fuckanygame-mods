#pragma once

#include <vise.hpp>

#include <cstdint>
#include <optional>
#include <string>

namespace gta {
using Millis = std::uint64_t;
constexpr Millis timeout = 350;

struct Rumble {
    bool ready = false;
    std::uint8_t heavy = 0;
    std::uint8_t light = 0;
    bool active() const { return ready && (heavy || light); }

    static Rumble unpack(std::uint32_t state) {
        if (!(state & 0x10000)) return {};
        return {true, static_cast<std::uint8_t>(state), static_cast<std::uint8_t>(state >> 8)};
    }
    bool operator==(const Rumble&) const = default;
};

struct Activity {
    std::optional<bool> arrested;
    std::optional<bool> jumping;
    std::optional<bool> ragdoll;
    bool sprinting = false;
    bool falling = false;
    bool swimming = false;
    bool underwater = false;
    bool on_fire = false;
    bool camera_shake = false;
    bool operator==(const Activity&) const = default;
};

struct Crime {
    std::optional<bool> record;
    std::optional<bool> witnesses;
    std::optional<bool> nearby_call;
    // VISE uses -1 for no incident. A failed read must not rearm a report.
    std::optional<int32_t> incident;
};

struct Sample {
    vise::NativeHandle ped;
    int hp;
    int max_hp;
    int wanted;
    bool dead;
    std::optional<float> armour;
    // An empty handle means on foot. A missing read cannot establish a transition.
    std::optional<vise::NativeHandle> vehicle;
    std::optional<float> body;
    std::optional<float> engine;
    float speed_mps = 0;
    int time_minutes = 0;
    bool night = false;
    bool waypoint = false;
    bool radio = false;
    std::optional<bool> shooting;
    Rumble rumble;
    Activity activity;
    Crime crime;
};

struct Output {
    bool active = false;
    float health = 100;
    bool dead = false;
    int wanted = 0;
    float armour = 0;
    float speed_kmh = 0;
    bool in_vehicle = false;
    float vehicle_health = 0;
    float engine_health = 0;
    int time_minutes = 0;
    bool night = false;
    bool waypoint = false;
    bool radio = false;
    bool shooting = false;
    Rumble rumble;
    Activity activity;
    bool crime_active = false;
    bool witnesses_active = false;
    bool police_incident = false;
    std::string events;

    bool operator==(const Output&) const = default;
    std::string packet() const;
};

class Vitals {
public:
    Output update(Sample sample);
    void reset() { previous.reset(); }

private:
    std::optional<Sample> previous;
};
} // namespace gta
