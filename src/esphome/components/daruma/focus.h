#pragma once

// The focus ring for boards without touch: which item NEXT, PREV and SELECT
// act on. The menu keeps one for the dock and one for the app board; an app
// with a list can keep its own (Tasks does).
//
// Plain C++ with no ESPHome includes, so a host test can check it
// (tests/test_layout.cpp).
//
//   FocusRing focus;              // in the app
//   focus.set_count(items.size());
//   case Input::NEXT: focus.next(); first = focus.keep_visible(first, rows); return true;
//   case Input::SELECT: toggle(focus.index()); return true;
//   ... draw a ring around row focus.index() when AppView::focus is true.
//
// Lead slots come before the items, such as a banner over a list
// (set_lead). The focus can rest on one: then on_lead() is true and
// index() is -1. index(), set(), page() and keep_visible() count items only.

#include <algorithm>

namespace Daruma {

class FocusRing {
 public:
  explicit FocusRing(bool wrap = true) : wrap_(wrap) {}

  // How many items there are. The focus stays on a valid slot; with none
  // it is -1.
  void set_count(int count) {
    this->items_ = std::max(0, count);
    this->slots_ = this->items_ + this->lead_;
    this->slot_ = this->slots_ == 0 ? NONE : std::max(0, std::min(this->slot_, this->slots_ - 1));
  }
  // Slots before the items. The focus stays on the slot it was on.
  void set_lead(int lead) {
    lead = std::max(0, lead);
    if (this->slot_ >= 0)
      this->slot_ = std::max(0, this->slot_ + lead - this->lead_);
    this->lead_ = lead;
    this->set_count(this->items_);
  }
  int count() const { return this->items_; }
  // The focused item; -1 on a lead slot or with no focus.
  int index() const { return this->slot_ < this->lead_ ? -1 : this->slot_ - this->lead_; }
  bool valid() const { return this->index() >= 0; }
  bool on_lead() const { return this->slot_ >= 0 && this->slot_ < this->lead_; }
  void set(int index) {
    this->slot_ = this->slots_ == 0 ? NONE : std::max(0, std::min(index + this->lead_, this->slots_ - 1));
  }
  // The first slot: a lead slot when there is one.
  void reset() { this->slot_ = this->slots_ == 0 ? NONE : 0; }

  // Moves on by one. At the end it wraps around (or stays, without wrap).
  // Returns true when the focus moved.
  bool next() { return this->step_(1); }
  bool prev() { return this->step_(-1); }

  // The page (of `per_page` items) the focus is on.
  // A division by 0 does not trap on every CPU, so no test tells per_page
  // >= 0 apart.
  int page(int per_page) const {
    return per_page > 0 ? std::max(0, this->index()) / per_page : 0;  // pragma: no mutate
  }

  // The first row to show so the focused row is in a window of `rows` rows
  // starting at `first`: unchanged when it already is.
  int keep_visible(int first, int rows) const {
    const int index = this->index();
    if (index < 0 || rows <= 0)
      return first;
    if (index < first)  // pragma: no mutate
      return index;
    if (index >= first + rows)
      return index - rows + 1;
    return first;
  }

 protected:
  bool step_(int d) {
    if (this->slots_ == 0)
      return false;
    int i = this->slot_ < 0 ? 0 : this->slot_ + d;  // pragma: no mutate
    if (i < 0 || i >= this->slots_) {
      if (!this->wrap_)
        return false;
      i = (i + this->slots_) % this->slots_;
    }
    const bool moved = i != this->slot_;
    this->slot_ = i;
    return moved;
  }

  static constexpr int NONE = -1;  // No focus: no slots. pragma: no mutate
  int items_{0};
  int lead_{0};
  int slots_{0};    // Lead slots and items.
  int slot_{NONE};  // The focused slot.
  bool wrap_;
};

}  // namespace Daruma
