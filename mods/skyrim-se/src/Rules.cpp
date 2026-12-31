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
            case DamageType::Whip: return "whip";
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

Ms Rules::watchdog() const {
    return scene_ ? tune::kSceneWatchdogMs : tune::kGameWatchdogMs;
}

std::optional<Ms> Rules::nextDeadline() const {
    if (!active_) return nextReset_;
    std::optional<Ms> next;
    const auto consider = [&](Ms at) {
        if (!next || at < *next) next = at;
    };
    if (lastTick_) consider(*lastTick_ + watchdog());
    if (merge_) consider(merge_->first + tune::kMergeMs);
    for (const Dot& dot : dots_) {
        if (dot.running) consider(*dot.lastDrop + tune::kDotWindowMs);
    }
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
    if (lastTick_ && now - *lastTick_ >= watchdog()) {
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
    if (!speedFrom_ || tick.scene || tick.mounted != mounted_) {
        // SexLab moves the player into place, which is not walking. Mounting switches to the mount's position.
        speed_ = 0;
        speedFrom_ = {now, tick.position};
    } else if (now - speedFrom_->at >= tune::kTickMs) {
        // Measured over a full tick, because one frame more or less skews the shorter riding ticks.
        const Vec3& from = speedFrom_->position;
        speed_ = std::hypot(double(tick.position.x) - from.x, double(tick.position.y) - from.y,
                            double(tick.position.z) - from.z) * 1000 / double(now - speedFrom_->at);
        speedFrom_ = {now, tick.position};
    }
    lastTick_ = now;
    mounted_ = tick.mounted;
    gait_ = tick.gait;
    casting_ = tick.casting;
    arousal_ = tick.arousal;
    inCombat_ = tick.inCombat;
    devices_ = tick.devices;
    const bool came = tick.scene && scene_ && tick.scene->threadId == scene_->threadId &&
                      tick.scene->orgasms > scene_->orgasms;
    scene_ = tick.scene;
    sendState();
    if (came) orgasm();
}

// Resend the snapshot each tick so late connections and dropped packets recover.
void Rules::sendState() {
    const SceneSnapshot scene = scene_.value_or(SceneSnapshot{});
    const Contacts& contacts = scene.contacts;
    std::string values = "active=1";
    const auto add = [&](std::string_view name, auto value) { values += std::format("\n{}={}", name, +value); };
    const auto round = [](double value) { return std::round(value * 100) / 100; };
    add("speed", mounted_ ? 0 : speed_);
    add("in_combat", inCombat_);
    add("burn_active", dots_[0].running);
    add("frost_active", dots_[1].running);
    add("shock_active", dots_[2].running);
    add("poison_active", dots_[3].running);
    add("sexlab_stage", std::clamp(scene.stage, 0, 128));
    add("sexlab_stages", std::clamp(scene.stageCount, 0, 128));
    add("device_vibration", devices_.vibration > 0);
    add("vibration_strength", round(devices_.vibration * 100));
    add("plug_vaginal", devices_.plugVaginal);
    add("plug_anal", devices_.plugAnal);
    add("piercings", devices_.piercings);
    add("sex", scene_.has_value());
    add("victim", scene.victim);
    add("enjoyment", scene.enjoyment);
    add("vaginal", contacts.vaginal);
    add("anal", contacts.anal);
    add("penetrated", contacts.penetrated());
    add("oral", contacts.oral);
    add("penis", contacts.penis());
    add("penis_vaginal", contacts.penisVaginal);
    add("penis_anal", contacts.penisAnal);
    add("penis_oral", contacts.penisOral);
    add("penis_hand", contacts.penisHand);
    add("licked", contacts.licked);
    add("fingered", contacts.fingered);
    add("grinding", contacts.grinding);
    add("thrust_depth", round(scene.thrust.depth));
    add("thrust_rate", round(scene.thrust.rate));
    add("thrust_tempo", round(scene.thrust.tempo));
    add("hit_back", hitBack_);
    add("arousal", std::clamp(arousal_, 0, 100));
    add("casting", casting_.any);
    add("casting_fire", casting_.fire);
    add("casting_frost", casting_.frost);
    add("casting_shock", casting_.shock);
    add("casting_healing", casting_.healing);
    // A horse that stands still sends nothing, however much it moves its head.
    const bool riding = mounted_ && speed_ >= tune::kRidingSpeed;
    const Thrust gait = riding ? gait_ : Thrust{};
    add("riding", riding);
    add("ride_speed", riding ? round(speed_) : 0);
    add("ride_bounce", round(gait.depth));
    add("ride_tempo", round(gait.tempo));
    send_(std::move(values));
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
    speedFrom_.reset();
    speed_ = 0;
    mounted_ = false;
    gait_ = {};
    casting_ = {};
    arousal_ = 0;
    inCombat_ = false;
    lastHeal_.reset();
    scene_.reset();
    devices_ = {};
    hitBack_ = false;
    lastOrgasm_.reset();
    lastDeviceShock_.reset();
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
    const auto from = hit.what.type == DamageType::Explosion ? Side::Neither : side(hit.attacker.heading);
    // Sent ahead of the events so a route can place this hit.
    hitBack_ = from == Side::Back;
    std::string payload = std::format("hit_back={:d}\n!damage={}", hitBack_, fraction);
    const auto add = [&](std::string_view event) { payload += std::format("\n!{}={}", event, fraction); };
    if (hit.what.type != DamageType::Generic) add(name(hit.what.type));
    if (from == Side::Front) add("front_hit");
    if (from == Side::Back) add("back_hit");
    if (hit.what.low && from != Side::Neither) add(from == Side::Front ? "groin_hit" : "butt_hit");
    if (hit.what.heavy) add("heavy_hit");
    if (hit.what.crit) add("crit");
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

void Rules::orgasm() {
    if (!acceptingFacts() || within(lastOrgasm_, tune::kOrgasmDedupeMs)) return;
    lastOrgasm_ = now_();
    send_("!orgasm");
}

void Rules::edge() {
    if (acceptingFacts()) send_("!edge");
}

void Rules::deviceShock() {
    if (!acceptingFacts() || within(lastDeviceShock_, tune::kDeviceShockDedupeMs)) return;
    lastDeviceShock_ = now_();
    send_("!device_shock");
}

void Rules::cast() {
    if (acceptingFacts()) send_("!cast");
}

}  // namespace sexmods
