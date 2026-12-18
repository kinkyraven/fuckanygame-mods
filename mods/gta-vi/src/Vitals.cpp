#include "Vitals.hpp"
#include "Declarations.hpp"

#include <algorithm>
#include <cmath>
#include <format>

namespace gta {
namespace {
void validate(std::optional<float>& value, float max) {
    if (value && (!std::isfinite(*value) || *value < 0 || *value > max)) value.reset();
}

bool dropped(std::optional<float> before, std::optional<float> after) {
    return before && after && *after < *before;
}

std::string transitions(const Sample& last, const Sample& sample) {
    if (last.dead && !sample.dead) return "!respawn\n";
    if (last.ped != sample.ped) return {};

    std::string events;
    if (!last.dead) {
        const bool same_max = sample.max_hp == last.max_hp;
        const bool armour_hit = dropped(last.armour, sample.armour);
        if (sample.dead || (same_max && sample.hp < last.hp) || armour_hit) events += "!damage\n";
        if (armour_hit) events += "!armour_hit\n";
        if (!sample.dead && same_max && sample.hp > last.hp) events += "!healed\n";
        if (sample.dead) events += "!death\n!wasted\n";
    }
    if (!last.dead && !sample.dead) {
        const auto& a = last.activity;
        const auto& b = sample.activity;
        if (a.arrested == false && b.arrested == true) events += "!busted\n";
        if (a.jumping == false && b.jumping == true) events += "!jump\n";
        if (a.ragdoll == false && b.ragdoll == true) events += "!ragdoll_started\n";
        const auto& before = last.crime;
        const auto& now = sample.crime;
        if (before.record == false && now.record == true) events += "!crime_committed\n";
        if (before.witnesses == false && now.witnesses == true) events += "!crime_witnessed\n";
        // A witness may leave the active set on the frame they make the call.
        const bool witness_cleared = before.witnesses == true && now.witnesses == false;
        if (before.nearby_call == false && now.nearby_call == true &&
            (now.witnesses == true || witness_cleared)) events += "!cops_called\n";
        if (before.incident && now.incident && *now.incident >= 0 &&
            before.incident != now.incident) events += "!crime_reported\n";
    }
    if (sample.wanted > last.wanted) events += "!wanted_up\n";
    if (sample.wanted < last.wanted) {
        events += "!wanted_down\n";
        if (sample.wanted == 0) events += "!wanted_cleared\n";
    }
    if (last.vehicle && sample.vehicle) {
        if (last.vehicle != sample.vehicle) {
            if (last.vehicle->valid()) events += "!vehicle_exit\n";
            if (sample.vehicle->valid()) events += "!vehicle_enter\n";
        } else if (sample.vehicle->valid() && dropped(last.body, sample.body)) {
            events += "!vehicle_damage\n";
        }
    }
    if (last.shooting && sample.shooting && *last.shooting != *sample.shooting) {
        events += *sample.shooting ? "!shooting_started\n" : "!shooting_stopped\n";
    }
    if (last.rumble.ready && sample.rumble.ready && last.rumble.active() != sample.rumble.active()) {
        events += sample.rumble.active() ? "!rumble_started\n" : "!rumble_stopped\n";
    }
    return events;
}
} // namespace

Output Vitals::update(Sample sample) {
    if (!sample.ped.valid() || sample.max_hp <= 0 || sample.hp < 0 ||
        sample.wanted < 0 || sample.wanted > 6) {
        reset();
        return {};
    }
    sample.dead |= sample.hp == 0;
    validate(sample.armour, 600);
    validate(sample.body, 1);
    validate(sample.engine, 1);

    Output out;
    out.active = true;
    out.health = sample.dead ? 0.f : std::min(100.f, 100.f * sample.hp / sample.max_hp);
    out.dead = sample.dead;
    out.wanted = sample.wanted;
    out.armour = sample.armour.value_or(0);
    if (std::isfinite(sample.speed_mps) && sample.speed_mps > 0) {
        // Compare at the same precision sent over the wire to ignore physics jitter.
        out.speed_kmh = std::min(400.f, std::round(sample.speed_mps * 36.f) / 10.f);
    }
    out.in_vehicle = sample.vehicle && sample.vehicle->valid();
    if (out.in_vehicle) {
        out.vehicle_health = 100.f * sample.body.value_or(0);
        out.engine_health = 100.f * sample.engine.value_or(0);
    }
    out.time_minutes = sample.time_minutes;
    out.night = sample.night;
    out.waypoint = sample.waypoint;
    out.radio = sample.radio;
    out.shooting = sample.shooting.value_or(false);
    out.activity = sample.activity;
    out.rumble = sample.rumble;
    out.crime_active = sample.crime.record.value_or(false);
    out.witnesses_active = sample.crime.witnesses.value_or(false);
    out.police_incident = sample.crime.incident.value_or(-1) >= 0;
    if (previous) out.events = transitions(*previous, sample);
    previous = sample;
    return out;
}

std::string Output::packet() const {
    const auto percent = [](uint8_t level) { return 100.f * level / 255.f; };
    return std::format(
        "{}active={}\nhealth={:.2f}\ndead={}\nwanted={}\narmour={:.2f}\n"
        "speed_kmh={:.1f}\nin_vehicle={}\nvehicle_health={:.2f}\nengine_health={:.2f}\n"
        "time_minutes={}\nnight={}\nwaypoint={}\nradio={}\n"
        "shooting={}\nrumble_ready={}\nrumble={:.2f}\nrumble_heavy={:.2f}\nrumble_light={:.2f}\n"
        "being_arrested={}\nsprinting={}\njumping={}\nfalling={}\nragdoll={}\n"
        "swimming={}\nunderwater={}\non_fire={}\ncamera_shake={}\n"
        "crime_active={}\nwitnesses_active={}\npolice_incident={}\n{}",
        declarations, int(active), health, int(dead), wanted, armour, speed_kmh,
        int(in_vehicle), vehicle_health, engine_health, time_minutes,
        int(night), int(waypoint), int(radio), int(shooting), int(rumble.ready),
        percent(std::max(rumble.heavy, rumble.light)), percent(rumble.heavy), percent(rumble.light),
        int(activity.arrested.value_or(false)), int(activity.sprinting), int(activity.jumping.value_or(false)),
        int(activity.falling), int(activity.ragdoll.value_or(false)), int(activity.swimming),
        int(activity.underwater), int(activity.on_fire), int(activity.camera_shake),
        int(crime_active), int(witnesses_active), int(police_incident), events);
}
} // namespace gta
