// Tests for fag_stim.hpp. A fake clock and a captured write stand in for time and the socket.
#include "fag_stim.hpp"

#include "check.hpp"

#include <stdexcept>

using namespace std::chrono_literals;

namespace {

struct Fake {
    fag::StimSender::Clock::time_point now{};
    std::vector<std::string> sent;
    fag::StimSender sender{"my-game",
                           {"@tag groin_hit Groin and butt hits", "@tag healing play=off Healing"},
                           [this](const std::string& datagram) { sent.push_back(datagram); },
                           [this] { return now; }};

    std::vector<std::string> pump() {
        sent.clear();
        sender.pump();
        return sent;
    }
};

const std::string kHeartbeat = "@game my-game\n@tag groin_hit Groin and butt hits\n@tag healing play=off Healing";

void every_line_is_its_own_datagram_with_the_game_prefix() {
    Fake fake;
    fake.pump();
    fake.sender.send("~pain.slash intensity=90 duration=0.3");
    fake.sender.send("~pleasure.thrust intensity=50 duration=0.4 label=Jump");
    const auto sent = fake.pump();
    CHECK_EQ(sent.size(), 2u);
    CHECK_EQ(sent[0], "@game my-game\n~pain.slash intensity=90 duration=0.3");
    CHECK_EQ(sent[1], "@game my-game\n~pleasure.thrust intensity=50 duration=0.4 label=Jump");
    CHECK(fake.pump().empty());
}

void heartbeat_goes_out_on_start_and_every_two_seconds() {
    Fake fake;
    fake.sender.send("~stop");
    auto sent = fake.pump();
    CHECK_EQ(sent.size(), 2u);
    CHECK_EQ(sent[0], kHeartbeat);  // before the first line, so its tags are declared

    fake.now += 1999ms;
    CHECK(fake.pump().empty());
    fake.now += 1ms;
    sent = fake.pump();
    CHECK_EQ(sent.size(), 1u);
    CHECK_EQ(sent[0], kHeartbeat);
    fake.now += 1999ms;
    CHECK(fake.pump().empty());
}

void a_game_with_no_tags_sends_only_the_hello() {
    std::vector<std::string> sent;
    fag::StimSender sender("my-game", {}, [&](const std::string& datagram) { sent.push_back(datagram); });
    sender.pump();
    CHECK_EQ(sent.size(), 1u);
    CHECK_EQ(sent[0], "@game my-game");
}

void stale_lines_are_dropped_but_stops_are_not() {
    Fake fake;
    fake.pump();
    fake.sender.send("~pain.slash intensity=90 duration=0.3");
    fake.now += 250ms;
    CHECK_EQ(fake.pump().size(), 1u);  // 250 ms old is still fresh

    fake.sender.send("~pain.slash intensity=90 duration=0.3");
    fake.sender.send("~pleasure.stroke#pleasure location=body intensity=45 hz=1.18 ttl=1");
    fake.sender.send("~pleasure.stroke#pleasure duration=stop");
    fake.sender.send("~stop");
    fake.now += 251ms;
    const auto sent = fake.pump();
    CHECK_EQ(sent.size(), 2u);
    CHECK_EQ(sent[0], "@game my-game\n~pleasure.stroke#pleasure duration=stop");
    CHECK_EQ(sent[1], "@game my-game\n~stop");
}

void stop_fields_are_parsed_before_the_label() {
    Fake fake;
    fake.pump();
    fake.sender.send("~pain.slash duration=0.3 label=Enemy duration=stop");
    fake.sender.send("~pain.slash duration=stopped");
    fake.sender.send("~pain.slash duration=stop duration=0.3");
    fake.sender.send("~stopped");
    fake.sender.send("~painful duration=stop");
    fake.sender.send("~pain.slash#one duration=stop label=Enemy duration=0.3");
    fake.sender.send(" \t~stop \t");
    fake.now += 251ms;
    const auto sent = fake.pump();
    CHECK_EQ(sent.size(), 2u);
    CHECK_EQ(sent[0], "@game my-game\n~pain.slash#one duration=stop label=Enemy duration=0.3");
    CHECK_EQ(sent[1], "@game my-game\n \t~stop \t");
}

void age_is_checked_immediately_before_each_write() {
    fag::StimSender::Clock::time_point now{};
    std::vector<std::string> sent;
    bool slow = false;
    fag::StimSender sender("my-game", {}, [&](const std::string& datagram) {
        sent.push_back(datagram);
        if (slow) now += 300ms;
    }, [&] { return now; });
    sender.pump();
    sent.clear();
    sender.send("~pain intensity=80 duration=0.3 label=First");
    sender.send("~pain intensity=80 duration=0.3 label=Second");
    sender.send("~stop");
    slow = true;
    sender.pump();
    CHECK_EQ(sent.size(), 2u);
    CHECK_EQ(sent[0], "@game my-game\n~pain intensity=80 duration=0.3 label=First");
    CHECK_EQ(sent[1], "@game my-game\n~stop");
}

void queue_overflow_evicts_ordinary_lines_and_preserves_stops() {
    Fake fake;
    fake.pump();
    fake.sender.send("~pleasure.stroke#pleasure duration=stop");
    for (std::size_t i = 0; i < 100000; ++i) fake.sender.send("~pain intensity=80 duration=0.3");
    const auto sent = fake.pump();
    CHECK_EQ(sent.size(), fag::StimSender::kQueueLimit);
    CHECK_EQ(sent[0], "@game my-game\n~pleasure.stroke#pleasure duration=stop");
    CHECK(fake.pump().empty());
}

void stop_overflow_coalesces_into_one_global_stop() {
    Fake fake;
    fake.pump();
    for (std::size_t i = 0; i < fag::StimSender::kQueueLimit + 1; ++i) {
        fake.sender.send("~pain#" + std::to_string(i) + " duration=stop");
    }
    for (std::size_t i = 0; i < fag::StimSender::kQueueLimit; ++i) {
        fake.sender.send("~pain intensity=80 duration=0.3");
    }
    const auto sent = fake.pump();
    CHECK_EQ(sent.size(), fag::StimSender::kQueueLimit);
    CHECK_EQ(sent[0], "@game my-game\n~stop");
    CHECK(fake.pump().empty());
}

void datagram_size_includes_the_game_prefix() {
    Fake fake;
    fake.pump();
    const auto prefixSize = std::string_view("@game my-game\n").size();
    fake.sender.send(std::string(fag::StimSender::kDatagramLimit - prefixSize, 'a'));
    fake.sender.send(std::string(fag::StimSender::kDatagramLimit - prefixSize + 1, 'a'));
    fake.sender.send("~pain\n~stop");
    const auto sent = fake.pump();
    CHECK_EQ(sent.size(), 1u);
    CHECK_EQ(sent[0].size(), fag::StimSender::kDatagramLimit);
}

void transport_and_queue_failures_do_not_escape() {
    fag::StimSender::Clock::time_point now{};
    bool failQueue = false;
    std::size_t writes = 0;
    fag::StimSender sender("my-game", {}, [&](const std::string&) {
        ++writes;
        throw std::runtime_error("Transport unavailable");
    }, [&] {
        if (failQueue) throw std::bad_alloc();
        return now;
    });
    static_assert(noexcept(sender.send("~stop")));
    sender.pump();
    failQueue = true;
    sender.send("~pain duration=0.3");
    sender.send("~stop");
    failQueue = false;
    sender.pump();
    CHECK_EQ(writes, 2u);  // heartbeat and the stop recovered after failed enqueue
}

// The one test on the real clock: start() runs the worker, which wakes for a queued line.
void the_worker_thread_sends_without_pump() {
    std::mutex mutex;
    std::vector<std::string> sent;
    fag::StimSender sender("my-game", {}, [&](const std::string& datagram) {
        std::lock_guard lock(mutex);
        sent.push_back(datagram);
    });
    sender.start();
    sender.send("~stop");
    const auto deadline = fag::StimSender::Clock::now() + 5s;
    for (;;) {
        {
            std::lock_guard lock(mutex);
            if (sent.size() == 2 || fag::StimSender::Clock::now() > deadline) break;
        }
        std::this_thread::sleep_for(1ms);
    }
    std::lock_guard lock(mutex);
    CHECK_EQ(sent.size(), 2u);
    if (sent.size() == 2) {
        CHECK_EQ(sent[0], "@game my-game");
        CHECK_EQ(sent[1], "@game my-game\n~stop");
    }
}

void destruction_sends_the_final_global_stop() {
    std::mutex mutex;
    std::condition_variable changed;
    std::vector<std::string> sent;
    bool streamSent = false;
    bool streamObserved = false;
    {
        fag::StimSender sender("my-game", {}, [&](const std::string& datagram) {
            std::lock_guard lock(mutex);
            sent.push_back(datagram);
            if (datagram.find("~pleasure.stroke") != std::string::npos) streamSent = true;
            changed.notify_one();
        });
        sender.start();
        sender.send("~pleasure.stroke#moving intensity=45 ttl=1");
        std::unique_lock lock(mutex);
        streamObserved = changed.wait_for(lock, 5s, [&] { return streamSent; });
        lock.unlock();
        // No stop is queued by the caller. Shutdown must cover every active key.
        sender.send("~pain intensity=80 duration=0.3 label=Queued");
    }
    CHECK(streamObserved);
    CHECK(!sent.empty());
    if (sent.empty()) return;
    CHECK_EQ(sent.back(), "@game my-game\n~stop");
    const auto stop = std::find(sent.begin(), sent.end(), "@game my-game\n~stop");
    CHECK(stop == std::prev(sent.end()));
}

void a_failed_final_write_does_not_escape_destruction() {
    std::mutex mutex;
    std::condition_variable changed;
    bool heartbeat = false;
    bool heartbeatObserved = false;
    bool finalStopAttempted = false;
    {
        fag::StimSender sender("my-game", {}, [&](const std::string& datagram) {
            std::lock_guard lock(mutex);
            if (datagram == "@game my-game\n~stop") {
                finalStopAttempted = true;
                throw std::runtime_error("Transport unavailable");
            }
            heartbeat = true;
            changed.notify_one();
        });
        sender.start();
        std::unique_lock lock(mutex);
        heartbeatObserved = changed.wait_for(lock, 5s, [&] { return heartbeat; });
    }
    CHECK(heartbeatObserved);
    CHECK(finalStopAttempted);
}

void signal_batches_reset_without_stimuli() {
    std::vector<std::string> sent;
    fag::SignalSender sender("test", {"@var hp 0 100", "@event hit"}, "hp=0",
                             [&](const std::string& packet) { sent.push_back(packet); });
    sender.send("hp=30\n!hit");
    sender.send("hp=20\n~stop");
    sender.send("!hit\n@game other");
    sender.pump();
    CHECK_EQ(sent.size(), 2u);
    CHECK_EQ(sent.at(0), "@game test\n@var hp 0 100\n@event hit");
    CHECK_EQ(sent.at(1), "@game test\nhp=30\n!hit");
    sender.send("!hit");
    sender.reset();
    sender.send("hp=100");
    sender.pump();
    CHECK_EQ(sent.size(), 4u);
    CHECK_EQ(sent.at(2), "@game test\nhp=0");
    CHECK_EQ(sent.at(3), "@game test\nhp=100");
}

void signal_shutdown_only_writes_declared_reset_values() {
    for (const std::string reset : {"", "hp=0\nactive=0"}) {
        std::vector<std::string> sent;
        {
            fag::SignalSender sender("test", {}, reset,
                                     [&](const std::string& packet) { sent.push_back(packet); });
            sender.start();
        }
        for (const auto& packet : sent) CHECK(packet.find('~') == std::string::npos);
        if (!reset.empty()) CHECK_EQ(sent.at(sent.size() - 1), "@game test\n" + reset);
    }
}

}  // namespace

int main() {
    RUN(signal_batches_reset_without_stimuli);
    RUN(signal_shutdown_only_writes_declared_reset_values);
    RUN(every_line_is_its_own_datagram_with_the_game_prefix);
    RUN(heartbeat_goes_out_on_start_and_every_two_seconds);
    RUN(a_game_with_no_tags_sends_only_the_hello);
    RUN(stale_lines_are_dropped_but_stops_are_not);
    RUN(stop_fields_are_parsed_before_the_label);
    RUN(age_is_checked_immediately_before_each_write);
    RUN(queue_overflow_evicts_ordinary_lines_and_preserves_stops);
    RUN(stop_overflow_coalesces_into_one_global_stop);
    RUN(datagram_size_includes_the_game_prefix);
    RUN(transport_and_queue_failures_do_not_escape);
    RUN(the_worker_thread_sends_without_pump);
    RUN(destruction_sends_the_final_global_stop);
    RUN(a_failed_final_write_does_not_escape_destruction);
    return check::report("fag_stim_test");
}
