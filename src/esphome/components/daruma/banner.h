#pragma once

// A banner: one wide button over an app's list, for a step the list waits
// on, such as Habitica's "Start my day". Another module fills it in; the
// app draws it and calls press() on a tap or SELECT. Habits and Tasks take
// one each, so the step looks the same in every list.
//
//   Banner b;
//   b.text = []() { return pending ? std::string("Start my day") : ""; };
//   b.press = []() { start(); };
//   app.set_banner(b);

#include <algorithm>
#include <functional>
#include <string>

#include "draw.h"
#include "hub.h"
#include "text.h"
#include "ui_tree.h"

namespace Daruma {

struct Banner {
  // The label; "" hides the banner.
  std::function<std::string()> text;
  std::function<void()> press;

  std::string label() const { return this->text ? this->text() : ""; }
  bool shown() const { return !this->label().empty(); }
};

// The banner's height, and the gap under it, in design pixels.
static constexpr int BANNER_H = 34;
static constexpr int BANNER_GAP = 6;

// A filled button in the accent color across `r`, with a ring when focused.
inline void draw_banner(AppView &v, const Rect &r, const std::string &label, bool focused) {
  auto &it = v.display;
  const Theme &t = v.theme;
  const int radius = std::min(v.px(10), r.h / 2);
  if (focused)
    Utilities::Draw::roundedRectangle(&it, r.x - v.px(3), r.y - v.px(3), r.w + v.px(6), r.h + v.px(6), radius + v.px(3),
                                      t.on(t.panel, t.focus_color()));
  const esphome::Color fill_color = t.on(t.panel, t.accent);
  Utilities::Draw::roundedRectangle(&it, r.x, r.y, r.w, r.h, radius, fill_color);
  it.print(r.cx(), r.cy(), v.text, t.on(fill_color, t.panel), esphome::display::TextAlign::CENTER,
           fit_text(it, v.text, label, r.w - v.px(12)).c_str(), fill_color);
  UiTree::add("button", label, r, focused);
}

}  // namespace Daruma
