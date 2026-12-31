// Turns Skyrim's events into facts for Rules.
#include "Rules.hpp"
#include "HitDataMatch.hpp"
#include "OptionalMods.hpp"
#include "Sender.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <condition_variable>

namespace {

    using sexmods::Ms;
    using sexmods::DamageType;

    Ms NowMs() {
        return std::chrono::duration_cast<std::chrono::milliseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    }

    // Facts arrive from the game's threads and poll() from the deadline worker,
    // so every use of the rules holds this lock.
    std::mutex g_lock;
    std::condition_variable g_wake;
    sexmods::Rules g_rules{NowMs, sexmods::Send, sexmods::ResetSender};
    sexmods::HitDataMatch g_hitData;

    template <class F>
    void Fact(F&& fact) noexcept {
        try {
            std::lock_guard lock(g_lock);
            try {
                fact(g_rules);
            } catch (...) {
                g_rules.reset();
            }
        } catch (...) {
            sexmods::ResetSender();
        }
        g_wake.notify_one();
    }

    // Flushes merged hits and expired state when they fall due. The 100 ms task is too coarse for that.
    void DeadlineWorker() {
        std::unique_lock lock(g_lock);
        for (;;) {
            if (const auto next = g_rules.nextDeadline()) {
                g_wake.wait_for(lock, std::chrono::milliseconds(std::max<Ms>(0, *next - NowMs())));
            } else {
                g_wake.wait(lock);
            }
            g_rules.poll();
        }
    }

    // Permanent value plus the temporary modifier, so buffed health counts.
    float MaxHealth(RE::Actor* actor) {
        return (std::max)(1.0f, actor->AsActorValueOwner()->GetPermanentActorValue(RE::ActorValue::kHealth) +
                                  actor->GetActorValueModifier(RE::ACTOR_VALUE_MODIFIER::kTemporary,
                                                               RE::ActorValue::kHealth));
    }

    // Only actors give a direction. A trap or rune still gives its name.
    sexmods::Attacker AttackerOf(RE::TESObjectREFR* ref) {
        auto* player = RE::PlayerCharacter::GetSingleton();
        sexmods::Attacker attacker;
        if (!player || !ref || ref == player) return attacker;
        if (const char* name = ref->GetDisplayFullName()) attacker.name = name;
        if (ref->Is(RE::FormType::ActorCharacter)) {
            attacker.heading = player->GetHeadingAngle(ref->GetPosition(), false);
        }
        return attacker;
    }

    DamageType ElementOf(const RE::EffectSetting* effect) {
        if (!effect || !effect->data.flags.any(RE::EffectSetting::EffectSettingData::Flag::kHostile)) {
            return DamageType::Generic;
        }
        switch (effect->data.resistVariable) {
            case RE::ActorValue::kResistFire: return DamageType::Burn;
            case RE::ActorValue::kResistFrost: return DamageType::Frost;
            case RE::ActorValue::kResistShock: return DamageType::Shock;
            case RE::ActorValue::kPoisonResist: return DamageType::Poison;
            default: return DamageType::Generic;
        }
    }

    bool IsHealing(const RE::EffectSetting* effect) {
        using Flag = RE::EffectSetting::EffectSettingData::Flag;
        return effect && effect->data.archetype == RE::EffectSetting::Archetype::kValueModifier &&
               effect->data.primaryAV == RE::ActorValue::kHealth &&
               effect->data.flags.none(Flag::kHostile, Flag::kDetrimental);
    }

    // The spell, staff, scroll, power or shout on this caster. Weapon enchantments use the same casters.
    const RE::MagicItem* CastFrom(const RE::MagicCaster* caster) {
        using Type = RE::MagicSystem::SpellType;
        const auto* spell = caster ? caster->currentSpell : nullptr;
        if (!spell) return nullptr;
        switch (spell->GetSpellType()) {
            case Type::kSpell: case Type::kPower: case Type::kLesserPower: case Type::kVoicePower:
            case Type::kStaffEnchantment: case Type::kScroll:
                return spell;
            default:
                return nullptr;
        }
    }

