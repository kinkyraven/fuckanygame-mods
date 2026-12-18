#include "Rules.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace sexmods {
namespace {

    constexpr std::string_view kPleasureStream = "~pleasure.stroke#pleasure";
    constexpr std::string_view kSceneStream = "~pleasure.thrust#sexlab";
    constexpr std::string_view kDeviceStream = "~pleasure.vibrate#devious_devices";

    bool isElement(Pain type) { return type >= Pain::Burn && type <= Pain::Poison; }

    std::size_t dotIndex(Pain element) {
        return static_cast<std::size_t>(element) - static_cast<std::size_t>(Pain::Burn);
    }

    std::string_view name(Pain type) {
        switch (type) {
            case Pain::Slash: return "slash";
            case Pain::Pierce: return "pierce";
            case Pain::Blunt: return "blunt";
            case Pain::Bite: return "bite";
            case Pain::Whip: return "whip";
            case Pain::Burn: return "burn";
            case Pain::Frost: return "frost";
            case Pain::Shock: return "shock";
            case Pain::Poison: return "poison";
            case Pain::Explosion: return "explosion";
            case Pain::Crush: return "crush";
            case Pain::Generic: break;
        }
        return "";
    }

    // "~pain.burn#dot-burn"
    std::string dotStream(Pain element) {
        const std::string type{name(element)};
        return "~pain." + type + "#dot-" + type;
    }

    // At most two decimals, trailing zeros cut: 0.24, 0.4, 2.
    std::string decimal(double value) {
        const long long hundredths = std::llround(value * 100 + 1e-6);
        std::string out = std::to_string(hundredths / 100);
        if (const long long rest = hundredths % 100) {
            out += '.';
            out += static_cast<char>('0' + rest / 10);
            if (rest % 10) out += static_cast<char>('0' + rest % 10);
        }
        return out;
    }

    enum class Side { Front, Back, Neither };

    Side side(const std::optional<float>& heading) {
        if (!heading || !std::isfinite(*heading)) return Side::Neither;
        const double degrees = std::abs(*heading);
        if (degrees <= tune::kFrontDegrees) return Side::Front;
        if (degrees > tune::kBackDegrees) return Side::Back;
        return Side::Neither;
    }

    void addLabel(std::string& line, std::string_view name, std::string_view suffix = {}) {
        std::string label = cleanLabel(name, tune::kLabelMax - suffix.size());
        if (!suffix.empty()) label += label.empty() ? suffix.substr(1) : suffix;
        if (!label.empty()) line += " label=" + label;
    }

    // Length of the UTF-8 sequence at the start of text, or 0 when it isn't one.
    std::size_t utf8Length(std::string_view text) {
        const auto at = [&](std::size_t i) { return i < text.size() ? static_cast<unsigned char>(text[i]) : 0u; };
        const unsigned lead = at(0);
        if (lead < 0x80) return 1;
        const std::size_t length = lead >= 0xC2 && lead <= 0xDF ? 2 : lead >= 0xE0 && lead <= 0xEF ? 3 : lead >= 0xF0 && lead <= 0xF4 ? 4 : 0;
        for (std::size_t i = 1; i < length; ++i) {
            if ((at(i) & 0xC0) != 0x80) return 0;
        }
        const unsigned second = at(1);
        const bool outOfRange = (lead == 0xE0 && second < 0xA0) || (lead == 0xED && second > 0x9F) ||
                                (lead == 0xF0 && second < 0x90) || (lead == 0xF4 && second > 0x8F);
        return outOfRange ? 0 : length;
    }

}  // namespace

std::string cleanLabel(std::string_view raw, std::size_t max) {
    std::string out;
    for (std::size_t i = 0, count = 0; i < raw.size() && count < max; ++count) {
        const std::size_t length = utf8Length(raw.substr(i));
        const auto byte = static_cast<unsigned char>(raw[i]);
        if (length == 0) {
            out += '?';
        } else if (byte < 0x20 || byte == 0x7F) {
            out += ' ';
        } else {
            out.append(raw, i, length);
        }
        i += std::max<std::size_t>(length, 1);
    }
    const auto first = out.find_first_not_of(' ');
    if (first == std::string::npos) return {};
    return out.substr(first, out.find_last_not_of(' ') - first + 1);
}

