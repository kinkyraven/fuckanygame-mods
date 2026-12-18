// Sends Mod mode lines to Fuck Any Game over UDP, 127.0.0.1:42425.
//
//   fag::SignalSender fag("my-game-slug", {"@var hp 0 100", "@event hit"}, "hp=0");
//   fag.start();
//   fag.send("hp=75\n!hit");
//
// C++20, Windows, link ws2_32. Signal batches share one datagram.
// Streams are refreshed by the game loop, never by this header.
#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>

#include <chrono>
#include <condition_variable>
#include <algorithm>
#include <deque>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace fag {

class StimSender {
public:
    using Clock = std::chrono::steady_clock;
    using Write = std::function<void(const std::string& datagram)>;
    using Now = std::function<Clock::time_point()>;

    static constexpr std::chrono::milliseconds kHeartbeat{2000};
    static constexpr std::chrono::milliseconds kStale{250};
    static constexpr unsigned short kPort = 42425;
    static constexpr std::size_t kQueueLimit = 256;
    static constexpr std::size_t kDatagramLimit = 4096;

    // tags are whole "@tag ..." lines and go out with every heartbeat.
    // Tests pass write and now, then call pump() themselves and skip start().
    StimSender(std::string slug, const std::vector<std::string>& tags, Write write = {}, Now now = Clock::now)
        : prefix_("@game " + std::move(slug) + "\n"), write_(std::move(write)), now_(std::move(now)) {
        heartbeat_ = prefix_.substr(0, prefix_.size() - 1);
        for (const auto& tag : tags) heartbeat_ += "\n" + tag;
        stopAll_ = prefix_ + "~stop";
        datagram_.reserve(kDatagramLimit);
    }

    StimSender(const StimSender&) = delete;
    StimSender& operator=(const StimSender&) = delete;

    ~StimSender() {
        {
            std::lock_guard lock(mutex_);
            stopping_ = true;
            queue_.clear();
            emergencyStop_ = false;
        }
        wake_.notify_one();
        if (worker_.joinable()) worker_.join();
        if (socket_ != INVALID_SOCKET) {
            closesocket(socket_);
        }
        if (winsockStarted_) WSACleanup();
    }

    // Opens the socket and starts the worker thread. Call once.
    void start() {
        if (!write_) {
            WSADATA data{};
            winsockStarted_ = WSAStartup(MAKEWORD(2, 2), &data) == 0;
            if (winsockStarted_) socket_ = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
            if (socket_ != INVALID_SOCKET) {
                u_long nonblocking = 1;
                if (ioctlsocket(socket_, FIONBIO, &nonblocking) == SOCKET_ERROR) {
                    closesocket(socket_);
                    socket_ = INVALID_SOCKET;
                }
            }
            sockaddr_in to{};
            to.sin_family = AF_INET;
            to.sin_port = htons(kPort);
            to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
            write_ = [this, to](const std::string& datagram) {
                if (socket_ == INVALID_SOCKET) return;
                sendto(socket_, datagram.data(), static_cast<int>(datagram.size()), 0,
                       reinterpret_cast<const sockaddr*>(&to), sizeof(to));
            };
        }
        worker_ = std::thread([this] { run(); });
    }

    // Queues a line and returns. Safe from any thread, never waits on the network.
    // Taking a view keeps allocation inside this exception boundary.
    void send(std::string_view line) noexcept {
        if (line.find_first_of("\r\n") == std::string_view::npos) enqueue(line, isStop(line));
    }

private:
    friend class SignalSender;