    sexmods::Casting CastingOf(RE::Actor* player) {
        using Source = RE::MagicSystem::CastingSource;
        using State = RE::MagicCaster::State;
        sexmods::Casting casting;
        for (const auto source : {Source::kLeftHand, Source::kRightHand}) {
            const auto* caster = player->GetMagicCaster(source);
            const auto* spell = CastFrom(caster);
            // From the button press, through charging and holding, to the release. kNone is an idle hand
            // and the states after kUnk07 are interruptions.
            if (!spell || caster->state.get() == State::kNone || caster->state.get() > State::kUnk07) continue;
            casting.any = true;
            for (const auto* effect : spell->effects) {
                if (!effect) continue;
                const auto element = ElementOf(effect->baseEffect);
                casting.fire |= element == DamageType::Burn;
                casting.frost |= element == DamageType::Frost;
                casting.shock |= element == DamageType::Shock;
                casting.healing |= IsHealing(effect->baseEffect);
            }
        }
        return casting;
    }

    // Mods add whips and canes as swords or maces, so only the name tells them apart.
    bool IsWhip(const RE::TESObjectWEAP* weapon) {
        std::string name = weapon->GetName();
        std::ranges::transform(name, name.begin(), [](unsigned char letter) { return char(std::tolower(letter)); });
        return std::ranges::any_of(std::array{"whip"sv, "riding crop"sv, "flogger"sv, "paddle"sv},
                                   [&](std::string_view word) { return name.contains(word); }) ||
               name == "cane" || name.ends_with(" cane") || name.starts_with("cane ");
    }

    DamageType DamageTypeOf(const RE::HitData& hit, RE::Actor* aggressor) {
        using Flag = RE::HitData::Flag;
        if (hit.flags.any(Flag::kExplosion)) return DamageType::Explosion;
        if (hit.flags.any(Flag::kBash)) return DamageType::Blunt;
        const auto* weapon = hit.weapon;
        if (!weapon || weapon->IsHandToHandMelee()) {
            if (!aggressor) return DamageType::Generic;
            return aggressor->HasKeywordString("ActorTypeNPC") ? DamageType::Blunt : DamageType::Bite;
        }
        if (IsWhip(weapon)) return DamageType::Whip;
        switch (weapon->GetWeaponType()) {
            case RE::WEAPON_TYPE::kOneHandSword:
            case RE::WEAPON_TYPE::kOneHandAxe:
            case RE::WEAPON_TYPE::kTwoHandSword:
                return DamageType::Slash;
            case RE::WEAPON_TYPE::kOneHandDagger:
                return DamageType::Pierce;
            case RE::WEAPON_TYPE::kOneHandMace:
                return DamageType::Blunt;
            case RE::WEAPON_TYPE::kTwoHandAxe:  // battleaxes and warhammers share it
                return weapon->HasKeywordString("WeapTypeWarhammer") ? DamageType::Blunt : DamageType::Slash;
            case RE::WEAPON_TYPE::kBow:
            case RE::WEAPON_TYPE::kCrossbow:
                return DamageType::Arrow;
            default:
                return DamageType::Generic;
        }
    }

    struct Nearest {
        const RE::NiAVObject* bone = nullptr;
        float distance = sexmods::tune::kLowHitRadius;
    };

    void FindNearestBone(RE::NiAVObject* object, const RE::NiPoint3& position, Nearest& nearest) {
        if (!object) return;
        if (std::string_view(object->name).starts_with("NPC ")) {
            const float distance = object->world.translate.GetDistance(position);
            if (distance < nearest.distance) nearest = {object, distance};
        }
        if (auto* node = object->AsNode()) {
            for (const auto& child : node->GetChildren()) FindNearestBone(child.get(), position, nearest);
        }
    }

    // A low hit is one whose nearest bone is the pelvis (PLAN.md 5.4). The debug line is the calibration data.
    bool IsLowHit(RE::Actor* player, const RE::NiPoint3& position) {
        Nearest nearest;
        FindNearestBone(player->Get3D(false), position, nearest);
        const std::string_view bone = nearest.bone ? std::string_view(nearest.bone->name) : "none"sv;
        SKSE::log::debug("hit position: nearest bone {} at {:.1f}", bone, nearest.distance);
        return bone == "NPC Pelvis [Pelv]" || bone == "NPC GenitalsBase [GenBase]";
    }

