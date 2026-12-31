#include "OptionalMods.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <format>
#include <limits>
#include <mutex>

#undef GetObject

namespace sexmods {
namespace {

using Object = RE::BSTSmartPointer<RE::BSScript::Object>;
using Variable = RE::BSScript::Variable;
using VM = RE::BSScript::Internal::VirtualMachine;

// ---- Reading Papyrus scripts ----

Object BoundScript(VM* vm, RE::TESForm* form, const char* name) {
    Object object;
    auto* policy = form ? vm->GetObjectHandlePolicy() : nullptr;
    if (!policy) return object;
    const auto handle = policy->GetHandleForObject(form->GetFormType(), form);
    if (!policy->IsHandleObjectAvailable(handle) || !vm->FindBoundObject(handle, name, object) ||
        !object || !object->IsValid() || !object->IsInitialized()) return {};
    return object;
}

// A script variable, or an auto property. Properties with their own getter cannot be read this way.
Variable Field(VM* vm, Object object, const char* name) {
    Variable value;
    if (!object) return value;
    if (const auto* variable = object->GetVariable(name)) return *variable;
    // The variable the compiler makes for an auto property, found on parent scripts too.
    if (const auto* variable = object->GetVariable(std::format("::{}_var", name))) return *variable;
    if (!vm->GetPropertyValue(object, name, value)) return {};
    return value;
}

Object ObjectField(VM* vm, const Object& object, const char* name) {
    const auto value = Field(vm, object, name);
    return value.IsObject() ? value.GetObject() : Object{};
}

int IntegerField(VM* vm, const Object& object, const char* name, int fallback = 0) {
    const auto value = Field(vm, object, name);
    return value.IsInt() ? value.GetSInt() : fallback;
}

bool BoolField(VM* vm, const Object& object, const char* name) {
    const auto value = Field(vm, object, name);
    return value.IsBool() && value.GetBool();
}

// A copy of an array's entries, empty when it is None.
std::vector<Variable> ArrayField(VM* vm, const Object& object, const char* name) {
    std::vector<Variable> entries;
    const auto value = Field(vm, object, name);
    if (!value.IsArray()) return entries;
    if (const auto array = value.GetArray(); array && array->size() <= 128) {
        for (const auto& entry : *array) entries.emplace_back(entry);
    }
    return entries;
}

template <class T>
T* FormOf(VM* vm, const Object& object, RE::FormType type) {
    auto* policy = object ? vm->GetObjectHandlePolicy() : nullptr;
    if (!policy || !policy->HandleIsType(type, object->GetHandle())) return nullptr;
    auto* form = policy->GetObjectForHandle(type, object->GetHandle());
    return form ? form->As<T>() : nullptr;
}

RE::Actor* ActorOf(VM* vm, const Variable& value) {
    return value.IsObject() ? FormOf<RE::Actor>(vm, value.GetObject(), RE::FormType::ActorCharacter) : nullptr;
}

RE::TESQuest* Quest(RE::FormID id, std::string_view plugin) {
    auto* data = RE::TESDataHandler::GetSingleton();
    return data ? data->LookupForm<RE::TESQuest>(id, plugin) : nullptr;
}

// ---- SexLab P+ contact detection ----

// P+ measures who touches what. The answer comes back on a script thread.
struct Measured {
    std::mutex lock;
    std::uint64_t scene = 0;  // raised for each new scene, so late answers are dropped
    std::optional<Ms> asked;
    std::optional<Contacts> fresh;
};
Measured g_measured;

class ContactsAnswer final : public RE::BSScript::IStackCallbackFunctor {
public:
    ContactsAnswer(std::uint64_t scene, bool hasPenis) : scene_(scene), hasPenis_(hasPenis) {}

    void operator()(Variable result) override {
        Contacts contacts;
        if (result.IsArray()) {
            if (const auto types = result.GetArray()) {
                for (const auto& entry : *types) {
                    const Variable type = entry;
                    if (type.IsInt()) addInteraction(contacts, type.GetSInt(), hasPenis_);
                }
            }
        }
        std::lock_guard lock(g_measured.lock);
        if (scene_ != g_measured.scene) return;
        g_measured.asked.reset();
        g_measured.fresh = contacts;
    }

