#include "Rules.hpp"
#include "tests/check.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <limits>
#include <vector>

using namespace sexmods;

struct Rig {
    Ms time = 0;
    std::vector<std::string> lines;
    Rules rules;
    explicit Rig(bool calibrated = false) : rules([this] { return time; },
        [this](std::string line) { lines.push_back(std::move(line)); }, calibrated) {
        rules.state({true, 0, false, 0});
    }
    void at(Ms ms) { time = ms; rules.poll(); }
    void state(double speed = 0, bool combat = false, unsigned dots = 0) { rules.state({true, speed, combat, dots}); }
    void hit(Pain type = Pain::Pierce, double damage = 10, double facing = 0, double height = -1,
             std::string label = {}) { rules.hit({type, damage, 100, facing, height, std::move(label)}); }
    std::string last() const { return lines.empty() ? "" : lines.back(); }
};

void damage_band() {
    constexpr std::array<double, 6> damage{1, 5, 10, 25, 50, 90};
    constexpr std::array<int, 6> intensity{80, 82, 84, 90, 100, 100};
    constexpr std::array<std::string_view, 6> duration{"0.16", "0.2", "0.24", "0.38", "0.6", "0.6"};
    for (std::size_t i = 0; i < damage.size(); ++i) {
        Rig r;
        r.hit(Pain::Pierce, damage[i]);
        r.at(7);
        CHECK(r.lines.empty());
        r.at(8);
        CHECK_EQ(r.last(), "~pain.pierce location=body intensity=" + std::to_string(intensity[i]) + " duration=" + std::string(duration[i]));
        CHECK(r.last().find("boost=") == std::string::npos);
    }
    Rig invalid;
    invalid.hit(Pain::Pierce, 0.9);
    invalid.at(8);
    invalid.rules.hit({Pain::Slash, 50, 0, 0, -1, ""});
    invalid.rules.hit({Pain::Slash, std::numeric_limits<double>::quiet_NaN(), 100, 0, -1, ""});
    invalid.at(16);
    CHECK(invalid.lines.empty());
}

void merge_and_cooldown() {
    Rig r;
    r.hit(Pain::Pierce, 7, -1, -1, "Small");
    r.at(2); r.hit(Pain::Slash, 10, 1, -1, "Big");
    r.at(7); r.hit(Pain::Blunt, 5, 0, -1, "Other");
    CHECK_EQ(*r.rules.nextDeadline(), 8);
    r.at(8);
    CHECK_EQ(r.last(), "~pain.slash location=body toward=anus intensity=89 duration=0.35 label=Big");
    CHECK_EQ(r.lines.size(), 1u);
    r.at(10); r.hit();
    r.at(20); r.hit();
    r.at(30); r.hit();
    r.at(57); CHECK_EQ(r.lines.size(), 1u);
    r.at(58); CHECK_EQ(r.lines.size(), 2u);
    r.at(70); r.hit();
    r.at(107); CHECK_EQ(r.lines.size(), 2u);
    r.at(108); CHECK_EQ(r.lines.size(), 3u);
    Rig replacement;
    replacement.hit(); replacement.at(8);
    replacement.at(10); replacement.hit(Pain::Pierce, 2);
    replacement.at(20); replacement.hit(Pain::Blunt, 20);
    replacement.at(58);
    CHECK_EQ(replacement.last(), "~pain.blunt location=body intensity=88 duration=0.33");
    Rig pellets;
    pellets.hit(); pellets.at(8);
    pellets.at(10); pellets.hit(Pain::Pierce, 10, -1, -1, "Earlier");
    pellets.at(20); pellets.hit(Pain::Slash, 6, 1, -1, "Later");
    pellets.at(21); pellets.hit(Pain::Slash, 6, 1, -1, "Later");
    pellets.at(30); pellets.hit(Pain::Blunt, 2, 0, -1, "Separate");
    pellets.at(57); CHECK_EQ(pellets.lines.size(), 1u);
    pellets.at(58);
    CHECK_EQ(pellets.lines.size(), 2u);
    CHECK_EQ(pellets.last(), "~pain.slash location=body toward=anus intensity=85 duration=0.26 label=Later");
}

