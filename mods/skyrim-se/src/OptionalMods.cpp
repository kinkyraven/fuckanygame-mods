#include "OptionalMods.hpp"
#include "OptionalEvents.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <mutex>

#undef GetObject

namespace sexmods {
namespace {

using Object = RE::BSTSmartPointer<RE::BSScript::Object>;
using Variable = RE::BSScript::Variable;
using VM = RE::BSScript::Internal::VirtualMachine;
using optional::EventKind;
using optional::EventTicket;
using optional::SceneToken;

Ms Now() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch()).count();
}

std::mutex g_optionalLock;
OptionalModCallbacks g_callbacks;
optional::SceneGate g_scene;
optional::EventInbox g_inbox;
bool g_active = false;
bool g_recover = false;

void EndKnownScene() {
    if (const auto current = g_scene.current(); current && g_callbacks.endScene) {
        g_callbacks.endScene(current->thread);
    }
}

void Clear(bool recover) {
    EndKnownScene();
    g_scene.reset();
    g_inbox.clear();
    g_recover = recover;
}

Object BoundScript(VM* vm, RE::TESForm* form, const char* name) {
    Object object;
    if (!vm || !form) return object;
    auto* policy = vm->GetObjectHandlePolicy();
    if (!policy) return object;
    const auto handle = policy->GetHandleForObject(form->GetFormType(), form);
    if (!policy->IsHandleObjectAvailable(handle) || !vm->FindBoundObject(handle, name, object) ||
        !object || !object->IsValid() || !object->IsInitialized()) return {};
    return object;
}

std::optional<Variable> Property(VM* vm, Object object, const char* name) {
    Variable value;
    if (!object || !vm->GetPropertyValue(object, name, value)) return {};
    return value;
}

std::optional<int> IntegerVariable(const Object& object, const char* name) {
    const auto* value = object ? object->GetVariable(name) : nullptr;
    if (!value || !value->IsInt()) return {};
    const Variable copy = *value;
    return copy.GetSInt();
}

bool IsPlayer(VM* vm, const Variable& value, RE::PlayerCharacter* player) {
    if (!value.IsObject() || !player) return false;
    const auto actor = value.GetObject();
    auto* policy = vm->GetObjectHandlePolicy();
    return actor && policy && actor->GetHandle() == policy->GetHandleForObject(player->GetFormType(), player);
}

Object Framework(VM* vm) {
    auto* data = RE::TESDataHandler::GetSingleton();
    auto* quest = data ? data->LookupForm<RE::TESQuest>(0xD62, "SexLab.esm") : nullptr;
    auto object = BoundScript(vm, quest, "SexLabFramework");
    // The computed Enabled property is implemented by this state in stock SexLab.
    if (object && object->currentState != "Enabled") return {};
    return object;
}

struct Frame {
    SceneSnapshot scene;
    Object controller;
    Object animation;
};

std::optional<Frame> ReadFrame(VM* vm, const Object& controller, RE::PlayerCharacter* player) {
    const auto thread = IntegerVariable(controller, "thread_id");
    const auto stage = Property(vm, controller, "Stage");
    const auto positions = Property(vm, controller, "Positions");
    const auto playerRef = Property(vm, controller, "PlayerRef");
    const auto hasPlayer = Property(vm, controller, "HasPlayer");
    const auto animation = Property(vm, controller, "Animation");
    if (!thread || *thread < 0 || !stage || !stage->IsInt() || !positions || !positions->IsObjectArray() ||
        !playerRef || !IsPlayer(vm, *playerRef, player) || !hasPlayer || !hasPlayer->IsBool() ||
        !animation || !animation->IsObject()) return {};
    const auto actors = positions->GetArray();
    const auto animationObject = animation->GetObject();
    if (!actors || actors->size() > 128 || !animationObject || !animationObject->IsValid()) return {};
    bool present = false;
    for (const auto& value : *actors) {
        const Variable actor = value;
        if (IsPlayer(vm, actor, player)) present = true;
    }
    if (present != hasPlayer->GetBool()) return {};

    // StageCount is a computed getter. Stages is its verified stock backing variable.
    const auto count = IntegerVariable(animationObject, "Stages");
    if (!count || *count < 1 || stage->GetSInt() < 1 || stage->GetSInt() > *count) return {};
    const RE::BSFixedString state = controller->currentState;
    return Frame{{static_cast<std::uint32_t>(*thread), present, state == "Animating", stage->GetSInt(), *count},
                 controller, animationObject};
}

