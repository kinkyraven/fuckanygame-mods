#include "Rules.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace sexmods {
namespace {
constexpr std::array<std::string_view, 9> kPainNames{
    "pierce", "slash", "blunt", "whip", "burn", "shock", "poison", "explosion", "crush"};
constexpr std::array<std::string_view, 5> kBoostNames{"heal", "booster", "sandevistan", "berserk", "revive"};
constexpr std::array<std::string_view, 4> kDotStreams{
    "~pain.burn#dot-burn", "~pain.shock#dot-shock", "~pain.poison#dot-poison", "~pain.slash#dot-bleed"};
constexpr std::array<std::string_view, 4> kDotLabels{"Burning", "Electrocuted", "Poisoned", "Bleeding"};
constexpr std::array<std::string_view, 5> kBoostLines{
    "~pain.pierce location=body intensity=60 duration=0.8 tags=boosts label=Healing",
    "~pain.pierce location=body intensity=50 duration=0.6 tags=boosts label=Booster",
    "~pain.shock location=body intensity=70 duration=1 tags=boosts label=Sandevistan",
    "~pain.shock location=body intensity=70 duration=1 tags=boosts label=Berserk",
    "~pain.shock location=body intensity=100 duration=1.5 tags=boosts label=Second Heart"};
constexpr std::string_view kPleasure = "~pleasure.stroke#pleasure";
constexpr std::array<std::string_view, 7> kBodyParts{"body", "head", "chest", "belly", "arms", "hands", "legs"};

std::string decimal(double value) {
    const auto cents = std::llround(value * 100);
    std::string out = std::to_string(cents / 100);
    if (const auto rest = cents % 100) {
        out += '.';
        out += static_cast<char>('0' + rest / 10);
        if (rest % 10) out += static_cast<char>('0' + rest % 10);
    }
    return out;
}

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

std::optional<Pain> painType(std::string_view value) {
    for (std::size_t i = 0; i < kPainNames.size(); ++i) {
        if (kPainNames[i] == value) return static_cast<Pain>(i);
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

Rules::Rules(Clock now, Send send, bool calibrated)
    : now_(std::move(now)), send_(std::move(send)), lowHitsCalibrated_(calibrated) {}

Ms Rules::hitDeadline() const {
    const Ms merged = pending_->first + tune::kMergeMs;
    return lastPain_ ? std::max(merged, *lastPain_ + tune::kPainGapMs) : merged;
}

std::optional<Ms> Rules::nextDeadline() const {
    std::optional<Ms> result;
    const auto consider = [&](Ms at) { if (!result || at < *result) result = at; };
    if (active_ && lastFrame_) consider(*lastFrame_ + tune::kGameWatchdogMs);
    if (merging_) consider(merging_->first + tune::kMergeMs);
    if (pending_) consider(hitDeadline());
    return result;
}

void Rules::poll() {
    const Ms now = now_();
    if (active_ && lastFrame_ && now - *lastFrame_ >= tune::kGameWatchdogMs) {
        deactivate();
        return;
    }
    if (merging_ && now >= merging_->first + tune::kMergeMs) {
        if (!pending_ || merging_->total > pending_->total) pending_ = std::move(merging_);
        merging_.reset();
    }
    if (pending_ && now >= hitDeadline()) {
        const Pending pending = std::move(*pending_);
        pending_.reset();
        if (pending.total >= 1 && now - pending.first <= tune::kStalePainMs) {
            lastPain_ = now;
            sendHit(pending);
        }
    }
}

bool Rules::acceptingFacts() {
    poll();
    return active_;
}

void Rules::decayHeat() {
    const Ms now = now_();
    if (heatAt_) heat_ = std::max(0.0, heat_ - 20 * static_cast<double>(now - *heatAt_) / 1000);
    heatAt_ = now;
}

void Rules::state(const State& state) {
    if (!state.active || !std::isfinite(state.speed) || state.speed < 0 || state.dots > 15) {
        deactivate();
        return;
    }
    poll();
    active_ = true;
    lastFrame_ = now_();
    current_ = state;
    decayHeat();
    pleasure();
    const Ms now = now_();
    for (std::size_t i = 0; i < kDotStreams.size(); ++i) {
        const unsigned bit = 1u << i;
        if (state.dots & bit) {
            if (!(dots_ & bit) || !lastDot_[i] || now - *lastDot_[i] >= tune::kStatusRefreshMs) {
                send_(std::string(kDotStreams[i]) + " location=body intensity=40 ttl=1 label=" + std::string(kDotLabels[i]));
                lastDot_[i] = now;
            }
        } else if (dots_ & bit) {
            send_(std::string(kDotStreams[i]) + " duration=stop");
            lastDot_[i].reset();
        }
    }
    dots_ = state.dots;
}

void Rules::frame(bool active) {
    if (!active) {
        deactivate();
        return;
    }
    poll();
    // A frame heartbeat may maintain a current state, but never resumes old
    // movement or status facts after a pause or hitch. A fresh state does that.
    if (active_) lastFrame_ = now_();
}

void Rules::hit(const Hit& hit) {
    if (!acceptingFacts() || !std::isfinite(hit.damage) || hit.damage <= 0 ||
        !std::isfinite(hit.maxHealth) || hit.maxHealth <= 0 ||
        static_cast<std::size_t>(hit.type) >= kPainNames.size() ||
        static_cast<std::size_t>(hit.part) >= kBodyParts.size()) return;
    // Keep the current pellet group separate from the strongest completed
    // group waiting for the 50 ms gap. Compare their totals after 8 ms.
    if (!merging_) merging_ = Pending{hit, 0, now_()};
    Pending& pending = *merging_;
    pending.total += hit.damage;
    if (hit.damage > pending.biggest.damage) pending.biggest = hit;
}

void Rules::sendHit(const Pending& pending) {
    const Hit& hit = pending.biggest;
    const double scale = std::min(1.0, pending.total / hit.maxHealth / 0.5);
    const int intensity = static_cast<int>(std::lround(80 + 20 * scale));
    const double duration = 0.15 + 0.45 * scale;
    const bool front = std::isfinite(hit.facing) && hit.facing <= -0.5;
    const bool back = std::isfinite(hit.facing) && hit.facing >= 0.5;
    const bool torso = hit.part == BodyPart::Body || hit.part == BodyPart::Belly;
    const bool low = lowHitsCalibrated_ && torso && (front || back) && std::isfinite(hit.height) &&
                     hit.height >= tune::kLowMin && hit.height <= tune::kLowMax;
    std::string line = "~pain." + std::string(kPainNames[static_cast<std::size_t>(hit.type)]);
    const auto location = back && (hit.part == BodyPart::Chest || hit.part == BodyPart::Belly)
        ? std::string_view("back") : kBodyParts[static_cast<std::size_t>(hit.part)];
    line += " location=";
    line += low ? (front ? "genitals" : "anus") : location;
    if (!low && front) line += " toward=genitals";
    if (!low && back) line += " toward=anus";
    line += " intensity=" + std::to_string(intensity) + " duration=" + decimal(duration);
    if (low) line += " tags=groin_hit";
    else if (hit.part != BodyPart::Body) line += " tags=" + std::string(location) + "_hit";
    const std::string_view suffix = !low ? "" : front ? " (groin)" : " (butt)";
    std::string label = cleanLabel(hit.label, 60 - suffix.size());
    if (!suffix.empty()) label += label.empty() ? suffix.substr(1) : suffix;
    if (!label.empty()) line += " label=" + label;
    send_(std::move(line));
}

void Rules::pleasure() {
    const Ms now = now_();
    const double move = current_.speed < 0.5 ? 0 : 60 * std::min(1.0, current_.speed / 7.5);
    const double combat = std::max(heat_, current_.inCombat ? 20.0 : 0.0);
    const int intensity = static_cast<int>(std::lround(std::max(move, combat)));
    if (intensity > 0) zeroSince_.reset();
    else {
        if (!pleasureRunning_) return;
        if (!zeroSince_) zeroSince_ = now;
        if (now - *zeroSince_ >= tune::kPleasureStopMs) {
            pleasureRunning_ = false;
            zeroSince_.reset();
            send_(std::string(kPleasure) + " duration=stop");
            return;
        }
    }
    if (lastPleasure_ && now - *lastPleasure_ < tune::kPleasureGapMs) return;
    lastPleasure_ = now;
    pleasureRunning_ = true;
    send_(std::string(kPleasure) + " location=body intensity=" + std::to_string(intensity) +
          " hz=" + decimal(0.5 + 1.5 * intensity / 100) + " ttl=1");
}

void Rules::dealt(double fraction, bool critical) {
    if (!acceptingFacts() || !std::isfinite(fraction) || fraction <= 0) return;
    decayHeat();
    heat_ = std::min(100.0, heat_ + 40 * std::min(1.0, fraction) * (critical ? 1.5 : 1));
    pleasure();
}

void Rules::shot() {
    if (!acceptingFacts()) return;
    decayHeat();
    heat_ = std::min(100.0, heat_ + 15);
    pleasure();
}

void Rules::killed() {
    if (!acceptingFacts()) return;
    decayHeat();
    heat_ = std::min(100.0, heat_ + 25);
    pleasure();
}

void Rules::boost(Boost key) {
    const auto index = static_cast<std::size_t>(key);
    if (!acceptingFacts() || index >= lastBoost_.size()) return;
    const Ms now = now_();
    if (lastBoost_[index] && now - *lastBoost_[index] < tune::kBoostDedupeMs) return;
    lastBoost_[index] = now;
    send_(std::string(kBoostLines[index]));
}

void Rules::deactivate() {
    if (active_) send_("~stop");
    active_ = false;
    current_ = {};
    lastFrame_.reset();
    heatAt_.reset();
    heat_ = 0;
    merging_.reset();
    pending_.reset();
    lastPain_.reset();
    lastPleasure_.reset();
    zeroSince_.reset();
    pleasureRunning_ = false;
    dots_ = 0;
    lastDot_ = {};
    lastBoost_ = {};
}

void Rules::reset() { deactivate(); }

}