void facing_and_calibration() {
    constexpr std::array<double, 5> facing{-0.5, -0.49, 0.5, 0, 0.49};
    constexpr std::array<std::string_view, 5> toward{" toward=genitals", "", " toward=anus", "", ""};
    for (std::size_t i = 0; i < facing.size(); ++i) {
        Rig r;
        r.hit(Pain::Pierce, 10, facing[i], 0.9, "Enemy"); r.at(8);
        CHECK_EQ(r.last(), "~pain.pierce location=body" + std::string(toward[i]) + " intensity=84 duration=0.24 label=Enemy");
        CHECK(r.last().find("groin_hit") == std::string::npos);
    }
    for (const bool front : {false, true}) {
        Rig r(true);
        r.hit(Pain::Slash, 10, front ? -0.5 : 0.5, 0.9, "Enemy"); r.at(8);
        CHECK_EQ(r.last(), std::string("~pain.slash location=") + (front ? "genitals" : "anus") +
            " intensity=84 duration=0.24 tags=groin_hit label=Enemy" + (front ? " (groin)" : " (butt)"));
    }
    for (const double height : {-1.0, 0.74, 1.06, std::numeric_limits<double>::quiet_NaN()}) {
        Rig r(true); r.hit(Pain::Pierce, 10, -1, height); r.at(8);
        CHECK_EQ(r.last(), "~pain.pierce location=body toward=genitals intensity=84 duration=0.24");
    }
}

void pleasure_and_heat() {
    Rig walk; walk.state(3.5);
    CHECK_EQ(walk.last(), "~pleasure.stroke#pleasure location=body intensity=28 hz=0.92 ttl=1");
    Rig deadzone; deadzone.state(0.4); CHECK(deadzone.lines.empty());
    Rig combat; combat.state(0, true);
    CHECK_EQ(combat.last(), "~pleasure.stroke#pleasure location=body intensity=20 hz=0.8 ttl=1");
    Rig heat; heat.rules.dealt(0.5, true);
    CHECK_EQ(heat.last(), "~pleasure.stroke#pleasure location=body intensity=30 hz=0.95 ttl=1");
    heat.at(100); heat.state();
    CHECK_EQ(heat.last(), "~pleasure.stroke#pleasure location=body intensity=28 hz=0.92 ttl=1");
    heat.at(200); heat.rules.killed();
    CHECK_EQ(heat.last(), "~pleasure.stroke#pleasure location=body intensity=51 hz=1.27 ttl=1");
    for (int i = 0; i < 10; ++i) { heat.time = 201 + i * 5; heat.rules.killed(); }
    CHECK_EQ(heat.lines.size(), 3u);
    heat.time = 300; heat.state();
    CHECK_EQ(heat.last(), "~pleasure.stroke#pleasure location=body intensity=99 hz=1.99 ttl=1");
    Rig rest; rest.state(7.5);
    for (int i = 1; i <= 10; ++i) { rest.time = i * 100; rest.state(); }
    CHECK_EQ(rest.lines.size(), 11u);
    rest.time = 1100; rest.state();
    CHECK_EQ(rest.last(), "~pleasure.stroke#pleasure duration=stop");
    rest.time = 1200; rest.state(3.5);
    CHECK_EQ(rest.last(), "~pleasure.stroke#pleasure location=body intensity=28 hz=0.92 ttl=1");
}

void shots_without_damage() {
    Rig r;
    r.rules.shot();
    CHECK_EQ(r.last(), "~pleasure.stroke#pleasure location=body intensity=15 hz=0.73 ttl=1");
    for (int i = 1; i <= 9; ++i) { r.time = i * 10; r.rules.shot(); }
    CHECK_EQ(r.lines.size(), 1u);
    r.time = 100; r.state();
    CHECK_EQ(r.last(), "~pleasure.stroke#pleasure location=body intensity=100 hz=2 ttl=1");
    r.time = 200; r.state();
    CHECK_EQ(r.last(), "~pleasure.stroke#pleasure location=body intensity=98 hz=1.97 ttl=1");
    r.rules.frame(false);
    const auto stopped = r.lines.size();
    r.rules.shot();
    CHECK_EQ(r.lines.size(), stopped);
    r.state();
    CHECK_EQ(r.lines.size(), stopped);
    r.rules.shot();
    CHECK_EQ(r.last(), "~pleasure.stroke#pleasure location=body intensity=15 hz=0.73 ttl=1");
}

