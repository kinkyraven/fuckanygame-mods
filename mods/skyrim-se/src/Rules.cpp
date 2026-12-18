#include "Rules.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <utility>

namespace sexmods {
namespace {

    bool isElement(DamageType type) { return type >= DamageType::Burn && type <= DamageType::Poison; }

    std::size_t dotIndex(DamageType element) {
        return static_cast<std::size_t>(element) - static_cast<std::size_t>(DamageType::Burn);
    }

    std::string_view name(DamageType type) {
        switch (type) {
            case DamageType::Slash: return "slash";
            case DamageType::Pierce: return "pierce";
            case DamageType::Blunt: return "blunt";
            case DamageType::Bite: return "bite";
            case DamageType::Arrow: return "arrow";
            case DamageType::Burn: return "burn";
            case DamageType::Frost: return "frost";
            case DamageType::Shock: return "shock";
            case DamageType::Poison: return "poison";
            case DamageType::Explosion: return "explosion";
            case DamageType::Fall: return "fall";
            case DamageType::Drowning: return "drowning";
            case DamageType::Generic: break;
        }
        return "";
    }

    enum class Side { Front, Back, Neither };

    Side side(const std::optional<float>& heading) {
        if (!heading || !std::isfinite(*heading)) return Side::Neither;
        const double degrees = std::abs(*heading);
        if (degrees <= tune::kFrontDegrees) return Side::Front;
        if (degrees > tune::kBackDegrees) return Side::Back;
        return Side::Neither;
    }

}  // namespace

Rules::Rules(Clock now, Send send, Reset reset)
    : now_(std::move(now)), send_(std::move(send)), reset_(std::move(reset)) {}

bool Rules::within(const std::optional<Ms>& since, Ms window) const {
    return since && now_() >= *since && now_() - *since <= window;
}

std::optional<Ms> Rules::nextDeadline() const {
    if (!active_) return nextReset_;
    std::optional<Ms> next;
    const auto consider = [&](Ms at) {
        if (!next || at < *next) next = at;
    };
    if (lastTick_) consider(*lastTick_ + tune::kGameWatchdogMs);
    if (merge_) consider(merge_->first + tune::kMergeMs);
    for (const Dot& dot : dots_) {
        if (dot.running) consider(*dot.lastDrop + tune::kDotWindowMs);
    }
    if (scene_ && lastSceneSeen_) consider(*lastSceneSeen_ + tune::kOptionalFreshMs);
    if (lastDeviceSeen_) consider(*lastDeviceSeen_ + tune::kOptionalFreshMs);
    return next;
}

void Rules::poll() {
    const Ms now = now_();
    if (!active_) {
        // A lost UDP reset must not leave the previous values held by FAG's heartbeat.
        if (now >= nextReset_) {
            send_(kReset);
            nextReset_ = now + tune::kGameWatchdogMs;
        }
        return;
    }
    if (lastTick_ && now - *lastTick_ >= tune::kGameWatchdogMs) {
        deactivate();
        return;
    }
    if (merge_ && now - merge_->first >= tune::kMergeMs) {
        sendHit(*merge_);
        merge_.reset();
    }
    bool changed = false;
    for (auto& dot : dots_) {
        if (dot.running && now - *dot.lastDrop >= tune::kDotWindowMs) {
            dot.running = false;
            changed = true;
        }
    }
    if (lastSceneSeen_ && now - *lastSceneSeen_ >= tune::kOptionalFreshMs) {
        scene_.reset();
        lastSceneSeen_.reset();
        changed = true;
    }
    if (lastDeviceSeen_ && now - *lastDeviceSeen_ >= tune::kOptionalFreshMs) {
        lastDeviceSeen_.reset();
        changed = true;
    }
    if (changed) sendState();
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
    speed_ = 0;
    if (lastPosition_ && seconds > 0 && !tick.mounted) {
        speed_ = std::hypot(double(tick.position.x) - lastPosition_->x, double(tick.position.y) - lastPosition_->y,
                            double(tick.position.z) - lastPosition_->z) / seconds;
    }
    lastTick_ = now;
    lastPosition_ = tick.position;
    inCombat_ = tick.inCombat;
    sendState();
}

// Resend the snapshot each tick so late connections and dropped packets recover.
void Rules::sendState() {
    send_(std::format("active=1\nspeed={}\nin_combat={:d}\nburn_active={:d}\nfrost_active={:d}\n"
                      "shock_active={:d}\npoison_active={:d}\nsexlab_stage={}\nsexlab_stages={}\ndevice_vibration={:d}",
                      speed_, inCombat_, dots_[0].running, dots_[1].running, dots_[2].running, dots_[3].running,
                      scene_ ? scene_->stage : 0, scene_ ? scene_->stageCount : 0, lastDeviceSeen_.has_value()));
}

void Rules::deactivate() {
    if (active_) {
        reset_();
        nextReset_ = now_() + tune::kGameWatchdogMs;
    }
    active_ = false;
    lastHealth_.reset();
    lastMaxHealth_.reset();
    seenDamage_ = 0;
    merge_.reset();
    magic_.reset();
    lastElement_.reset();
    landed_.reset();
    dots_ = {};
    lastTick_.reset();
    lastPosition_.reset();
    speed_ = 0;
    inCombat_ = false;
    lastHeal_.reset();
    scene_.reset();
    lastSceneSeen_.reset();
    lastDeviceSeen_.reset();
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

// Match each health loss to the first available cause.
void Rules::drop(const Damage& damage) {
    if (damage.physical) {
        addHit(damage, *damage.physical, damage.attacker, false);
        return;
    }
    DamageType type = DamageType::Generic;
    Attacker attacker = damage.attacker;
    bool unexplained = false;
    if (magic_ && within(magic_->at, tune::kMagicWindowMs)) {
        type = magic_->element;
    } else if (within(landed_, tune::kFallWindowMs)) {
        type = DamageType::Fall;
        attacker = {};
    } else if (damage.underwater) {
        type = DamageType::Drowning;
        attacker = {};
    } else if (lastElement_ && recentDrop(*lastElement_)) {
        type = *lastElement_;  // damage over time outlasts the effect's arrival
    } else {
        unexplained = true;
    }

    if (isElement(type)) {
        if (!attacker.heading && magic_ && magic_->element == type) attacker = magic_->caster;
        auto& dot = dots_[dotIndex(type)];
        const bool started = !dot.running && recentDrop(type);
        dot.lastDrop = now_();
        lastElement_ = type;
        if (started) {
            dot.running = true;
            sendState();
        }
    }
    addHit(damage, {type, false, false}, attacker, unexplained);
}

// A second drop of this element within the window indicates ongoing damage.
bool Rules::recentDrop(DamageType element) const {
    const auto& last = dots_[dotIndex(element)].lastDrop;
    return last && now_() - *last < tune::kDotWindowMs;
}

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
    // All attributes of an impact share the same fraction of maximum health lost.
    const double fraction = std::min(1.0, hit.amount / hit.maxHealth);
    std::string payload = std::format("!damage={}", fraction);
    const auto add = [&](std::string_view event) { payload += std::format("\n!{}={}", event, fraction); };
    if (hit.what.type != DamageType::Generic) add(name(hit.what.type));
    const auto from = hit.what.type == DamageType::Explosion ? Side::Neither : side(hit.attacker.heading);
    if (from == Side::Front) add("front_hit");
    if (from == Side::Back) add("back_hit");
    if (hit.what.low && from != Side::Neither) add(from == Side::Front ? "groin_hit" : "butt_hit");
    if (hit.what.heavy) add("heavy_hit");
    send_(std::move(payload));
}

void Rules::magic(DamageType element, const Attacker& caster) {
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
        merge_->what.type = DamageType::Fall;
        merge_->attacker = {};
        merge_->unexplained = false;
    }
}

