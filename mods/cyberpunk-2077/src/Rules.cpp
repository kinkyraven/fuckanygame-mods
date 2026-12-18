#include "Rules.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <utility>

namespace sexmods {
namespace {
constexpr std::array<std::string_view, 9> kDamageNames{
    "pierce", "slash", "blunt", "whip", "burn", "shock", "poison", "explosion", "crush"};
constexpr std::array<std::string_view, 5> kBoostNames{"heal", "booster", "sandevistan", "berserk", "revive"};
constexpr std::array<std::string_view, 7> kBodyParts{"body", "head", "chest", "belly", "arms", "hands", "legs"};

std::size_t utf8Length(std::string_view text) {
    const auto at = [&](std::size_t i) { return i < text.size() ? static_cast<unsigned char>(text[i]) : 0u; };
    const unsigned lead = at(0);
    if (lead < 0x80) return 1;
    const std::size_t length = lead >= 0xC2 && lead <= 0xDF ? 2 : lead >= 0xE0 && lead <= 0xEF ? 3 :
                               lead >= 0xF0 && lead <= 0xF4 ? 4 : 0;
    for (std::size_t i = 1; i < length; ++i) {
        if ((at(i) & 0xC0) != 0x80) return 0;
    }
    const unsigned second = at(1);
    const bool invalid = (lead == 0xE0 && second < 0xA0) || (lead == 0xED && second > 0x9F) ||
                         (lead == 0xF0 && second < 0x90) || (lead == 0xF4 && second > 0x8F);
    return invalid ? 0 : length;
}
}

std::optional<Damage> damageType(std::string_view value) {
    for (std::size_t i = 0; i < kDamageNames.size(); ++i) {
        if (kDamageNames[i] == value) return static_cast<Damage>(i);
    }
    return std::nullopt;
}

std::optional<Boost> boostType(std::string_view value) {
    for (std::size_t i = 0; i < kBoostNames.size(); ++i) {
        if (kBoostNames[i] == value) return static_cast<Boost>(i);
    }
    return std::nullopt;
}

BodyPart bodyPart(std::string_view value) {
    for (std::size_t i = 0; i < kBodyParts.size(); ++i) {
        if (kBodyParts[i] == value) return static_cast<BodyPart>(i);
    }
    return BodyPart::Body;
}

std::string cleanLabel(std::string_view raw, std::size_t max) {
    std::string out;
    for (std::size_t i = 0, count = 0; i < raw.size() && count < max; ++count) {
        const auto length = utf8Length(raw.substr(i));
        const auto byte = static_cast<unsigned char>(raw[i]);
        if (length == 0) out += '?';
        else if (byte < 0x20 || byte == 0x7F) out += ' ';
        else out.append(raw, i, length);
        i += std::max<std::size_t>(length, 1);
    }
    const auto first = out.find_first_not_of(' ');
    if (first == std::string::npos) return {};
    return out.substr(first, out.find_last_not_of(' ') - first + 1);
}

std::vector<std::string> declarations() {
    std::vector<std::string> lines{
        "@var active 0 1", "@var speed 0 15", "@var in_combat 0 1", "@var burning 0 1",
        "@var electrocuted 0 1", "@var poisoned 0 1", "@var bleeding 0 1",
        "@event shot", "@event kill", "@event damage_dealt", "@event critical_hit", "@event hit"};
    for (const auto name : kDamageNames) lines.push_back(std::format("@event {}_hit", name));
    for (const auto name : {"front", "rear", "groin", "head", "chest", "belly", "back", "arms", "hands", "legs"})
        lines.push_back(std::format("@event {}_hit", name));
    lines.emplace_back("@event boosts");
    for (const auto name : kBoostNames) lines.push_back(std::format("@event {}", name));
    return lines;
}

std::string statePayload(const State& state) {
    return std::format("active={:d}\nspeed={}\nin_combat={:d}\nburning={}\nelectrocuted={}\npoisoned={}\nbleeding={}",
                       state.active, state.speed, state.inCombat, state.dots & 1, (state.dots >> 1) & 1,
                       (state.dots >> 2) & 1, (state.dots >> 3) & 1);
}

Rules::Rules(Clock now, Send send, Reset reset, bool calibrated)
    : now_(std::move(now)), send_(std::move(send)), reset_(std::move(reset)), lowHitsCalibrated_(calibrated) {}

Ms Rules::nextDeadline() const {
    if (!lastFrame_) return stateDeadline_;
    const Ms timeout = std::min(*lastFrame_ + tune::kGameWatchdogMs, stateDeadline_);
    return pending_ ? std::min(timeout, pending_->first + tune::kMergeMs) : timeout;
}

void Rules::poll() {
    const Ms now = now_();
    if (now >= stateDeadline_ || (lastFrame_ && now - *lastFrame_ >= tune::kGameWatchdogMs)) {
        reset();
        return;
    }
    if (pending_ && now - pending_->first >= tune::kMergeMs) {
        const Pending hit = *pending_;
        pending_.reset();
        if (hit.total >= 1 && now - hit.first <= tune::kGameWatchdogMs) sendHit(hit);
    }
}

bool Rules::acceptingFacts() {
    poll();
    return lastFrame_.has_value();
}

void Rules::state(const State& state) {
    if (!state.active || !std::isfinite(state.speed) || state.speed < 0 || state.dots > 15) {
        reset();
        return;
    }
    poll();
    lastFrame_ = now_();
    stateDeadline_ = *lastFrame_ + tune::kStateTimeoutMs;
    send_(statePayload(state));
}

void Rules::frame(bool active) {
    if (!active) {
        reset();
        return;
    }
    if (acceptingFacts()) lastFrame_ = now_();
}

void Rules::hit(const Hit& hit) {
    if (!acceptingFacts() || !std::isfinite(hit.damage) || hit.damage <= 0 ||
        !std::isfinite(hit.maxHealth) || hit.maxHealth <= 0 ||
        static_cast<std::size_t>(hit.type) >= kDamageNames.size() ||
        static_cast<std::size_t>(hit.part) >= kBodyParts.size()) return;
    // Group pellets from one impact, keeping the biggest pellet's classification.
    if (!pending_) pending_ = Pending{hit, 0, now_()};
    pending_->total += hit.damage;
    if (hit.damage > pending_->biggest.damage) pending_->biggest = hit;
}

void Rules::sendHit(const Pending& pending) {
    const Hit& hit = pending.biggest;
    const auto fraction = static_cast<float>(pending.total / hit.maxHealth);
    if (!std::isfinite(fraction)) return;
    const bool front = std::isfinite(hit.facing) && hit.facing <= -0.5;
    const bool back = std::isfinite(hit.facing) && hit.facing >= 0.5;
    const bool torso = hit.part == BodyPart::Body || hit.part == BodyPart::Belly;
    const bool low = lowHitsCalibrated_ && torso && (front || back) && std::isfinite(hit.height) &&
                     hit.height >= tune::kLowMin && hit.height <= tune::kLowMax;
    auto location = kBodyParts[static_cast<std::size_t>(hit.part)];
    if (low) location = "groin";
    else if (back && (hit.part == BodyPart::Chest || hit.part == BodyPart::Belly)) location = "back";

    auto payload = std::format("!hit={0}\n!{1}_hit={0}", fraction, kDamageNames[static_cast<std::size_t>(hit.type)]);
    if (front || back) payload += std::format("\n!{}_hit={}", front ? "front" : "rear", fraction);
    if (location != "body") payload += std::format("\n!{}_hit={}", location, fraction);
    send_(std::move(payload));
}

void Rules::dealt(float fraction, bool critical) {
    if (!acceptingFacts() || !std::isfinite(fraction) || fraction <= 0) return;
    auto payload = std::format("!damage_dealt={}", fraction);
    if (critical) payload += std::format("\n!critical_hit={}", fraction);
    send_(std::move(payload));
}

void Rules::shot() {
    if (acceptingFacts()) send_("!shot");
}

void Rules::killed() {
    if (acceptingFacts()) send_("!kill");
}

void Rules::boost(Boost key) {
    const auto index = static_cast<std::size_t>(key);
    if (!acceptingFacts() || index >= lastBoost_.size()) return;
    const Ms now = now_();
    if (lastBoost_[index] && now - *lastBoost_[index] < tune::kBoostDedupeMs) return;
    lastBoost_[index] = now;
    send_(std::format("!boosts\n!{}", kBoostNames[index]));
}

void Rules::reset() {
    // UDP may lose the transition. Repeat neutral state while the SDK keeps the feed connected.
    const Ms now = now_();
    if (!lastFrame_ && now < stateDeadline_) return;
    stateDeadline_ = now + tune::kStateTimeoutMs;
    lastFrame_.reset();
    pending_.reset();
    lastBoost_ = {};
    reset_();
}

}
