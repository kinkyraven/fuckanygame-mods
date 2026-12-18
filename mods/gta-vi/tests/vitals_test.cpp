#include "Vitals.hpp"

#include <cstdlib>
#include <iostream>
#include <limits>
#include <set>
#include <sstream>

using namespace gta;

namespace {
void check(bool ok, const char* message) {
    if (!ok) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

void check_manifest(const std::string& packet, const std::string& fired) {
    std::set<std::string> declared, sampled, events, seen;
    std::istringstream lines(packet);
    for (std::string line; std::getline(lines, line);) {
        if (line.starts_with("@var ")) declared.insert(line.substr(5, line.find(' ', 5) - 5));
        if (line.starts_with("@event ")) events.insert(line.substr(7));
        if (auto i = line.find('='); i != std::string::npos) sampled.insert(line.substr(0, i));
    }
    std::istringstream event_lines(fired);
    for (std::string line; std::getline(event_lines, line);) seen.insert(line.substr(1));
    check(declared == sampled && seen == events, "all and only manifest signals");
    check(packet.starts_with("@game grand-theft-auto-vi\n") && packet.size() + fired.size() < 4096,
          "single datagram");
}
} // namespace

int main() {
    Vitals v;
    Sample p{{1, 2}, 200, 200, 0, false, 50.f, vise::NativeHandle{}};
    std::string fired;
    auto read = [&] {
        auto out = v.update(p);
        fired += out.events;
        return out;
    };
    auto out = read();
    check(out.active && out.health == 100 && out.armour == 50 && out.events.empty(), "baseline");
    p.hp = 100;
    p.wanted = 2;
    out = read();
    check(out.health == 50 && out.wanted == 2 && out.events == "!damage\n!wanted_up\n",
          "damage and wanted increase");
    check(out.packet().ends_with(out.events) && read().events.empty(), "events appear once");
    p.hp = 90;
    check(read().events == "!damage\n", "repeated hit");
    p.armour = 45.f;
    check(read().events == "!damage\n!armour_hit\n", "armour-only damage");
    p.hp = 140;
    p.wanted = 1;
    check(read().events == "!healed\n!wanted_down\n", "healing and star loss");
    p.wanted = 0;
    check(read().events == "!wanted_down\n!wanted_cleared\n", "wanted cleared");
    p.hp = 0;
    out = read();
    check(out.dead && out.health == 0 && out.events == "!damage\n!death\n!wasted\n", "fatal hit");
    check(read().events.empty(), "death held without repeated events");
    p.hp = 200;
    p.ped.hi++;
    check(read().events == "!respawn\n", "respawn on new handle");
    p.hp = 80;
    p.wanted = 3;
    p.ped.lo++;
    check(read().events.empty(), "character switch");
    p.hp = 40;
    p.max_hp = 100;
    check(read().events.empty(), "health capacity change");

    p.vehicle = vise::NativeHandle{3, 4};
    p.body = 0.8f;
    p.engine = 0.5f;
    p.speed_mps = 20;
    out = read();
    check(out.events == "!vehicle_enter\n" && out.in_vehicle && out.speed_kmh == 72 &&
          out.vehicle_health == 80 && out.engine_health == 50, "vehicle entry and units");
    p.body = 0.7f;
    check(read().events == "!vehicle_damage\n", "vehicle damage distinct from player damage");
    p.vehicle->hi++;
    p.body = 0.5f;
    check(read().events == "!vehicle_exit\n!vehicle_enter\n", "switching vehicles");
    p.body.reset();
    p.armour = std::numeric_limits<float>::quiet_NaN();
    p.engine = -1.f;
    p.speed_mps = std::numeric_limits<float>::infinity();
    out = read();
    check(out.active && out.events.empty() && out.armour == 0 && out.speed_kmh == 0 &&
          out.engine_health == 0 && out.vehicle_health == 0, "optional native loss");
    p.armour = 20.f;
    p.body = 0.25f;
    check(read().events.empty(), "unknown armour and body cannot establish damage");
    p.vehicle.reset();
    check(read().events.empty(), "unknown vehicle is not an exit");
    p.vehicle = vise::NativeHandle{};
    check(read().events.empty(), "recovery on foot");

    p.crime = {false, false, false, -1};
    check(read().events.empty(), "first law sample");
    p.crime.nearby_call = true;
    check(read().events.empty(), "unrelated nearby call");
    p.crime.record = true;
    check(read().events == "!crime_committed\n", "unwitnessed crime");
    p.crime.witnesses = true;
    check(read().events == "!crime_witnessed\n", "a prior call cannot belong to a new witness");
    p.crime.nearby_call = false;
    check(read().events.empty(), "witness still active");
    p.crime.witnesses.reset();
    p.crime.nearby_call = true;
    check(read().events.empty(), "a missing witness read cannot confirm a nearby call");
    p.crime.witnesses = true;
    p.crime.nearby_call = false;
    check(read().events.empty(), "a recovered witness is a baseline");
    p.crime.nearby_call = true;
    p.crime.witnesses = false;
    check(read().events == "!cops_called\n", "call just as witness clears");
    p.crime.incident = 0;
    out = read();
    check(out.events == "!crime_reported\n" && out.police_incident && out.crime_active &&
          !out.witnesses_active && read().events.empty(), "one report per incident, including id zero");
    p.crime.incident = 7;
    check(read().events == "!crime_reported\n", "new incident without a star change");
    p.crime = {};
    check(read().events.empty(), "missing crime samples");
    p.crime = {true, true, true, 7};
    check(read().events.empty(), "no crime events on recovery");
    p.crime = {false, false, false, -1};
    check(read().events.empty(), "cleared record and incident");
    p.ped.lo++;
    p.crime = {true, true, true, 8};
    check(read().events.empty(), "character switch with existing crime");

    p.activity.arrested = false;
    p.activity.jumping = false;
    p.activity.ragdoll = false;
    check(read().events.empty(), "first action sample");
    p.activity.arrested = true;
    check(read().events == "!busted\n" && read().events.empty(), "one arrest per transition");
    p.activity.arrested = false;
    p.activity.jumping = true;
    p.activity.ragdoll = true;
    check(read().events == "!jump\n!ragdoll_started\n", "movement events");
    p.activity.arrested.reset();
    check(read().events.empty(), "missing arrest sample");
    p.activity.arrested = true;
    check(read().events.empty(), "arrest sample after a gap");

    p.shooting = false;
    p.rumble = Rumble::unpack(0x10000);
    check(read().events.empty(), "new optional inputs establish baselines");
    p.shooting = true;
    p.rumble = Rumble::unpack(0x1ff80);
    out = read();
    check(out.events == "!shooting_started\n!rumble_started\n" &&
          out.packet().find("shooting=1\nrumble_ready=1\nrumble=100.00\nrumble_heavy=50.20\nrumble_light=100.00\n")
              != std::string::npos, "shooting and two raw rumble motors");
    p.rumble = Rumble::unpack(0x100ff);
    check(read().events.empty(), "a motor change during a burst is not a new burst");
    p.shooting = false;
    p.rumble = Rumble::unpack(0x10000);
    check(read().events == "!shooting_stopped\n!rumble_stopped\n", "both bursts end");
    p.shooting.reset();
    p.rumble = Rumble::unpack(0xffff);
    check(read().events.empty(), "no receiver means no rumble");
    p.shooting = true;
    p.rumble = Rumble::unpack(0x1ff00);
    check(read().events.empty(), "no phantom events on reconnect");

    p.max_hp = 0;
    check(read() == Output{}, "required data loss");
    p.max_hp = 200;
    p.hp = 25;
    p.wanted = 5;
    out = read();
    check(out.active && out.health == 12.5f && out.events.empty(), "new baseline");
    check_manifest(out.packet(), fired);
}
