#pragma once

#include <charconv>
#include <array>
#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>
#include <string_view>

namespace sexmods::optional {

enum class EventKind { Start, StageStart, StageEnd, Change, ActorChangeStart, ActorChangeEnd, End };

struct SceneEvent {
    EventKind kind;
    std::uint32_t sender;
    std::uint32_t thread;
};

// Typed Hook events bypass SKSE's native dispatcher. These are SexLab's legacy callbacks.
inline std::optional<SceneEvent> parseEvent(std::string_view name, std::string_view argument, std::uint32_t sender) {
    if (sender == 0 || argument.empty()) return {};
    EventKind kind;
    if (name == "PlayerAnimationStart") kind = EventKind::Start;
    else if (name == "PlayerStageStart") kind = EventKind::StageStart;
    else if (name == "PlayerStageEnd" || name == "PlayerOrgasmEnd") kind = EventKind::StageEnd;
    else if (name == "PlayerAnimationChange" || name == "PlayerPositionChange") kind = EventKind::Change;
    else if (name == "ActorChangeStart") kind = EventKind::ActorChangeStart;
    else if (name == "ActorChangeEnd") kind = EventKind::ActorChangeEnd;
    else if (name == "AnimationEnding" || name == "AnimationEnd") kind = EventKind::End;
    else return {};

    std::uint32_t thread;
    const auto [end, error] = std::from_chars(argument.data(), argument.data() + argument.size(), thread);
    if (error != std::errc{} || end != argument.data() + argument.size() ||
        thread > static_cast<std::uint32_t>((std::numeric_limits<std::int32_t>::max)())) return {};
    return SceneEvent{kind, sender, thread};
}

inline bool stops(EventKind kind) {
    return kind == EventKind::StageEnd || kind == EventKind::ActorChangeStart || kind == EventKind::End;
}

struct EventTicket {
    SceneEvent event;
    std::uint64_t epoch;
    std::uint64_t sequence;
    std::int64_t at;
};

// A retry keeps its original sequence and deadline even if new callbacks arrive before the next drain.
class EventInbox {
public:
    bool push(const EventTicket& ticket) {
        if (full()) return false;
        tickets_[size_++] = ticket;
        return true;
    }

    std::size_t drain(std::array<EventTicket, 32>& output) {
        const auto count = size_;
        std::copy_n(tickets_.begin(), count, output.begin());
        size_ = 0;
        std::sort(output.begin(), output.begin() + count,
                  [](const EventTicket& first, const EventTicket& second) { return first.sequence < second.sequence; });
        return count;
    }

    bool full() const { return size_ == tickets_.size(); }
    bool empty() const { return size_ == 0; }
    void clear() { size_ = 0; }

private:
    std::array<EventTicket, 32> tickets_{};
    std::size_t size_ = 0;
};

// Later facts from a scene wait for its failed verification. Other scenes remain independent.
class DeferredSources {
public:
    bool contains(const EventTicket& ticket) const {
        for (std::size_t index = 0; index < size_; ++index) {
            if (sources_[index].sender == ticket.event.sender && sources_[index].thread == ticket.event.thread) return true;
        }
        return false;
    }

    bool add(const EventTicket& ticket) {
        if (contains(ticket)) return true;
        if (size_ == sources_.size()) return false;
        sources_[size_++] = ticket.event;
        return true;
    }

private:
    std::array<SceneEvent, 32> sources_{};
    std::size_t size_ = 0;
};

struct SceneToken {
    std::uint32_t sender;
    std::uint32_t thread;
    std::uint64_t epoch;
    std::uint64_t generation;
    bool operator==(const SceneToken&) const = default;
};

// Identifiers are safe to retain across tasks. Every game-state read must still be verified separately.
class SceneGate {
public:
    EventTicket capture(SceneEvent event, std::int64_t now) {
        const auto sequence = ++sequence_;
        fenceFor(event).captured = sequence;
        return {event, epoch_, sequence, now};
    }

    void reset() {
        ++epoch_;
        ++sequence_;
        current_.reset();
        ready_ = false;
        ended_ = false;
        changingActors_ = false;
        stageStarted_ = false;
        pollable_ = false;
        lastApplied_ = 0;
        fences_ = {};
        nextFence_ = 0;
    }

    bool valid(const EventTicket& ticket, std::int64_t now) const {
        return ticket.epoch == epoch_ && ticket.at <= now &&
               (stops(ticket.event.kind) || now - ticket.at <= 250);
    }

    bool matches(const SceneEvent& event) const {
        return current_ && current_->sender == event.sender && current_->thread == event.thread;
    }

    // Stops need no VM query, and their sequence prevents older queued starts from reviving a scene.
    bool stop(const EventTicket& ticket) {
        if (ticket.epoch != epoch_) return false;
        if (matches(ticket.event) && ticket.sequence <= lastApplied_) return false;
        auto& fence = fenceFor(ticket.event);
        if (ticket.sequence <= fence.sequence) return false;
        fence.sequence = ticket.sequence;
        if (ticket.event.kind == EventKind::ActorChangeStart) fence.changingActors = true;
        if (ticket.event.kind == EventKind::End) fence.ended = true;
        if (ticket.event.kind == EventKind::StageEnd) fence.waitingStage = true;
        if (!matches(ticket.event) || ticket.sequence <= lastApplied_) return false;
        lastApplied_ = ticket.sequence;
        current_->generation = ++generation_;
        ready_ = false;
        pollable_ = false;
        if (ticket.event.kind == EventKind::ActorChangeStart) changingActors_ = true;
        if (ticket.event.kind == EventKind::End) ended_ = true;
        return true;
    }

