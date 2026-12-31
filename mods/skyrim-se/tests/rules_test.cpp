// An injected clock exercises event correlation and stale-state handling without Skyrim.
#include "Rules.hpp"
#include "HitDataMatch.hpp"
#include "fag_stim.hpp"
#include "tests/check.hpp"

#include <algorithm>
#include <fstream>
#include <limits>
#include <sstream>
#include <utility>

using namespace sexmods;

namespace {

struct Game {
    Ms now = 1000;
    Tick state{.active = true, .health = 100, .maxHealth = 100};
    std::vector<std::string> sent;
    std::string idle;
    int resets = 0;
    Rules rules{[this] { return now; }, [this](std::string data) { sent.push_back(std::move(data)); },
                [this] { ++resets; sent.emplace_back(kReset); }};

    Game() {
        rules.tick(state);
        idle = last();
    }

    void step(Ms ms = tune::kTickMs) {
        now += ms;
        rules.tick(state);
    }

    void poll(Ms ms = tune::kMergeMs) {
        now += ms;
        rules.poll();
    }

    void hit(const Damage& damage) {
        rules.damage(damage);
        poll();
    }

    const std::string& last() const { return sent.back(); }
};

Damage physical(float amount, DamageType type, std::optional<float> heading = {}, bool low = false, bool heavy = false, bool crit = false) {
    return {.amount = amount, .maxHealth = 100, .attacker = {heading}, .physical = Physical{type, low, heavy, crit}};
}

Damage drop(float amount) {
    return {.amount = amount, .maxHealth = 100};
}

void one_impact_combines_callbacks_but_separate_hits_are_never_throttled() {
    Game game;
    game.rules.damage(physical(5, DamageType::Slash));
    game.poll(5);
    game.rules.damage(physical(20, DamageType::Blunt, -180.f, true, true));
    CHECK_EQ(*game.rules.nextDeadline(), 1008);
    game.poll(2);
    CHECK_EQ(game.sent.size(), 1u);
    game.poll(1);
    CHECK_EQ(game.last(), "hit_back=1\n!damage=0.25\n!blunt=0.25\n!back_hit=0.25\n!butt_hit=0.25\n!heavy_hit=0.25");
    game.hit(physical(25, DamageType::Slash, {}, false, true, true));
    CHECK_EQ(game.last(), "hit_back=0\n!damage=0.25\n!slash=0.25\n!heavy_hit=0.25\n!crit=0.25");
    auto arrow = physical(10, DamageType::Arrow, 60.f, true);
    arrow.maxHealth = 200;
    game.hit(arrow);
    CHECK_EQ(game.last(), "hit_back=0\n!damage=0.05\n!arrow=0.05\n!front_hit=0.05\n!groin_hit=0.05");
    game.hit(physical(0.5f, DamageType::Bite, 120.f));
    CHECK_EQ(game.last(), "hit_back=0\n!damage=0.005\n!bite=0.005");
    game.hit(physical(200, DamageType::Explosion, 0.f));
    CHECK_EQ(game.last(), "hit_back=0\n!damage=1\n!explosion=1");
    CHECK_EQ(game.sent.size(), 6u);
}

void rapid_hits_reach_the_sender_as_distinct_packets() {
    Game game;
    game.sent.clear();
    game.rules.magic(DamageType::Burn, {});
    game.hit(drop(1));
    game.poll(30 - tune::kMergeMs);
    game.hit(physical(40, DamageType::Slash));

    std::vector<std::string> packets;
    fag::SignalSender sender(std::string(kSlug), kDeclarations, kReset,
                             [&](const std::string& packet) { packets.push_back(packet); });
    for (const auto& payload : game.sent) sender.send(payload);
    sender.pump();
    const std::string prefix = "@game " + std::string(kSlug) + "\n";
    CHECK_EQ(packets.size(), 3u);  // heartbeat and two impacts
    CHECK_EQ(packets.at(1), prefix + "hit_back=0\n!damage=0.01\n!burn=0.01");
    CHECK_EQ(packets.at(2), prefix + "hit_back=0\n!damage=0.4\n!slash=0.4");
}

void cause_and_direction_follow_the_game() {
    Game game;
    game.rules.damage(drop(10));
    game.poll(3);
    game.rules.landed();
    game.poll(5);
    CHECK_EQ(game.last(), "hit_back=0\n!damage=0.1\n!fall=0.1");
    game.rules.magic(DamageType::Frost, {170.f});
    game.hit(drop(10));
    CHECK_EQ(game.last(), "hit_back=1\n!damage=0.1\n!frost=0.1\n!back_hit=0.1");
    game.hit(physical(10, DamageType::Pierce, 0.f));
    CHECK_EQ(game.last(), "hit_back=0\n!damage=0.1\n!pierce=0.1\n!front_hit=0.1");
    for (int i = 0; i < 5; ++i) game.step();
    Damage drowning = drop(1);
    drowning.underwater = true;
    game.hit(drowning);
    CHECK_EQ(game.last(), "hit_back=0\n!damage=0.01\n!drowning=0.01");
    game.hit(drop(1));
    CHECK_EQ(game.last(), "hit_back=0\n!damage=0.01");
    game.rules.magic(DamageType::Burn, {});
    CHECK_EQ(game.last(), "hit_back=0\n!damage=0.01");  // too late to reclassify the previous hit
}

void fallback_subtracts_reported_damage_and_expired_health_buffs() {
    Game game;
    game.state.health = game.state.maxHealth = 150;
    game.step();
    game.hit(physical(5, DamageType::Slash));
    game.state.maxHealth = 100;
    game.state.health = 87;
    game.step();
    game.poll();
    CHECK_EQ(game.last(), "hit_back=0\n!damage=0.08");
    game.hit(physical(10, DamageType::Slash));
    game.state.health = 77;
    game.step();
    game.poll();
    CHECK_EQ(game.last(), game.idle);  // no second event for the same health loss
}

void physical_hit_data_is_consumed_once_per_signature() {
    HitDataMatch matches;
    HitSignature hit{1, 10, {1, 2, 3}, 42};
    CHECK(!matches.take(5, hit));
    CHECK(!matches.take(10, hit));
    CHECK(!matches.take(10, hit));
    hit.pointer = 2;
    CHECK(matches.take(10, hit));
    hit.position.z = 4;
    CHECK(matches.take(10, hit));
    hit.aggressor = 43;
    CHECK(matches.take(10, hit));
    hit.totalDamage = 20;
    CHECK(matches.take(20, hit));
    CHECK(!matches.take(20, hit));
    matches.reset();
    CHECK(matches.take(20, hit));
    hit.position.x = std::numeric_limits<float>::infinity();
    CHECK(!matches.take(20, hit));
}

void elemental_damage_expires_independently() {
    Game game;
    game.rules.damage(drop(1));
    game.rules.magic(DamageType::Burn, {0.f});
    game.poll();
    CHECK_EQ(game.last(), "hit_back=0\n!damage=0.01\n!burn=0.01\n!front_hit=0.01");
    game.hit(drop(0.5f));
    CHECK_EQ(game.last(), "hit_back=0\n!damage=0.005\n!burn=0.005\n!front_hit=0.005");
    game.step();
    CHECK(game.last().contains("burn_active=1"));
    for (auto element : {DamageType::Frost, DamageType::Shock, DamageType::Poison}) {
        game.rules.magic(element, {});
        game.hit(drop(1));
        game.hit(drop(1));
    }
    game.step();
    CHECK(game.last().contains("burn_active=1\nfrost_active=1\nshock_active=1\npoison_active=1"));
    game.step();
    game.step();
    game.step();
    CHECK(game.last().contains("burn_active=0\nfrost_active=1"));
    game.step();
    CHECK_EQ(game.last(), game.idle);
}

void movement_and_combat_are_independent() {
    Game game;
    CHECK(game.idle.starts_with("active=1\nspeed=0\nin_combat=0\n"));
    game.state.inCombat = true;
    game.state.position = {30, 40, 0};
    game.step();
    CHECK(game.last().starts_with("active=1\nspeed=500\nin_combat=1\n"));
    game.step();
    CHECK(game.last().starts_with("active=1\nspeed=0\nin_combat=1\n"));
    game.state.inCombat = false;
    game.step();
    game.rules.dealtHit(false);
    CHECK_EQ(game.last(), "!hit_dealt");
    game.rules.dealtHit(true);
    CHECK_EQ(game.last(), "!hit_dealt\n!power_hit_dealt");
    game.rules.killed();
    CHECK_EQ(game.last(), "!kill");
    game.rules.jumped();
    CHECK_EQ(game.last(), "!jump");
    game.rules.healed(1, 42);
    CHECK_EQ(game.last(), "!healing");
    const auto count = game.sent.size();
    game.rules.healed(1, 42);
    CHECK_EQ(game.sent.size(), count);
    game.rules.healed(2, 42);
    game.rules.healed(2, 43);
    CHECK_EQ(game.sent.size(), count + 2);
    for (int i = 0; i < 5; ++i) game.step();
    CHECK_EQ(game.last(), game.idle);
    game.rules.healed(2, 43);
    CHECK_EQ(game.last(), "!healing");
    game.rules.cast();
    CHECK_EQ(game.last(), "!cast");
}

SceneSnapshot scene(std::uint32_t thread, int stage, int stages) {
    return {.threadId = thread, .stage = stage, .stageCount = stages};
}

// Whether the last packet holds this whole line.
bool says(const Game& game, std::string_view line) {
    return ("\n" + game.last() + "\n").contains("\n" + std::string(line) + "\n");
}

void riding_follows_the_gait_only_while_the_horse_moves() {
    Game game;
    game.state.mounted = true;
    game.state.position.x = 60;  // the horse's position now, not a jump
    game.state.gait = {.depth = 70, .rate = 2, .tempo = 59};
    game.step();
    CHECK_EQ(game.last(), game.idle);  // standing still
    // Frames make the ticks uneven. The speed stays the horse's.
    for (Ms ms : {33, 50, 34, 33, 49, 34, 33, 33, 34}) {
        game.state.position.x += 0.45f * float(ms);
        game.step(ms);
    }
    for (auto line : {"speed=0", "riding=1", "ride_speed=450", "ride_bounce=70", "ride_tempo=59"}) CHECK(says(game, line));
    for (int i = 0; i < 4; ++i) game.step(33);
    for (int i = 0; i < 4; ++i) game.step(33);
    CHECK_EQ(game.last(), game.idle);
}

void spells_and_arousal_are_reported() {
    Game game;
    game.state.arousal = 130;
    game.state.casting = {.any = true, .healing = true};
    game.step();
    for (auto line : {"arousal=100", "casting=1", "casting_fire=0", "casting_healing=1"}) CHECK(says(game, line));
    game.state.arousal = 0;
    game.state.casting = {};
    game.step();
    CHECK_EQ(game.last(), game.idle);
}

void a_hitch_does_not_interrupt_sex() {
    Game game;
    game.state.scene = scene(1, 1, 5);
    game.step();
    game.poll(tune::kSceneWatchdogMs - 1);
    CHECK_EQ(game.resets, 0);
    game.poll(1);
    CHECK_EQ(game.resets, 1);
}

void a_scene_reports_direction_rhythm_and_mood() {
    Game game;
    game.state.scene = scene(1, 2, 5);
    game.state.scene->contacts = {.anal = true, .penisHand = true};
    game.state.scene->thrust = {.depth = 80, .rate = 1.5, .tempo = 50};
    game.state.scene->victim = true;
    game.state.scene->enjoyment = 40;
    game.state.position.x = 25;  // moved into place, not walking
    game.step(tune::kMotionTickMs);
    for (auto line : {"sex=1", "speed=0", "sexlab_stage=2", "sexlab_stages=5", "vaginal=0", "anal=1", "penetrated=1",
                      "penis=1", "penis_hand=1", "penis_vaginal=0", "thrust_depth=80", "thrust_rate=1.5",
                      "thrust_tempo=50", "victim=1", "enjoyment=40"}) {
        CHECK(says(game, line));
    }
    game.state.scene.reset();
    game.step();
    CHECK_EQ(game.last(), game.idle);
}

void each_orgasm_is_sent_once() {
    Game game;
    const auto orgasms = [&] { return std::ranges::count(game.sent, "!orgasm"); };
    game.state.scene = scene(1, 5, 5);
    game.state.scene->orgasms = 2;  // the save was made mid-scene
    game.step();
    CHECK_EQ(orgasms(), 0);
    game.state.scene->orgasms = 3;
    game.step();
    CHECK_EQ(orgasms(), 1);
    game.rules.orgasm();  // Devious Devices reports it too
    CHECK_EQ(orgasms(), 1);
    game.state.scene = scene(2, 1, 5);
    game.state.scene->orgasms = 4;  // another scene keeps its own count
    for (int i = 0; i < 20; ++i) game.step();
    CHECK_EQ(orgasms(), 1);
    game.rules.orgasm();
    CHECK_EQ(orgasms(), 2);
}

void devices_report_their_strength_and_shocks() {
    Game game;
    game.state.devices = {.vibration = 0.6, .plugAnal = true, .piercings = true};
    game.step();
    for (auto line : {"device_vibration=1", "vibration_strength=60", "plug_vaginal=0", "plug_anal=1", "piercings=1"}) {
        CHECK(says(game, line));
    }
    game.rules.deviceShock();
    CHECK_EQ(game.last(), "!device_shock");
    const auto count = game.sent.size();
    game.rules.deviceShock();  // the same shock's second effect
    CHECK_EQ(game.sent.size(), count);
    game.rules.edge();
    CHECK_EQ(game.last(), "!edge");
    game.state.devices = {};
    game.step();
    CHECK_EQ(game.last(), game.idle);
}

void the_last_hit_keeps_its_side() {
    Game game;
    game.hit(physical(10, DamageType::Whip, 180.f));
    CHECK_EQ(game.last(), "hit_back=1\n!damage=0.1\n!whip=0.1\n!back_hit=0.1");
    game.step();
    CHECK(says(game, "hit_back=1"));
    game.hit(physical(10, DamageType::Slash, 0.f));
    game.step();
    CHECK(says(game, "hit_back=0"));
}

void inactivity_discards_state_and_pending_hits() {
    for (int cause = 0; cause < 5; ++cause) {
        Game game;
        game.state.scene = scene(1, 2, 3);
        game.state.devices.vibration = 1;
        game.step();
        game.state.scene.reset();
        game.state.devices = {};
        game.rules.damage(drop(10));
        if (cause == 0) game.rules.reset();
        if (cause == 1) game.rules.tick({});
        if (cause == 2) game.rules.tick({.active = true, .health = 0});
        if (cause == 3) {
            game.now += tune::kSceneWatchdogMs;
            game.rules.orgasm();
        }
        if (cause == 4) {
            auto bad = game.state;
            bad.position.x = std::numeric_limits<float>::infinity();
            game.rules.tick(bad);
        }
        CHECK_EQ(game.resets, 1);
        CHECK_EQ(game.last(), kReset);
        CHECK_EQ(*game.rules.nextDeadline(), game.now + tune::kGameWatchdogMs);
        const auto count = game.sent.size();
        game.rules.jumped();
        game.rules.healed(1, 42);
        game.rules.killed();
        game.rules.dealtHit(true);
        game.rules.orgasm();
        game.rules.edge();
        game.rules.deviceShock();
        game.rules.cast();
        game.hit(drop(10));
        game.rules.reset();
        CHECK_EQ(game.sent.size(), count);
        game.step();
        CHECK_EQ(game.last(), game.idle);
        CHECK_EQ(game.sent.size(), count + 1);
    }
}

void inactive_values_recover_after_a_lost_reset() {
    Game game;
    game.now += tune::kGameWatchdogMs;
    game.rules.jumped();
    CHECK_EQ(game.resets, 1);
    game.sent.clear();  // the first reset never reached FAG
    game.poll(tune::kGameWatchdogMs - 1);
    CHECK(game.sent.empty());
    game.poll(1);
    CHECK_EQ(game.sent.size(), 1u);
    CHECK_EQ(game.last(), kReset);
    game.poll(tune::kGameWatchdogMs);
    CHECK_EQ(game.sent.size(), 2u);
    CHECK_EQ(game.last(), kReset);
    game.step();
    CHECK_EQ(game.last(), game.idle);
}

void malformed_facts_cannot_inject_lines() {
    Game game;
    game.hit(drop(std::numeric_limits<float>::quiet_NaN()));
    game.hit(drop(std::numeric_limits<float>::infinity()));
    auto bad = drop(10);
    bad.maxHealth = 0;
    game.hit(bad);
    CHECK_EQ(game.sent.size(), 1u);
    auto hit = physical(10, DamageType::Slash, std::numeric_limits<float>::quiet_NaN());
    hit.attacker.name = "Bandit\n!kill";
    game.hit(hit);
    CHECK_EQ(game.last(), "hit_back=0\n!damage=0.1\n!slash=0.1");
}

// Exercise the actual sender and save one game prefix followed by declarations and samples.
std::string golden() {
    Game game;
    game.state.inCombat = true;
    game.state.position.x = 25;
    game.step();
    game.hit(physical(10, DamageType::Slash, 0.f, true, true));
    game.hit(physical(5, DamageType::Arrow, 180.f, true));
    game.rules.magic(DamageType::Burn, {});
    game.hit(drop(2));
    game.hit(drop(1));
    game.rules.dealtHit(true);
    game.rules.killed();
    game.rules.jumped();
    game.rules.healed(1, 42);
    game.state.casting = {.any = true, .fire = true};
    game.state.mounted = true;
    game.state.gait = {.depth = 50, .rate = 2, .tempo = 58.94};
    game.step();
    game.state.position.x = 70;
    game.step();
    game.rules.cast();
    game.state.casting = {};
    game.state.mounted = false;
    game.state.scene = scene(1, 3, 5);
    game.state.scene->contacts = {.vaginal = true};
    game.state.scene->thrust = {.depth = 75, .rate = 2, .tempo = 58.94};
    game.state.scene->enjoyment = 60;
    game.state.devices = {.vibration = 0.4, .plugAnal = true};
    game.state.arousal = 55;
    game.step();
    game.rules.orgasm();
    game.rules.edge();
    game.rules.deviceShock();

    std::string text;
    const std::string prefix = "@game " + std::string(kSlug) + "\n";
    fag::SignalSender sender(std::string(kSlug), kDeclarations, kReset, [&](const std::string& packet) {
        CHECK(packet.starts_with(prefix));
        CHECK(packet.size() <= 4096);
        text += (text.empty() ? packet : packet.substr(prefix.size())) + "\n";
    });
    for (const auto& payload : game.sent) sender.send(payload);
    sender.pump();
    sender.send("!kill");  // reset must flush the queue
    sender.reset();
    sender.pump();
    return text;
}

void golden_lines_match_the_file() {
    for (const auto& line : kDeclarations) {
        CHECK(line.starts_with("@var ") || line.starts_with("@event "));
        CHECK(line.find_first_of("\r\n") == std::string::npos);
    }
    std::ifstream in(GOLDEN_LINES);
    std::ostringstream file;
    file << in.rdbuf();
    const auto text = golden();
    CHECK_EQ(text, file.str());
    CHECK(!text.contains('~'));
    CHECK(!text.contains("@tag"));
    CHECK(text.ends_with(std::string(kReset) + "\n"));
}

}  // namespace

