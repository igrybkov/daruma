// Host test of yesterday's activity (daruma_habitica/yesterday.h).
//
//   c++ -std=c++17 -Wall -Wextra -I src tests/test_habitica_yesterday.cpp \
//       -o /tmp/test_habitica_yesterday && /tmp/test_habitica_yesterday

#include <cstdio>
#include <string>
#include <vector>

#include "esphome/components/daruma_habitica/yesterday.h"

using namespace Daruma;
using State = HabiticaYesterday::State;
using Notice = HabiticaYesterday::Notice;

static int failures = 0;

#define CHECK(cond) \
  do { \
    if (!(cond)) { \
      std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      failures++; \
    } \
  } while (0)

static const char *const TWO = "Y\nD\tu1\tStretch\nD\tu2\tRead 10 pages";

// A sheet wired to records of what it asked HA for.
struct Rig {
  HabiticaYesterday y;
  std::vector<int> fetched;
  std::vector<std::string> calls;  // "tick:<uid>" and "start", in order.
  Rig() {
    y.set_fetcher([this](int g) { fetched.emplace_back(g); });
    y.set_ticker([this](const std::string &uid) { calls.emplace_back("tick:" + uid); });
    y.set_starter([this]() { calls.emplace_back("start"); });
    y.set_timeout(1000);
  }
  void shown() {
    y.open(0);
    y.on_list(fetched.back(), TWO, 0);
  }
};

static void test_parse() {
  std::vector<YesterdayDaily> out;
  CHECK(HabiticaYesterday::yesterday_parse(TWO, out));
  CHECK(out.size() == 2 && out[0].uid == "u1" && out[0].title == "Stretch" && !out[0].ticked);
  CHECK(out[1].uid == "u2" && out[1].title == "Read 10 pages");
  // A title may hold anything but a newline; bad lines are skipped.
  CHECK(HabiticaYesterday::yesterday_parse(
      "Y\nD\tu3\tA\tB\nD\t\tno uid\nD\t\tx\ty\nD\tu4\nX\tu5\tt\nXD\tu7\tt\nD\tu6\t", out));
  CHECK(out.size() == 2 && out[0].title == "A\tB" && out[1].uid == "u6" && out[1].title.empty());
  CHECK(HabiticaYesterday::yesterday_parse("Y", out) && out.empty());
  // Not a list: no Y line.
  CHECK(!HabiticaYesterday::yesterday_parse("D\tu1\tStretch", out) && out.size() == 1);
  CHECK(!HabiticaYesterday::yesterday_parse("", out) && out.empty());
}

static void test_open_and_list() {
  Rig r;
  CHECK(r.y.state() == State::IDLE && !r.y.active());
  r.y.open(0);
  CHECK(r.y.state() == State::LOADING && r.y.active() && r.fetched.size() == 1);
  r.y.on_list(r.fetched.back() + 1, TWO, 0);  // An old fetch's reply.
  CHECK(r.y.state() == State::LOADING);
  r.y.on_list(r.fetched.back(), TWO, 0);
  CHECK(r.y.state() == State::SHOWN && r.y.dailies().size() == 2);
  r.y.on_list(r.fetched.back(), "Y", 0);  // Late: already shown.
  CHECK(r.y.dailies().size() == 2);
  // Leaving drops it; opening again fetches again.
  r.y.close();
  CHECK(!r.y.active());
  r.y.open(0);
  CHECK(r.fetched.size() == 2 && r.fetched[1] == r.fetched[0] + 1 && r.y.dailies().empty());
}

static void test_nothing_open_starts_at_once() {
  Rig r;
  r.y.open(0);
  r.y.on_list(r.fetched.back(), "Y", 0);
  CHECK(r.calls == std::vector<std::string>{"start"} && r.y.state() == State::STARTING);
  r.y.day_started();
  CHECK(!r.y.active());
}

static void test_ticks_go_before_start() {
  Rig r;
  r.shown();
  r.y.toggle(1);
  r.y.toggle(0);
  r.y.toggle(0);  // Changed its mind.
  r.y.toggle(5);  // No such row.
  CHECK(!r.y.dailies()[0].ticked && r.y.dailies()[1].ticked);
  r.y.start(0);
  CHECK(r.y.state() == State::RECORDING && r.y.busy());
  CHECK(r.calls == std::vector<std::string>{"tick:u2"});
  r.y.toggle(0);  // Busy: no change.
  CHECK(!r.y.dailies()[0].ticked);
  r.y.start(0);  // A second Start sends nothing more.
  r.y.open(0);   // Nor does opening again.
  CHECK(r.calls.size() == 1 && r.fetched.size() == 1);
  r.y.close();  // Leaving while it records keeps it going.
  CHECK(r.y.busy());
  r.y.on_tick(true, 0);
  CHECK(r.calls == (std::vector<std::string>{"tick:u2", "start"}) && r.y.state() == State::STARTING);
  r.y.on_tick(true, 0);  // A late answer changes nothing.
  CHECK(r.calls.size() == 2);
  r.y.day_started();
  CHECK(r.y.state() == State::IDLE && r.y.dailies().empty());
}