    bool apply(const EventTicket& ticket, bool playerPresent, bool playing, std::int64_t now) {
        if (!valid(ticket, now) || (matches(ticket.event) && ticket.sequence <= lastApplied_)) return false;
        if (stops(ticket.event.kind)) return stop(ticket);
        auto& fence = fenceFor(ticket.event);
        if (ticket.sequence <= fence.sequence) return false;
        if (!playerPresent) {
            if (matches(ticket.event)) {
                lastApplied_ = ticket.sequence;
                current_->generation = ++generation_;
                ready_ = false;
                pollable_ = false;
                ended_ = true;
            }
            return false;
        }
        const auto& event = ticket.event;
        if (event.kind == EventKind::ActorChangeEnd && !fence.changingActors && !stageStarted_) return false;
        if (event.kind == EventKind::Start) {
            fence.ended = false;
            fence.changingActors = false;
            fence.waitingStage = false;
        }
        if (event.kind == EventKind::StageStart && (fence.ended || fence.changingActors)) return false;
        if (event.kind == EventKind::ActorChangeEnd && fence.changingActors) {
            fence.changingActors = false;
            fence.ended = false;
            fence.waitingStage = false;
            if (!matches(event)) current_ = SceneToken{event.sender, event.thread, epoch_, ++generation_};
            ended_ = false;
            stageStarted_ = true;
        }
        if (event.kind == EventKind::Start || event.kind == EventKind::StageStart) {
            if (!matches(event) || event.kind == EventKind::Start) {
                current_ = SceneToken{event.sender, event.thread, epoch_, ++generation_};
                ended_ = false;
                changingActors_ = false;
                stageStarted_ = false;
            }
        }
        if (!matches(event) || ended_) return false;
        lastApplied_ = ticket.sequence;
        current_->generation = ++generation_;
        if (event.kind == EventKind::Start) {
            ready_ = false;
            pollable_ = false;
            stageStarted_ = false;
        }
        if (event.kind == EventKind::StageStart || event.kind == EventKind::ActorChangeEnd) {
            changingActors_ = false;
            fence.waitingStage = false;
            stageStarted_ = true;
            pollable_ = ticket.sequence == fence.captured;
            ready_ = playing && pollable_;
        }
        if (event.kind == EventKind::Change && !changingActors_) {
            pollable_ = stageStarted_ && !fence.waitingStage && ticket.sequence == fence.captured;
            ready_ = playing && pollable_;
        }
        return true;
    }

    void invalidate() {
        if (current_) current_->generation = ++generation_;
        ready_ = false;
        pollable_ = false;
    }

    void recover(std::uint32_t sender, std::uint32_t thread) {
        current_ = SceneToken{sender, thread, epoch_, ++generation_};
        lastApplied_ = ++sequence_;
        ready_ = true;
        ended_ = false;
        changingActors_ = false;
        stageStarted_ = true;
        pollable_ = true;
    }

    std::optional<SceneToken> current() const { return current_; }
    std::uint64_t revision() const { return sequence_; }
    std::uint64_t epoch() const { return epoch_; }

    bool accepts(const SceneToken& token) const {
        return canRefresh(token) && ready_;
    }

    bool canRefresh(const SceneToken& token) const {
        return current_ && *current_ == token && pollable_ && !ended_ && !changingActors_;
    }

    // Refresh can resume an authorized phase after SexLab's Refresh state, which emits no new StageStart.
    bool refresh(const SceneToken& token, bool playerPresent, bool playing) {
        if (!canRefresh(token)) return false;
        if (!playerPresent) {
            ended_ = true;
            pollable_ = false;
            current_->generation = ++generation_;
        }
        ready_ = playerPresent && playing;
        return ready_;
    }

    bool canRecover(std::uint32_t sender, std::uint32_t thread, std::uint64_t beganAt) const {
        for (const auto& fence : fences_) {
            if (fence.sender == sender && fence.thread == thread) {
                return fence.captured <= beganAt && !fence.ended && !fence.changingActors && !fence.waitingStage;
            }
        }
        return true;
    }

private:
    struct Fence {
        std::uint32_t sender = 0;
        std::uint32_t thread = 0;
        std::uint64_t sequence = 0;
        std::uint64_t captured = 0;
        bool ended = false;
        bool changingActors = false;
        bool waitingStage = false;
    };

    Fence& fenceFor(const SceneEvent& event) {
        for (auto& fence : fences_) {
            if (fence.sender == event.sender && fence.thread == event.thread) return fence;
        }
        auto& fence = fences_[nextFence_++ % fences_.size()];
        fence = Fence{event.sender, event.thread};
        return fence;
    }

    std::array<Fence, 32> fences_{};
    std::size_t nextFence_ = 0;
    std::uint64_t epoch_ = 0;
    std::uint64_t sequence_ = 0;
    std::uint64_t generation_ = 0;
    std::uint64_t lastApplied_ = 0;
    std::optional<SceneToken> current_;
    bool ready_ = false;
    bool ended_ = false;
    bool changingActors_ = false;
    bool stageStarted_ = false;
    bool pollable_ = false;
};

}  // namespace sexmods::optional
