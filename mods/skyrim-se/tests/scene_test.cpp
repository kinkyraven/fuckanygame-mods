#include "Scene.hpp"
#include "tests/check.hpp"

#include <initializer_list>
#include <limits>
#include <numbers>
#include <string_view>

using namespace sexmods;

namespace {

Contacts tagged(const SceneRole& role, std::initializer_list<std::string_view> tags) {
    return contactsFromTags(role, [&](std::string_view tag) { return std::ranges::find(tags, tag) != tags.end(); });
}

Contacts measured(std::initializer_list<int> types, bool hasPenis) {
    Contacts contacts;
    for (int type : types) addInteraction(contacts, type, hasPenis);
    return contacts;
}

constexpr SceneRole kWomanReceiving{.receives = true, .female = true, .anyFemale = true};
constexpr SceneRole kManReceiving{.receives = true};
constexpr SceneRole kManGiving{.anyFemale = true};

void tags_tell_vaginal_from_anal_and_giving_from_receiving() {
    CHECK(tagged(kWomanReceiving, {"Vaginal"}) == Contacts{.vaginal = true});
    CHECK(tagged(kWomanReceiving, {"Anal"}) == Contacts{.anal = true});
    CHECK(tagged(kManReceiving, {"Vaginal"}) == Contacts{.anal = true});
    CHECK(tagged(kManGiving, {"Vaginal"}) == Contacts{.penisVaginal = true});
    CHECK(tagged({}, {"Vaginal"}) == Contacts{.penisAnal = true});
    CHECK(tagged(kManGiving, {"Oral", "Blowjob"}) == Contacts{.penisOral = true});
    CHECK(tagged(kWomanReceiving, {"Oral", "Blowjob"}) == Contacts{.oral = true});
    CHECK(tagged(kWomanReceiving, {"Oral", "Cunnilingus"}) == Contacts{.licked = true});
    CHECK(tagged(kManGiving, {"Oral", "Cunnilingus"}) == Contacts{.oral = true});
    CHECK(tagged(kManGiving, {"Handjob"}) == Contacts{.penisHand = true});
    CHECK(!tagged(kWomanReceiving, {"Handjob"}).any());
    CHECK(tagged({.solo = true}, {"Masturbation"}) == Contacts{.penisHand = true});
    CHECK(tagged({.solo = true, .female = true}, {"Masturbation"}) == Contacts{.grinding = true});
}

void measured_contacts_keep_their_direction() {
    CHECK(measured({24}, false) == Contacts{.vaginal = true});
    CHECK(measured({26}, true) == Contacts{.anal = true});
    CHECK(measured({23}, true) == Contacts{.penisVaginal = true});
    CHECK(measured({25}, true) == Contacts{.penisAnal = true});
    CHECK(measured({17, 19}, false) == Contacts{.oral = true});
    CHECK(measured({18}, true) == Contacts{.penisOral = true});
    CHECK(measured({18}, false) == Contacts{.licked = true});
    CHECK(measured({10}, true) == Contacts{.penisHand = true});
    CHECK(measured({10}, false) == Contacts{.fingered = true});
    CHECK((measured({24, 26, 9}, false) == Contacts{.vaginal = true, .anal = true}));
    CHECK(!measured({0, 9, 13, -1, 99}, true).any());
}

void a_measured_contact_outlasts_the_top_of_a_stroke() {
    ContactHold hold;
    CHECK(!hold.measured());
    hold.add({}, 0);
    CHECK(!hold.measured());
    hold.add({.anal = true}, 100);
    hold.add({}, 400);
    CHECK(hold.current(400) == Contacts{.anal = true});
    hold.add({}, 1400);
    CHECK(!hold.current(1400).any());
    // P+ answers late: the contact stays until it is clearly lost.
    hold.add({.anal = true}, 2000);
    CHECK(hold.current(4900) == Contacts{.anal = true});
    CHECK(!hold.current(5100).any());
    CHECK(hold.measured());
}

struct Motion {
    ThrustTracker tracker;
    std::int64_t now = 0;
    Thrust last;

    // One sample every 33 ms, as the plugin takes them.
    void run(double hz, std::int64_t ms, double travel = 10) {
        for (const auto end = now + ms; now < end; now += 33) {
            last = tracker.sample(20 + travel / 2 * std::cos(2 * std::numbers::pi * hz * double(now) / 1000), now);
        }
    }
};

void the_rate_matches_the_animation() {
    for (double hz : {0.5, 1.0, 2.0, 3.5, 5.0}) {
        Motion motion;
        motion.run(hz, 6000);
        CHECK(std::abs(motion.last.rate - hz) < hz * 0.08);
    }
    Motion motion;
    motion.run(1.5, 6000);
    CHECK(std::abs(motion.last.tempo - 50) < 3);  // the middle of Beautiful Estim's scale
}

void depth_is_full_at_the_closest_point() {
    ThrustTracker tracker;
    std::int64_t now = 0;
    for (double distance : {10., 15., 20., 15.}) tracker.sample(distance, now += 100);
    CHECK_EQ(tracker.sample(10, now += 100).depth, 100.);
    CHECK_EQ(tracker.sample(20, now += 100).depth, 0.);
    CHECK_EQ(tracker.sample(15, now += 100).depth, 50.);
}

void a_slight_sway_is_not_a_full_stroke() {
    Motion motion;
    double deepest = 0;
    for (int i = 0; i < 100; ++i) {
        motion.run(1, 33, 2);
        deepest = (std::max)(deepest, motion.last.depth);
    }
    CHECK(deepest > 40 && deepest <= 50.01);
}

void stillness_gaps_and_bad_numbers_read_as_no_thrust() {
    Motion motion;
    motion.run(2, 4000, 0.5);
    CHECK_EQ(motion.last.rate, 0.);
    CHECK_EQ(motion.last.depth, 0.);
    motion.run(2, 4000);
    CHECK(motion.last.rate > 1.8);
    // The animation stops: the rate falls at once and reaches zero.
    const double held = 20;
    Thrust stopped;
    for (int i = 0; i < 30; ++i) stopped = motion.tracker.sample(held, motion.now += 33);
    CHECK(stopped.rate < 1.6);
    for (int i = 0; i < 100; ++i) stopped = motion.tracker.sample(held, motion.now += 33);
    CHECK_EQ(stopped.rate, 0.);
    motion.run(2, 4000);
    CHECK_EQ(motion.tracker.sample(20, motion.now + 1000).rate, 0.);
    CHECK_EQ(motion.tracker.sample(std::numeric_limits<double>::quiet_NaN(), motion.now + 1033).rate, 0.);
}

}  // namespace

int main() {
    RUN(tags_tell_vaginal_from_anal_and_giving_from_receiving);
    RUN(measured_contacts_keep_their_direction);
    RUN(a_measured_contact_outlasts_the_top_of_a_stroke);
    RUN(the_rate_matches_the_animation);
    RUN(depth_is_full_at_the_closest_point);
    RUN(a_slight_sway_is_not_a_full_stroke);
    RUN(stillness_gaps_and_bad_numbers_read_as_no_thrust);
    return check::report("scene_test");
}