    void SetObject(const Object&) override {}

private:
    std::uint64_t scene_;
    bool hasPenis_;
};

// Returns the newest answer once and asks again. A lost answer is retried after a second.
std::optional<Contacts> MeasuredContacts(VM* vm, Object controller, RE::PlayerCharacter* player, bool hasPenis, Ms now) {
    std::optional<Contacts> fresh;
    std::uint64_t scene;
    {
        std::lock_guard lock(g_measured.lock);
        fresh = std::exchange(g_measured.fresh, std::nullopt);
        if (g_measured.asked && now - *g_measured.asked < 1000) return fresh;
        g_measured.asked = now;
        scene = g_measured.scene;
    }
    RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> answer{new ContactsAnswer(scene, hasPenis)};
    auto* arguments = RE::MakeFunctionArguments(static_cast<RE::Actor*>(player), static_cast<RE::Actor*>(nullptr));
    vm->DispatchMethodCall(controller, "GetActiveInterTypesImpl", arguments, answer);
    return fresh;
}

// ---- SexLab scenes. Main thread only. ----

struct Tracking {
    std::uint32_t thread = 0;
    int stage = 0;
    ContactHold contacts;
    int hole = 0;  // above zero is vaginal, below is anal
    ThrustPair pair = ThrustPair::None;
    RE::FormID partner = 0;
    std::array<ThrustTracker, 2> trackers;  // the second follows the other hand
};
std::optional<Tracking> g_tracking;

struct Scene {
    Object controller;
    bool plus = false;
    std::vector<RE::Actor*> actors;
    std::size_t playerIndex = 0;
};

std::optional<Scene> FindScene(VM* vm, RE::PlayerCharacter* player) {
    const auto framework = BoundScript(vm, Quest(0xD62, "SexLab.esm"), "SexLabFramework");
    const auto slots = ObjectField(vm, framework, "ThreadSlots");
    if (!slots) return {};
    auto threads = ArrayField(vm, slots, "Slots");
    if (threads.empty()) threads = ArrayField(vm, slots, "Threads");  // P+
    for (const auto& thread : threads) {
        if (!thread.IsObject()) continue;
        Scene scene{.controller = thread.GetObject()};
        if (!scene.controller || !scene.controller->IsValid()) continue;
        const RE::BSFixedString state = scene.controller->currentState;
        // Classic SexLab passes through Advancing between stages and Refresh when the animation changes.
        if (state != "Animating" && state != "Advancing" && state != "Refresh") continue;
        scene.plus = scene.controller->GetVariable("_Positions") != nullptr;
        for (const auto& position : ArrayField(vm, scene.controller, scene.plus ? "_Positions" : "Positions")) {
            if (auto* actor = ActorOf(vm, position)) scene.actors.push_back(actor);
        }
        const auto found = std::ranges::find(scene.actors, static_cast<RE::Actor*>(player));
        if (found == scene.actors.end()) continue;
        scene.playerIndex = std::size_t(found - scene.actors.begin());
        return scene;
    }
    return {};
}

RE::NiPoint3 BonePosition(RE::NiAVObject* model, const char* bone) {
    auto* node = model->GetObjectByName(bone);
    return (node ? node : model)->world.translate;  // creatures name their bones differently
}

// When an animation is tagged both vaginal and anal, the tip of the penis shows which one it is.
// The answer builds up over a second, so one odd frame cannot flip it.
void TellHolesApart(bool& vaginal, bool& anal, RE::NiAVObject* receiver, RE::NiAVObject* giver, int& hole) {
    if (!vaginal || !anal || !receiver || !giver) return;
    const auto* vagina = receiver->GetObjectByName("VaginaDeep1");
    const auto* anus = receiver->GetObjectByName("NPC Anus Deep1");
    const auto* penis = giver->GetObjectByName("NPC Genitals06 [Gen06]");
    if (!vagina || !anus || !penis) return;
    const auto& tip = penis->world.translate;
    const bool nearVagina = tip.GetDistance(vagina->world.translate) < tip.GetDistance(anus->world.translate);
    hole = std::clamp(hole + (nearVagina ? 1 : -1), -30, 30);
    vaginal = hole >= 0;
    anal = hole < 0;
}

Thrust FollowThrust(Tracking& tracking, const Contacts& contacts, bool newStage, const Scene& scene,
                    RE::PlayerCharacter* player, Ms now) {
    // Contact can come and go within a stroke. Keep following the same bones meanwhile.
    const auto touching = thrustPair(contacts, scene.actors.size() == 1);
    const auto pair = touching == ThrustPair::None ? tracking.pair : touching;
    auto* self = player->Get3D(false);
    if (pair == ThrustPair::None || !self) return {};
    const auto restart = [&] {
        for (auto& tracker : tracking.trackers) tracker.reset();
    };
    const bool changed = std::exchange(tracking.pair, pair) != pair;
    if (changed) restart();
    const auto pelvis = BonePosition(self, "NPC Pelvis [Pelv]");

    // Stay with the partner who was nearest when the stage began.
    RE::NiAVObject* partner = self;
    if (pair != ThrustPair::OwnHands) {
        partner = nullptr;
        RE::FormID chosen = 0;
        float nearest = (std::numeric_limits<float>::max)();
        for (auto* actor : scene.actors) {
            auto* model = actor == player ? nullptr : actor->Get3D(false);
            if (!model) continue;
            const float distance = pelvis.GetDistance(BonePosition(model, "NPC Pelvis [Pelv]"));
            const bool keep = !changed && !newStage && actor->GetFormID() == tracking.partner;
            if (!keep && distance >= nearest) continue;
            partner = model;
            chosen = actor->GetFormID();
            nearest = distance;
            if (keep) break;
        }
        if (std::exchange(tracking.partner, chosen) != chosen) restart();
        if (!partner) return {};
    }

    const auto follow = [&](std::size_t tracker, const RE::NiPoint3& from, const char* bone) {
        return tracking.trackers[tracker].sample(from.GetDistance(BonePosition(partner, bone)), now);
    };
    Thrust thrust;
    switch (pair) {
        case ThrustPair::Hips: thrust = follow(0, pelvis, "NPC Pelvis [Pelv]"); break;
        case ThrustPair::PartnerHead: thrust = follow(0, pelvis, "NPC Head [Head]"); break;
        case ThrustPair::PlayerHead: thrust = follow(0, BonePosition(self, "NPC Head [Head]"), "NPC Pelvis [Pelv]"); break;
        default: {
            // Whichever hand moves further is the one doing the work.
            const auto left = follow(0, pelvis, "NPC L Hand [LHnd]");
            const auto right = follow(1, pelvis, "NPC R Hand [RHnd]");
            thrust = left.travel > right.travel ? left : right;
        }
    }
    return touching == ThrustPair::None ? Thrust{} : thrust;
}

std::optional<SceneSnapshot> ReadScene(VM* vm, RE::PlayerCharacter* player, Ms now) {
    const auto scene = FindScene(vm, player);
    if (!scene) {
        g_tracking.reset();
        return {};
    }
    const auto& controller = scene->controller;
    SceneSnapshot snapshot;
    snapshot.threadId = std::uint32_t(IntegerField(vm, controller, "thread_id"));

    SceneRole role{.solo = scene->actors.size() == 1};
    bool hasPenis = false;
    for (const auto& entry : ArrayField(vm, controller, "ActorAlias")) {
        const auto alias = entry.IsObject() ? entry.GetObject() : Object{};
        const auto* actor = alias ? ActorOf(vm, Field(vm, alias, scene->plus ? "_ActorRef" : "ActorRef")) : nullptr;
        if (!actor) continue;
        const int sex = scene->plus ? IntegerField(vm, alias, "_sex") : BoolField(vm, alias, "IsFemale");
        const bool female = sex == 1 || sex == 4;  // P+: 0 male, 1 female, 2 futa, 3 and 4 male and female creatures
        role.anyFemale |= female;
        if (actor != player) continue;
        role.female = female;
        hasPenis = !female;
        snapshot.victim = BoolField(vm, alias, scene->plus ? "_victim" : "IsVictim");
        snapshot.enjoyment = std::clamp(IntegerField(vm, alias, scene->plus ? "_FullEnjoyment" : "FullEnjoyment"), 0, 100);
        snapshot.orgasms = IntegerField(vm, alias, scene->plus ? "_OrgasmCount" : "Orgasms");
    }

    std::vector<Variable> tags;
    if (scene->plus) {
        snapshot.stage = int(ArrayField(vm, controller, "_StageHistory").size());
        tags = ArrayField(vm, controller, "_ThreadTags");
        role.receives = role.female || (!role.anyFemale && scene->playerIndex == 0);
    } else {
        const auto animation = ObjectField(vm, controller, "Animation");
        snapshot.stage = IntegerField(vm, controller, "Stage");
        snapshot.stageCount = IntegerField(vm, animation, "Stages");
        tags = ArrayField(vm, animation, "Tags");
        // The animation says which positions were made for a woman, whoever fills them.
        const auto genders = ArrayField(vm, animation, "Positions");
        const auto isFemale = [](const Variable& gender) { return gender.IsInt() && gender.GetSInt() == 1; };
        role.receives = std::ranges::any_of(genders, isFemale)
                            ? scene->playerIndex < genders.size() && isFemale(genders[scene->playerIndex])
                            : scene->playerIndex == 0;
    }

    if (!g_tracking || g_tracking->thread != snapshot.threadId) {
        g_tracking = Tracking{.thread = snapshot.threadId};
        std::lock_guard lock(g_measured.lock);
        ++g_measured.scene;
        g_measured.asked.reset();
        g_measured.fresh.reset();
    }
    const bool newStage = std::exchange(g_tracking->stage, snapshot.stage) != snapshot.stage;
    if (newStage) g_tracking->hole = 0;

    if (scene->plus) {
        if (const auto fresh = MeasuredContacts(vm, controller, player, hasPenis, now)) {
            g_tracking->contacts.add(*fresh, now);
        }
    }
    if (g_tracking->contacts.measured()) {
        snapshot.contacts = g_tracking->contacts.current(now);
    } else {
        // Classic SexLab, or P+ until its physics first reports a contact.
        snapshot.contacts = contactsFromTags(role, [&](std::string_view name) {
            return std::ranges::any_of(tags, [&](const Variable& tag) { return tag.IsString() && RE::BSFixedString(tag.GetString()) == name; });
        });
        if (scene->actors.size() == 2) {
            auto* self = player->Get3D(false);
            auto* partner = scene->actors[1 - scene->playerIndex]->Get3D(false);
            auto& contacts = snapshot.contacts;
            TellHolesApart(contacts.vaginal, contacts.anal, self, partner, g_tracking->hole);
            TellHolesApart(contacts.penisVaginal, contacts.penisAnal, partner, self, g_tracking->hole);
        }
    }
    snapshot.thrust = FollowThrust(*g_tracking, snapshot.contacts, newStage, *scene, player, now);
    return snapshot;
}

// ---- Devious Devices ----

OptionalModCallbacks g_callbacks;
std::atomic<float> g_vibrationStrength = 0;  // as sent by DD: 1 to 5, multiplied for the devices worn
float g_vibrators = 0;     // that multiplier. Main thread only, as are the next three.
bool g_wasStill = false;   // seen not vibrating since the save loaded
std::array<std::atomic<RE::FormID>, 4> g_shockEffects;
Devices g_worn;
std::optional<Ms> g_wornAt;

void ReadWornDevices(RE::PlayerCharacter* player) {
    g_worn = {};
    bool nipples = false, clit = false, blindfold = false;
    for (const auto& [item, entry] : player->GetInventory([](RE::TESBoundObject& object) { return object.IsArmor(); })) {
        if (!entry.second || !entry.second->IsWorn()) continue;
        const auto* armor = item->As<RE::TESObjectARMO>();
        if (!armor) continue;
        g_worn.plugVaginal |= armor->HasKeywordString("zad_DeviousPlugVaginal");
        g_worn.plugAnal |= armor->HasKeywordString("zad_DeviousPlugAnal");
        nipples |= armor->HasKeywordString("zad_DeviousPiercingsNipple");
        clit |= armor->HasKeywordString("zad_DeviousPiercingsVaginal");
        blindfold |= armor->HasKeywordString("zad_DeviousBlindfold");
    }
    g_worn.piercings = nipples || clit;
    // From VibrateEffectV2 in zadLibs. Dividing by it gives back DD's own strength.
    g_vibrators = (0.7f * g_worn.plugVaginal + 0.3f * g_worn.plugAnal + 0.25f * nipples + 0.5f * clit) *
                  (blindfold ? 1.15f : 1.0f);
}

Devices ReadDevices(VM* vm, RE::PlayerCharacter* player, Ms now) {
    const auto library = BoundScript(vm, Quest(0x00F624, "Devious Devices - Integration.esm"), "zadlibs");
    if (!library) return {};
    // Looking through the inventory is slow, and devices take a while to put on.
    if (!g_wornAt || now - *g_wornAt >= 1000) {
        g_wornAt = now;
        ReadWornDevices(player);
        const auto* spell = FormOf<RE::SpellItem>(vm, ObjectField(vm, library, "ShockEffect"), RE::FormType::Spell);
        for (std::size_t i = 0; i < g_shockEffects.size(); ++i) {
            const auto* effect = spell && i < spell->effects.size() ? spell->effects[RE::BSTArrayBase::size_type(i)] : nullptr;
            g_shockEffects[i] = effect && effect->baseEffect ? effect->baseEffect->GetFormID() : 0;
        }
    }
    Devices devices = g_worn;
    auto* faction = FormOf<RE::TESFaction>(vm, ObjectField(vm, library, "zadVibratorFaction"), RE::FormType::Faction);
    // The rank is how long the vibration lasts. Zero means it is being replaced.
    if (faction && player->IsInFaction(faction) && player->GetFactionRank(faction, true) > 0) {
        const float strength = g_vibrationStrength;
        if (strength > 0) {
            devices.vibration = (std::min)(1.0f, strength / (5 * (g_vibrators > 0 ? g_vibrators : 1)));
        } else if (!g_wasStill) {
            devices.vibration = 0.5;  // already running when the save loaded, so its strength is unknown
        }
    } else {
        g_wasStill = true;
        g_vibrationStrength = 0;
    }
    return devices;
}

// ---- SexLab Aroused ----

// Every version, OSL Aroused included, keeps the arousal as the rank in this faction.
int ReadArousal(RE::PlayerCharacter* player) {
    auto* data = RE::TESDataHandler::GetSingleton();
    auto* faction = data ? data->LookupForm<RE::TESFaction>(0x3FC36, "SexLabAroused.esm") : nullptr;
    return faction ? std::clamp(int(player->GetFactionRank(faction, true)), 0, 100) : 0;
}

class ModEvents final : public RE::BSTEventSink<SKSE::ModCallbackEvent> {
public:
    RE::BSEventNotifyControl ProcessEvent(const SKSE::ModCallbackEvent* event,
                                          RE::BSTEventSource<SKSE::ModCallbackEvent>*) override {
        const auto* player = event ? RE::PlayerCharacter::GetSingleton() : nullptr;
        const auto* base = player ? player->GetActorBase() : nullptr;
        // DD only says the actor's name.
        if (!base || event->strArg != base->GetName()) return RE::BSEventNotifyControl::kContinue;
        if (event->eventName == "DeviceVibrateEffectStart") {
            if (std::isfinite(event->numArg)) g_vibrationStrength = (std::max)(0.0f, event->numArg);
        } else if (event->eventName == "DeviceActorOrgasm") {
            g_callbacks.orgasm();
        } else if (event->eventName == "DeviceEdgedActor") {
            g_callbacks.edge();
        }
        return RE::BSEventNotifyControl::kContinue;
    }
};

ModEvents g_events;

}  // namespace

void InstallOptionalMods(OptionalModCallbacks callbacks) {
    g_callbacks = callbacks;
    if (auto* source = SKSE::GetModCallbackEventSource()) source->AddEventSink(&g_events);
}

OptionalState SampleOptionalMods(RE::PlayerCharacter* player, Ms now) {
    auto* vm = VM::GetSingleton();
    if (!vm || !player) return {};
    return {ReadScene(vm, player, now), ReadDevices(vm, player, now), ReadArousal(player)};
}

void ResetOptionalMods() {
    g_tracking.reset();
    g_wornAt.reset();
    g_vibrationStrength = 0;
    g_wasStill = false;
}

bool IsDeviceShock(RE::FormID effect) {
    return effect && std::ranges::any_of(g_shockEffects, [&](const auto& shock) { return shock == effect; });
}

}  // namespace sexmods
