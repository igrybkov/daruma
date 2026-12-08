"""Emoji for the text font: from pictures to the bytes daruma/emoji.h reads.

Plain Python (Pillow only), so host tests use it (tests/test_emoji_build.py).
emoji_sources.py fetches the pictures; __init__.py writes the result as C++.

A key is an emoji's code points without variation selectors and skin tones.
Each key gets one picture: the one in the chosen skin tone when the set has
it, else the plain one. Text in any tone then draws in the chosen one.
"""

from __future__ import annotations

from collections.abc import Callable, Iterable
from dataclasses import dataclass

from esphome.components.daruma.sprite_codec import gray_for
from PIL import Image

STYLES = ("none", "noto_mono", "noto_color", "twemoji")
EDGES = {"sharp": 1, "soft": 2}  # Alpha bits per pixel.
TONES = {
    "none": None,
    "light": 0x1F3FB,
    "medium_light": 0x1F3FC,
    "medium": 0x1F3FD,
    "medium_dark": 0x1F3FE,
    "dark": 0x1F3FF,
}
MAX_COLORS = 16  # A 4-bit index per pixel.
# Sharp edges: the alpha a pixel needs to show. Pictures split at half.
# A mask is line art, whose strokes are often thinner than a pixel at
# text sizes, so it keeps fainter pixels.
SHARP_CUT = 128
SHARP_CUT_MASK = 80


def is_tone(cp: int) -> bool:
    return 0x1F3FB <= cp <= 0x1F3FF


def is_ignorable(cp: int) -> bool:
    """Picks a look, not the emoji: variation selectors and skin tones."""
    return cp in (0xFE0E, 0xFE0F) or is_tone(cp)


def key_of(seq: Iterable[int]) -> tuple[int, ...]:
    return tuple(cp for cp in seq if not is_ignorable(cp))


def pick(sources: dict[tuple[int, ...], object], tone: int | None) -> dict[tuple[int, ...], object]:
    """One source per key. A sequence whose tones are all `tone` wins, then
    one without tones. Mixed tones and lone tones never make it."""
    best: dict[tuple[int, ...], tuple[int, object]] = {}
    for seq, source in sources.items():
        key = key_of(seq)
        if not key:
            continue
        tones = {cp for cp in seq if is_tone(cp)}
        if not tones:
            rank = 1
        elif tone is not None and tones == {tone}:
            rank = 2  # pragma: no mutate (any rank above 1)
        else:
            continue
        if key not in best or rank > best[key][0]:
            best[key] = (rank, source)
    return {key: source for key, (_, source) in best.items()}