    void enqueue(std::string_view line, bool stop) noexcept {
        try {
            std::lock_guard lock(mutex_);
            if (stopping_) return;
            if (prefix_.size() > kDatagramLimit || line.size() > kDatagramLimit - prefix_.size()) return;
            const auto capacity = kQueueLimit - (emergencyStop_ ? 1 : 0);
            if (queue_.size() >= capacity) {
                const auto ordinary = std::find_if(queue_.begin(), queue_.end(), [](const Queued& queued) {
                    return !queued.stop;
                });
                if (ordinary != queue_.end()) {
                    queue_.erase(ordinary);
                } else if (stop) {
                    // More distinct stops than the bound can hold are covered
                    // by one global stop. No earlier stop is discarded unsent.
                    queue_.clear();
                    emergencyStop_ = true;
                    wake_.notify_one();
                    return;
                } else {
                    return;
                }
            }
            try {
                queue_.push_back({std::string(line), now_(), stop});
            } catch (...) {
                if (stop) {
                    queue_.clear();
                    emergencyStop_ = true;
                }
            }
        } catch (...) {
            // A failed queue operation must not unwind into a game callback.
        }
        wake_.notify_one();
    }

public:
    // One worker pass: the heartbeat when it is due, then every queued line as
    // its own datagram. Lines that waited longer than kStale are dropped, except stops.
    void pump() noexcept {
        try {
            {
                std::lock_guard lock(mutex_);
                if (stopping_) return;
            }
            const auto now = now_();
            if (!beat_ || now - *beat_ >= kHeartbeat) {
                beat_ = now;
                if (heartbeat_.size() <= kDatagramLimit) writeSafely(heartbeat_);
            }
            for (std::size_t count = 0; count < kQueueLimit; ++count) {
                std::optional<Queued> next;
                bool emergency = false;
                {
                    std::lock_guard lock(mutex_);
                    if (stopping_) return;
                    emergency = std::exchange(emergencyStop_, false);
                    if (!emergency && !queue_.empty()) {
                        next = std::move(queue_.front());
                        queue_.pop_front();
                    }
                }
                if (emergency) {
                    if (!stopAll_.empty()) writeSafely(stopAll_);
                } else if (next) {
                    datagram_.assign(prefix_);
                    datagram_ += next->line;
                    // A slow earlier write can make a later line stale.
                    if (next->stop || now_() - next->queued <= kStale) writeSafely(datagram_);
                } else {
                    break;
                }
            }
        } catch (...) {
            // A test transport or allocation failure must not kill the worker.
        }
    }

private:
    struct Queued {
        std::string line;
        Clock::time_point queued;
        bool stop;
    };

    static bool isStop(std::string_view line) noexcept {
        const auto whitespace = [](char value) { return value == ' ' || value == '\t'; };
        const auto token = [&]() {
            while (!line.empty() && whitespace(line.front())) line.remove_prefix(1);
            const auto end = line.find_first_of(" \t");
            const auto part = line.substr(0, end);
            line.remove_prefix(end == std::string_view::npos ? line.size() : end);
            return part;
        };
        const auto command = token();
        if (command == "~stop") return true;
        if (!(command == "~pain" || command.starts_with("~pain.") || command.starts_with("~pain#") ||
              command == "~pleasure" || command.starts_with("~pleasure.") || command.starts_with("~pleasure#"))) return false;
        bool stopped = false;
        while (!line.empty()) {
            const auto field = token();
            if (field.starts_with("label=")) return stopped;
            if (field.empty()) break;
            if (field.find('=') == std::string_view::npos) return false;
            if (field.starts_with("duration=")) stopped = field == "duration=stop";
        }
        return stopped;
    }

    void writeSafely(const std::string& datagram) noexcept {
        try {
            if (write_) write_(datagram);
        } catch (...) {
        }
    }

    void run() {
        std::unique_lock lock(mutex_);
        while (!stopping_) {
            lock.unlock();
            pump();
            lock.lock();
            wake_.wait_until(lock, beat_.value_or(now_()) + kHeartbeat,
                             [this] { return stopping_ || emergencyStop_ || !queue_.empty(); });
        }
        lock.unlock();
        // Shutdown has discarded queued work. This is the final worker write,
        // and the destructor joins it before releasing the socket or transport.
        if (!stopAll_.empty() && stopAll_.size() <= kDatagramLimit) writeSafely(stopAll_);
    }

    std::string prefix_;
    std::string heartbeat_;
    std::string stopAll_;
    std::string datagram_;  // reserved once; pump() has one consumer
    Write write_;
    Now now_;
    SOCKET socket_ = INVALID_SOCKET;
    bool winsockStarted_ = false;
    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<Queued> queue_;
    std::optional<Clock::time_point> beat_;
    bool stopping_ = false;
    bool emergencyStop_ = false;
    std::thread worker_;
};

// Same transport, with a game-state reset instead of a stimulus stop.
class SignalSender final : private StimSender {
public:
    using StimSender::Clock;
    using StimSender::Write;
    using StimSender::Now;
    using StimSender::start;
    using StimSender::pump;

    SignalSender(std::string slug, const std::vector<std::string>& declarations,
                 std::string resetValues, Write write = {}, Now now = Clock::now)
        : StimSender(std::move(slug), declarations, std::move(write), std::move(now)) {
        stopAll_.clear();
        if (valid(resetValues) && prefix_.size() + resetValues.size() <= kDatagramLimit)
            stopAll_ = prefix_ + resetValues;
    }

    void send(std::string_view payload) noexcept {
        if (valid(payload)) enqueue(payload, false);
    }

    // Discard pending events from the previous session before any new samples.
    void reset() noexcept {
        try {
            std::lock_guard lock(mutex_);
            queue_.clear();
            emergencyStop_ = !stopAll_.empty();
            wake_.notify_one();
        } catch (...) {
            // Never unwind through a game callback.
        }
    }

private:
    static bool valid(std::string_view payload) {
        return !payload.empty() && payload.find_first_of("\r@~") == std::string_view::npos;
    }
};

}  // namespace fag
