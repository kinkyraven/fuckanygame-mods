#include "OptionalEvents.hpp"
#include "tests/check.hpp"

#include <cstdint>
#include <optional>
#include <string_view>

using sexmods::optional::EventKind;
using sexmods::optional::EventInbox;
using sexmods::optional::DeferredSources;
using sexmods::optional::EventTicket;
using sexmods::optional::SceneGate;
using sexmods::optional::SceneToken;
using sexmods::optional::parseEvent;
using sexmods::optional::stops;

namespace {

constexpr std::uint32_t kQuest = 0x01000D62;
constexpr std::uint32_t kThread = 7;
constexpr std::int64_t kNow = 1000;

std::optional<SceneToken> startPlaying(SceneGate& gate, std::int64_t now = kNow) {
    const auto start = gate.capture({EventKind::Start, kQuest, kThread}, now);
    CHECK(gate.apply(start, true, true, now));
    const auto stage = gate.capture({EventKind::StageStart, kQuest, kThread}, now);
    CHECK(gate.apply(stage, true, true, now));
    const auto token = gate.current();
    CHECK(token.has_value());
    if (token) CHECK(gate.accepts(*token));
    return token;
}

void only_exact_supported_event_names_are_parsed() {
    const struct {
        std::string_view name;
        EventKind kind;
    } supported[] = {
        {"PlayerAnimationStart", EventKind::Start},
        {"PlayerStageStart", EventKind::StageStart},
        {"PlayerStageEnd", EventKind::StageEnd},
        {"PlayerOrgasmEnd", EventKind::StageEnd},
        {"PlayerAnimationChange", EventKind::Change},
        {"PlayerPositionChange", EventKind::Change},
        {"ActorChangeStart", EventKind::ActorChangeStart},
        {"ActorChangeEnd", EventKind::ActorChangeEnd},
        {"AnimationEnding", EventKind::End},
        {"AnimationEnd", EventKind::End},
    };
    for (const auto& row : supported) {
        const auto parsed = parseEvent(row.name, "7", kQuest);
        CHECK(parsed.has_value());
        if (!parsed) continue;
        CHECK(parsed->kind == row.kind);
        CHECK_EQ(parsed->sender, kQuest);
        CHECK_EQ(parsed->thread, kThread);
    }

    constexpr std::string_view unsupported[] = {
        "", "AnimationStart", "StageStart", "StageEnd", "OrgasmStart", "OrgasmEnd",
        "PlayerOrgasmStart", "PlayerAnimationEnding", "PlayerAnimationEnd",
        "PlayerActorChangeStart", "PlayerActorChangeEnd", "HookPlayerStageStart",
        "HookAnimationEnd", "playerStageStart", "PlayerStageStartNPC",
        "PlayerStageStart ", "NPCAnimationStart", "DeviceVibrateEffectStart",
    };
    for (const auto name : unsupported) CHECK(!parseEvent(name, "7", kQuest));
    CHECK(!parseEvent("PlayerStageStart", "7", 0));
}

void thread_ids_require_complete_decimal_values_in_the_signed_range() {
    const struct {
        std::string_view text;
        std::uint32_t thread;
    } supported[] = {
        {"0", 0}, {"7", 7}, {"0007", 7}, {"2147483647", 2147483647},
    };
    for (const auto& row : supported) {
        const auto parsed = parseEvent("PlayerStageStart", row.text, kQuest);
        CHECK(parsed.has_value());
        if (parsed) CHECK_EQ(parsed->thread, row.thread);
    }

    constexpr std::string_view invalid[] = {
        "", "-1", "-0", "+7", " 7", "7 ", "\t7", "7\n", "7.0", "7e0", "0x7",
        "2147483648", "4294967295", "4294967296", "18446744073709551615",
        "99999999999999999999999999999999999999", "NPC", "NPC:7", "7:NPC",
        "7,NPC", "7_NPC", "7 NPC", "thread=7", std::string_view{"7\0NPC", 5},
    };
    for (const auto argument : invalid) CHECK(!parseEvent("PlayerStageStart", argument, kQuest));
}

void npc_snapshots_cannot_create_or_replace_the_player_scene() {
    constexpr EventKind kinds[] = {
        EventKind::Start, EventKind::StageStart, EventKind::Change, EventKind::ActorChangeEnd,
    };
    for (const auto kind : kinds) {
        SceneGate gate;
        const auto ticket = gate.capture({kind, kQuest, kThread}, kNow);
        CHECK(!gate.apply(ticket, false, true, kNow));
        CHECK(!gate.current());
    }

    SceneGate gate;
    const auto player = startPlaying(gate);
    if (!player) return;
    for (const auto kind : kinds) {
        const auto npc = gate.capture({kind, kQuest + 1, kThread + 1}, kNow);
        CHECK(!gate.apply(npc, false, true, kNow));
        CHECK(gate.accepts(*player));
        CHECK(gate.current() == player);
    }
}

void initial_start_waits_for_a_verified_playing_stage() {
    SceneGate gate;
    const auto start = gate.capture({EventKind::Start, kQuest, kThread}, kNow);
    CHECK(gate.apply(start, true, true, kNow));
    const auto starting = gate.current();
    CHECK(starting.has_value());
    if (!starting) return;
    CHECK(!gate.accepts(*starting));

    const auto change = gate.capture({EventKind::Change, kQuest, kThread}, kNow);
    CHECK(gate.apply(change, true, true, kNow));
    const auto changed = gate.current();
    CHECK(changed.has_value());
    if (!changed) return;
    CHECK(!gate.accepts(*changed));

    const auto actorEnd = gate.capture({EventKind::ActorChangeEnd, kQuest, kThread}, kNow);
    gate.apply(actorEnd, true, true, kNow);
    const auto untrackedEnd = gate.current();
    CHECK(untrackedEnd.has_value());
    if (!untrackedEnd) return;
    CHECK(!gate.accepts(*untrackedEnd));

    const auto stoppedStage = gate.capture({EventKind::StageStart, kQuest, kThread}, kNow);
    CHECK(gate.apply(stoppedStage, true, false, kNow));
    const auto stopped = gate.current();
    CHECK(stopped.has_value());
    if (!stopped) return;
    CHECK(!gate.accepts(*stopped));

    const auto playingStage = gate.capture({EventKind::StageStart, kQuest, kThread}, kNow);
    CHECK(gate.apply(playingStage, true, true, kNow));
    const auto playing = gate.current();
    CHECK(playing.has_value());
    if (!playing) return;
    CHECK(gate.accepts(*playing));
    CHECK(!gate.accepts(*starting));
}

void global_actor_change_end_closes_a_scene_when_the_player_was_removed() {
    SceneGate gate;
    const auto old = startPlaying(gate);
    if (!old) return;
    const auto change = gate.capture({EventKind::ActorChangeStart, kQuest, kThread}, kNow);
    CHECK(gate.stop(change));
    CHECK(!gate.accepts(*old));

    const auto removed = gate.capture({EventKind::ActorChangeEnd, kQuest, kThread}, kNow);
    CHECK(!gate.apply(removed, false, true, kNow));
    const auto ended = gate.current();
    CHECK(ended.has_value());
    if (!ended) return;
    CHECK(!gate.accepts(*ended));

    // A queued stage from the old scene cannot undo the verified removal.
    const auto stage = gate.capture({EventKind::StageStart, kQuest, kThread}, kNow);
    CHECK(!gate.apply(stage, true, true, kNow));
    CHECK(!gate.accepts(*ended));
}

void immediate_global_end_blocks_older_queued_start_and_stage() {
    SceneGate gate;
    const auto old = startPlaying(gate);
    if (!old) return;
    const auto start = gate.capture({EventKind::Start, kQuest, kThread}, kNow);
    const auto stage = gate.capture({EventKind::StageStart, kQuest, kThread}, kNow);
    const auto end = gate.capture({EventKind::End, kQuest, kThread}, kNow);
    CHECK(gate.stop(end));
    CHECK(!gate.accepts(*old));
    CHECK(!gate.apply(start, true, true, kNow));
    CHECK(!gate.apply(stage, true, true, kNow));
    const auto ended = gate.current();
    CHECK(ended.has_value());
    if (ended) CHECK(!gate.accepts(*ended));
}

void global_end_also_blocks_a_start_that_has_not_been_applied_yet() {
    SceneGate gate;
    const auto start = gate.capture({EventKind::Start, kQuest, kThread}, kNow);
    const auto stage = gate.capture({EventKind::StageStart, kQuest, kThread}, kNow);
    const auto end = gate.capture({EventKind::End, kQuest, kThread}, kNow);
    gate.stop(end);
    CHECK(!gate.apply(start, true, true, kNow));
    CHECK(!gate.apply(stage, true, true, kNow));
    const auto ended = gate.current();
    if (ended) CHECK(!gate.accepts(*ended));

    // A later scene may reuse the same quest and thread identifiers.
    const auto fresh = startPlaying(gate, kNow + 1);
    if (fresh) CHECK(gate.accepts(*fresh));
}

void an_unrelated_npc_end_cannot_stop_the_player_scene() {
    SceneGate gate;
    const auto player = startPlaying(gate);
    if (!player) return;
    const auto npcEnd = gate.capture({EventKind::End, kQuest, kThread + 1}, kNow);
    CHECK(!gate.stop(npcEnd));
    CHECK(gate.accepts(*player));
    CHECK(gate.current() == player);
}

void generations_reject_old_snapshots_and_ends_when_thread_ids_are_reused() {
    SceneGate gate;
    const auto old = startPlaying(gate);
    if (!old) return;
    const auto oldEnd = gate.capture({EventKind::End, kQuest, kThread}, kNow);
    const auto fresh = startPlaying(gate, kNow + 1);
    if (!fresh) return;
    CHECK_EQ(fresh->sender, old->sender);
    CHECK_EQ(fresh->thread, old->thread);
    CHECK(fresh->generation != old->generation);
    CHECK(!gate.accepts(*old));
    CHECK(gate.accepts(*fresh));
    CHECK(!gate.stop(oldEnd));
    CHECK(!gate.apply(oldEnd, true, true, kNow + 1));
    CHECK(gate.accepts(*fresh));

    // Rejecting the old end must not leave a stop fence on the new scene.
    const auto stage = gate.capture({EventKind::StageStart, kQuest, kThread}, kNow + 1);
    CHECK(gate.apply(stage, true, true, kNow + 1));
    const auto staged = gate.current();
    CHECK(staged.has_value());
    if (!staged) return;
    CHECK(gate.accepts(*staged));

    const auto change = gate.capture({EventKind::Change, kQuest, kThread}, kNow + 1);
    CHECK(gate.apply(change, true, true, kNow + 1));
    const auto changed = gate.current();
    CHECK(changed.has_value());
    if (!changed) return;
    CHECK(!gate.accepts(*fresh));
    CHECK(gate.accepts(*changed));
}

void pause_reset_invalidates_queued_tickets_and_snapshot_tokens() {
    SceneGate gate;
    const auto old = startPlaying(gate);
    if (!old) return;
    const auto start = gate.capture({EventKind::Start, kQuest, kThread}, kNow);
    const auto stage = gate.capture({EventKind::StageStart, kQuest, kThread}, kNow);
    const auto end = gate.capture({EventKind::End, kQuest, kThread}, kNow);
    const auto recoveryRevision = gate.revision();
    gate.reset();
    CHECK(gate.revision() != recoveryRevision);
    CHECK(!gate.current());
    CHECK(!gate.accepts(*old));
    CHECK(!gate.valid(start, kNow));
    CHECK(!gate.valid(stage, kNow));
    CHECK(!gate.valid(end, kNow));
    CHECK(!gate.apply(start, true, true, kNow));
    CHECK(!gate.apply(stage, true, true, kNow));
    CHECK(!gate.stop(end));

    gate.recover(kQuest, kThread);
    const auto recovered = gate.current();
    CHECK(recovered.has_value());
    if (!recovered) return;
    CHECK(gate.accepts(*recovered));
    CHECK(recovered->epoch != old->epoch);
    CHECK(!gate.accepts(*old));
    CHECK(!gate.stop(end));
    CHECK(gate.accepts(*recovered));
}

void ordinary_events_expire_after_250_ms_without_changing_the_scene() {
    constexpr EventKind kinds[] = {
        EventKind::Start, EventKind::StageStart, EventKind::Change, EventKind::ActorChangeEnd,
    };
    for (const auto kind : kinds) {
        SceneGate gate;
        const auto player = startPlaying(gate);
        if (!player) continue;
        const auto ticket = gate.capture({kind, kQuest, kThread}, kNow);
        CHECK(gate.valid(ticket, kNow + 250));
        CHECK(!gate.valid(ticket, kNow + 251));
        CHECK(!gate.valid(ticket, kNow - 1));
        CHECK(!gate.apply(ticket, true, true, kNow + 251));
        CHECK(gate.current() == player);
        CHECK(gate.accepts(*player));
    }
}

void stop_events_do_not_expire() {
    constexpr EventKind kinds[] = {EventKind::StageEnd, EventKind::ActorChangeStart, EventKind::End};
    for (const auto kind : kinds) {
        SceneGate gate;
        const auto player = startPlaying(gate);
        if (!player) continue;
        const auto ticket = gate.capture({kind, kQuest, kThread}, kNow);
        CHECK(stops(kind));
        CHECK(gate.valid(ticket, kNow + 86'400'000));
        CHECK(!gate.valid(ticket, kNow - 1));
        CHECK(gate.apply(ticket, false, false, kNow + 86'400'000));
        CHECK(!gate.accepts(*player));
        const auto stopped = gate.current();
        CHECK(stopped.has_value());
        if (stopped) CHECK(!gate.accepts(*stopped));
    }
    CHECK(!stops(EventKind::Start));
    CHECK(!stops(EventKind::StageStart));
    CHECK(!stops(EventKind::Change));
    CHECK(!stops(EventKind::ActorChangeEnd));
}

void actor_change_stays_blocked_until_a_verified_end() {
    SceneGate gate;
    const auto player = startPlaying(gate);
    if (!player) return;
    const auto start = gate.capture({EventKind::ActorChangeStart, kQuest, kThread}, kNow);
    CHECK(gate.stop(start));
    CHECK(!gate.accepts(*player));

    const auto stage = gate.capture({EventKind::StageStart, kQuest, kThread}, kNow);
    gate.apply(stage, true, true, kNow);
    const auto during = gate.current();
    CHECK(during.has_value());
    if (!during) return;
    CHECK(!gate.accepts(*during));

    const auto end = gate.capture({EventKind::ActorChangeEnd, kQuest, kThread}, kNow);
    CHECK(gate.apply(end, true, true, kNow));
    const auto after = gate.current();
    CHECK(after.has_value());
    if (!after) return;
    CHECK(gate.accepts(*after));
    CHECK(!gate.accepts(*during));
    CHECK(!gate.accepts(*player));
}

void event_capture_invalidates_an_in_flight_snapshot_until_verification() {
    SceneGate gate;
    const auto old = startPlaying(gate);
    if (!old) return;
    const auto revision = gate.revision();
    const auto stage = gate.capture({EventKind::StageStart, kQuest, kThread}, kNow);
    gate.invalidate();
    CHECK(gate.revision() != revision);
    CHECK(!gate.accepts(*old));
    const auto pending = gate.current();
    CHECK(pending.has_value());
    if (!pending) return;
    CHECK(pending->generation != old->generation);
    CHECK(!gate.accepts(*pending));

    CHECK(gate.apply(stage, true, true, kNow));
    const auto verified = gate.current();
    CHECK(verified.has_value());
    if (!verified) return;
    CHECK(gate.accepts(*verified));
    CHECK(!gate.accepts(*old));
    CHECK(!gate.accepts(*pending));
}

void actor_change_end_can_establish_a_verified_player_scene() {
    SceneGate gate;
    const auto start = gate.capture({EventKind::ActorChangeStart, kQuest, kThread}, kNow);
    CHECK(!gate.stop(start));
    CHECK(!gate.current());
    const auto stage = gate.capture({EventKind::StageStart, kQuest, kThread}, kNow);
    CHECK(!gate.apply(stage, true, true, kNow));
    CHECK(!gate.current());

    const auto npcEnd = gate.capture({EventKind::ActorChangeEnd, kQuest, kThread}, kNow);
    CHECK(!gate.apply(npcEnd, false, true, kNow));
    CHECK(!gate.current());
    const auto stoppedEnd = gate.capture({EventKind::ActorChangeEnd, kQuest, kThread}, kNow);
    CHECK(gate.apply(stoppedEnd, true, false, kNow));
    const auto refreshing = gate.current();
    CHECK(refreshing.has_value());
    if (!refreshing) return;
    CHECK(gate.canRefresh(*refreshing));
    CHECK(!gate.accepts(*refreshing));

    const auto end = gate.capture({EventKind::ActorChangeEnd, kQuest, kThread}, kNow);
    CHECK(gate.apply(end, true, true, kNow));
    const auto player = gate.current();
    CHECK(player.has_value());
    if (player) CHECK(gate.accepts(*player));
}

void animation_refresh_resumes_without_a_second_stage_start() {
    SceneGate gate;
    const auto old = startPlaying(gate);
    if (!old) return;
    const auto change = gate.capture({EventKind::Change, kQuest, kThread}, kNow);
    gate.invalidate();
    CHECK(!gate.canRefresh(*old));
    CHECK(gate.apply(change, true, false, kNow));
    const auto refreshing = gate.current();
    CHECK(refreshing.has_value());
    if (!refreshing) return;
    CHECK(gate.canRefresh(*refreshing));
    CHECK(!gate.accepts(*refreshing));
    CHECK(!gate.refresh(*refreshing, true, false));
    CHECK(gate.canRefresh(*refreshing));
    CHECK(gate.refresh(*refreshing, true, true));
    CHECK(gate.accepts(*refreshing));
    CHECK(!gate.accepts(*old));
}

void actor_change_refresh_resumes_only_after_its_verified_end() {
    SceneGate gate;
    const auto old = startPlaying(gate);
    if (!old) return;
    const auto start = gate.capture({EventKind::ActorChangeStart, kQuest, kThread}, kNow);
    CHECK(gate.stop(start));
    const auto changing = gate.current();
    CHECK(changing.has_value());
    if (!changing) return;
    CHECK(!gate.canRefresh(*changing));
    CHECK(!gate.refresh(*changing, true, true));
    const auto end = gate.capture({EventKind::ActorChangeEnd, kQuest, kThread}, kNow);
    CHECK(gate.apply(end, true, false, kNow));
    const auto refreshing = gate.current();
    CHECK(refreshing.has_value());
    if (!refreshing) return;
    CHECK(gate.canRefresh(*refreshing));
    CHECK(!gate.accepts(*refreshing));
    CHECK(!gate.refresh(*refreshing, true, false));
    CHECK(gate.refresh(*refreshing, true, true));
    CHECK(gate.accepts(*refreshing));
    CHECK(!gate.accepts(*changing));
}

void polling_cannot_revive_player_loss_or_an_ended_scene() {
    SceneGate gate;
    const auto old = startPlaying(gate);
    if (!old) return;
    CHECK(!gate.refresh(*old, false, true));
    const auto removed = gate.current();
    CHECK(removed.has_value());
    if (!removed) return;
    CHECK(!gate.canRefresh(*removed));
    CHECK(!gate.refresh(*removed, true, true));
    CHECK(!gate.accepts(*old));

    const auto start = gate.capture({EventKind::Start, kQuest, kThread}, kNow);
    CHECK(gate.apply(start, true, true, kNow));
    const auto preparing = gate.current();
    CHECK(preparing.has_value());
    if (!preparing) return;
    CHECK(!gate.canRefresh(*preparing));
    const auto stage = gate.capture({EventKind::StageStart, kQuest, kThread}, kNow);
    CHECK(gate.apply(stage, true, true, kNow));
    const auto player = gate.current();
    CHECK(player.has_value());
    if (!player) return;
    const auto end = gate.capture({EventKind::End, kQuest, kThread}, kNow);
    CHECK(gate.stop(end));
    const auto ended = gate.current();
    CHECK(ended.has_value());
    if (!ended) return;
    CHECK(!gate.canRefresh(*ended));
    CHECK(!gate.refresh(*ended, true, true));
    CHECK(!gate.refresh(*player, true, true));
}

void newer_same_source_callbacks_keep_old_verification_blocked() {
    for (const auto next : {EventKind::Start, EventKind::Change}) {
        SceneGate gate;
        const auto old = startPlaying(gate);
        if (!old) continue;
        const auto verifying = gate.capture({EventKind::Change, kQuest, kThread}, kNow);
        gate.invalidate();
        const auto newer = gate.capture({next, kQuest, kThread}, kNow + 1);
        gate.invalidate();
        CHECK(gate.apply(verifying, true, true, kNow + 2));
        const auto waiting = gate.current();
        CHECK(waiting.has_value());
        if (!waiting) continue;
        CHECK(!gate.accepts(*waiting));
        CHECK(!gate.canRefresh(*waiting));
        CHECK(!gate.refresh(*waiting, true, true));
        CHECK(gate.apply(newer, true, true, kNow + 2));
        const auto verified = gate.current();
        CHECK(verified.has_value());
        if (!verified) continue;
        CHECK(gate.canRefresh(*verified) == (next == EventKind::Change));
        CHECK(gate.accepts(*verified) == (next == EventKind::Change));
        CHECK(!gate.accepts(*waiting));
    }
}

void recovery_ignores_npc_callbacks_and_respects_player_stop_fences() {
    SceneGate gate;
    gate.reset();
    const auto began = gate.revision();
    const auto npc = gate.capture({EventKind::End, kQuest + 1, kThread + 1}, kNow);
    CHECK(!gate.stop(npc));
    CHECK(gate.revision() != began);
    CHECK(gate.canRecover(kQuest, kThread, began));
    CHECK(!gate.canRecover(kQuest + 1, kThread + 1, gate.revision()));

    for (const auto kind : {EventKind::StageEnd, EventKind::ActorChangeStart, EventKind::End}) {
        SceneGate player;
        const auto lookup = player.revision();
        const auto stop = player.capture({kind, kQuest, kThread}, kNow);
        CHECK(!player.stop(stop));
        CHECK(!player.canRecover(kQuest, kThread, lookup));
        CHECK(!player.canRecover(kQuest, kThread, player.revision()));
    }
}

void tickets_use_validation_time_after_capture() {
    SceneGate gate;
    const auto sampleStarted = kNow;
    const auto duringSample = gate.capture({EventKind::StageStart, kQuest, kThread}, sampleStarted + 1);
    CHECK(!gate.valid(duringSample, sampleStarted));
    CHECK(gate.valid(duringSample, sampleStarted + 2));
    CHECK(gate.apply(duringSample, true, true, sampleStarted + 2));
    const auto player = gate.current();
    CHECK(player.has_value());
    if (player) CHECK(gate.accepts(*player));
}

void deferred_stage_verification_precedes_newer_changes() {
    SceneGate gate;
    EventInbox inbox;
    std::array<EventTicket, 32> batch{};
    const auto start = gate.capture({EventKind::Start, kQuest, kThread}, kNow);
    CHECK(gate.apply(start, true, false, kNow));
    const auto stage = gate.capture({EventKind::StageStart, kQuest, kThread}, kNow + 1);
    const auto change = gate.capture({EventKind::Change, kQuest, kThread}, kNow + 2);
    CHECK(inbox.push(stage));
    CHECK(inbox.push(change));
    CHECK_EQ(inbox.drain(batch), 2u);
    DeferredSources deferred;
    // The stage's snapshot was inconsistent. Both it and its later change retain their original tickets.
    CHECK(deferred.add(batch[0]));
    CHECK(inbox.push(batch[0]));
    CHECK(deferred.contains(batch[1]));
    CHECK(inbox.push(batch[1]));
    const auto preparing = gate.current();
    CHECK(preparing.has_value());
    if (!preparing) return;
    CHECK(!gate.canRefresh(*preparing));
    CHECK(!deferred.contains(gate.capture({EventKind::Change, kQuest + 1, kThread}, kNow + 3)));
    CHECK(!deferred.contains(gate.capture({EventKind::Change, kQuest, kThread + 1}, kNow + 3)));

    const auto next = gate.capture({EventKind::Change, kQuest, kThread}, kNow + 4);
    CHECK(inbox.push(next));
    CHECK_EQ(inbox.drain(batch), 3u);
    CHECK_EQ(batch[0].sequence, stage.sequence);
    CHECK_EQ(batch[1].sequence, change.sequence);
    CHECK_EQ(batch[2].sequence, next.sequence);
    for (std::size_t index = 0; index < 3; ++index) CHECK(gate.apply(batch[index], true, true, kNow + 5));
    const auto player = gate.current();
    CHECK(player.has_value());
    if (player) CHECK(gate.accepts(*player));
    CHECK(inbox.empty());
}

void retry_insertion_order_cannot_override_a_new_scene_start() {
    SceneGate gate;
    EventInbox inbox;
    std::array<EventTicket, 32> batch{};
    const auto start = gate.capture({EventKind::Start, kQuest, kThread}, kNow);
    CHECK(gate.apply(start, true, false, kNow));
    const auto stage = gate.capture({EventKind::StageStart, kQuest, kThread}, kNow + 1);
    const auto change = gate.capture({EventKind::Change, kQuest, kThread}, kNow + 2);
    const auto replacement = gate.capture({EventKind::Start, kQuest, kThread}, kNow + 3);
    // A callback can arrive before the main thread appends its older retries.
    CHECK(inbox.push(replacement));
    CHECK(inbox.push(stage));
    CHECK(inbox.push(change));
    CHECK_EQ(inbox.drain(batch), 3u);
    CHECK_EQ(batch[0].sequence, stage.sequence);
    CHECK_EQ(batch[1].sequence, change.sequence);
    CHECK_EQ(batch[2].sequence, replacement.sequence);
    for (std::size_t index = 0; index < 3; ++index) CHECK(gate.apply(batch[index], true, true, kNow + 4));
    const auto preparing = gate.current();
    CHECK(preparing.has_value());
    if (!preparing) return;
    CHECK(!gate.accepts(*preparing));
    CHECK(!gate.canRefresh(*preparing));
    const auto newStage = gate.capture({EventKind::StageStart, kQuest, kThread}, kNow + 5);
    CHECK(gate.apply(newStage, true, true, kNow + 5));
    const auto player = gate.current();
    CHECK(player.has_value());
    if (player) CHECK(gate.accepts(*player));
    CHECK(!gate.accepts(*preparing));
}

void a_stop_remains_effective_while_older_verification_is_deferred() {
    SceneGate gate;
    EventInbox inbox;
    std::array<EventTicket, 32> batch{};
    const auto start = gate.capture({EventKind::Start, kQuest, kThread}, kNow);
    CHECK(gate.apply(start, true, false, kNow));
    const auto stage = gate.capture({EventKind::StageStart, kQuest, kThread}, kNow + 1);
    const auto change = gate.capture({EventKind::Change, kQuest, kThread}, kNow + 2);
    CHECK(inbox.push(stage));
    CHECK(inbox.push(change));
    const auto end = gate.capture({EventKind::End, kQuest, kThread}, kNow + 3);
    CHECK(gate.stop(end));
    CHECK_EQ(inbox.drain(batch), 2u);
    for (std::size_t index = 0; index < 2; ++index) CHECK(!gate.apply(batch[index], true, true, kNow + 4));
    const auto stopped = gate.current();
    CHECK(stopped.has_value());
    if (stopped) CHECK(!gate.canRefresh(*stopped));
}

}  // namespace

