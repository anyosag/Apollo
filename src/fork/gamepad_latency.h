/**
 * @file src/fork/gamepad_latency.h
 * @brief How long the client's gamepad states take on this PC: from the control stream handing a
 * packet to input until the virtual pad's update call returns, for a log line every so often.
 *
 * The control stream's thread hands each input packet to `input::passthrough()`, which queues it
 * for the input thread (`task_pool`). That thread batches gamepad states that only move the sticks
 * or triggers into the latest one and calls `platf::gamepad_update()` (ViGEm on Windows). A line
 * says how many packets came, how many updates the pad got, how long the oldest packet of each
 * update took to reach the pad (and how much of that it waited in the queue), and the longest gap
 * between two packets.
 *
 * Header-only, without Boost, so tests can build it on its own. Not thread-safe: Apollo holds a
 * lock around it, since packets arrive on one thread and reach the pad on another.
 */
#pragma once

// standard includes
#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>

namespace gamepad_latency {
  /// One window's numbers
  struct counts_t {
    uint64_t packets = 0;  ///< Gamepad state packets handed over by the control stream
    uint64_t updates = 0;  ///< Virtual pad updates (a batch of packets is one)
    int64_t total_us = 0;  ///< Arrival of each update's oldest packet to its update returning, added up
    int64_t max_us = 0;
    int64_t queued_total_us = 0;  ///< Of that, the time before the input thread took the packet
    int64_t queued_max_us = 0;
    std::optional<int64_t> max_gap_us;  ///< Between two packets of this window; none with fewer than two
  };

  class tracker_t {
  public:
    using clock = std::chrono::steady_clock;

    /// A gamepad state packet handed over by the control stream
    void arrived(clock::time_point at) {
      start(at);
      if (_last_arrival) {
        auto gap = to_us(at - *_last_arrival);
        _window.max_gap_us = std::max(_window.max_gap_us.value_or(0), gap);
      }
      _last_arrival = at;
      _window.packets++;
    }

    /**
     * @brief A virtual pad update returned.
     * @param arrived When the oldest packet in it was handed over.
     * @param taken When the input thread took it off the queue.
     * @param done When the update call returned.
     */
    void applied(clock::time_point arrived, clock::time_point taken, clock::time_point done) {
      start(done);
      auto total = std::max<int64_t>(0, to_us(done - arrived));
      auto queued = std::clamp<int64_t>(to_us(taken - arrived), 0, total);

      _window.updates++;
      _window.total_us += total;
      _window.max_us = std::max(_window.max_us, total);
      _window.queued_total_us += queued;
      _window.queued_max_us = std::max(_window.queued_max_us, queued);
    }

    /**
     * @brief The line for the time since the last one, once `every` has passed and packets arrived
     * in it. Nothing otherwise; a window without packets is dropped quietly.
     */
    std::optional<std::string> take_summary(clock::time_point now, clock::duration every) {
      start(now);
      if (now - _window_start < every) {
        return std::nullopt;
      }

      std::optional<std::string> line;
      if (_window.packets) {
        auto seconds = std::chrono::duration<double>(now - _window_start).count();
        line = describe(_window, seconds);
      }

      _window = {};
      _window_start = now;
      _last_arrival.reset();  // Gaps are between packets of one window, so a pause between windows isn't one
      return line;
    }

    const counts_t &window() const {
      return _window;
    }

    static std::string describe(const counts_t &c, double seconds) {
      char buffer[256];
      auto avg = [](int64_t total, uint64_t n) {
        return n ? (double) total / (double) n : 0.0;
      };
      std::snprintf(buffer, sizeof(buffer), "%llu packets in %.1f s, %llu pad updates; to apply avg %.0f \xC2\xB5s, max %lld \xC2\xB5s (queued avg %.0f \xC2\xB5s, max %lld \xC2\xB5s)", (unsigned long long) c.packets, seconds, (unsigned long long) c.updates, avg(c.total_us, c.updates), (long long) c.max_us, avg(c.queued_total_us, c.updates), (long long) c.queued_max_us);
      std::string text = buffer;
      if (c.max_gap_us) {
        std::snprintf(buffer, sizeof(buffer), "; max gap between packets %.1f ms", (double) *c.max_gap_us / 1000.0);
        text += buffer;
      }
      return text;
    }

  private:
    static int64_t to_us(clock::duration d) {
      return std::chrono::duration_cast<std::chrono::microseconds>(d).count();
    }

    void start(clock::time_point now) {
      if (!_started) {
        _started = true;
        _window_start = now;
      }
    }

    bool _started = false;
    clock::time_point _window_start;
    std::optional<clock::time_point> _last_arrival;
    counts_t _window;
  };
}  // namespace gamepad_latency