void body_mapping() {
    constexpr std::array<std::string_view, 7> names{"body", "head", "chest", "belly", "arms", "hands", "legs"};
    for (const auto name : names) {
        Rig r;
        r.rules.hit({Pain::Pierce, 10, 100, 0, -1, "", bodyPart(name)});
        r.at(8);
        const std::string tag = name == "body" ? "" : " tags=" + std::string(name) + "_hit";
        CHECK_EQ(r.last(), "~pain.pierce location=" + std::string(name) + " intensity=84 duration=0.24" + tag);
    }
    CHECK(bodyPart("unknown") == BodyPart::Body);
    CHECK(bodyPart("head intensity=100") == BodyPart::Body);
    for (const auto part : {BodyPart::Chest, BodyPart::Belly}) {
        Rig r;
        r.rules.hit({Pain::Slash, 10, 100, 1, -1, "", part});
        r.at(8);
        CHECK_EQ(r.last(), "~pain.slash location=back toward=anus intensity=84 duration=0.24 tags=back_hit");
    }
    Rig head(true);
    head.rules.hit({Pain::Pierce, 10, 100, -1, 0.9, "", BodyPart::Head});
    head.at(8);
    CHECK_EQ(head.last(), "~pain.pierce location=head toward=genitals intensity=84 duration=0.24 tags=head_hit");
    Rig invalid;
    invalid.rules.hit({Pain::Pierce, 10, 100, 0, -1, "", static_cast<BodyPart>(99)});
    invalid.at(8);
    CHECK(invalid.lines.empty());
    Rig merged;
    merged.rules.hit({Pain::Pierce, 5, 100, 0, -1, "", BodyPart::Legs});
    merged.rules.hit({Pain::Slash, 20, 100, 0, -1, "", BodyPart::Arms});
    merged.at(8);
    CHECK_EQ(merged.last(), "~pain.slash location=arms intensity=90 duration=0.38 tags=arms_hit");
}

void status_edges() {
    Rig r; r.state(0, false, 15);
    CHECK_EQ(r.lines.size(), 4u);
    CHECK_EQ(r.lines[0], "~pain.burn#dot-burn location=body intensity=40 ttl=1 label=Burning");
    CHECK_EQ(r.lines[3], "~pain.slash#dot-bleed location=body intensity=40 ttl=1 label=Bleeding");
    r.time = 100; r.state(0, false, 15); CHECK_EQ(r.lines.size(), 4u);
    r.time = 200; r.rules.frame(true);
    r.time = 250; r.state(0, false, 15); CHECK_EQ(r.lines.size(), 8u);
    r.time = 251; r.state(); CHECK_EQ(r.lines.size(), 12u);
    CHECK_EQ(r.last(), "~pain.slash#dot-bleed duration=stop");
}

void boost_dedupe() {
    Rig r;
    for (const auto key : {Boost::Heal, Boost::Booster, Boost::Sandevistan, Boost::Berserk, Boost::Revive}) r.rules.boost(key);
    CHECK_EQ(r.lines.size(), 5u);
    CHECK_EQ(r.lines[0], "~pain.pierce location=body intensity=60 duration=0.8 tags=boosts label=Healing");
    CHECK_EQ(r.last(), "~pain.shock location=body intensity=100 duration=1.5 tags=boosts label=Second Heart");
    r.time = 200; r.state(); r.rules.boost(Boost::Heal); CHECK_EQ(r.lines.size(), 5u);
    r.time = 400; r.state(); r.rules.boost(Boost::Heal); CHECK_EQ(r.lines.size(), 5u);
    r.time = 500; r.state(); r.rules.boost(Boost::Heal); CHECK_EQ(r.lines.size(), 6u);
}

void inactive_watchdog() {
    Rig r; r.state(3.5, false, 1); r.hit();
    r.time = 4; r.rules.frame(false);
    CHECK_EQ(r.last(), "~stop"); CHECK_EQ(r.lines.size(), 3u);
    r.rules.frame(false); r.hit(); r.rules.killed(); r.rules.boost(Boost::Heal); r.rules.dealt(1, true);
    r.at(1000); CHECK_EQ(r.lines.size(), 3u);
    r.rules.frame(true); CHECK_EQ(r.lines.size(), 3u);
    r.state(3.5, false, 1); CHECK_EQ(r.lines.size(), 5u);
    Rig stalled; stalled.state(7.5, true, 15); stalled.hit();
    stalled.at(251);
    CHECK_EQ(stalled.last(), "~stop"); CHECK_EQ(stalled.lines.size(), 6u);
    stalled.rules.frame(true); stalled.hit(); stalled.rules.killed(); stalled.at(500);
    CHECK_EQ(stalled.lines.size(), 6u);
    stalled.state(); CHECK_EQ(stalled.lines.size(), 6u);
    stalled.hit(); stalled.at(508);
    CHECK_EQ(stalled.last(), "~pain.pierce location=body intensity=84 duration=0.24");
}