void Rules::jumped() {
    if (acceptingFacts()) send_("!jump");
}

void Rules::healed(std::uint32_t effect, std::uint32_t caster) {
    if (!acceptingFacts()) return;
    const Ms now = now_();
    if (lastHeal_ && lastHeal_->effect == effect && lastHeal_->caster == caster &&
        now - lastHeal_->at < tune::kHealDedupeMs) return;
    lastHeal_ = Heal{effect, caster, now};
    send_("!healing");
}

void Rules::dealtHit(bool power) {
    if (acceptingFacts()) send_(power ? "!hit_dealt\n!power_hit_dealt" : "!hit_dealt");
}

void Rules::killed() {
    if (acceptingFacts()) send_("!kill");
}

void Rules::endScene(std::uint32_t threadId) {
    if (!acceptingFacts() || !scene_ || scene_->threadId != threadId) return;
    scene_.reset();
    lastSceneSeen_.reset();
    sendState();
}

void Rules::scene(const SceneSnapshot& snapshot) {
    if (!acceptingFacts()) return;
    if (!snapshot.playerPresent || !snapshot.playing || snapshot.stageCount < 1 || snapshot.stageCount > 128 ||
        snapshot.stage < 1 || snapshot.stage > snapshot.stageCount) {
        endScene(snapshot.threadId);
        return;
    }
    const bool changed = !scene_ || scene_->stage != snapshot.stage || scene_->stageCount != snapshot.stageCount;
    scene_ = snapshot;
    lastSceneSeen_ = now_();
    if (changed) sendState();
}

void Rules::deviceVibration(const DeviceVibrationSnapshot& snapshot) {
    if (!acceptingFacts() || !snapshot.player) return;
    const bool changed = lastDeviceSeen_.has_value() != snapshot.active;
    if (snapshot.active) lastDeviceSeen_ = now_();
    else lastDeviceSeen_.reset();
    if (changed) sendState();
}

}  // namespace sexmods