std::optional<Frame> VerifiedScene(VM* vm, std::uint32_t sender, RE::PlayerCharacter* player) {
    auto* quest = RE::TESForm::LookupByID<RE::TESQuest>(sender);
    const auto* file = quest ? quest->GetFile(0) : nullptr;
    if (!file || file->GetFilename() != "SexLab.esm") return {};
    const auto controller = BoundScript(vm, quest, "sslThreadController");
    if (!controller) return {};
    const auto first = ReadFrame(vm, controller, player);
    const auto second = ReadFrame(vm, controller, player);
    // VM fields are not an atomic snapshot. Keep both objects alive and reject an observed transition.
    if (!first || !second || first->controller != second->controller || first->animation != second->animation ||
        first->scene.threadId != second->scene.threadId || first->scene.playerPresent != second->scene.playerPresent ||
        first->scene.playing != second->scene.playing || first->scene.stage != second->scene.stage ||
        first->scene.stageCount != second->scene.stageCount) return {};
    return second;
}

struct Discovery {
    bool stable = false;
    std::optional<std::pair<std::uint32_t, Frame>> scene;
};

Discovery CurrentPlayerScene(VM* vm, const Object& framework, RE::PlayerCharacter* player) {
    const auto slotsValue = Property(vm, framework, "ThreadSlots");
    if (!slotsValue || !slotsValue->IsObject()) return {};
    const auto slots = slotsValue->GetObject();
    const auto* value = slots ? slots->GetVariable("Slots") : nullptr;
    if (!value || !value->IsObjectArray()) return {};
    const Variable copy = *value;
    const auto array = copy.GetArray();
    auto* policy = vm->GetObjectHandlePolicy();
    if (!array || array->size() > 128 || !policy) return {};
    bool transitioning = false;
    for (const auto& entry : *array) {
        const Variable controllerValue = entry;
        if (!controllerValue.IsObject()) continue;
        const auto controller = controllerValue.GetObject();
        if (!controller || !policy->HandleIsType(RE::FormType::Quest, controller->GetHandle())) continue;
        const auto hasPlayer = Property(vm, controller, "HasPlayer");
        if (!hasPlayer || !hasPlayer->IsBool()) {
            transitioning = true;
            continue;
        }
        if (!hasPlayer->GetBool()) continue;
        auto* form = policy->GetObjectForHandle(RE::FormType::Quest, controller->GetHandle());
        const auto frame = form ? VerifiedScene(vm, form->GetFormID(), player) : std::nullopt;
        if (frame && frame->scene.playerPresent && frame->scene.playing) {
            return {true, std::pair{form->GetFormID(), *frame}};
        }
        transitioning = true;
    }
    return {!transitioning, {}};
}

bool PlayerVibrating(VM* vm, RE::PlayerCharacter* player) {
    auto* data = RE::TESDataHandler::GetSingleton();
    auto* quest = data ? data->LookupForm<RE::TESQuest>(0x00F624, "Devious Devices - Integration.esm") : nullptr;
    const auto library = BoundScript(vm, quest, "zadlibs");
    const auto playerRef = Property(vm, library, "PlayerRef");
    const auto value = Property(vm, library, "zadVibratorFaction");
    if (!playerRef || !IsPlayer(vm, *playerRef, player) || !value || !value->IsObject()) return false;
    const auto factionObject = value->GetObject();
    auto* policy = vm->GetObjectHandlePolicy();
    if (!factionObject || !policy || !policy->HandleIsType(RE::FormType::Faction, factionObject->GetHandle())) return false;
    auto* form = policy->GetObjectForHandle(RE::FormType::Faction, factionObject->GetHandle());
    auto* faction = form ? form->As<RE::TESFaction>() : nullptr;
    // DD stores duration in the rank. Zero is a replacement-stop sentinel, never an intensity.
    return faction && player->IsInFaction(faction) && player->GetFactionRank(faction, true) > 0;
}

bool ActiveGame(RE::PlayerCharacter* player) {
    auto* ui = RE::UI::GetSingleton();
    return player && ui && !player->IsDead() && !ui->GameIsPaused() &&
           !ui->IsMenuOpen(RE::MainMenu::MENU_NAME) && !ui->IsMenuOpen(RE::LoadingMenu::MENU_NAME) &&
           player->AsActorValueOwner()->GetActorValue(RE::ActorValue::kHealth) > 0;
}

class ModEvents final : public RE::BSTEventSink<SKSE::ModCallbackEvent> {
public:
    RE::BSEventNotifyControl ProcessEvent(const SKSE::ModCallbackEvent* event,
                                        RE::BSTEventSource<SKSE::ModCallbackEvent>*) override {
        if (!event || !event->sender) return RE::BSEventNotifyControl::kContinue;
        const auto parsed = optional::parseEvent(event->eventName.c_str(), event->strArg.c_str(), event->sender->GetFormID());
        if (!parsed) return RE::BSEventNotifyControl::kContinue;
        std::lock_guard lock(g_optionalLock);
        if (!g_active) return RE::BSEventNotifyControl::kContinue;
        if (g_inbox.full()) Clear(false);
        const auto ticket = g_scene.capture(*parsed, Now());
        if (optional::stops(parsed->kind)) {
            if (g_scene.stop(ticket) && g_callbacks.endScene) g_callbacks.endScene(parsed->thread);
        } else if (g_scene.matches(*parsed)) {
            g_scene.invalidate();
            if (g_callbacks.endScene) g_callbacks.endScene(parsed->thread);
        }
        g_inbox.push(ticket);
        return RE::BSEventNotifyControl::kContinue;
    }
};

