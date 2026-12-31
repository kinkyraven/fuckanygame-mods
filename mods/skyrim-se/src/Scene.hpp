// What a sex scene is doing to the player, worked out without Skyrim's headers.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <optional>
#include <string_view>

namespace sexmods {

// What touches the player right now.
struct Contacts {
    bool vaginal = false;       // penetrated
    bool anal = false;          // penetrated
    bool oral = false;          // their mouth is in use
    bool penisVaginal = false;  // their penis, or strap-on, in a vagina
    bool penisAnal = false;
    bool penisOral = false;
    bool penisHand = false;     // hands, feet or breasts
    bool licked = false;        // oral on them without a penis
    bool fingered = false;      // a hand or foot on them without a penis
    bool grinding = false;      // also masturbation without a penis

    bool operator==(const Contacts&) const = default;
    bool penetrated() const { return vaginal || anal; }
    bool penis() const { return penisVaginal || penisAnal || penisOral || penisHand; }
    bool any() const { return penetrated() || penis() || oral || licked || fingered || grinding; }
};

// SexLab P+ reports measured contacts as numbers, from sslThreadModel's InterType list.
// "a" types are the player doing it and "p" types are the player receiving it.
inline void addInteraction(Contacts& contacts, int type, bool hasPenis) {
    switch (type) {
        case 3: case 4: contacts.grinding = true; break;
        // P+ also calls a hand or foot between a woman's legs a hand or foot job.
        case 8: case 10: case 12: (hasPenis ? contacts.penisHand : contacts.fingered) = true; break;  // pFootJob, pHandJob, pBoobJob
        case 15: case 17: case 19: case 22: contacts.oral = true; break;  // aLickingShaft, aOral, aDeepthroat, pSkullfuck
        case 16: case 20: case 21: contacts.penisOral = true; break;  // pLickingShaft, pDeepthroat, aSkullfuck
        case 18: (hasPenis ? contacts.penisOral : contacts.licked) = true; break;  // pOral
        case 23: contacts.penisVaginal = true; break;
        case 24: contacts.vaginal = true; break;
        case 25: contacts.penisAnal = true; break;
        case 26: contacts.anal = true; break;
        default: break;  // kissing, toes and facials
    }
}

struct SceneRole {
    bool solo = false;
    bool receives = false;   // the player is in the position that gets penetrated
    bool female = false;     // the player's SexLab gender
    bool anyFemale = false;  // in the whole scene
};

// Classic SexLab only tags the whole animation, so the player's position decides who does what.
template <class HasTag>
Contacts contactsFromTags(const SceneRole& role, HasTag&& has) {
    Contacts contacts;
    const bool vaginal = has("Vaginal") || has("Pussy");
    const bool cunnilingus = has("Cunnilingus");
    const bool blowjob = has("Blowjob") || (has("Oral") && !cunnilingus);
    const bool hand = has("Handjob") || has("Footjob") || has("Boobjob");
    if (role.solo) {
        (role.female ? contacts.grinding : contacts.penisHand) = true;
    } else if (role.receives) {
        // SexLab counts vaginal animations as anal when nobody has a vagina.
        contacts.vaginal = vaginal && role.female;
        contacts.anal = has("Anal") || (vaginal && !role.female);
        contacts.oral = blowjob;
        contacts.licked = cunnilingus && role.female;
    } else {
        contacts.penisVaginal = vaginal && role.anyFemale;
        contacts.penisAnal = has("Anal") || (vaginal && !role.anyFemale);
        contacts.penisOral = blowjob;
        contacts.penisHand = hand;
        contacts.oral = cunnilingus;
    }
    return contacts;
}

// P+ measures contact many times a second and drops it at the top of a stroke, so each one is held briefly.
class ContactHold {
public:
    static constexpr std::int64_t kHoldMs = 1200;
    static constexpr std::int64_t kLostMs = 3000;

    void add(const Contacts& contacts, std::int64_t now) {
        answered_ = now;
        for (std::size_t i = 0; i < kAll.size(); ++i) {
            if (contacts.*kAll[i]) seen_[i] = now;
        }
    }

    // Whether anything was ever measured.
    bool measured() const {
        return std::ranges::any_of(seen_, [](const auto& at) { return at.has_value(); });
    }