    // The player lost health. a_damage is negative.
    void OnHealthDamage(RE::Actor* player, RE::Actor* attacker, float a_damage) {
        if (!player || !std::isfinite(a_damage) || a_damage >= 0) return;
        Fact([&](sexmods::Rules& rules) {
            sexmods::Damage damage;
            damage.amount = -a_damage;
            damage.maxHealth = MaxHealth(player);
            damage.attacker = AttackerOf(attacker);
            damage.underwater = player->AsActorState()->IsSwimming();

            const auto* process = player->GetMiddleHighProcess();
            const auto* hit = process ? process->lastHitData : nullptr;
            if (hit && g_hitData.take(damage.amount, {
                    reinterpret_cast<std::uintptr_t>(hit), hit->totalDamage,
                    {hit->hitPosition.x, hit->hitPosition.y, hit->hitPosition.z}, hit->aggressor.native_handle()})) {
                const auto aggressor = hit->aggressor.get();
                const auto source = hit->sourceRef.get();
                if (aggressor) {
                    damage.attacker = AttackerOf(aggressor.get());
                } else if (source) {
                    damage.attacker = AttackerOf(source.get());
                }
                using Flag = RE::HitData::Flag;
                damage.physical = sexmods::Physical{
                    DamageTypeOf(*hit, aggressor.get()), IsLowHit(player, hit->hitPosition),
                    hit->flags.any(Flag::kCritical, Flag::kSneakAttack, Flag::kPowerAttack),
                    hit->flags.any(Flag::kCritical)};
            }
            SKSE::log::debug("health -{:.2f} of {:.0f}, last hit {:.2f}, physical {}, attacker {}", damage.amount,
                             damage.maxHealth, hit ? hit->totalDamage : 0.0f, damage.physical.has_value(),
                             damage.attacker.name);
            rules.damage(damage);
        });
    }

    // Actor::HandleHealthDamage, vfunc 0x104 on SE and AE, in PlayerCharacter's vtable.
    struct HealthDamageHook {
        static void thunk(RE::Actor* a_this, RE::Actor* a_attacker, float a_damage) {
            OnHealthDamage(a_this, a_attacker, a_damage);
            original(a_this, a_attacker, a_damage);
        }

        static void Install() {
            REL::Relocation<std::uintptr_t> vtable{RE::VTABLE_PlayerCharacter[0]};
            original = vtable.write_vfunc(0x104, thunk);
        }

        static inline REL::Relocation<decltype(thunk)> original;
    };