ModEvents g_events;

}  // namespace

void InstallOptionalMods(OptionalModCallbacks callbacks) {
    {
        std::lock_guard lock(g_optionalLock);
        g_callbacks = callbacks;
    }
    if (auto* source = SKSE::GetModCallbackEventSource()) source->AddEventSink(&g_events);
}

void ResetOptionalMods() {
    std::lock_guard lock(g_optionalLock);
    Clear(true);
    g_active = false;
    if (g_callbacks.deviceVibration) g_callbacks.deviceVibration({true, false});
}

void SampleOptionalMods(bool active, Ms now) {
    std::array<EventTicket, 32> events{};
    std::size_t count;
    bool recover;
    std::uint64_t revision;
    std::uint64_t epoch;
    {
        std::lock_guard lock(g_optionalLock);
        if (!active) {
            if (g_active) {
                Clear(true);
                g_active = false;
            }
            return;
        }
        g_active = true;
        count = g_inbox.drain(events);
        recover = g_recover && count == 0;
        revision = g_scene.revision();
        epoch = g_scene.epoch();
    }

    auto* vm = VM::GetSingleton();
    auto* player = RE::PlayerCharacter::GetSingleton();
    const auto framework = vm && player ? Framework(vm) : Object{};
    optional::DeferredSources deferred;
    for (std::size_t index = 0; index < count; ++index) {
        const auto& ticket = events[index];
        if (optional::stops(ticket.event.kind)) continue;  // already applied synchronously
        {
            std::lock_guard lock(g_optionalLock);
            if (!g_active || !g_scene.valid(ticket, Now())) continue;
            if (deferred.contains(ticket)) {
                if (!g_inbox.push(ticket)) Clear(false);
                continue;
            }
        }
        const auto frame = framework ? VerifiedScene(vm, ticket.event.sender, player) : std::nullopt;
        std::lock_guard lock(g_optionalLock);
        if (!g_active) continue;
        if (!frame) {
            // A concurrent script transition can invalidate one copy. Retry only within the event's original deadline.
            if (framework && g_scene.valid(ticket, Now())) {
                if (!g_inbox.push(ticket) || !deferred.add(ticket)) Clear(false);
            }
            continue;
        }
        const bool tracked = g_scene.matches(ticket.event);
        const bool belongs = frame && frame->scene.threadId == ticket.event.thread;
        const bool applied = g_scene.apply(ticket, belongs && frame->scene.playerPresent, belongs && frame->scene.playing, Now());
        if (tracked && (!belongs || !frame->scene.playerPresent)) EndKnownScene();
        if (applied && belongs && frame->scene.playerPresent) g_recover = false;
    }

    if (recover && framework) {
        const auto scene = CurrentPlayerScene(vm, framework, player);
        std::lock_guard lock(g_optionalLock);
        if (g_active && g_scene.epoch() == epoch && scene.stable) {
            if (scene.scene) {
                if (g_scene.canRecover(scene.scene->first, scene.scene->second.scene.threadId, revision)) {
                    g_scene.recover(scene.scene->first, scene.scene->second.scene.threadId);
                    g_recover = false;
                }
            } else if (g_inbox.empty()) {
                g_recover = false;
            }
        }
    }

    std::optional<SceneToken> token;
    {
        std::lock_guard lock(g_optionalLock);
        token = g_scene.current();
    }
    const auto scene = token && framework ? VerifiedScene(vm, token->sender, player) : std::nullopt;
    const bool vibration = vm && player && PlayerVibrating(vm, player);
    const bool stillActive = ActiveGame(player) && Now() - now <= tune::kGameWatchdogMs;
    {
        std::lock_guard lock(g_optionalLock);
        if (!g_active || g_scene.epoch() != epoch) return;
        if (!stillActive) {
            Clear(true);
            g_active = false;
            if (g_callbacks.deviceVibration) g_callbacks.deviceVibration({true, false});
            return;
        }
        if (token && g_scene.canRefresh(*token)) {
            if (scene && scene->scene.threadId == token->thread && scene->scene.playerPresent) {
                g_scene.refresh(*token, true, scene->scene.playing);
                if (g_callbacks.scene) g_callbacks.scene(scene->scene);
            } else {
                if (scene && scene->scene.threadId == token->thread) g_scene.refresh(*token, false, false);
                else if (framework) g_scene.refresh(*token, true, false);
                else g_scene.invalidate();
                EndKnownScene();
            }
        }
        if (g_callbacks.deviceVibration) g_callbacks.deviceVibration({true, vibration});
    }
}

}  // namespace sexmods
