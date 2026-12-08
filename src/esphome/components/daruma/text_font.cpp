#include "text_font.h"

#include <algorithm>

#include "sprite.h"

namespace Daruma {

using esphome::Color;
using esphome::display::BaseFont;
using esphome::display::Display;

// Space on each side of an emoji, in pixels.
static const int EMOJI_GAP = 1;

static std::vector<TextFont *> &registry() {
  static std::vector<TextFont *> fonts;
  return fonts;
}

TextFont::TextFont(esphome::font::Font *base, const EmojiSet *emoji, int emoji_size)
    : base_(base), emoji_(emoji), emoji_size_(emoji_size) {
  registry().push_back(this);
}

TextFont *TextFont::of(BaseFont *font) {
  for (TextFont *f : registry()) {
    if (f == font)
      return f;
  }
  return nullptr;
}

std::vector<TextPiece> TextFont::split(const std::string &text) const {
  return split_text(text, this->emoji_, [this](uint32_t cp) { return this->can_draw(cp); });
}

int TextFont::run_advance_(const std::string &run, int *x_offset) {
  int width, baseline, height;
  this->base_->measure(run.c_str(), &width, x_offset, &baseline, &height);
  return *x_offset + width;
}

int TextFont::emoji_width_(const EmojiGlyph &g) const {
  return this->emoji_size_ == 0 ? g.width : emoji_scaled(g.width, this->emoji_size_, this->emoji_->size);
}

int TextFont::emoji_height_(const EmojiGlyph &g) const {
  return this->emoji_size_ == 0 ? g.height : emoji_scaled(g.height, this->emoji_size_, this->emoji_->size);
}

int TextFont::emoji_top_(int y, const EmojiGlyph &g) const {
  // Centered on the middle of the capitals.
  const int middle = y + this->base_->get_baseline() - this->base_->get_capheight() / 2;
  return middle - this->emoji_height_(g) / 2;
}

// True when every byte is ASCII: no emoji, and the base font draws it alone.
static bool plain_ascii(const char *text) {
  for (const char *c = text; *c != 0; c++) {
    if ((uint8_t) *c >= 0x80)
      return false;
  }
  return true;
}

void TextFont::measure(const char *text, int *width, int *x_offset, int *baseline, int *height) {
  if (plain_ascii(text)) {
    this->base_->measure(text, width, x_offset, baseline, height);
    return;
  }
  const std::string s(text);
  int pen = 0;
  int first = 0;
  bool started = false;
  for (const TextPiece &p : this->split(s)) {
    int offset = 0;
    int advance;
    if (p.emoji == NO_EMOJI)
      advance = this->run_advance_(s.substr(p.begin, p.end - p.begin), &offset);
    else
      advance = this->emoji_width_(this->emoji_->glyphs[p.emoji]) + 2 * EMOJI_GAP;
    if (!started)
      first = offset;
    started = true;
    pen += advance;
  }
  *x_offset = first;
  *width = pen - first;
  *baseline = this->base_->get_baseline();
  *height = this->base_->get_height();
}

void TextFont::print(int x, int y, Display *display, Color color, const char *text, Color background) {
  if (plain_ascii(text)) {
    this->base_->print(x, y, display, color, text, background);
    return;
  }
  const std::string s(text);
  int pen = x;
  for (const TextPiece &p : this->split(s)) {
    if (p.emoji == NO_EMOJI) {
      const std::string run = s.substr(p.begin, p.end - p.begin);
      this->base_->print(pen, y, display, color, run.c_str(), background);
      int offset;
      pen += this->run_advance_(run, &offset);
    } else {
      const EmojiGlyph &g = this->emoji_->glyphs[p.emoji];
      this->draw_emoji_(display, pen + EMOJI_GAP, this->emoji_top_(y, g), g, color, background);
      pen += this->emoji_width_(g) + 2 * EMOJI_GAP;
    }
  }
}

static uint8_t mix(uint8_t from, uint8_t to, int a, int max) { return (uint8_t) (from + (to - from) * a / max); }

static Color blend(Color background, Color c, int a, int max) {
  if (a == max)
    return c;
  return Color(mix(background.r, c.r, a, max), mix(background.g, c.g, a, max), mix(background.b, c.b, a, max));
}

void TextFont::draw_emoji_(Display *display, int x, int y, const EmojiGlyph &g, Color color, Color background) const {
  const int w = this->emoji_width_(g), h = this->emoji_height_(g);
  if (w == g.width && h == g.height) {
    emoji_pixels(*this->emoji_, g, [&](int px, int py, int rgb565, int a, int max) {
      const Color c = rgb565 < 0 ? color : from_565((uint16_t) rgb565);
      display->draw_pixel_at(x + px, y + py, blend(background, c, a, max));
    });
    return;
  }
  emoji_pixels_shrunk(*this->emoji_, g, w, h, [&](int px, int py, int rgb, int a, int max) {
    const Color c = rgb < 0 ? color : Color((uint8_t) (rgb >> 16), (uint8_t) (rgb >> 8), (uint8_t) rgb);
    display->draw_pixel_at(x + px, y + py, blend(background, c, a, max));
  });
}

}  // namespace Daruma