void labels_and_types() {
    CHECK_EQ(cleanLabel("\rEnemy\n\tname\x7f "), "Enemy  name");
    CHECK_EQ(cleanLabel(std::string(70, 'x')).size(), 60u);
    CHECK_EQ(cleanLabel("\xC0\xAF"), "??");
    CHECK_EQ(cleanLabel("\xE2\x82\xAC", 1), "\xE2\x82\xAC");
    CHECK_EQ(cleanLabel("\xED\xA0\x80"), "???");
    CHECK(painType("pierce") == Pain::Pierce); CHECK(!painType("arbitrary"));
    CHECK(boostType("heal") == Boost::Heal); CHECK(!boostType("arbitrary"));
}

void golden() {
    std::ifstream file(GOLDEN_LINES);
    CHECK(file.good());
    std::vector<std::string> expected;
    std::string line;
    while (std::getline(file, line)) { if (!line.empty() && line.back() == '\r') line.pop_back(); expected.push_back(line); }
    std::vector<std::string> got{"@game cyberpunk-2077", "@tag groin_hit Groin and butt hits", "@tag boosts Healing and boosts"};
    for (const auto declaration : {"@tag head_hit Head hits", "@tag chest_hit Chest hits", "@tag belly_hit Belly hits",
         "@tag back_hit Back hits", "@tag arms_hit Arm hits", "@tag hands_hit Hand hits", "@tag legs_hit Leg hits"}) got.emplace_back(declaration);
    const auto record = [&](const Rig& r) { got.insert(got.end(), r.lines.begin(), r.lines.end()); };
    for (const auto type : {Pain::Pierce, Pain::Slash, Pain::Blunt, Pain::Whip, Pain::Burn, Pain::Shock, Pain::Poison, Pain::Explosion, Pain::Crush}) {
        Rig r; r.hit(type, 10); r.at(8); record(r);
    }
    { Rig r; r.hit(Pain::Pierce, 10, -0.5, -1, "Maelstrom Ganger"); r.at(8); record(r); }
    { Rig r(true); r.hit(Pain::Slash, 25, 0.5, 0.9, "Tyger Claws Thug"); r.at(8); record(r); }
    { Rig r(true); r.hit(Pain::Pierce, 10, -0.5, 0.9, "Enemy"); r.at(8); record(r); }
    { Rig r; r.state(3.5); r.time = 100; r.rules.frame(false); record(r); }
    { Rig r; r.state(0, false, 15); r.time = 1; r.state(); record(r); }
    { Rig r; for (const auto key : {Boost::Heal, Boost::Booster, Boost::Sandevistan, Boost::Berserk, Boost::Revive}) r.rules.boost(key); record(r); }
    { Rig r; r.rules.shot(); record(r); }
    for (const auto part : {BodyPart::Head, BodyPart::Chest, BodyPart::Belly, BodyPart::Arms, BodyPart::Hands, BodyPart::Legs}) {
        Rig r; r.rules.hit({Pain::Pierce, 10, 100, 0, -1, "", part}); r.at(8); record(r);
    }
    { Rig r; r.rules.hit({Pain::Slash, 10, 100, 1, -1, "", BodyPart::Chest}); r.at(8); record(r); }
    { Rig r; r.state(3.5); for (int i = 1; i <= 11; ++i) { r.time = i * 100; r.state(); } got.push_back(r.last()); }
    CHECK_EQ(got.size(), expected.size());
    for (std::size_t i = 0; i < std::min(got.size(), expected.size()); ++i) CHECK_EQ(got[i], expected[i]);
}

int main() {
    RUN(damage_band); RUN(merge_and_cooldown); RUN(facing_and_calibration); RUN(pleasure_and_heat);
    RUN(status_edges); RUN(boost_dedupe); RUN(inactive_watchdog); RUN(labels_and_types); RUN(golden);
    RUN(shots_without_damage); RUN(body_mapping);
    return check::report("cyberpunk_rules");
}