Rules::Rules(Clock now, Send send) : now_(std::move(now)), send_(std::move(send)) {}

bool Rules::within(const std::optional<Ms>& since, Ms window) const {
    return since && now_() >= *since && now_() - *since <= window;
}

Ms Rules::hitDeadline() const {
    const Ms merged = pending_->first + tune::kMergeMs;
    return lastPain_ ? std::max(merged, *lastPain_ + tune::kPainGapMs) : merged;
}

std::optional<Ms> Rules::nextDeadline() const {
    std::optional<Ms> next;
    const auto consider = [&](Ms at) {
        if (!next || at < *next) next = at;
    };
    if (active_ && lastTick_) consider(*lastTick_ + tune::kGameWatchdogMs);
    if (merge_) consider(merge_->first + tune::kMergeMs);
    if (pending_) consider(hitDeadline());
    for (const Dot& stream : dots_) {
        if (stream.running) consider(*stream.lastDrop + tune::kDotWindowMs);
    }
    if (scene_ && lastSceneSeen_) consider(*lastSceneSeen_ + tune::kOptionalFreshMs);
    if (deviceActive_ && lastDeviceSeen_) consider(*lastDeviceSeen_ + tune::kOptionalFreshMs);
    return next;
}

void Rules::poll() {
    const Ms now = now_();
    if (active_ && lastTick_ && now - *lastTick_ >= tune::kGameWatchdogMs) {
        deactivate();
        return;
    }
    if (merge_ && now - merge_->first >= tune::kMergeMs) {
        if (!pending_ || merge_->amount > pending_->amount) pending_ = std::move(merge_);
        merge_.reset();
    }
    if (pending_ && now >= hitDeadline()) {
        const Hit hit = std::move(*pending_);
        pending_.reset();
        if (hit.amount >= tune::kMinDamage && now - hit.first <= tune::kStalePainMs) {
            lastPain_ = now;
            sendHit(hit);
        }
    }
    for (const Pain element : {Pain::Burn, Pain::Frost, Pain::Shock, Pain::Poison}) {
        Dot& stream = dots_[dotIndex(element)];
        if (stream.running && now - *stream.lastDrop >= tune::kDotWindowMs) {
            stream.running = false;
            stream.lastSent.reset();
            stream.hadToward = false;
            stream.hadLabel = false;
            send_(dotStream(element) + " duration=stop");
        }
    }
    if (scene_ && lastSceneSeen_ && now - *lastSceneSeen_ >= tune::kOptionalFreshMs) stopScene();
    if (deviceActive_ && lastDeviceSeen_ && now - *lastDeviceSeen_ >= tune::kOptionalFreshMs) {
        stopDeviceVibration();
    }
}

void Rules::tick(const Tick& tick) {
    if (!tick.active || !std::isfinite(tick.health) || tick.health <= 0 ||
        !std::isfinite(tick.maxHealth) || tick.maxHealth <= 0 ||
        !std::isfinite(tick.position.x) || !std::isfinite(tick.position.y) || !std::isfinite(tick.position.z)) {
        deactivate();
        return;
    }
    poll();
    active_ = true;

    // A drop the damage hook never reported.
    if (lastHealth_ && lastMaxHealth_) {
        const double maxHealthLost = std::max(0.0f, *lastMaxHealth_ - tick.maxHealth);
        const double unreported = *lastHealth_ - tick.health - seenDamage_ - maxHealthLost;
        if (unreported >= tune::kMinDamage) {
            Damage unseen;
            unseen.amount = static_cast<float>(unreported);
            unseen.maxHealth = tick.maxHealth;
            unseen.underwater = tick.underwater;
            drop(unseen);
        }
    }
    lastHealth_ = tick.health;
    lastMaxHealth_ = tick.maxHealth;
    seenDamage_ = 0;

    const Ms now = now_();
    const double seconds = lastTick_ ? static_cast<double>(now - *lastTick_) / 1000 : 0;
    double move = 0;
    if (lastPosition_ && seconds > 0 && !tick.mounted) {
        const double speed = std::hypot(tick.position.x - lastPosition_->x, tick.position.y - lastPosition_->y,
                                        tick.position.z - lastPosition_->z) / seconds;
        if (speed >= tune::kWalkDeadZone) move = tune::kMoveMax * std::min(1.0, speed / tune::kSprintSpeed);
    }
    lastTick_ = now;
    lastPosition_ = tick.position;

    heat_ = std::max(0.0, heat_ - tune::kHeatDecay * seconds);
    const double combat = std::max(heat_, tick.inCombat ? tune::kCombatFloor : 0.0);
    sendPleasure(static_cast<int>(std::lround(std::max(move, combat))));
    refreshOptional();
}

