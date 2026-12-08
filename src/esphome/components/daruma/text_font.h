#pragma once

// The text font: an ESPHome font plus emoji. It takes the font's place
// (daruma_text: in YAML), so every print and every measure goes through
// it. It draws what the font has, draws emoji from its set, and leaves out
// the rest without a word in the log.

#include <string>
#include <vector>

#include "esphome/components/display/display.h"
#include "esphome/components/font/font.h"
#include "emoji.h"

namespace Daruma {

class TextFont : public esphome::display::BaseFont {
 public:
  // emoji_size: how tall this font wants its emoji. A set built larger is
  // shrunk to it as it draws; 0 draws the set as built.
  TextFont(esphome::font::Font *base, const EmojiSet *emoji, int emoji_size = 0);

  // The TextFont behind a font pointer, or null for a plain ESPHome font.
  static TextFont *of(esphome::display::BaseFont *font);

  esphome::font::Font *base() const { return this->base_; }
  const EmojiSet *emoji() const { return this->emoji_; }

  // True when the base font has the code point.
  bool can_draw(uint32_t cp) const { return this->base_->find_glyph(cp) != nullptr; }
  // The text as plain runs and emoji (emoji.h).
  std::vector<TextPiece> split(const std::string &text) const;

  void print(int x, int y, esphome::display::Display *display, esphome::Color color, const char *text,
             esphome::Color background) override;
  void measure(const char *text, int *width, int *x_offset, int *baseline, int *height) override;

 protected:
  // How far a run of plain text moves the pen, and its first pixel's offset.
  int run_advance_(const std::string &run, int *x_offset);
  // The emoji's size on screen: the glyph's, shrunk to this font's size.
  int emoji_width_(const EmojiGlyph &g) const;
  int emoji_height_(const EmojiGlyph &g) const;
  // The emoji's top, for a line whose top is y.
  int emoji_top_(int y, const EmojiGlyph &g) const;
  void draw_emoji_(esphome::display::Display *display, int x, int y, const EmojiGlyph &g, esphome::Color color,
                   esphome::Color background) const;

  esphome::font::Font *base_;
  const EmojiSet *emoji_;
  int emoji_size_;
};

}  // namespace Daruma