    // One object sinks every event. The script and kill sources are registered
    // once, the animation graph again whenever the player's 3D changes.
    class Sinks :
        public RE::BSTEventSink<RE::TESHitEvent>,
        public RE::BSTEventSink<RE::TESMagicEffectApplyEvent>,
        public RE::BSTEventSink<RE::TESSpellCastEvent>,
        public RE::BSTEventSink<RE::ActorKill::Event>,
        public RE::BSTEventSink<RE::BSAnimationGraphEvent> {
    public:
        using Control = RE::BSEventNotifyControl;

        // Spells that hit the player, and hits the player deals.
        Control ProcessEvent(const RE::TESHitEvent* event, RE::BSTEventSource<RE::TESHitEvent>*) override {
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (!event || !event->target) return Control::kContinue;
            if (event->target.get() == player) {
                if (const auto* spell = RE::TESForm::LookupByID<RE::MagicItem>(event->source)) {
                    for (const auto* effect : spell->effects) {
                        if (effect) Magic(ElementOf(effect->baseEffect), event->cause.get());
                    }
                }
            } else if (event->cause.get() == player && event->target->Is(RE::FormType::ActorCharacter)) {
                const bool power = event->flags.any(RE::TESHitEvent::Flag::kPowerAttack);
                Fact([&](sexmods::Rules& rules) { rules.dealtHit(power); });
            }
            return Control::kContinue;
        }

        // Elements and healing applied to the player.
        Control ProcessEvent(const RE::TESMagicEffectApplyEvent* event,
                             RE::BSTEventSource<RE::TESMagicEffectApplyEvent>*) override {
            if (!event || event->target.get() != RE::PlayerCharacter::GetSingleton()) return Control::kContinue;
            const auto* effect = RE::TESForm::LookupByID<RE::EffectSetting>(event->magicEffect);
            if (!effect) return Control::kContinue;
            Magic(ElementOf(effect), event->caster.get());
            if (sexmods::IsDeviceShock(event->magicEffect)) {
                Fact([](sexmods::Rules& rules) { rules.deviceShock(); });
            }
            if (IsHealing(effect)) {
                Fact([&](sexmods::Rules& rules) {
                    rules.healed(event->magicEffect, event->caster ? event->caster->GetFormID() : 0);
                });
            }
            return Control::kContinue;
        }

        // Sent once as a spell goes off. Scripts and perks cast through the instant caster, which is left out.
        Control ProcessEvent(const RE::TESSpellCastEvent* event, RE::BSTEventSource<RE::TESSpellCastEvent>*) override {
            using Source = RE::MagicSystem::CastingSource;
            auto* player = RE::PlayerCharacter::GetSingleton();
            if (!event || !player || event->object.get() != player) return Control::kContinue;
            for (const auto source : {Source::kLeftHand, Source::kRightHand, Source::kOther}) {
                const auto* spell = CastFrom(player->GetMagicCaster(source));
                if (!spell || spell->GetFormID() != event->spell) continue;
                Fact([](sexmods::Rules& rules) { rules.cast(); });
                break;
            }
            return Control::kContinue;
        }

        Control ProcessEvent(const RE::ActorKill::Event* event, RE::BSTEventSource<RE::ActorKill::Event>*) override {
            if (event && event->killer == RE::PlayerCharacter::GetSingleton()) {
                Fact([](sexmods::Rules& rules) { rules.killed(); });
            }
            return Control::kContinue;
        }

        Control ProcessEvent(const RE::BSAnimationGraphEvent* event,
                             RE::BSTEventSource<RE::BSAnimationGraphEvent>*) override {
            if (!event) return Control::kContinue;
            const std::string_view tag = event->tag;
            if (tag == "JumpUp") {
                Fact([](sexmods::Rules& rules) { rules.jumped(); });
            } else if (tag.starts_with("JumpLand")) {
                Fact([](sexmods::Rules& rules) { rules.landed(); });
            }
            return Control::kContinue;
        }

    private:
        static void Magic(DamageType element, RE::TESObjectREFR* caster) {
            if (element == DamageType::Generic) return;
            Fact([&](sexmods::Rules& rules) { rules.magic(element, AttackerOf(caster)); });
        }
    };

    Sinks g_sinks;
    const RE::NiAVObject* g_playerModel = nullptr;  // main thread only
    sexmods::ThrustTracker g_gait;                  // main thread only
    std::atomic<Ms> g_tickMs = sexmods::tune::kTickMs;

    // The game seats the rider on SaddleBone, so its distance from the mount's feet is the bounce.
    sexmods::Thrust GaitOf(const RE::Actor* mount, Ms now) {
        auto* model = mount ? mount->Get3D(false) : nullptr;
        const auto* saddle = model ? model->GetObjectByName("SaddleBone") : nullptr;
        if (!saddle) {
            g_gait.reset();
            return {};
        }
        return g_gait.sample(saddle->world.translate.GetDistance(model->world.translate), now);
    }

