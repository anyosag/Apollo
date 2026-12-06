// Tests for src/fork/gamepad_latency.h: how long gamepad states take to reach the virtual pad. A
// standalone program, so CI builds it without the rest of Apollo:
//   g++ -std=c++23 -iquote src tests/fork/header/gamepad_latency_test.cpp

#include "fork/gamepad_latency.h"

#include <cstdio>
#include <string>

using namespace gamepad_latency;
using namespace std::chrono_literals;
using clock_t_ = tracker_t::clock;

static int s_Failures = 0;

#define CHECK(cond) \
  do { \
    if (!(cond)) { \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      s_Failures++; \
    } \
  } while (0)

static bool contains(const std::string &text, const std::string &part) {
  return text.find(part) != std::string::npos;
}

static void test_quiet_window() {
  tracker_t t;
  auto t0 = clock_t_::time_point {} + 1h;

  // Nothing arrived: no line, also once the window is over
  CHECK(!t.take_summary(t0, 10s));
  CHECK(!t.take_summary(t0 + 11s, 10s));
  CHECK(!t.take_summary(t0 + 30s, 10s));
}

static void test_summary() {
  tracker_t t;
  auto t0 = clock_t_::time_point {} + 1h;

  // Three packets 4 ms apart, then one 20 ms later; the first two applied one at a time, the last
  // two as one batched update
  t.arrived(t0);
  t.applied(t0, t0 + 50us, t0 + 150us);
  t.arrived(t0 + 4ms);
  t.applied(t0 + 4ms, t0 + 4ms + 10us, t0 + 4ms + 90us);
  t.arrived(t0 + 8ms);
  t.arrived(t0 + 28ms);
  t.applied(t0 + 8ms, t0 + 28ms + 100us, t0 + 28ms + 400us);

  auto &w = t.window();
  CHECK(w.packets == 4);
  CHECK(w.updates == 3);
  CHECK(w.max_us == 20400);
  CHECK(w.total_us == 150 + 90 + 20400);
  CHECK(w.queued_max_us == 20100);
  CHECK(w.queued_total_us == 50 + 10 + 20100);
  CHECK(w.max_gap_us && *w.max_gap_us == 20000);

  // Not before the window is over
  CHECK(!t.take_summary(t0 + 9s, 10s));

  auto line = t.take_summary(t0 + 10s, 10s);
  CHECK(line.has_value());
  if (line) {
    std::printf("%s\n", line->c_str());
    CHECK(contains(*line, "4 packets in 10.0 s, 3 pad updates"));
    CHECK(contains(*line, "avg 6880 \xC2\xB5s, max 20400 \xC2\xB5s"));
    CHECK(contains(*line, "queued avg 6720 \xC2\xB5s, max 20100 \xC2\xB5s"));
    CHECK(contains(*line, "max gap between packets 20.0 ms"));
  }

  // The next window starts empty
  CHECK(t.window().packets == 0);
  CHECK(!t.take_summary(t0 + 20s, 10s));
}

static void test_gaps_stay_in_their_window() {
  tracker_t t;
  auto t0 = clock_t_::time_point {} + 1h;

  t.arrived(t0);
  CHECK(t.take_summary(t0 + 10s, 10s).has_value());

  // A pause across windows isn't a gap; one packet alone has none
  t.arrived(t0 + 15s);
  t.applied(t0 + 15s, t0 + 15s, t0 + 15s + 80us);
  CHECK(!t.window().max_gap_us);
  auto line = t.take_summary(t0 + 20s, 10s);
  CHECK(line.has_value());
  if (line) {
    CHECK(!contains(*line, "gap"));
    CHECK(contains(*line, "1 packets in 10.0 s, 1 pad updates"));
  }
}

static void test_clock_oddities() {
  tracker_t t;
  auto t0 = clock_t_::time_point {} + 1h;

  // Taken "before" it arrived, or done before taken: never negative, queued never above the total
  t.arrived(t0);
  t.applied(t0, t0 - 5us, t0 + 30us);
  t.applied(t0, t0 + 40us, t0 + 30us);
  CHECK(t.window().queued_max_us == 30);
  CHECK(t.window().max_us == 30);
  t.applied(t0, t0, t0 - 1ms);
  CHECK(t.window().max_us == 30);
  CHECK(t.window().updates == 3);
}

int main() {
  test_quiet_window();
  test_summary();
  test_gaps_stay_in_their_window();
  test_clock_oddities();

  if (s_Failures) {
    std::printf("%d failure(s)\n", s_Failures);
    return 1;
  }
  std::printf("gamepad_latency_test: all passed\n");
  return 0;
}