    Contacts current(std::int64_t now) const {
        Contacts contacts;
        // Counted from P+'s last answer, because a busy script engine answers late.
        if (now - answered_ > kLostMs) return contacts;
        for (std::size_t i = 0; i < kAll.size(); ++i) contacts.*kAll[i] = seen_[i] && answered_ - *seen_[i] <= kHoldMs;
        return contacts;
    }

private:
    static constexpr std::array kAll = {
        &Contacts::vaginal, &Contacts::anal, &Contacts::oral, &Contacts::penisVaginal, &Contacts::penisAnal,
        &Contacts::penisOral, &Contacts::penisHand, &Contacts::licked, &Contacts::fingered,
        &Contacts::grinding,
    };
    std::array<std::optional<std::int64_t>, kAll.size()> seen_;
    std::int64_t answered_ = 0;
};

// The two body parts whose distance shows the thrusting.
enum class ThrustPair { None, Hips, PartnerHead, PlayerHead, PartnerHands, OwnHands };

inline ThrustPair thrustPair(const Contacts& contacts, bool solo) {
    if (solo) return contacts.any() ? ThrustPair::OwnHands : ThrustPair::None;
    if (contacts.penetrated() || contacts.penisVaginal || contacts.penisAnal) return ThrustPair::Hips;
    if (contacts.penisOral || contacts.licked) return ThrustPair::PartnerHead;
    if (contacts.penisHand || contacts.fingered) return ThrustPair::PartnerHands;
    if (contacts.oral) return ThrustPair::PlayerHead;
    return contacts.grinding ? ThrustPair::Hips : ThrustPair::None;
}

struct Thrust {
    double depth = 0;  // 100 is all the way in
    double rate = 0;   // strokes a second
    double tempo = 0;  // rate on Beautiful Estim's tempo scale, 0 to 100
    double travel = 0;  // distance covered by a stroke, in game units
};

// Follows the real animation from the distance between two bones, so it works with every
// animation pack and keeps up when a mod changes the playback speed.
class ThrustTracker {
public:
    static constexpr std::int64_t kWindowMs = 3000;
    static constexpr std::int64_t kGapMs = 250;
    static constexpr double kMinTravel = 1.0;  // game units, about 1.4 cm. Less is breathing.
    static constexpr double kFullTravel = 4;   // shorter strokes only reach part of the depth scale
    static constexpr double kMaxRate = 10;

    void reset() { *this = {}; }

    Thrust sample(double distance, std::int64_t now) {
        if (!std::isfinite(distance)) {
            reset();
            return {};
        }
        if (!samples_.empty() && (now < samples_.back().at || now - samples_.back().at > kGapMs)) reset();
        samples_.push_back({now, distance});
        while (now - samples_.front().at > kWindowMs) samples_.pop_front();
        const auto [low, high] = std::minmax_element(samples_.begin(), samples_.end(),
            [](const Sample& a, const Sample& b) { return a.distance < b.distance; });
        const double nearest = low->distance;
        const double travel = high->distance - nearest;
        if (travel < kMinTravel) {
            turns_.clear();
            turn_ = {now, distance};
            return {};
        }
        findTurns({now, distance}, travel * 0.3);
        Thrust thrust;
        thrust.depth = 100 * (1 - (distance - nearest) / travel) * (std::min)(1.0, travel / kFullTravel);
        thrust.travel = travel;
        thrust.rate = rate(now);
        // Beautiful Estim's tempo runs from 0.3 strokes a second at 0 to 7.5 at 1, evenly by ratio.
        if (thrust.rate > 0) thrust.tempo = 100 * std::clamp(std::log(thrust.rate / 0.3) / std::log(25.0), 0.0, 1.0);
        return thrust;
    }

private:
    struct Sample {
        std::int64_t at = 0;
        double distance = 0;
    };

    // A turn counts once the movement has clearly gone the other way. Each deepest point ends one stroke.
    void findTurns(const Sample& sample, double margin) {
        if (!turn_) turn_ = sample;
        const double sign = goingIn_ ? 1 : -1;
        if (sign * (sample.distance - turn_->distance) <= 0) {
            turn_ = sample;
        } else if (sign * (sample.distance - turn_->distance) > margin) {
            if (goingIn_) turns_.push_back(turn_->at);
            if (turns_.size() > 4) turns_.pop_front();
            goingIn_ = !goingIn_;
            turn_ = sample;
        }
    }

    double rate(std::int64_t now) const {
        if (turns_.size() < 2) return 0;
        const double period = double(turns_.back() - turns_.front()) / double(turns_.size() - 1);
        // Slows as soon as the next stroke is late.
        const double waited = double(now - turns_.back());
        if (period <= 0 || waited > kWindowMs) return 0;
        return (std::min)(kMaxRate, 1000 / (std::max)(period, waited / 1.5));
    }

    std::deque<Sample> samples_;
    std::deque<std::int64_t> turns_;
    std::optional<Sample> turn_;
    bool goingIn_ = true;
};

}  // namespace sexmods