def fit(img: Image.Image, size: int) -> Image.Image:
    """The RGBA picture in a box `size` high: scaled to fit, centered up and
    down, and with empty columns at the sides cut off."""
    scale = size / max(img.size)
    w, h = max(1, round(img.width * scale)), max(1, round(img.height * scale))
    small = img.resize((w, h), Image.Resampling.LANCZOS)
    box = Image.new("RGBA", (w, size), (0, 0, 0, 0))
    box.paste(small, (0, (size - h) // 2))
    bbox = box.getchannel("A").getbbox()
    if bbox is None:
        return box
    return box.crop((bbox[0], 0, bbox[2], size))


def to_screen(img: Image.Image, mode: str) -> Image.Image:
    """The picture in the screen's grays for a gray4 or mono display
    profile, as sprites get them. Alpha stays as it is."""
    if mode not in ("gray4", "mono"):
        return img
    out = img.copy()
    px = out.load()
    for y in range(out.height):
        for x in range(out.width):
            r, g, b, a = px[x, y]
            v = gray_for(mode, r, g, b)
            px[x, y] = (v, v, v, a)
    return out


def _alpha_levels(img: Image.Image, bits: int, cut: int) -> list[int]:
    top = (1 << bits) - 1
    alpha = img.getchannel("A").tobytes()
    if bits == 1:
        return [1 if a >= cut else 0 for a in alpha]
    return [round(a * top / 255) for a in alpha]


def _pack_bits(values: list[int], bits: int) -> list[int]:
    """Values of `bits` bits each, first one in the high bits of a byte."""
    out: list[int] = []
    acc = filled = 0
    for v in values:
        acc = (acc << bits) | v
        filled += bits
        if filled == 8:
            out.append(acc)
            acc = filled = 0
    if filled:
        out.append(acc << (8 - filled))
    return out


def rgb565(r: int, g: int, b: int) -> int:
    return ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3)


def _palette_of(img: Image.Image, levels: list[int]) -> tuple[list[int], list[int]]:
    """At most MAX_COLORS colors for the visible pixels: (palette, index per pixel)."""
    rgb = img.convert("RGB")
    pixels = list(rgb.get_flattened_data())
    visible = [pixels[i] for i, a in enumerate(levels) if a]
    if not visible:
        return [0], []  # No pixel shows, so none takes an index.
    strip = Image.new("RGB", (len(visible), 1))  # pragma: no mutate (more rows are black, and no pixel maps to them)
    strip.putdata(visible)
    pal_img = strip.quantize(MAX_COLORS)  # Median cut, for RGB.
    mapped = rgb.quantize(palette=pal_img, dither=Image.Dither.NONE)
    flat = pal_img.getpalette()
    indices = list(mapped.get_flattened_data())
    used = sorted(set(indices))
    remap = {old: new for new, old in enumerate(used)}
    palette = [rgb565(*flat[i * 3 : i * 3 + 3]) for i in used]
    return palette, [remap[i] for i in indices]


@dataclass
class Glyph:
    width: int
    height: int
    colors: int  # 0: a mask in the text's color.
    data: list[int]


def encode(img: Image.Image, bits: int, mask: bool = False) -> Glyph:
    """A fitted picture as emoji.h stores it."""
    levels = _alpha_levels(img, bits, SHARP_CUT_MASK if mask else SHARP_CUT)
    data: list[int] = []
    colors = 0
    if not mask:
        palette, index = _palette_of(img, levels)
        colors = len(palette)
        for c in palette:
            data += [c >> 8, c & 0xFF]
    data += _pack_bits(levels, bits)
    if not mask:
        # Clear pixels take no color, so only the shown ones have an index.
        data += _pack_bits([index[p] for p, a in enumerate(levels) if a], 4)
    return Glyph(img.width, img.height, colors, data)


@dataclass
class Packed:
    keys: list[int]
    key_at: list[int]
    glyphs: list[tuple[int, int, int, int]]  # width, height, colors, offset
    data: list[int]
    max_len: int


def pack(glyphs: dict[tuple[int, ...], Glyph]) -> Packed:
    """The table, sorted by key, as EmojiSet holds it."""
    out = Packed([], [0], [], [], 0)
    for key in sorted(glyphs):
        g = glyphs[key]
        out.keys += key
        out.key_at.append(len(out.keys))
        out.glyphs.append((g.width, g.height, g.colors, len(out.data)))
        out.data += g.data
        out.max_len = max(out.max_len, len(key))
    return out


def build(
    sources: dict[tuple[int, ...], Callable[[], Image.Image]],
    size: int,
    edges: str,
    tone: str,
    mask: bool = False,
    only: set[tuple[int, ...]] | None = None,
    mode: str = "full",  # pragma: no mutate (any mode but gray4 and mono)
) -> Packed:
    """Every emoji of a style at one size, or the keys in `only`. `sources`
    maps a sequence to a function that opens its picture."""
    bits = EDGES[edges]
    glyphs = {}
    for key, open_picture in pick(sources, TONES[tone]).items():
        if only is not None and key not in only:
            continue
        glyphs[key] = encode(to_screen(fit(open_picture(), size), mode), bits, mask)
    return pack(glyphs)
