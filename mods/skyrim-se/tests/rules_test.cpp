// Tests for Rules (PLAN.md 12.1), on a fake clock.
// `rules_test --print-golden` prints what belongs in golden-lines.txt.
#include "Rules.hpp"
#include "HitDataMatch.hpp"

#include "fag_stim.hpp"
#include "tests/check.hpp"

#include <fstream>
#include <set>
#include <sstream>
#include <limits>
#include <utility>
#include <vector>

using namespace sexmods;

namespace {

// A type of this file's own, so CHECK_EQ finds the operator<< below.
struct Lines : std::vector<std::string> {
    using vector::vector;
};

Lines everyLine;  // each line any test produced, for the checks that hold for all of them

std::ostream& operator<<(std::ostream& out, const Lines& lines) {
    for (const auto& line : lines) out << "\n    " << line;
    return out;
}

// An active game at full health, standing still.
struct Game {
    Ms now = 1000;
    Lines lines;
    Tick state{.active = true, .health = 100, .maxHealth = 100};
    Rules rules{[this] { return now; }, [this](std::string line) {
                    everyLine.push_back(line);
                    lines.push_back(std::move(line));
                }};

    Game() { rules.tick(state); }

    Lines take() { return std::exchange(lines, {}); }

    Lines wait(Ms ms) {
        // Normal tests keep Skyrim's main thread sampling. Watchdog tests
        // advance now and call poll() directly to model a stalled game.
        while (ms >= tune::kTickMs) {
            now += tune::kTickMs;
            ms -= tune::kTickMs;
            rules.tick(state);
        }
        now += ms;
        rules.tick(state);
        return take();
    }

    // Long enough for the merge window and the gap between one-shots.
    Lines hit(const Damage& damage) {
        rules.damage(damage);
        return wait(tune::kPainGapMs);
    }