// The whole line every time, so the same line starts, refreshes and restarts the stream.
void Rules::sendPleasure(int intensity) {
    const Ms now = now_();
    if (intensity > 0) {
        zeroSince_.reset();
    } else {
        if (!pleasureRunning_) return;
        if (!zeroSince_) zeroSince_ = now;
        if (now - *zeroSince_ >= tune::kPleasureStopMs) {
            pleasureRunning_ = false;
            zeroSince_.reset();
            send_(std::string(kPleasureStream) + " duration=stop");
            return;
        }
    }
    if (lastPleasure_ && now - *lastPleasure_ < tune::kPleasureGapMs) return;
    lastPleasure_ = now;
    pleasureRunning_ = true;
    send_(std::string(kPleasureStream) + " location=body intensity=" + std::to_string(intensity) +
          " hz=" + decimal(tune::kHzMin + tune::kHzSpan * intensity / 100) + " ttl=1");
}

void Rules::deactivate() {
    if (active_) send_("~stop");
    active_ = false;
    lastHealth_.reset();
    lastMaxHealth_.reset();
    seenDamage_ = 0;
    merge_.reset();
    pending_.reset();
    lastPain_.reset();
    magic_.reset();
    lastElement_.reset();
    landed_.reset();
    dots_ = {};
    lastTick_.reset();
    lastPosition_.reset();
    heat_ = 0;
    pleasureRunning_ = false;
    zeroSince_.reset();
    lastPleasure_.reset();
    lastHeal_.reset();
    scene_.reset();
    lastSceneSeen_.reset();
    lastSceneSent_.reset();
    sceneRunning_ = false;
    lastDeviceSeen_.reset();
    lastDeviceSent_.reset();
    deviceActive_ = false;
    deviceRunning_ = false;
}

void Rules::reset() {
    deactivate();
}

bool Rules::acceptingFacts() {
    poll();
    return active_;
}

void Rules::damage(const Damage& damage) {
    if (!acceptingFacts() || !std::isfinite(damage.amount) || damage.amount <= 0 ||
        !std::isfinite(damage.maxHealth) || damage.maxHealth <= 0) return;
    seenDamage_ += damage.amount;
    drop(damage);
}

// PLAN.md 5.1: the first cause that fits.
void Rules::drop(const Damage& damage) {
    if (damage.physical) {
        addHit(damage, *damage.physical, damage.attacker, false);
        return;
    }
    Pain type = Pain::Generic;
    Attacker attacker = damage.attacker;
    bool unexplained = false;
    if (magic_ && within(magic_->at, tune::kMagicWindowMs)) {
        type = magic_->element;
    } else if (within(landed_, tune::kFallWindowMs)) {
        type = Pain::Crush;
        attacker = {{}, "Fall"};
    } else if (damage.underwater) {
        attacker = {{}, "Drowning"};
    } else if (lastElement_ && streaming(*lastElement_)) {
        type = *lastElement_;  // damage over time outlasts the effect's arrival
    } else {
        unexplained = true;
    }

    if (isElement(type)) {
        if (!attacker.heading && magic_ && magic_->element == type) attacker = magic_->caster;
        const bool ongoing = streaming(type);
        dots_[dotIndex(type)].lastDrop = now_();
        lastElement_ = type;
        if (ongoing) {
            sendDot(type, attacker);
            return;
        }
    }
    addHit(damage, {type, false, false}, attacker, unexplained);
}

