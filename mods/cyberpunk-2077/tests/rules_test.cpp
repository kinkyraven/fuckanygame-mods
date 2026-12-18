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
    std::vector<std::string> packets;
    Rules rules;
    explicit Rig(bool calibrated = false) : rules([this] { return time; },
        [this](std::string packet) { packets.push_back(std::move(packet)); },
        [this] { packets.push_back(statePayload({})); }, calibrated) {
        rules.state({true});
        packets.clear();
    }
    void at(Ms ms) { time = ms; rules.poll(); }
    void hit(Damage type = Damage::Pierce, double damage = 10, double facing = 0,
             BodyPart part = BodyPart::Body, double height = -1) {
        rules.hit({type, damage, 100, facing, height, part});
    }
    std::string last() const { return packets.empty() ? "" : packets.back(); }
};

void pellet_grouping() {
    Rig r;
    r.hit(Damage::Pierce, 7, -1, BodyPart::Legs);
    r.at(2); r.hit(Damage::Slash, 10, 1, BodyPart::Chest);
    r.at(7); r.hit(Damage::Blunt, 5);
    CHECK_EQ(r.rules.nextDeadline(), 8);
    CHECK(r.packets.empty());
    r.at(8);
    CHECK_EQ(r.last(), "!hit=0.22\n!slash_hit=0.22\n!rear_hit=0.22\n!back_hit=0.22");
    r.hit(Damage::Pierce, 2);
    r.at(16); r.hit(Damage::Blunt, 20);
    r.at(24);
    CHECK_EQ(r.packets.size(), 3u);
    CHECK_EQ(r.packets[1], "!hit=0.02\n!pierce_hit=0.02");
    CHECK_EQ(r.last(), "!hit=0.2\n!blunt_hit=0.2");
    CHECK_EQ(r.rules.nextDeadline(), 250);
}

void invalid_hits() {
    Rig r;
    r.hit(Damage::Pierce, 0.9);
    r.at(8);
    r.rules.hit({Damage::Slash, 50, 0});
    r.hit(Damage::Slash, std::numeric_limits<double>::quiet_NaN());
    r.hit(static_cast<Damage>(99));
    r.hit(Damage::Slash, 10, 0, static_cast<BodyPart>(99));
    r.at(16);
    CHECK(r.packets.empty());
}

void facing_and_calibration() {
    constexpr std::array<double, 5> facing{-0.5, -0.49, 0.5, 0, 0.49};
    constexpr std::array<std::string_view, 5> direction{"\n!front_hit=0.1", "", "\n!rear_hit=0.1", "", ""};
    for (std::size_t i = 0; i < facing.size(); ++i) {
        Rig r;
        r.hit(Damage::Pierce, 10, facing[i], BodyPart::Body, 0.9); r.at(8);
        CHECK_EQ(r.last(), "!hit=0.1\n!pierce_hit=0.1" + std::string(direction[i]));
    }
    for (const bool front : {false, true}) {
        Rig r(true);
        r.hit(Damage::Slash, 10, front ? -0.5 : 0.5, BodyPart::Belly, 0.9); r.at(8);
        CHECK_EQ(r.last(), std::string("!hit=0.1\n!slash_hit=0.1\n!") +
            (front ? "front" : "rear") + "_hit=0.1\n!groin_hit=0.1");
    }
    for (const double height : {-1.0, 0.74, 1.06, std::numeric_limits<double>::quiet_NaN()}) {
        Rig r(true); r.hit(Damage::Pierce, 10, -1, BodyPart::Body, height); r.at(8);
        CHECK_EQ(r.last(), "!hit=0.1\n!pierce_hit=0.1\n!front_hit=0.1");
    }
    Rig head(true); head.hit(Damage::Pierce, 10, -1, BodyPart::Head, 0.9); head.at(8);
    CHECK_EQ(head.last(), "!hit=0.1\n!pierce_hit=0.1\n!front_hit=0.1\n!head_hit=0.1");
    CHECK(bodyPart("unknown") == BodyPart::Body);
    CHECK(bodyPart("head\n!shot") == BodyPart::Body);
}

void movement_and_status() {
    Rig r;
    r.rules.state({true, 0.4f, false, 5});
    CHECK_EQ(r.last(), "active=1\nspeed=0.4\nin_combat=0\nburning=1\nelectrocuted=0\npoisoned=1\nbleeding=0");
    r.rules.state({true, 9.5f, true, 10});
    CHECK_EQ(r.last(), "active=1\nspeed=9.5\nin_combat=1\nburning=0\nelectrocuted=1\npoisoned=0\nbleeding=1");
    r.rules.state({true});
    CHECK_EQ(r.last(), "active=1\nspeed=0\nin_combat=0\nburning=0\nelectrocuted=0\npoisoned=0\nbleeding=0");
    r.rules.state({true, std::numeric_limits<float>::infinity()});
    CHECK_EQ(r.last(), statePayload({}));
    r.rules.state({true});
    r.rules.state({true, 0, false, 16});
    CHECK_EQ(r.last(), statePayload({}));
}

void combat_events() {
    Rig r;
    r.rules.dealt(0, true);
    r.rules.dealt(std::numeric_limits<float>::quiet_NaN(), true);
    CHECK(r.packets.empty());
    r.rules.shot();
    r.at(5); r.rules.shot();
    CHECK_EQ(r.packets.size(), 2u);
    CHECK_EQ(r.last(), "!shot");
    r.rules.dealt(0.125f, false);
    CHECK_EQ(r.last(), "!damage_dealt=0.125");
    r.rules.dealt(0.5f, true);
    CHECK_EQ(r.last(), "!damage_dealt=0.5\n!critical_hit=0.5");
    r.rules.killed();
    CHECK_EQ(r.last(), "!kill");
}