    // Runs on the main thread. Gating follows SkyrimOpenshock's Sample().
    void Sample() {
        auto* player = RE::PlayerCharacter::GetSingleton();
        auto* ui = RE::UI::GetSingleton();
        sexmods::Tick tick;
        if (player && ui && !ui->GameIsPaused() && !ui->IsMenuOpen(RE::MainMenu::MENU_NAME) &&
            !ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME)) {
            tick.health = player->AsActorValueOwner()->GetActorValue(RE::ActorValue::kHealth);
            tick.active = !player->IsDead() && tick.health > 0;
        }
        if (tick.active) {
            RE::NiPointer<RE::Actor> mount;
            tick.mounted = player->IsOnMount() && player->GetMount(mount) && mount;
            // Climbing on and off moves the player, not the horse.
            const auto position = tick.mounted ? mount->GetPosition() : player->GetPosition();
            tick.maxHealth = MaxHealth(player);
            tick.position = {position.x, position.y, position.z};
            tick.inCombat = player->IsInCombat();
            tick.underwater = player->AsActorState()->IsSwimming();
            tick.gait = GaitOf(tick.mounted ? mount.get() : nullptr, NowMs());
            tick.casting = CastingOf(player);

            // A race change, werewolf or vampire lord form builds new 3D with a new animation graph.
            if (const auto* model = player->Get3D(false); model != g_playerModel) {
                g_playerModel = model;
                player->AddAnimationGraphEventSink(&g_sinks);
            }
            const auto optional = sexmods::SampleOptionalMods(player, NowMs());
            tick.scene = optional.scene;
            tick.devices = optional.devices;
            tick.arousal = optional.arousal;
        }
        g_tickMs = tick.scene || tick.mounted ? sexmods::tune::kMotionTickMs : sexmods::tune::kTickMs;
        Fact([&](sexmods::Rules& rules) { rules.tick(tick); });
    }

    // Asks for the next sample only after the last one ran, so a stalled main
    // thread (a loading screen) never builds up a queue of them.
    void Ticker() {
        static std::atomic_flag sampled;
        for (;;) {
            std::this_thread::sleep_for(std::chrono::milliseconds(g_tickMs));
            sampled.clear();
            SKSE::GetTaskInterface()->AddTask([] {
                Sample();
                sampled.test_and_set();
                sampled.notify_one();
            });
            sampled.wait(false);
        }
    }

    void OnMessage(SKSE::MessagingInterface::Message* message) {
        switch (message->type) {
            case SKSE::MessagingInterface::kDataLoaded: {
                sexmods::StartSender();
                auto* scripts = RE::ScriptEventSourceHolder::GetSingleton();
                scripts->AddEventSink<RE::TESHitEvent>(&g_sinks);
                scripts->AddEventSink<RE::TESMagicEffectApplyEvent>(&g_sinks);
                scripts->AddEventSink<RE::TESSpellCastEvent>(&g_sinks);
                RE::ActorKill::GetEventSource()->AddEventSink(
                    static_cast<RE::BSTEventSink<RE::ActorKill::Event>*>(&g_sinks));
                sexmods::InstallOptionalMods({
                    [] { Fact([](sexmods::Rules& rules) { rules.orgasm(); }); },
                    [] { Fact([](sexmods::Rules& rules) { rules.edge(); }); },
                });
                std::thread(DeadlineWorker).detach();
                std::thread(Ticker).detach();
                break;
            }
            case SKSE::MessagingInterface::kPreLoadGame:
            case SKSE::MessagingInterface::kPostLoadGame:
            case SKSE::MessagingInterface::kNewGame:
                sexmods::ResetOptionalMods();
                g_playerModel = nullptr;
                g_gait.reset();
                Fact([](sexmods::Rules& rules) {
                    rules.reset();
                    g_hitData.reset();
                });
                break;
            default:
                break;
        }
    }

}  // namespace

SKSEPluginLoad(const SKSE::LoadInterface* skse) {
    // Set SEXMODS_DEBUG to log the calibration data (PLAN.md 12.2).
    const bool debug = std::getenv("SEXMODS_DEBUG") != nullptr;
    SKSE::Init(skse, {.logLevel = debug ? spdlog::level::debug : spdlog::level::info});
    SKSE::log::info("SexMods on game {}", REL::Module::get().version().string("."sv));

    const auto* messages = SKSE::GetMessagingInterface();
    if (!messages || !SKSE::GetTaskInterface() || !messages->RegisterListener(OnMessage)) return false;
    // Installing the hook is the final load step. Nothing after it can reject
    // the plugin and leave a game vtable pointing into an unloaded DLL.
    HealthDamageHook::Install();
    return true;
}