static void test_ticks_one_at_a_time() {
  Rig r;
  r.shown();
  r.y.toggle(0);
  r.y.toggle(1);
  r.y.start(0);
  CHECK(r.calls == std::vector<std::string>{"tick:u1"});
  r.y.on_tick(true, 0);
  CHECK(r.calls == (std::vector<std::string>{"tick:u1", "tick:u2"}));
  r.y.on_tick(true, 0);
  CHECK(r.calls.back() == "start");
}

static void test_a_refused_tick_stops_the_start() {
  Rig r;
  r.shown();
  r.y.toggle(0);
  r.y.toggle(1);
  r.y.start(0);
  r.y.on_tick(false, 0);
  CHECK(r.y.state() == State::SHOWN && r.y.notice() == Notice::TICK_FAILED);
  CHECK(r.calls.size() == 1);                                 // No start.
  CHECK(r.y.dailies()[0].ticked && r.y.dailies()[1].ticked);  // Ticks kept.
  // Start again: every tick goes again, then the day.
  r.y.start(0);
  CHECK(r.y.notice() == Notice::NONE && r.calls.back() == "tick:u1");
  r.y.on_tick(true, 0);
  r.y.on_tick(true, 0);
  CHECK(r.calls.back() == "start");
}

static void test_no_answer_gives_up() {
  Rig r;
  r.shown();
  r.y.toggle(0);
  r.y.start(100);
  r.y.loop(1099);
  CHECK(r.y.state() == State::RECORDING);
  r.y.loop(1100);
  CHECK(r.y.state() == State::SHOWN && r.y.notice() == Notice::TICK_FAILED);
  // The day does not start in time either.
  r.y.start(2000);
  r.y.on_tick(true, 2500);
  CHECK(r.y.state() == State::STARTING);
  r.y.loop(3499);
  CHECK(r.y.state() == State::STARTING);
  r.y.loop(3500);
  CHECK(r.y.state() == State::SHOWN && r.y.notice() == Notice::START_FAILED);
  // Nothing waits while the list shows.
  r.y.loop(99999);
  CHECK(r.y.state() == State::SHOWN);
}

static void test_the_default_timeout() {
  HabiticaYesterday y;
  std::vector<int> fetched;
  y.set_fetcher([&fetched](int g) { fetched.emplace_back(g); });
  y.open(0);
  y.on_list(fetched.back(), "Y\nD\tu1\tStretch", 0);
  y.toggle(0);
  y.start(0);
  y.loop(29999);
  CHECK(y.state() == State::RECORDING);
  y.loop(30000);
  CHECK(y.state() == State::SHOWN);
}

static void test_a_list_that_fails() {
  Rig r;
  r.y.open(0);
  r.y.on_list_error(r.fetched.back() + 1);  // An old fetch's error.
  CHECK(r.y.state() == State::LOADING);
  r.y.on_list_error(r.fetched.back());
  CHECK(r.y.state() == State::FAILED && r.y.active());
  r.y.on_list_error(r.fetched.back());  // Twice: still failed.
  CHECK(r.y.state() == State::FAILED);
  // Start still starts the day, with nothing to send.
  r.y.start(0);
  CHECK(r.calls == std::vector<std::string>{"start"});
  // No answer: back to the failed sheet.
  r.y.loop(1000);
  CHECK(r.y.state() == State::FAILED && r.y.notice() == Notice::START_FAILED);
  // A reply that is not a list fails too.
  Rig bad;
  bad.y.open(0);
  bad.y.on_list(bad.fetched.back(), "nonsense", 0);
  CHECK(bad.y.state() == State::FAILED);
  // Start does nothing before anything opened.
  Rig idle;
  idle.y.start(0);
  CHECK(idle.calls.empty() && !idle.y.active());
}

int main() {
  test_parse();
  test_open_and_list();
  test_nothing_open_starts_at_once();
  test_ticks_go_before_start();
  test_ticks_one_at_a_time();
  test_a_refused_tick_stops_the_start();
  test_no_answer_gives_up();
  test_the_default_timeout();
  test_a_list_that_fails();
  if (failures == 0)
    std::printf("All yesterday tests passed\n");
  return failures == 0 ? 0 : 1;
}