    // One 100 ms tick, having moved this many units.
    Lines move(float units = 0) {
        state.position.x += units;
        now += tune::kTickMs;
        rules.tick(state);
        return take();
    }
};

Damage physical(float amount, Pain type, std::optional<float> heading = {}, std::string name = {},
                bool low = false, bool heavy = false) {
    return {.amount = amount,
            .maxHealth = 100,
            .attacker = {heading, std::move(name)},
            .physical = Physical{type, low, heavy}};
}

Damage unexplained(float amount) {
    return {.amount = amount, .maxHealth = 100};
}

void damage_only_nudges_intensity_and_sets_duration() {
    const struct {
        float percent;
        const char* line;
    } rows[] = {
        {1, "~pain.slash location=body intensity=80 duration=0.16"},
        {5, "~pain.slash location=body intensity=82 duration=0.2"},
        {10, "~pain.slash location=body intensity=84 duration=0.24"},
        {25, "~pain.slash location=body intensity=90 duration=0.38"},
        {50, "~pain.slash location=body intensity=100 duration=0.6"},
        {90, "~pain.slash location=body intensity=100 duration=0.6"},
    };
    Game game;
    for (const auto& row : rows) {
        // Max health 400, so the fraction decides, not the points.
        Damage damage = physical(row.percent * 4, Pain::Slash);
        damage.maxHealth = 400;
        CHECK_EQ(game.hit(damage), Lines{row.line});
    }
    CHECK_EQ(game.hit(physical(50, Pain::Whip)), Lines{"~pain.whip location=body intensity=100 duration=0.15"});
}

void under_one_health_point_sends_nothing() {
    Game game;
    CHECK(game.hit(physical(0.9f, Pain::Slash)).empty());
    CHECK_EQ(*game.rules.nextDeadline(), game.now + tune::kGameWatchdogMs);
    CHECK_EQ(game.hit(physical(1, Pain::Slash)).size(), 1u);
}

void hits_merge_for_8_ms_and_one_shots_stay_50_ms_apart() {
    Game game;
    game.rules.damage(physical(5, Pain::Slash, 0.f, "Bandit"));
    CHECK_EQ(*game.rules.nextDeadline(), 1008);
    game.now += 5;
    game.rules.damage(physical(20, Pain::Blunt, 180.f, "Draugr"));
    CHECK_EQ(*game.rules.nextDeadline(), 1008);
    CHECK(game.wait(2).empty());
    // Summed damage, the biggest hit's type and direction.
    CHECK_EQ(game.wait(1), Lines{"~pain.blunt location=body toward=anus intensity=90 duration=0.38 label=Draugr"});
    CHECK_EQ(*game.rules.nextDeadline(), game.now + tune::kGameWatchdogMs);

    game.now += 10;  // 1018
    game.rules.damage(physical(10, Pain::Slash));
    CHECK_EQ(*game.rules.nextDeadline(), 1026);
    game.now += 30;  // outside the merge window, so the larger hit replaces it
    game.rules.damage(physical(15, Pain::Slash));
    CHECK(game.wait(9).empty());
    CHECK_EQ(game.wait(1), Lines{"~pain.slash location=body intensity=86 duration=0.29"});
}

void direction_comes_from_the_heading() {
    const struct {
        std::optional<float> heading;
        const char* where;
    } rows[] = {
        {0.f, "location=body toward=genitals "},  {59.f, "location=body toward=genitals "},
        {-59.f, "location=body toward=genitals "}, {61.f, "location=body "},
        {-90.f, "location=body "},                 {120.f, "location=body "},
        {121.f, "location=body toward=anus "},     {-180.f, "location=body toward=anus "},
        {std::nullopt, "location=body "},
    };
    Game game;
    for (const auto& row : rows) {
        const Lines want{std::string("~pain.slash ") + row.where + "intensity=84 duration=0.24"};
        CHECK_EQ(game.hit(physical(10, Pain::Slash, row.heading)), want);
    }
    // An explosion has no direction, whoever set it off.
    CHECK_EQ(game.hit(physical(10, Pain::Explosion, 0.f)), Lines{"~pain.explosion location=body intensity=84 duration=0.24"});
}

void low_and_heavy_hits_are_tagged() {
    Game game;
    CHECK_EQ(game.hit(physical(10, Pain::Slash, 10.f, "Draugr", true)),
             Lines{"~pain.slash location=genitals intensity=84 duration=0.24 tags=groin_hit label=Draugr (groin)"});
    CHECK_EQ(game.hit(physical(10, Pain::Slash, 170.f, "Draugr", true)),
             Lines{"~pain.slash location=anus intensity=84 duration=0.24 tags=groin_hit label=Draugr (butt)"});
    CHECK_EQ(game.hit(physical(10, Pain::Slash, 90.f, "Draugr", true)),
             Lines{"~pain.slash location=body intensity=84 duration=0.24 label=Draugr"});
    CHECK_EQ(game.hit(physical(10, Pain::Slash, 10.f, "Draugr", false, true)),
             Lines{"~pain.slash location=body toward=genitals intensity=84 duration=0.24 tags=heavy_hit label=Draugr"});
    CHECK_EQ(game.hit(physical(10, Pain::Slash, 170.f, "", true, true)),
             Lines{"~pain.slash location=anus intensity=84 duration=0.24 tags=groin_hit,heavy_hit label=(butt)"});
}

void a_drop_takes_the_first_cause_that_fits() {
    Game game;
    CHECK_EQ(game.hit(unexplained(10)), Lines{"~pain location=body intensity=84 duration=0.24"});

    game.rules.landed();
    CHECK(game.wait(tune::kFallWindowMs).empty());
    CHECK_EQ(game.hit(unexplained(10)), Lines{"~pain.crush location=body intensity=84 duration=0.24 label=Fall"});
    CHECK(game.wait(tune::kFallWindowMs).empty());
    CHECK_EQ(game.hit(unexplained(10)), Lines{"~pain location=body intensity=84 duration=0.24"});

    Damage drowning = unexplained(10);
    drowning.underwater = true;
    CHECK_EQ(game.hit(drowning), Lines{"~pain location=body intensity=84 duration=0.24 label=Drowning"});

    game.rules.magic(Pain::Frost, {170.f, "Frost Troll"});
    game.now += tune::kMagicWindowMs;
    CHECK_EQ(game.hit(unexplained(10)),
             Lines{"~pain.frost location=body toward=anus intensity=84 duration=0.24 label=Frost Troll"});

    // A physical hit wins over magic that arrived with it.
    CHECK(game.wait(1000).empty());
    game.rules.magic(Pain::Shock, {0.f, "Storm Mage"});
    CHECK_EQ(game.hit(physical(10, Pain::Pierce, 0.f, "Bandit")),
             Lines{"~pain.pierce location=body toward=genitals intensity=84 duration=0.24 label=Bandit"});
}

void a_cause_arriving_inside_the_merge_window_claims_the_drop() {
    Game fall;
    fall.rules.damage(unexplained(10));
    fall.now += 3;
    fall.rules.landed();
    CHECK_EQ(fall.wait(5), Lines{"~pain.crush location=body intensity=84 duration=0.24 label=Fall"});

    Game fire;
    fire.rules.damage(unexplained(10));
    fire.now += 3;
    fire.rules.magic(Pain::Burn, {0.f, "Fire Mage"});
    CHECK_EQ(fire.wait(5), Lines{"~pain.burn location=body toward=genitals intensity=84 duration=0.24 label=Fire Mage"});
    // That drop counts as the element's first, so the next one streams.
    fire.rules.damage(unexplained(1));
    CHECK_EQ(fire.take(), Lines{"~pain.burn#dot-burn location=body toward=genitals intensity=40 ttl=1 label=Fire Mage"});
}

void drops_the_hook_missed_show_up_on_the_tick() {
    Game game;
    game.state.health = 90;
    CHECK(game.move().empty());
    CHECK_EQ(game.wait(tune::kMergeMs), Lines{"~pain location=body intensity=84 duration=0.24"});

    // The hook reported this one, so the tick must not count it again.
    game.rules.damage(physical(10, Pain::Slash));
    game.state.health = 80;
    CHECK_EQ(game.move(), Lines{"~pain.slash location=body intensity=84 duration=0.24"});
    CHECK(game.wait(200).empty());

    game.state.health = 100;  // healing is not a drop
    CHECK(game.move().empty());
}

void fallback_subtracts_hook_damage_and_expired_health_buffs() {
    Game game;
    game.state.health = game.state.maxHealth = 150;
    CHECK(game.move().empty());
    game.state.health = game.state.maxHealth = 100;
    CHECK(game.move().empty());
    CHECK(game.wait(tune::kMergeMs).empty());

    // A hooked 1 HP drop must not hide the remaining 49 HP drop.
    game.rules.damage(physical(1, Pain::Slash));
    game.now += tune::kMergeMs;
    game.rules.poll();
    CHECK_EQ(game.take(), Lines{"~pain.slash location=body intensity=80 duration=0.16"});
    game.state.health = 50;
    CHECK(game.move().empty());
    CHECK_EQ(game.wait(tune::kMergeMs), Lines{"~pain location=body intensity=100 duration=0.59"});

    // Both adjustments apply in the same interval, leaving 8 HP unreported.
    Game mixed;
    mixed.state.health = mixed.state.maxHealth = 150;
    mixed.move();
    mixed.rules.damage(physical(5, Pain::Slash));
    mixed.now += tune::kMergeMs;
    mixed.rules.poll();
    CHECK_EQ(mixed.take().size(), 1u);
    mixed.state.maxHealth = 100;
    mixed.state.health = 87;
    CHECK(mixed.move().empty());
    CHECK_EQ(mixed.wait(tune::kMergeMs), Lines{"~pain location=body intensity=83 duration=0.22"});
}

void a_closed_merge_group_keeps_only_the_larger_later_hit() {
    Game game;
    game.hit(physical(1, Pain::Slash));
    game.rules.damage(physical(20, Pain::Blunt, 180.f, "Large"));
    game.now += 20;
    game.rules.damage(physical(10, Pain::Slash, 0.f, "Small"));
    CHECK_EQ(game.wait(30), Lines{"~pain.blunt location=body toward=anus intensity=88 duration=0.33 label=Large"});

    Game merged;
    merged.hit(physical(1, Pain::Slash));
    merged.rules.damage(physical(15, Pain::Blunt));
    merged.now += 3;
    merged.rules.damage(physical(15, Pain::Blunt));
    merged.now += 20;
    merged.rules.damage(physical(20, Pain::Slash));  // smaller than the closed 30 HP group
    CHECK_EQ(merged.wait(27), Lines{"~pain.blunt location=body intensity=92 duration=0.42"});
}

void a_later_group_competes_using_its_complete_sum() {
    Game game;
    game.hit(physical(1, Pain::Slash));
    game.rules.damage(physical(10, Pain::Slash, 0.f, "Older"));
    game.now += 20;
    game.rules.damage(physical(6, Pain::Blunt, 180.f, "Later group"));
    game.now += 3;
    game.rules.damage(physical(6, Pain::Slash));
    CHECK_EQ(*game.rules.nextDeadline(), game.now + 5);
    CHECK(game.wait(5).empty());
    CHECK_EQ(*game.rules.nextDeadline(), 1100);
    CHECK_EQ(game.wait(22), Lines{"~pain.blunt location=body toward=anus intensity=85 duration=0.26 label=Later group"});
}

void separate_groups_never_add_to_the_waiting_sum() {
    Game game;
    game.hit(physical(1, Pain::Slash));
    game.rules.damage(physical(10, Pain::Slash));
    game.now += 20;
    game.rules.damage(physical(6, Pain::Blunt));
    game.now += 3;
    game.rules.damage(physical(6, Pain::Blunt));
    game.now += 17;
    game.rules.damage(physical(2, Pain::Pierce));
    CHECK_EQ(game.wait(10), Lines{"~pain.blunt location=body intensity=85 duration=0.26"});
    CHECK(game.wait(50).empty());
}

void equal_groups_keep_the_earlier_hit_and_the_8_ms_boundary_closes_a_group() {
    for (bool boundary : {false, true}) {
        Game game;
        game.hit(physical(1, Pain::Slash));
        game.rules.damage(physical(10, Pain::Slash, 0.f, "Earlier"));
        game.now += 20;
        game.rules.damage(physical(boundary ? 6 : 5, Pain::Blunt));
        game.now += boundary ? 8 : 3;
        game.rules.damage(physical(boundary ? 6 : 5, Pain::Blunt));
        CHECK_EQ(game.wait(boundary ? 22 : 27),
                 Lines{"~pain.slash location=body toward=genitals intensity=84 duration=0.24 label=Earlier"});
    }
}

void a_late_cause_cannot_claim_a_closed_merge_group() {
    for (bool magic : {false, true}) {
        Game game;
        game.hit(physical(1, Pain::Slash));
        game.rules.damage(unexplained(10));
        game.now += 30;
        if (magic) game.rules.magic(Pain::Burn, {0.f, "Late"});
        else game.rules.landed();
        CHECK_EQ(game.wait(20), Lines{"~pain location=body intensity=84 duration=0.24"});
    }
}

void a_stalled_main_thread_stops_and_drops_pending_pain() {
    Game game;
    game.rules.killed();
    game.move();
    game.rules.magic(Pain::Burn, {});
    game.rules.damage(unexplained(0.2f));
    game.rules.damage(unexplained(0.2f));
    game.rules.damage(physical(10, Pain::Slash));
    game.take();
    game.now += tune::kGameWatchdogMs;
    game.rules.poll();
    CHECK_EQ(game.take(), Lines{"~stop"});
    CHECK(!game.rules.nextDeadline());
    game.rules.poll();
    game.rules.damage(physical(10, Pain::Slash));
    game.rules.jumped();
    game.rules.healed();
    game.rules.dealtHit(true);
    CHECK(game.take().empty());

    game.now += 1000;
    game.rules.poll();
    CHECK(game.take().empty());
    game.rules.tick(game.state);
    CHECK(game.take().empty());  // no old combat heat or pending hit after reactivation
    CHECK_EQ(game.hit(physical(10, Pain::Slash)), Lines{"~pain.slash location=body intensity=84 duration=0.24"});
}

void the_watchdog_deadline_is_present_without_pending_work() {
    Game game;
    CHECK_EQ(*game.rules.nextDeadline(), game.now + tune::kGameWatchdogMs);
    game.now += tune::kGameWatchdogMs - 1;
    game.rules.poll();
    CHECK(game.take().empty());
    game.now += 1;
    game.rules.jumped();  // a fact after the deadline also closes the gate
    CHECK_EQ(game.take(), Lines{"~stop"});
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

void a_mismatched_signature_cannot_tag_a_later_unrelated_drop() {
    Game game;
    HitDataMatch matches;
    const HitSignature hit{1, 10, {1, 2, 3}, 42};
    const auto classified = [&](float amount) {
        Damage damage = unexplained(amount);
        damage.attacker = {0.f, "Draugr"};
        if (matches.take(amount, hit)) damage.physical = Physical{Pain::Slash, true, true};
        return damage;
    };
    CHECK_EQ(game.hit(classified(5)), Lines{"~pain location=body toward=genitals intensity=82 duration=0.2 label=Draugr"});
    CHECK_EQ(game.hit(classified(10)), Lines{"~pain location=body toward=genitals intensity=84 duration=0.24 label=Draugr"});
}

void invalid_numeric_facts_never_produce_output() {
    Game game;
    auto invalid = physical(std::numeric_limits<float>::quiet_NaN(), Pain::Slash);
    game.rules.damage(invalid);
    invalid.amount = std::numeric_limits<float>::infinity();
    game.rules.damage(invalid);
    invalid.amount = 10;
    invalid.maxHealth = 0;
    game.rules.damage(invalid);
    CHECK(game.wait(100).empty());
    game.state.position.x = std::numeric_limits<float>::infinity();
    game.rules.tick(game.state);
    CHECK_EQ(game.take(), Lines{"~stop"});
    game.rules.jumped();
    CHECK(game.take().empty());
}

void repeated_elemental_drops_become_a_stream() {
    const std::string stream = "~pain.burn#dot-burn location=body toward=genitals intensity=40 ttl=1 label=Alduin";
    Game game;
    game.rules.magic(Pain::Burn, {0.f, "Alduin"});
    CHECK_EQ(game.hit(unexplained(1)), Lines{"~pain.burn location=body toward=genitals intensity=80 duration=0.16 label=Alduin"});

    game.rules.damage(unexplained(0.2f));  // the second drop inside 0.5 s, however small
    CHECK_EQ(game.take(), Lines{stream});
    game.now += 50;
    game.rules.damage(unexplained(0.2f));  // refreshes are 100 ms apart
    CHECK(game.take().empty());
    game.now += 50;
    game.rules.damage(unexplained(0.2f));
    CHECK_EQ(game.take(), Lines{stream});  // the full line again

    // Long after the effect arrived, drops still belong to the stream, and
    // its direction follows whoever the game names as the attacker.
    CHECK(game.wait(400).empty());
    Damage behind = unexplained(0.2f);
    behind.attacker = {180.f, "Alduin"};
    game.rules.damage(behind);
    CHECK_EQ(game.take(), Lines{"~pain.burn#dot-burn location=body toward=anus intensity=40 ttl=1 label=Alduin"});

    CHECK_EQ(*game.rules.nextDeadline(), game.now + tune::kGameWatchdogMs);
    CHECK(game.wait(tune::kDotWindowMs - 1).empty());
    CHECK_EQ(game.wait(1), Lines{"~pain.burn#dot-burn duration=stop"});
    CHECK_EQ(*game.rules.nextDeadline(), game.now + tune::kGameWatchdogMs);

    // The stream is over, so the next drop is a hit of its own.
    game.rules.magic(Pain::Burn, {0.f, "Alduin"});
    CHECK_EQ(game.hit(unexplained(1)), Lines{"~pain.burn location=body toward=genitals intensity=80 duration=0.16 label=Alduin"});
}

void each_element_has_its_own_stream() {
    Game game;
    const std::pair<Pain, const char*> elements[] = {{Pain::Frost, "frost"}, {Pain::Shock, "shock"}, {Pain::Poison, "poison"}};
    for (const auto& [element, name] : elements) {
        game.rules.magic(element, {});
        game.rules.damage(unexplained(0.2f));
        game.rules.damage(unexplained(0.2f));
        const std::string key = std::string("~pain.") + name + "#dot-" + name;
        CHECK_EQ(game.take(), Lines{key + " location=body intensity=40 ttl=1"});
    }
    CHECK_EQ(game.wait(tune::kDotWindowMs),
             (Lines{"~pain.frost#dot-frost duration=stop", "~pain.shock#dot-shock duration=stop",
                    "~pain.poison#dot-poison duration=stop"}));
}

void omitted_element_fields_stop_then_restart_the_key() {
    for (const Attacker attacker : {Attacker{90.f, "Alduin"}, Attacker{0.f, ""}, Attacker{90.f, ""}}) {
        Game game;
        game.rules.magic(Pain::Burn, {0.f, "Alduin"});
        game.rules.damage(unexplained(0.2f));
        game.rules.damage(unexplained(0.2f));
        CHECK_EQ(game.take(), Lines{"~pain.burn#dot-burn location=body toward=genitals intensity=40 ttl=1 label=Alduin"});
        CHECK(game.wait(100).empty());
        auto damage = unexplained(0.2f);
        damage.attacker = attacker;
        game.rules.damage(damage);
        std::string line = "~pain.burn#dot-burn location=body";
        if (attacker.heading == 0.f) line += " toward=genitals";
        line += " intensity=40 ttl=1";
        if (!attacker.name.empty()) line += " label=" + attacker.name;
        CHECK_EQ(game.take(), (Lines{"~pain.burn#dot-burn duration=stop", line}));
    }
}

void pleasure_follows_movement() {
    Game game;
    CHECK(game.move(3).empty());  // 30 units a second is inside the dead zone
    CHECK_EQ(game.move(8), Lines{"~pleasure.stroke#pleasure location=body intensity=10 hz=0.65 ttl=1"});
    CHECK_EQ(game.move(37.5f), Lines{"~pleasure.stroke#pleasure location=body intensity=45 hz=1.18 ttl=1"});
    CHECK_EQ(game.move(50), Lines{"~pleasure.stroke#pleasure location=body intensity=60 hz=1.4 ttl=1"});
    CHECK_EQ(game.move(90), Lines{"~pleasure.stroke#pleasure location=body intensity=60 hz=1.4 ttl=1"});

    game.state.mounted = true;  // the horse does the moving
    CHECK_EQ(game.move(50), Lines{"~pleasure.stroke#pleasure location=body intensity=0 hz=0.5 ttl=1"});
}

void pleasure_follows_combat() {
    Game game;
    game.state.inCombat = true;
    CHECK_EQ(game.move(), Lines{"~pleasure.stroke#pleasure location=body intensity=20 hz=0.8 ttl=1"});
    CHECK_EQ(game.move(50), Lines{"~pleasure.stroke#pleasure location=body intensity=60 hz=1.4 ttl=1"});

    // Heat: 15 a hit, 25 a power attack, 25 a kill, falling 20 a second.
    game.rules.dealtHit(false);
    game.rules.dealtHit(true);
    CHECK_EQ(game.move(), Lines{"~pleasure.stroke#pleasure location=body intensity=38 hz=1.07 ttl=1"});
    game.rules.killed();
    CHECK_EQ(game.move(), Lines{"~pleasure.stroke#pleasure location=body intensity=61 hz=1.42 ttl=1"});
    for (int i = 0; i < 4; ++i) game.rules.killed();
    CHECK_EQ(game.move(), Lines{"~pleasure.stroke#pleasure location=body intensity=98 hz=1.97 ttl=1"});

    game.state.inCombat = false;
    for (int i = 0; i < 9; ++i) game.move();
    CHECK_EQ(game.move(), Lines{"~pleasure.stroke#pleasure location=body intensity=78 hz=1.67 ttl=1"});
}

void pleasure_stops_after_a_second_at_zero_and_starts_again() {
    Game game;
    game.move(50);
    for (int i = 0; i < 10; ++i) {
        CHECK_EQ(game.move(), Lines{"~pleasure.stroke#pleasure location=body intensity=0 hz=0.5 ttl=1"});
    }
    CHECK_EQ(game.move(), Lines{"~pleasure.stroke#pleasure duration=stop"});
    CHECK(game.move().empty());
    CHECK_EQ(game.move(50), Lines{"~pleasure.stroke#pleasure location=body intensity=60 hz=1.4 ttl=1"});
}

void pleasure_lines_stay_100_ms_apart() {
    Game game;
    game.state.inCombat = true;
    CHECK_EQ(game.move().size(), 1u);
    game.now += 99;
    game.rules.tick(game.state);
    CHECK(game.take().empty());
    game.now += 1;
    game.rules.tick(game.state);
    CHECK_EQ(game.take().size(), 1u);
}

const SceneSnapshot confirmedScene{42, true, true, 1, 5};
const DeviceVibrationSnapshot confirmedVibration{true, true};
const Lines sceneStart{"~pleasure.thrust#sexlab location=body intensity=25 hz=0.5 ttl=1 tags=sexlab label=SexLab"};
const Lines deviceStart{"~pleasure.vibrate#devious_devices location=body intensity=50 ttl=1 tags=devious_devices label=Device vibration"};

void only_playing_player_scenes_with_valid_stages_start() {
    const SceneSnapshot invalid[] = {
        {42, false, true, 1, 5}, {42, true, false, 1, 5},
        {42, true, true, 0, 5}, {42, true, true, 6, 5},
        {42, true, true, 1, 0}, {42, true, true, 1, 129},
    };
    for (const auto& snapshot : invalid) {
        Game game;
        game.rules.scene(snapshot);
        CHECK(game.take().empty());
        game.rules.scene(confirmedScene);
        CHECK_EQ(game.take(), sceneStart);

        auto unrelated = snapshot;
        unrelated.threadId = 99;
        game.rules.scene(unrelated);
        game.rules.endScene(99);
        CHECK(game.take().empty());
        game.rules.scene(snapshot);
        CHECK_EQ(game.take(), Lines{"~pleasure.thrust#sexlab duration=stop"});
        game.rules.endScene(42);
        CHECK(game.take().empty());
    }
}

void scene_stages_and_replacement_preserve_the_fixed_key() {
    Game game;
    game.rules.scene(confirmedScene);
    CHECK_EQ(game.take(), sceneStart);
    auto snapshot = confirmedScene;
    snapshot.stage = 3;
    game.now += 100;
    game.rules.scene(snapshot);
    game.rules.tick(game.state);
    CHECK_EQ(game.take(), Lines{"~pleasure.thrust#sexlab location=body intensity=63 hz=1.25 ttl=1 tags=sexlab label=SexLab"});
    snapshot.stage = 5;
    game.now += 100;
    game.rules.scene(snapshot);
    game.rules.tick(game.state);
    CHECK_EQ(game.take(), Lines{"~pleasure.thrust#sexlab location=body intensity=100 hz=2 ttl=1 tags=sexlab label=SexLab"});

    snapshot = {43, true, true, 1, 1};
    game.rules.scene(snapshot);
    CHECK_EQ(game.take(), (Lines{"~pleasure.thrust#sexlab duration=stop", sceneStart.front()}));
    game.rules.endScene(42);
    CHECK(game.take().empty());
    CHECK_EQ(game.wait(100), sceneStart);
    game.rules.endScene(43);
    CHECK_EQ(game.take(), Lines{"~pleasure.thrust#sexlab duration=stop"});
    CHECK(game.wait(100).empty());
}

void device_vibration_requires_the_player_and_an_active_fact() {
    Game game;
    game.rules.deviceVibration({false, true});
    CHECK(game.take().empty());
    game.rules.deviceVibration(confirmedVibration);
    CHECK_EQ(game.take(), deviceStart);
    game.rules.deviceVibration({false, false});
    game.rules.deviceVibration({false, true});
    CHECK(game.take().empty());
    CHECK_EQ(game.wait(100), deviceStart);
    game.rules.deviceVibration({true, false});
    CHECK_EQ(game.take(), Lines{"~pleasure.vibrate#devious_devices duration=stop"});
    game.rules.deviceVibration({true, false});
    CHECK(game.wait(100).empty());
    game.rules.deviceVibration(confirmedVibration);
    CHECK_EQ(game.take(), deviceStart);
}

void optional_refreshes_are_full_lines_at_most_ten_times_a_second() {
    Game game;
    game.rules.scene(confirmedScene);
    game.rules.deviceVibration(confirmedVibration);
    CHECK_EQ(game.take(), (Lines{sceneStart.front(), deviceStart.front()}));
    auto snapshot = confirmedScene;
    snapshot.stage = 3;
    game.now += 99;
    game.rules.scene(snapshot);
    game.rules.deviceVibration(confirmedVibration);
    game.rules.tick(game.state);
    CHECK(game.take().empty());
    game.now += 1;
    game.rules.scene(snapshot);
    game.rules.deviceVibration(confirmedVibration);
    game.rules.tick(game.state);
    CHECK_EQ(game.take(), (Lines{
        "~pleasure.thrust#sexlab location=body intensity=63 hz=1.25 ttl=1 tags=sexlab label=SexLab",
        deviceStart.front()}));
    snapshot.stage = 5;
    game.now += 1;
    game.rules.scene(snapshot);
    game.rules.deviceVibration(confirmedVibration);
    CHECK(game.take().empty());
    CHECK_EQ(game.wait(99), (Lines{
        "~pleasure.thrust#sexlab location=body intensity=100 hz=2 ttl=1 tags=sexlab label=SexLab",
        deviceStart.front()}));
}

void optional_verification_expires_independently_of_game_ticks_and_npcs() {
    Game game;
    game.rules.scene(confirmedScene);
    game.take();
    game.wait(100);
    game.rules.deviceVibration(confirmedVibration);
    game.take();
    game.wait(399);
    CHECK_EQ(*game.rules.nextDeadline(), 1500);
    game.rules.scene({99, false, true, 1, 5});
    game.rules.deviceVibration({false, true});
    CHECK(game.take().empty());
    game.now += 1;
    game.rules.poll();
    CHECK_EQ(game.take(), Lines{"~pleasure.thrust#sexlab duration=stop"});
    game.rules.tick(game.state);
    CHECK_EQ(game.take(), deviceStart);
    CHECK(game.wait(99).empty());
    CHECK_EQ(*game.rules.nextDeadline(), 1600);
    game.now += 1;
    game.rules.poll();
    CHECK_EQ(game.take(), Lines{"~pleasure.vibrate#devious_devices duration=stop"});
    CHECK(game.wait(100).empty());
    game.rules.scene(confirmedScene);
    game.rules.deviceVibration(confirmedVibration);
    CHECK_EQ(game.take(), (Lines{sceneStart.front(), deviceStart.front()}));
}

void optional_facts_cannot_keep_a_stalled_game_active() {
    Game game;
    game.rules.scene(confirmedScene);
    game.rules.deviceVibration(confirmedVibration);
    game.take();
    CHECK_EQ(*game.rules.nextDeadline(), game.now + tune::kGameWatchdogMs);
    game.now += tune::kGameWatchdogMs - 1;
    game.rules.scene(confirmedScene);
    game.rules.deviceVibration(confirmedVibration);
    game.take();
    game.now += 1;
    game.rules.poll();
    CHECK_EQ(game.take(), Lines{"~stop"});
    CHECK(!game.rules.nextDeadline());
    game.rules.scene(confirmedScene);
    game.rules.deviceVibration(confirmedVibration);
    CHECK(game.take().empty());
    game.rules.tick(game.state);
    CHECK(game.wait(100).empty());
    game.rules.scene(confirmedScene);
    game.rules.deviceVibration(confirmedVibration);
    CHECK_EQ(game.take(), (Lines{sceneStart.front(), deviceStart.front()}));
}

void optional_streams_forget_facts_on_load_pause_and_death() {
    enum class Cause { Load, Pause, Death };
    for (const auto cause : {Cause::Load, Cause::Pause, Cause::Death}) {
        Game game;
        game.rules.scene(confirmedScene);
        game.rules.deviceVibration(confirmedVibration);
        game.take();
        if (cause == Cause::Load) {
            game.rules.reset();
        } else {
            if (cause == Cause::Pause) game.state.active = false;
            else game.state.health = 0;
            game.rules.tick(game.state);
        }
        CHECK_EQ(game.take(), Lines{"~stop"});
        game.rules.scene(confirmedScene);
        game.rules.deviceVibration(confirmedVibration);
        game.rules.poll();
        CHECK(game.take().empty());
        CHECK(!game.rules.nextDeadline());
        game.state.active = true;
        game.state.health = 100;
        game.rules.tick(game.state);
        CHECK(game.wait(100).empty());
        game.rules.scene(confirmedScene);
        game.rules.deviceVibration(confirmedVibration);
        CHECK_EQ(game.take(), (Lines{sceneStart.front(), deviceStart.front()}));
    }
}

void optional_streams_coexist_with_movement_and_all_four_elements() {
    Game game;
    game.state.inCombat = true;
    game.rules.tick(game.state);
    for (Pain element : {Pain::Burn, Pain::Frost, Pain::Shock, Pain::Poison}) {
        game.rules.magic(element, {});
        game.rules.damage(unexplained(0.2f));
        game.rules.damage(unexplained(0.2f));
    }
    game.rules.scene(confirmedScene);
    game.rules.deviceVibration(confirmedVibration);
    const auto lines = game.take();
    CHECK_EQ(lines.size(), 7u);
    std::set<std::string> keys;
    for (const auto& line : lines) keys.insert(line.substr(0, line.find(' ')));
    CHECK((keys == std::set<std::string>{"~pleasure.stroke#pleasure", "~pain.burn#dot-burn",
          "~pain.frost#dot-frost", "~pain.shock#dot-shock", "~pain.poison#dot-poison",
          "~pleasure.thrust#sexlab", "~pleasure.vibrate#devious_devices"}));
    game.rules.endScene(42);
    game.rules.deviceVibration({true, false});
    CHECK_EQ(game.take(), (Lines{"~pleasure.thrust#sexlab duration=stop",
                                 "~pleasure.vibrate#devious_devices duration=stop"}));
    CHECK_EQ(game.move(), Lines{"~pleasure.stroke#pleasure location=body intensity=20 hz=0.8 ttl=1"});
    game.rules.damage(unexplained(0.2f));
    CHECK_EQ(game.take(), Lines{"~pain.poison#dot-poison location=body intensity=40 ttl=1"});
}

void jumping_and_healing_send_one_shots() {
    Game game;
    game.rules.jumped();
    CHECK_EQ(game.take(), Lines{"~pleasure.thrust location=body intensity=50 duration=0.4 label=Jump"});

    const Lines healing{"~pain.pierce location=body intensity=60 duration=0.8 tags=healing label=Healing"};
    game.rules.healed();
    CHECK_EQ(game.take(), healing);
    CHECK(game.wait(tune::kHealDedupeMs - 1).empty());
    game.rules.healed();
    CHECK(game.take().empty());
    game.now += 1;
    game.rules.healed();
    CHECK_EQ(game.take(), healing);
}

void going_inactive_sends_one_stop_then_nothing() {
    Game game;
    game.state.inCombat = true;
    game.move();
    game.rules.magic(Pain::Burn, {});
    game.rules.damage(unexplained(0.2f));
    game.rules.damage(unexplained(0.2f));  // a burn stream is running
    game.rules.damage(physical(10, Pain::Slash));  // and a hit is waiting to merge
    game.take();

    game.state.active = false;
    CHECK_EQ(game.move(), Lines{"~stop"});
    CHECK(game.move().empty());
    CHECK(!game.rules.nextDeadline());

    // Every fact is dropped, and the pending hit and the stream are gone.
    game.rules.damage(physical(10, Pain::Slash));
    game.rules.magic(Pain::Burn, {});
    game.rules.landed();
    game.rules.jumped();
    game.rules.healed();
    game.rules.dealtHit(true);
    game.rules.killed();
    CHECK(game.wait(1000).empty());

    // Health lost while inactive is not a hit, and the streams come back whole.
    game.state.active = true;
    game.state.health = 50;
    CHECK_EQ(game.move(), Lines{"~pleasure.stroke#pleasure location=body intensity=20 hz=0.8 ttl=1"});
    CHECK(game.wait(tune::kMergeMs).empty());
    game.rules.magic(Pain::Burn, {});
    game.rules.damage(unexplained(0.2f));
    CHECK(game.take().empty());  // the first drop again, not a refresh of the old stream
    game.rules.damage(unexplained(0.2f));
    CHECK_EQ(game.take(), Lines{"~pain.burn#dot-burn location=body intensity=40 ttl=1"});
}

void nothing_is_sent_before_the_game_is_active() {
    Lines lines;
    Rules rules([] { return Ms{0}; }, [&](std::string line) { lines.push_back(std::move(line)); });
    rules.tick({});
    rules.reset();
    rules.jumped();
    rules.scene(confirmedScene);
    rules.deviceVibration(confirmedVibration);
    CHECK(lines.empty());
}

void loading_a_save_stops_and_forgets() {
    Game game;
    for (int i = 0; i < 4; ++i) game.rules.killed();
    game.move();
    game.take();
    game.rules.reset();
    CHECK_EQ(game.take(), Lines{"~stop"});
    CHECK(game.move().empty());  // active again, and the heat from before the load is gone
}

void labels_cannot_break_a_line() {
    CHECK_EQ(cleanLabel("  Bandit\r\nChief\t "), "Bandit  Chief");
    CHECK_EQ(cleanLabel(std::string(70, 'a')), std::string(60, 'a'));
    // 60 characters, not 60 bytes.
    std::string cats;
    for (int i = 0; i < 70; ++i) cats += "\xE7\x8C\xAB";
    CHECK_EQ(cleanLabel(cats), cats.substr(0, 180));
    // Latin-1 and cut-off sequences are not UTF-8, and FAG drops a datagram that isn't.
    CHECK_EQ(cleanLabel("Bj\xF6rn"), "Bj?rn");
    CHECK_EQ(cleanLabel("cat \xE7\x8C"), "cat ??");
    CHECK_EQ(cleanLabel("\n"), "");

    Game game;
    const Lines sent = game.hit(physical(10, Pain::Slash, 0.f, std::string(70, 'a') + "\n~stop", true));
    CHECK_EQ(sent, Lines{"~pain.slash location=genitals intensity=84 duration=0.24 tags=groin_hit label=" +
                         std::string(52, 'a') + " (groin)"});
}

// PLAN.md section 9, through the real sender.
Lines heartbeat() {
    Lines datagrams;
    fag::StimSender sender(std::string(kSlug), std::vector<std::string>(kTags.begin(), kTags.end()),
                           [&](const std::string& datagram) { datagrams.push_back(datagram); });
    sender.pump();
    Lines lines;
    std::istringstream in(datagrams.at(0));
    for (std::string line; std::getline(in, line);) lines.push_back(line);
    return lines;
}

// Every line of PLAN.md section 8, in its order, then the types and streams its examples leave out.
Lines golden() {
    Lines out = heartbeat();
    const auto add = [&](const Lines& lines) { out.insert(out.end(), lines.begin(), lines.end()); };
    {
        Game game;
        add(game.hit(physical(10, Pain::Slash, 0.f, "Bandit Chief")));
        add(game.hit(physical(25, Pain::Blunt, 180.f, "Draugr Deathlord", false, true)));
        add(game.hit(physical(10, Pain::Blunt, 0.f, "Draugr", true, true)));
        add(game.hit(physical(2, Pain::Whip, 180.f, "Bandit Archer")));
        add(game.hit(physical(2, Pain::Whip, 180.f, "Bandit Archer", true)));
        game.rules.magic(Pain::Burn, {0.f, "Fire Mage"});
        add(game.hit(unexplained(1)));
    }
    {
        Game game;
        game.rules.magic(Pain::Burn, {0.f, "Alduin"});
        game.rules.damage(unexplained(0.5f));
        game.rules.damage(unexplained(0.5f));
        add(game.wait(tune::kDotWindowMs));
    }
    {
        Game game;
        add(game.hit(physical(25, Pain::Explosion, {}, "Fire Rune")));
        game.rules.landed();
        add(game.hit(unexplained(10)));
    }
    {
        Game game;
        Damage drowning = unexplained(1);
        drowning.underwater = true;
        add(game.hit(drowning));
    }
    {
        Game game;
        add(game.move(37.5f));
        for (int i = 0; i < 10; ++i) game.move();
        game.take();
        add(game.move());
        game.rules.jumped();
        game.rules.healed();
        game.state.active = false;
        add(game.move());
    }
    {
        Game game;
        add(game.hit(physical(10, Pain::Pierce, 0.f, "Bandit Thug")));
        add(game.hit(physical(10, Pain::Bite, 180.f, "Wolf")));
        const std::pair<Pain, const char*> elements[] = {
            {Pain::Frost, "Frost Troll"}, {Pain::Shock, "Storm Mage"}, {Pain::Poison, "Frostbite Spider"}};
        for (const auto& [element, caster] : elements) {
            game.rules.magic(element, {0.f, caster});
            add(game.hit(unexplained(10)));
            game.rules.damage(unexplained(0.5f));
            add(game.wait(tune::kDotWindowMs));
        }
    }
    {
        Game game;
        game.rules.scene(confirmedScene);
        add(game.take());
        auto snapshot = confirmedScene;
        snapshot.stage = 3;
        game.now += 100;
        game.rules.scene(snapshot);
        game.rules.tick(game.state);
        add(game.take());
        game.rules.deviceVibration(confirmedVibration);
        add(game.take());
        snapshot.stage = 5;
        game.now += 100;
        game.rules.scene(snapshot);
        game.rules.tick(game.state);
        add(game.take());
        game.rules.scene({43, true, true, 1, 1});
        add(game.take());
        game.rules.endScene(43);
        game.rules.deviceVibration({true, false});
        add(game.take());
    }
    return out;
}

void golden_lines_match_the_file() {
    Lines file;
    std::ifstream in(GOLDEN_LINES);
    for (std::string line; std::getline(in, line);) file.push_back(line);
    CHECK(!file.empty());
    CHECK_EQ(golden(), file);
}

void no_line_carries_boost_or_a_line_break() {
    CHECK(everyLine.size() > 50);
    for (const auto& line : everyLine) {
        CHECK(line.find("boost") == std::string::npos);
        CHECK(line.find_first_of("\r\n") == std::string::npos);
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (argc > 1 && std::string_view(argv[1]) == "--print-golden") {
        for (const auto& line : golden()) std::cout << line << '\n';
        return 0;
    }
    RUN(damage_only_nudges_intensity_and_sets_duration);
    RUN(under_one_health_point_sends_nothing);
    RUN(hits_merge_for_8_ms_and_one_shots_stay_50_ms_apart);
    RUN(direction_comes_from_the_heading);
    RUN(low_and_heavy_hits_are_tagged);
    RUN(a_drop_takes_the_first_cause_that_fits);
    RUN(a_cause_arriving_inside_the_merge_window_claims_the_drop);
    RUN(drops_the_hook_missed_show_up_on_the_tick);
    RUN(fallback_subtracts_hook_damage_and_expired_health_buffs);
    RUN(a_closed_merge_group_keeps_only_the_larger_later_hit);
    RUN(a_later_group_competes_using_its_complete_sum);
    RUN(separate_groups_never_add_to_the_waiting_sum);
    RUN(equal_groups_keep_the_earlier_hit_and_the_8_ms_boundary_closes_a_group);
    RUN(a_late_cause_cannot_claim_a_closed_merge_group);
    RUN(a_stalled_main_thread_stops_and_drops_pending_pain);
    RUN(the_watchdog_deadline_is_present_without_pending_work);
    RUN(physical_hit_data_is_consumed_once_per_signature);
    RUN(a_mismatched_signature_cannot_tag_a_later_unrelated_drop);
    RUN(invalid_numeric_facts_never_produce_output);
    RUN(repeated_elemental_drops_become_a_stream);
    RUN(each_element_has_its_own_stream);
    RUN(omitted_element_fields_stop_then_restart_the_key);
    RUN(pleasure_follows_movement);
    RUN(pleasure_follows_combat);
    RUN(pleasure_stops_after_a_second_at_zero_and_starts_again);
    RUN(pleasure_lines_stay_100_ms_apart);
    RUN(only_playing_player_scenes_with_valid_stages_start);
    RUN(scene_stages_and_replacement_preserve_the_fixed_key);
    RUN(device_vibration_requires_the_player_and_an_active_fact);
    RUN(optional_refreshes_are_full_lines_at_most_ten_times_a_second);
    RUN(optional_verification_expires_independently_of_game_ticks_and_npcs);
    RUN(optional_facts_cannot_keep_a_stalled_game_active);
    RUN(optional_streams_forget_facts_on_load_pause_and_death);
    RUN(optional_streams_coexist_with_movement_and_all_four_elements);
    RUN(jumping_and_healing_send_one_shots);
    RUN(going_inactive_sends_one_stop_then_nothing);
    RUN(nothing_is_sent_before_the_game_is_active);
    RUN(loading_a_save_stops_and_forgets);
    RUN(labels_cannot_break_a_line);
    RUN(golden_lines_match_the_file);
    RUN(no_line_carries_boost_or_a_line_break);
    return check::report("rules_test");
}