int main() {
    RUN(only_exact_supported_event_names_are_parsed);
    RUN(thread_ids_require_complete_decimal_values_in_the_signed_range);
    RUN(npc_snapshots_cannot_create_or_replace_the_player_scene);
    RUN(initial_start_waits_for_a_verified_playing_stage);
    RUN(global_actor_change_end_closes_a_scene_when_the_player_was_removed);
    RUN(immediate_global_end_blocks_older_queued_start_and_stage);
    RUN(global_end_also_blocks_a_start_that_has_not_been_applied_yet);
    RUN(an_unrelated_npc_end_cannot_stop_the_player_scene);
    RUN(generations_reject_old_snapshots_and_ends_when_thread_ids_are_reused);
    RUN(pause_reset_invalidates_queued_tickets_and_snapshot_tokens);
    RUN(ordinary_events_expire_after_250_ms_without_changing_the_scene);
    RUN(stop_events_do_not_expire);
    RUN(actor_change_stays_blocked_until_a_verified_end);
    RUN(event_capture_invalidates_an_in_flight_snapshot_until_verification);
    RUN(actor_change_end_can_establish_a_verified_player_scene);
    RUN(animation_refresh_resumes_without_a_second_stage_start);
    RUN(actor_change_refresh_resumes_only_after_its_verified_end);
    RUN(polling_cannot_revive_player_loss_or_an_ended_scene);
    RUN(newer_same_source_callbacks_keep_old_verification_blocked);
    RUN(recovery_ignores_npc_callbacks_and_respects_player_stop_fences);
    RUN(tickets_use_validation_time_after_capture);
    RUN(deferred_stage_verification_precedes_newer_changes);
    RUN(retry_insertion_order_cannot_override_a_new_scene_start);
    RUN(a_stop_remains_effective_while_older_verification_is_deferred);
    return check::report("optional_events");
}