int main(int argc, char** argv) {
    if (argc > 1 && std::string_view(argv[1]) == "--print-golden") {
        std::cout << golden();
        return 0;
    }
    RUN(one_impact_combines_callbacks_but_separate_hits_are_never_throttled);
    RUN(rapid_hits_reach_the_sender_as_distinct_packets);
    RUN(cause_and_direction_follow_the_game);
    RUN(fallback_subtracts_reported_damage_and_expired_health_buffs);
    RUN(physical_hit_data_is_consumed_once_per_signature);
    RUN(elemental_damage_expires_independently);
    RUN(movement_and_combat_are_independent);
    RUN(riding_follows_the_gait_only_while_the_horse_moves);
    RUN(spells_and_arousal_are_reported);
    RUN(a_hitch_does_not_interrupt_sex);
    RUN(a_scene_reports_direction_rhythm_and_mood);
    RUN(each_orgasm_is_sent_once);
    RUN(devices_report_their_strength_and_shocks);
    RUN(the_last_hit_keeps_its_side);
    RUN(inactivity_discards_state_and_pending_hits);
    RUN(inactive_values_recover_after_a_lost_reset);
    RUN(malformed_facts_cannot_inject_lines);
    RUN(golden_lines_match_the_file);
    return check::report("rules_test");
}
