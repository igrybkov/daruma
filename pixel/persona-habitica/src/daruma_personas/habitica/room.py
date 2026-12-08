"""The room: the avatar's Habitica background, widened to fill the screen.

The background is 47x49 art pixels. At 5x, 48 rows fill the BOX-3's 240
lines. The background stands raised: its top rows (sky) are cut, and its
bottom row carries on below it. So the pet's feet clear the info line at
the bottom of the screen. 64 columns fill the 320, so the background
stands in the middle with plain sides. Each row of a side
carries on the color at that edge of the background, so sky bands and
hills run on past the edge. A small thing at the edge, such as a tree's
leaves, is not stretched: when its color is rare in the row, the side
takes the row's most common color instead.

Without a background, the whole room is the plain sky and ground.
"""

from __future__ import annotations

from collections import Counter

from PIL import Image

W, H = 64, 48
ART_X, ART_Y = 8, -7  # Where the avatar's 47x49 canvas sits in the room.
SKY = (150, 196, 236)  # Without a background.
GROUND = (96, 156, 76)
EDGE = 3  # Columns at each edge that set the side's color.
SHARE = 3  # An edge color that fills under 1/SHARE of its row is a thing, not scenery.

Color = tuple[int, int, int]


def _mode(colors) -> Color:
    """The most common color; on a tie, the first."""
    counts = Counter(colors)
    return max(counts, key=counts.__getitem__)


def _row(img: Image.Image, y: int) -> list[Color]:
    return [img.getpixel((x, y))[:3] for x in range(img.width)]


def _side(row: list[Color], edge: list[Color]) -> Color:
    color = _mode(edge)
    return color if row.count(color) * SHARE >= len(row) else _mode(row)


def side_colors(bg: Image.Image) -> list[tuple[Color, Color]]:
    """Per row, the plain colors of the left and the right side."""
    rows = [_row(bg, y) for y in range(bg.height)]
    return [(_side(row, row[:EDGE]), _side(row, row[-EDGE:])) for row in rows]


def room(background: Image.Image | None) -> Image.Image:
    """The 64x48 room around the avatar's background (a 47x49 picture, or None)."""
    if background is None or background.getbbox() is None:
        plain = [SKY] * (H * 2 // 3) + [GROUND] * (H - H * 2 // 3)
        return _sides([(color, color) for color in plain])
    bg = _raised(background)
    out = _sides(side_colors(bg))
    out.alpha_composite(bg, (ART_X, 0))
    return out


def _raised(bg: Image.Image) -> Image.Image:
    """The background as the room's rows, in RGBA: the top cut, the bottom row repeated below."""
    kept = bg.crop((0, -ART_Y, bg.width, bg.height))
    out = Image.new("RGBA", (bg.width, H))
    out.paste(kept)  # Paste converts any mode to RGBA.
    bottom = kept.crop((0, kept.height - 1, bg.width, kept.height))
    for y in range(kept.height, H):
        out.paste(bottom, (0, y))
    return out


def _sides(colors: list[tuple[Color, Color]]) -> Image.Image:
    """The room filled row by row: the left color on the left half, the right on the right."""
    half = W // 2
    out = Image.new("RGB", (W, len(colors)))
    out.putdata([c for left, right in colors for c in [left] * half + [right] * (W - half)])
    return out.convert("RGBA")