// A drop of this element within the window makes the next one a stream.
bool Rules::streaming(Pain element) const {
    const auto& last = dots_[dotIndex(element)].lastDrop;
    return last && now_() - *last < tune::kDotWindowMs;
}

// Only the first 8 ms belong to a group. During the 50 ms gap a later,
// larger group replaces the waiting group without adding their damage.
void Rules::addHit(const Damage& damage, const Physical& what, const Attacker& attacker, bool unexplained) {
    if (!merge_) {
        merge_.emplace();
        merge_->first = now_();
    }
    Hit& hit = *merge_;
    hit.amount += damage.amount;
    if (damage.amount > hit.biggest) {
        hit.biggest = damage.amount;
        hit.maxHealth = damage.maxHealth;
        hit.what = what;
        hit.attacker = attacker;
        hit.unexplained = unexplained;
    }
}

void Rules::sendHit(const Hit& hit) {
    const double scale = std::min(1.0, hit.amount / std::max(1.0f, hit.maxHealth) / tune::kFullDamage);
    const long intensity = std::lround(tune::kPainBase + tune::kPainSpan * scale);
    const double duration =
        hit.what.type == Pain::Whip ? tune::kArrowDuration : tune::kDurationMin + tune::kDurationSpan * scale;
    const Side from = hit.what.type == Pain::Explosion ? Side::Neither : side(hit.attacker.heading);
    const bool low = hit.what.low && from != Side::Neither;

    std::string line = "~pain";
    if (hit.what.type != Pain::Generic) line += "." + std::string(name(hit.what.type));
    if (low) {
        line += from == Side::Front ? " location=genitals" : " location=anus";
    } else {
        line += " location=body";
        if (from == Side::Front) line += " toward=genitals";
        if (from == Side::Back) line += " toward=anus";
    }
    line += " intensity=" + std::to_string(intensity) + " duration=" + decimal(duration);
    if (low && hit.what.heavy) {
        line += " tags=groin_hit,heavy_hit";
    } else if (low) {
        line += " tags=groin_hit";
    } else if (hit.what.heavy) {
        line += " tags=heavy_hit";
    }
    addLabel(line, hit.attacker.name, !low ? "" : from == Side::Front ? " (groin)" : " (butt)");
    send_(std::move(line));
}

void Rules::sendDot(Pain element, const Attacker& attacker) {
    Dot& stream = dots_[dotIndex(element)];
    const Ms now = now_();
    if (stream.lastSent && now - *stream.lastSent < tune::kDotRefreshMs) return;
    stream.lastSent = now;

    std::string line = dotStream(element) + " location=body";
    const Side from = side(attacker.heading);
    if (from == Side::Front) line += " toward=genitals";
    if (from == Side::Back) line += " toward=anus";
    line += " intensity=" + std::to_string(tune::kDotIntensity) + " ttl=1";
    addLabel(line, attacker.name);
    const bool hasToward = from != Side::Neither;
    const bool hasLabel = line.find(" label=") != std::string::npos;
    if (stream.running && ((stream.hadToward && !hasToward) || (stream.hadLabel && !hasLabel))) {
        send_(dotStream(element) + " duration=stop");
    }
    stream.running = true;
    stream.hadToward = hasToward;
    stream.hadLabel = hasLabel;
    send_(std::move(line));
}

void Rules::magic(Pain element, const Attacker& caster) {
    if (!acceptingFacts() || !isElement(element)) return;
    magic_ = Magic{element, caster, now_()};
    // The effect can arrive just after the damage it explains.
    if (merge_ && merge_->unexplained) {
        merge_->what.type = element;
        merge_->attacker = caster;
        merge_->unexplained = false;
        dots_[dotIndex(element)].lastDrop = merge_->first;
        lastElement_ = element;
    }
}

