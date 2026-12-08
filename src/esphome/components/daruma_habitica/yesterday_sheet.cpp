// Yesterday's activity on screen: Habitica's start-of-day list, over the
// Habitica apps while the day waits. The data and the order of the HA
// calls live in yesterday.h; this file wraps the apps and draws.

#include <algorithm>

#include "esphome/components/daruma/draw.h"
#include "esphome/components/daruma/text.h"
#include "esphome/components/daruma/ui_tree.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"
#include "habitica_app.h"

namespace Daruma {

using esphome::Color;
using esphome::display::TextAlign;

static const char *const TAG = "daruma_habitica";
static const std::string PREFIX = "habitica.";
// A checked daily keeps its meaning on every theme, as in the Tasks app.
static const Color DONE_COLOR(46, 160, 87);

void HabiticaApp::set_yesterday_apps(const std::string &ids) {
  this->yesterday_apps_.clear();
  for (std::string id : split_words(ids)) {
    id.erase(0, id.find_first_not_of(' '));
    id.erase(id.find_last_not_of(' ') + 1);
    if (!id.empty())
      this->yesterday_apps_.push_back(id);
  }
}

// HA offers Start my day: the day has not started yet.
bool HabiticaApp::day_waits_() const {
  return this->start_button_ >= 0 && this->connected_ && this->buttons_[this->start_button_].available;
}

// The day started, here or anywhere: the covered app loads today's data.
void HabiticaApp::day_started_() {
  ESP_LOGI(TAG, "The day started");
  this->yesterday_.day_started();
  if (!this->covering_.empty()) {
    this->covering_.clear();
    if (this->cover_open_)
      this->cover_open_();
  }
  this->changed_();
}

// Once every app is on the board, the listed ones open through the sheet.
void HabiticaApp::wrap_apps_() {
  this->wrapped_ = true;
  this->yesterday_.set_starter([this]() {
    if (this->start_button_ >= 0)
      this->press_(this->start_button_);
  });
  for (const std::string &id : this->yesterday_apps_) {
    App *app = this->hub_->find_app(id);
    if (app == nullptr) {
      ESP_LOGW(TAG, "No app '%s' to show yesterday's activity in", id.c_str());
      continue;
    }
    this->wrap_app_(app);
  }
}

void HabiticaApp::wrap_app_(App *app) {
  const std::string id = app->id;
  auto open = app->on_open;
  auto close = app->on_close;
  auto draw = app->draw;
  auto input = app->input;
  auto back = app->back;
  app->on_open = [this, id, open]() {
    if (!this->day_waits_()) {
      if (open)
        open();
      return;
    }
    this->covering_ = id;
    this->cover_open_ = open;
    this->sheet_first_ = 0;
    this->sheet_focus_.reset();
    this->yesterday_.open(esphome::millis());
  };
  app->on_close = [this, id, close]() {
    if (this->covering_ == id) {
      this->covering_.clear();
      this->yesterday_.close();
    }
    if (close)
      close();
  };
  app->draw = [this, id, draw](AppView &v) {
    if (this->covers_(id)) {
      this->draw_yesterday_(v);
    } else if (draw) {
      draw(v);
    }
  };
  app->input = [this, id, input](Input in, int x, int y) {
    if (this->covers_(id))
      return this->yesterday_input_(in, x, y);
    return input ? input(in, x, y) : false;
  };
  // Back leaves the app: its list under the sheet is yesterday's.
  app->back = [this, id, back]() { return this->covers_(id) ? false : (back ? back() : false); };
}

std::string HabiticaApp::yesterday_notice_() const {
  switch (this->yesterday_.notice()) {
    case HabiticaYesterday::Notice::TICK_FAILED:
      return this->word_("tick_failed");
    case HabiticaYesterday::Notice::START_FAILED:
      return this->word_("start_failed");
    default:
      return "";
  }
}

// The title, the dailies to check off, and Start my new day at the bottom.
void HabiticaApp::draw_yesterday_(AppView &v) {
  auto &it = v.display;
  const Theme &t = v.theme;
  this->sheet_targets_.clear();
  const int pad = v.px(8);
  const std::string title = this->word_("yesterday");
  it.print(v.x + pad, v.y + pad + v.px(6), v.small, t.on(t.panel, t.ink), TextAlign::CENTER_LEFT,
           fit_text(it, v.small, title, v.w - 2 * pad).c_str(), t.panel);
  UiTree::add("text", title, Rect{v.x + pad, v.y + pad, v.w - 2 * pad, v.px(16)});

  const HabiticaYesterday::State state = this->yesterday_.state();
  const bool loading = state == HabiticaYesterday::State::LOADING;
  const Rect button{v.x + pad, v.y + v.h - pad - v.px(32), v.w - 2 * pad, v.px(32)};
  const std::string notice = this->yesterday_notice_();
  const int notice_h = notice.empty() ? 0 : v.px(20);
  const Rect area{v.x + pad, v.y + pad + v.px(18), v.w - 2 * pad,
                  button.y - v.px(6) - notice_h - (v.y + pad + v.px(18))};
  if (loading || state == HabiticaYesterday::State::FAILED) {
    const std::string message = this->word_(loading ? "loading" : "yesterday_error");
    it.print(area.cx(), area.cy(), v.small, t.on(t.panel, t.muted), TextAlign::CENTER,
             fit_text(it, v.small, message, area.w).c_str(), t.panel);
    UiTree::add("text", message, area);
  } else {
    this->draw_yesterday_rows_(v, area);
  }
  if (!notice.empty()) {
    it.print(v.x + v.w / 2, button.y - v.px(4) - notice_h / 2, v.small, t.on(t.panel, t.color(PREFIX + "hp")),
             TextAlign::CENTER, fit_text(it, v.small, notice, v.w - 2 * pad).c_str(), t.panel);
    UiTree::add("notice", notice, Rect{v.x, button.y - v.px(4) - notice_h, v.w, notice_h});
  }
  if (loading)
    return;
  // Start my new day; "Starting…" while the ticks and the start are on their way.
  const std::string label = this->word_(this->yesterday_.busy() ? "starting" : "new_day");
  const bool focused = v.focus && this->sheet_focus_.index() == (int) this->yesterday_.dailies().size();
  const Color fill_color = t.on(t.panel, t.accent);
  if (focused)
    Utilities::Draw::roundedRectangle(&it, button.x - v.px(3), button.y - v.px(3), button.w + v.px(6),
                                      button.h + v.px(6), v.px(13), t.on(t.panel, t.focus_color()));
  Utilities::Draw::roundedRectangle(&it, button.x, button.y, button.w, button.h, v.px(10), fill_color);
  it.print(button.cx(), button.cy(), v.text, t.on(fill_color, t.panel), TextAlign::CENTER,
           fit_text(it, v.text, label, button.w - v.px(12)).c_str(), fill_color);
  UiTree::add("button", label, button, focused);
  this->sheet_targets_.push_back(SheetTarget{Rect{button.x - v.x, button.y - v.y, button.w, button.h}, START});
  this->sheet_focus_.set_count((int) this->yesterday_.dailies().size() + 1);
}

void HabiticaApp::draw_yesterday_rows_(AppView &v, const Rect &area) {
  const auto &dailies = this->yesterday_.dailies();
  const int row_h = v.px(30);
  this->sheet_rows_ = std::max(1, area.h / row_h);
  const int total = (int) dailies.size();
  this->sheet_first_ = std::max(0, std::min(this->sheet_first_, total - this->sheet_rows_));
  for (int k = 0; k < this->sheet_rows_ && this->sheet_first_ + k < total; k++) {
    const int i = this->sheet_first_ + k;
    const Rect r{area.x, area.y + k * row_h, area.w, row_h - v.px(4)};
    this->draw_check_row_(v, r, dailies[i], v.focus && this->sheet_focus_.index() == i);
    this->sheet_targets_.push_back(SheetTarget{Rect{r.x - v.x, r.y - v.y, r.w, r.h}, i});
  }
  if (total > this->sheet_rows_) {
    const int x = area.right() - v.px(2);
    v.display.vertical_line(x, area.y, area.h, v.theme.fit(v.theme.dot));
  }
}

// A round check box and the daily's title, as in the Tasks app.
void HabiticaApp::draw_check_row_(AppView &v, const Rect &r, const YesterdayDaily &d, bool focused) {
  auto &it = v.display;
  const Theme &t = v.theme;
  const std::string title = drawable_text(v.text, d.title);
  if (focused)
    Utilities::Draw::roundedRectangle(&it, r.x - v.px(2), r.y - v.px(1), r.w + v.px(4), r.h + v.px(2), v.px(8),
                                      t.on(t.panel, t.focus_color()));
  const int radius = v.px(9);
  const int cx = r.x + v.px(4) + radius;
  const int cy = r.cy();
  if (d.ticked) {
    it.filled_circle(cx, cy, radius, DONE_COLOR);
    for (int dy = 0; dy < 2; dy++) {
      it.line(cx - radius * 45 / 100, cy + dy, cx - radius / 10, cy + radius * 38 / 100 + dy, Color::WHITE);
      it.line(cx - radius / 10, cy + radius * 38 / 100 + dy, cx + radius / 2, cy - radius * 35 / 100 + dy,
              Color::WHITE);
    }
  } else {
    it.circle(cx, cy, radius, t.on(t.panel, t.ink));
    it.circle(cx, cy, radius - 1, t.on(t.panel, t.ink));
  }
  const int tx = cx + radius + v.px(10);
  it.print(tx, cy, v.text, t.on(t.panel, t.ink), TextAlign::CENTER_LEFT,
           fit_text(it, v.text, title, r.right() - tx).c_str(), t.panel);
  UiTree::add("row", title, r, focused, d.ticked ? "done" : "");
}

// A daily flips its check; Start sends the checks and starts the day.
void HabiticaApp::yesterday_act_(int target) {
  if (target == START) {
    this->yesterday_.start(esphome::millis());
  } else {
    this->yesterday_.toggle((size_t) target);
  }
  this->changed_();
}

bool HabiticaApp::yesterday_input_(Input input, int x, int y) {
  const int total = (int) this->yesterday_.dailies().size();
  switch (input) {
    case Input::TAP:
      for (const SheetTarget &t : this->sheet_targets_) {
        if (t.rect.contains(x, y)) {
          this->yesterday_act_(t.index);
          return true;
        }
      }
      return true;
    case Input::SWIPE_UP:  // Finger moves up: show what is below.
    case Input::SWIPE_DOWN: {
      const int step = std::max(1, this->sheet_rows_ - 1) * (input == Input::SWIPE_UP ? 1 : -1);
      this->sheet_first_ = std::max(0, std::min(this->sheet_first_ + step, total - this->sheet_rows_));
      this->changed_();
      return true;
    }
    case Input::NEXT:
    case Input::PREV:
      input == Input::NEXT ? this->sheet_focus_.next() : this->sheet_focus_.prev();
      this->sheet_first_ = this->sheet_focus_.keep_visible(this->sheet_first_, this->sheet_rows_);
      this->changed_();
      return true;
    case Input::SELECT:
      if (this->sheet_focus_.valid())
        this->yesterday_act_(this->sheet_focus_.index() < total ? this->sheet_focus_.index() : START);
      return true;
    default:
      return false;
  }
}

}  // namespace Daruma
