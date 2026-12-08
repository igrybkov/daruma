#pragma once

// Yesterday's activity, as Habitica asks it at the start of a day: the
// dailies left open yesterday, to check off before the new day starts.
//
// Plain C++ with no ESPHome includes, so a host test can check it
// (tests/test_habitica_yesterday.cpp). Times come in as arguments.
//
// open() fetches the list. HA renders it as lines (packages/habitica.yaml):
//
//   Y                    the list follows
//   D  <uid>  <title>    one open daily of yesterday
//
// With none, the day starts at once, as in Habitica. Ticks stay on the
// device until Start: then each goes to HA, one at a time, and the day
// starts after the last. A tick HA refuses stops it there, so the daily
// is not counted as missed.

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace Daruma {

struct YesterdayDaily {
  std::string uid;
  std::string title;
  bool ticked{false};
};

class HabiticaYesterday {
 public:
  enum class State {
    IDLE,       // Nothing to show.
    LOADING,    // Fetching the list.
    SHOWN,      // The list, waiting for Start.
    FAILED,     // The list did not come; Start still works.
    RECORDING,  // Sending the ticks.
    STARTING,   // Start pressed; waiting for HA to start the day.
  };
  enum class Notice { NONE, TICK_FAILED, START_FAILED };
  using Fetch = std::function<void(int generation)>;
  using Tick = std::function<void(const std::string &uid)>;
  using Start = std::function<void()>;

  void set_fetcher(Fetch f) { this->fetch_ = std::move(f); }
  void set_ticker(Tick t) { this->tick_ = std::move(t); }
  void set_starter(Start s) { this->start_ = std::move(s); }
  void set_timeout(uint32_t ms) { this->timeout_ms_ = ms; }

  // A Habitica app opened while the day waits.
  void open(uint32_t now) {
    if (this->busy())
      return;
    this->dailies_.clear();
    this->notice_ = Notice::NONE;
    this->state_ = State::LOADING;
    this->since_ = now;
    if (this->fetch_)
      this->fetch_(++this->generation_);
  }
  // The app was left: a list nobody started goes.
  void close() {
    if (!this->busy())
      this->state_ = State::IDLE;
  }
  // HA took Start my day away: the day started.
  void day_started() {
    this->state_ = State::IDLE;
    this->dailies_.clear();
  }

  void on_list(int generation, const std::string &text, uint32_t now) {
    if (generation != this->generation_ || this->state_ != State::LOADING)
      return;
    if (!yesterday_parse(text, this->dailies_)) {
      this->state_ = State::FAILED;
      return;
    }
    if (this->dailies_.empty()) {
      this->start(now);  // Nothing to check off: the day starts.
      return;
    }
    this->state_ = State::SHOWN;
  }
  void on_list_error(int generation) {
    if (generation == this->generation_ && this->state_ == State::LOADING)
      this->state_ = State::FAILED;
  }

  void toggle(size_t index) {
    if (this->state_ == State::SHOWN && index < this->dailies_.size())  // pragma: no mutate (<= is out of bounds)
      this->dailies_[index].ticked = !this->dailies_[index].ticked;
  }

  // Start my new day: the ticks go first, then the day starts.
  void start(uint32_t now) {
    if (this->busy() || this->state_ == State::IDLE)
      return;
    this->notice_ = Notice::NONE;
    this->queue_.clear();
    for (const YesterdayDaily &d : this->dailies_) {
      if (d.ticked)
        this->queue_.push_back(d.uid);
    }
    this->state_ = State::RECORDING;
    this->next_(now);
  }

  // HA's answer to the tick on its way.
  void on_tick(bool ok, uint32_t now) {
    if (this->state_ != State::RECORDING)
      return;
    if (!ok) {
      this->fail_(Notice::TICK_FAILED);
      return;
    }
    this->queue_.erase(this->queue_.begin());
    this->next_(now);
  }

  // Call often: a tick or a start with no answer gives up.
  void loop(uint32_t now) {
    if (!this->busy() || now - this->since_ < this->timeout_ms_)
      return;
    this->fail_(this->state_ == State::RECORDING ? Notice::TICK_FAILED : Notice::START_FAILED);
  }

  State state() const { return this->state_; }
  // The sheet covers the app while this is true.
  bool active() const { return this->state_ != State::IDLE; }
  // Sending ticks or starting: a tap waits.
  bool busy() const { return this->state_ == State::RECORDING || this->state_ == State::STARTING; }
  const std::vector<YesterdayDaily> &dailies() const { return this->dailies_; }
  Notice notice() const { return this->notice_; }

  // Splits a fetched reply into dailies. False when it is not one.
  static bool yesterday_parse(const std::string &text, std::vector<YesterdayDaily> &out) {
    out.clear();
    bool list = false;
    size_t from = 0;
    while (from < text.size()) {  // pragma: no mutate
      size_t end = text.find('\n', from);
      if (end == std::string::npos)
        end = text.size();
      const std::string line = text.substr(from, end - from);
      from = end + 1;
      if (line == "Y") {
        list = true;
        continue;
      }
      const size_t a = line.find('\t');
      const size_t b = a == std::string::npos ? a : line.find('\t', a + 1);
      if (line.compare(0, 2, "D\t") != 0 || b == std::string::npos || b == a + 1)
        continue;
      out.push_back(YesterdayDaily{line.substr(a + 1, b - a - 1), line.substr(b + 1)});
    }
    return list;
  }

 protected:
  void next_(uint32_t now) {
    this->since_ = now;
    if (!this->queue_.empty()) {
      if (this->tick_)
        this->tick_(this->queue_.front());
      return;
    }
    this->state_ = State::STARTING;
    if (this->start_)
      this->start_();
  }

  // Back to the list, ticks kept, with a notice. Start tries again.
  void fail_(Notice notice) {
    this->notice_ = notice;
    this->state_ = this->dailies_.empty() ? State::FAILED : State::SHOWN;
  }

  Fetch fetch_;
  Tick tick_;
  Start start_;
  uint32_t timeout_ms_{30000};
  State state_{State::IDLE};
  Notice notice_{Notice::NONE};
  std::vector<YesterdayDaily> dailies_;
  std::vector<std::string> queue_;  // Ticks still to send; the front is on its way.
  int generation_{0};               // pragma: no mutate
  uint32_t since_{0};               // When the current step began. pragma: no mutate
};

}  // namespace Daruma