void Rules::landed() {
    if (!acceptingFacts()) return;
    landed_ = now_();
    // As with magic(), the landing can arrive just after its damage.
    if (merge_ && merge_->unexplained) {
        merge_->what.type = Pain::Crush;
        merge_->attacker = {{}, "Fall"};
        merge_->unexplained = false;
    }
}

void Rules::jumped() {
    if (!acceptingFacts()) return;
    send_("~pleasure.thrust location=body intensity=" + std::to_string(tune::kJumpIntensity) +
          " duration=" + decimal(tune::kJumpDuration) + " label=Jump");
}

void Rules::healed() {
    const Ms now = now_();
    if (!acceptingFacts() || (lastHeal_ && now - *lastHeal_ < tune::kHealDedupeMs)) return;
    lastHeal_ = now;
    send_("~pain.pierce location=body intensity=" + std::to_string(tune::kHealIntensity) +
          " duration=" + decimal(tune::kHealDuration) + " tags=healing label=Healing");
}

void Rules::dealtHit(bool power) {
    if (!acceptingFacts()) return;
    heat_ = std::min(tune::kHeatMax, heat_ + (power ? tune::kHeatPerPowerHit : tune::kHeatPerHit));
}

void Rules::killed() {
    if (!acceptingFacts()) return;
    heat_ = std::min(tune::kHeatMax, heat_ + tune::kHeatPerKill);
}

void Rules::stopScene() {
    if (sceneRunning_) send_(std::string(kSceneStream) + " duration=stop");
    scene_.reset();
    lastSceneSeen_.reset();
    lastSceneSent_.reset();
    sceneRunning_ = false;
}

void Rules::endScene(std::uint32_t threadId) {
    if (scene_ && scene_->threadId == threadId) stopScene();
}

void Rules::scene(const SceneSnapshot& snapshot) {
    if (!acceptingFacts()) return;
    if (!snapshot.playerPresent) {
        endScene(snapshot.threadId);
        return;
    }
    if (!snapshot.playing || snapshot.stageCount < 1 || snapshot.stageCount > 128 ||
        snapshot.stage < 1 || snapshot.stage > snapshot.stageCount) {
        endScene(snapshot.threadId);
        return;
    }
    if (scene_ && scene_->threadId != snapshot.threadId) stopScene();
    scene_ = snapshot;
    lastSceneSeen_ = now_();
    refreshOptional();
}

void Rules::stopDeviceVibration() {
    if (deviceRunning_) send_(std::string(kDeviceStream) + " duration=stop");
    lastDeviceSeen_.reset();
    lastDeviceSent_.reset();
    deviceActive_ = false;
    deviceRunning_ = false;
}

void Rules::deviceVibration(const DeviceVibrationSnapshot& snapshot) {
    if (!acceptingFacts() || !snapshot.player) return;
    if (!snapshot.active) {
        stopDeviceVibration();
        return;
    }
    deviceActive_ = true;
    lastDeviceSeen_ = now_();
    refreshOptional();
}

void Rules::refreshOptional() {
    const Ms now = now_();
    if (scene_ && (!lastSceneSent_ || now - *lastSceneSent_ >= tune::kOptionalRefreshMs)) {
        const double progress = scene_->stageCount == 1
                                    ? 0
                                    : static_cast<double>(scene_->stage - 1) / (scene_->stageCount - 1);
        const int intensity = static_cast<int>(std::lround(25 + 75 * progress));
        lastSceneSent_ = now;
        sceneRunning_ = true;
        send_(std::string(kSceneStream) + " location=body intensity=" + std::to_string(intensity) +
              " hz=" + decimal(0.5 + 1.5 * progress) + " ttl=1 tags=sexlab label=SexLab");
    }
    if (deviceActive_ && (!lastDeviceSent_ || now - *lastDeviceSent_ >= tune::kOptionalRefreshMs)) {
        lastDeviceSent_ = now;
        deviceRunning_ = true;
        send_(std::string(kDeviceStream) + " location=body intensity=" +
              std::to_string(tune::kDeviceVibrationIntensity) +
              " ttl=1 tags=devious_devices label=Device vibration");
    }
}

}  // namespace sexmods