void boost_dedupe() {
    Rig r;
    r.rules.boost(Boost::Heal);
    r.rules.boost(Boost::Booster);
    r.time = 200; r.rules.frame(true);
    r.time = 400; r.rules.frame(true);
    r.time = 499; r.rules.boost(Boost::Heal);
    CHECK_EQ(r.packets.size(), 2u);
    r.time = 500; r.rules.boost(Boost::Heal);
    CHECK_EQ(r.packets.size(), 3u);
    CHECK_EQ(r.last(), "!boosts\n!heal");
}

void inactive_watchdog() {
    for (bool pause : {false, true}) {
        Rig r;
        r.rules.state({true, 3.5f, true, 15});
        r.rules.boost(Boost::Heal);
        r.hit();
        if (pause) r.rules.frame(false);
        else r.at(250);
        CHECK_EQ(r.last(), statePayload({}));
        CHECK_EQ(r.packets.size(), 3u);
        CHECK_EQ(r.rules.nextDeadline(), r.time + tune::kStateTimeoutMs);
        r.rules.frame(false); r.rules.frame(true);
        r.hit(); r.rules.shot(); r.rules.killed(); r.rules.boost(Boost::Heal); r.rules.dealt(1, true);
        r.at(260);
        CHECK_EQ(r.packets.size(), 3u);
        r.rules.state({true});
        r.rules.boost(Boost::Heal);
        CHECK_EQ(r.last(), "!boosts\n!heal");
        r.at(268);
        CHECK_EQ(r.packets.size(), 5u);
    }
}

void lost_reset() {
    Rig r;
    r.rules.state({true, 9.5f, true, 15});
    r.rules.frame(false);
    r.packets.pop_back(); // Drop the first UDP reset.
    r.at(999);
    CHECK_EQ(r.packets.size(), 1u);
    r.at(1000);
    CHECK_EQ(r.last(), statePayload({}));
    r.at(2000);
    CHECK_EQ(r.packets.size(), 3u);
    CHECK_EQ(r.last(), statePayload({}));
    r.at(2900);
    r.rules.state({true, 3.5f});
    r.at(3000);
    CHECK_EQ(r.last(), statePayload({true, 3.5f}));
}

void stale_state() {
    Rig r;
    r.rules.state({true, 3.5f, true, 15});
    for (int i = 1; i <= 4; ++i) {
        r.time = i * 200;
        r.rules.frame(true);
    }
    CHECK_EQ(r.rules.nextDeadline(), 1000);
    r.at(1000);
    CHECK_EQ(r.last(), statePayload({}));
    r.rules.frame(true);
    r.rules.shot();
    CHECK_EQ(r.packets.size(), 2u);
}

void labels_and_types() {
    CHECK_EQ(cleanLabel("\rEnemy\n\tname\x7f "), "Enemy  name");
    CHECK_EQ(cleanLabel(std::string(70, 'x')).size(), 60u);
    CHECK_EQ(cleanLabel("\xC0\xAF"), "??");
    CHECK_EQ(cleanLabel("\xE2\x82\xAC", 1), "\xE2\x82\xAC");
    CHECK_EQ(cleanLabel("\xED\xA0\x80"), "???");
    CHECK(damageType("pierce") == Damage::Pierce); CHECK(!damageType("arbitrary"));
    CHECK(boostType("heal") == Boost::Heal); CHECK(!boostType("arbitrary"));
}

void golden() {
    Rig r;
    r.rules.state({true, 3.5f, true, 15});
    r.rules.shot();
    r.rules.dealt(0.25f, true);
    r.rules.killed();
    r.hit(Damage::Pierce, 10, -1, BodyPart::Head); r.at(8);
    r.hit(Damage::Slash, 20, 1, BodyPart::Belly); r.at(16);
    r.hit(Damage::Blunt, 10, 0, BodyPart::Chest); r.at(24);
    r.hit(Damage::Whip, 10, 0, BodyPart::Belly); r.at(32);
    r.hit(Damage::Burn, 10, 0, BodyPart::Arms); r.at(40);
    r.hit(Damage::Shock, 10, 0, BodyPart::Hands); r.at(48);
    r.hit(Damage::Poison, 10, 0, BodyPart::Legs); r.at(56);
    r.hit(Damage::Explosion); r.at(64);
    r.hit(Damage::Crush); r.at(72);
    for (const auto key : {Boost::Heal, Boost::Booster, Boost::Sandevistan, Boost::Berserk, Boost::Revive})
        r.rules.boost(key);
    r.rules.frame(false);

    std::string got = "@game cyberpunk-2077\n";
    for (const auto& line : declarations()) got += line + "\n";
    for (const auto& payload : r.packets) got += payload + "\n";
    std::ifstream file(GOLDEN_LINES);
    CHECK(file.good());
    std::string expected, line;
    while (std::getline(file, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        expected += line + "\n";
    }
    CHECK_EQ(got, expected);
}

int main() {
    RUN(pellet_grouping); RUN(invalid_hits); RUN(facing_and_calibration);
    RUN(movement_and_status); RUN(combat_events); RUN(boost_dedupe);
    RUN(inactive_watchdog); RUN(lost_reset); RUN(stale_state); RUN(labels_and_types); RUN(golden);
    return check::report("cyberpunk_rules");
}
