"""Text fonts with emoji: each wraps an ESPHome font and takes its place.

    daruma_text:
      emoji: noto_color     # noto_mono (default), noto_color, twemoji or none
      edges: soft           # sharp or soft
      skin_tone: none       # none (yellow), light, medium_light, medium,
                            # medium_dark or dark
      version: 16.0.0       # optional: the pinned release of the pictures
      glyphs: ["🍅", "👨‍💻"]  # optional: only these emoji
      shrink: true          # smaller fonts shrink the largest font's emoji
      fonts:
        - id: font_small            # the id apps print with
          font: font_small_glyphs   # the ESPHome font behind it
          emoji_size: 18            # optional; the font's size + 1

Packages add to `fonts:`. With `shrink: true` (the default) the device
stores one set of emoji, at the largest size a font wants. Smaller fonts
shrink it as they draw. With `shrink: false` each emoji size gets its own
set, built from the full-size pictures: sharper, and larger in flash.
With `emoji: none` the fonts only drop what they can't draw.

`version` pins where the pictures come from: for noto_color and twemoji
the npm version of emoji-datasource-google or -twitter, for noto_mono a
commit of github.com/google/fonts. Each style has a pinned default
(emoji_sources.VERSIONS). `glyphs` keeps only the listed emoji, for a
small build; a listed emoji the style lacks fails the build.

The C++ is in the daruma component (text_font.h, emoji.h). The pictures
come from emoji_sources.py and are packed by emoji_build.py. Both caches
sit in the build's data folder, under daruma_emoji/.
"""

from __future__ import annotations

import hashlib
import json
from pathlib import Path

import esphome.codegen as cg
import esphome.config_validation as cv
from esphome.components import font
from esphome.components.daruma import sprite
from esphome.const import CONF_FONT, CONF_ID
from esphome.core import CORE, EsphomeError

from . import emoji_build, emoji_sources, opentype

DEPENDENCIES = ["daruma", "font"]

CONF_EMOJI = "emoji"
CONF_EDGES = "edges"
CONF_SKIN_TONE = "skin_tone"
CONF_FONTS = "fonts"
CONF_EMOJI_SIZE = "emoji_size"
CONF_VERSION = "version"
CONF_GLYPHS = "glyphs"
CONF_SHRINK = "shrink"

daruma_ns = cg.esphome_ns.namespace("Daruma")
TextFont = daruma_ns.class_("TextFont", cg.esphome_ns.namespace("display").class_("BaseFont"))

FONT_SCHEMA = cv.Schema(
    {
        cv.Required(CONF_ID): cv.declare_id(TextFont),
        cv.Required(CONF_FONT): cv.use_id(font.Font),
        cv.Optional(CONF_EMOJI_SIZE): cv.int_range(min=6, max=64),
    }
)

CONFIG_SCHEMA = cv.Schema(
    {
        cv.Optional(CONF_EMOJI, default="noto_mono"): cv.one_of(*emoji_build.STYLES, lower=True),
        cv.Optional(CONF_EDGES, default="sharp"): cv.one_of(*emoji_build.EDGES, lower=True),
        cv.Optional(CONF_SKIN_TONE, default="none"): cv.one_of(*emoji_build.TONES, lower=True),
        cv.Optional(CONF_VERSION): cv.string_strict,
        cv.Optional(CONF_GLYPHS): cv.ensure_list(cv.string_strict),
        cv.Optional(CONF_SHRINK, default=True): cv.boolean,
        cv.Optional(CONF_FONTS, default=[]): cv.ensure_list(FONT_SCHEMA),
    }
)


def _font_size(font_id) -> int:
    """The `size:` of the ESPHome font with this id."""
    for entry in CORE.config.get("font", []):
        if entry[CONF_ID].id == font_id.id:
            return int(entry.get("size", 20))
    return 20


def _cache() -> Path:
    return Path(CORE.data_dir) / "daruma_emoji"


def _built(config, size: int) -> emoji_build.Packed:
    """The packed set, from the cache when this code and these options made it before."""
    style = config[CONF_EMOJI]
    version = config.get(CONF_VERSION) or emoji_sources.VERSIONS[style]
    glyphs = config.get(CONF_GLYPHS)
    inputs = [Path(m.__file__).read_bytes() for m in (emoji_build, emoji_sources, opentype)]
    mode = sprite.color_mode()
    inputs.append(json.dumps([version, glyphs, mode]).encode())
    digest = hashlib.sha256(b"".join(inputs)).hexdigest()[:16]
    path = _cache() / "built" / f"{style}-{size}-{config[CONF_EDGES]}-{config[CONF_SKIN_TONE]}-{digest}.json"
    if path.exists():
        saved = json.loads(path.read_text())
        saved["glyphs"] = [tuple(g) for g in saved["glyphs"]]
        return emoji_build.Packed(**saved)
    found = emoji_sources.sources(style, _cache(), size, version)
    only = None
    if glyphs is not None:
        wanted = {g: emoji_build.key_of(map(ord, g)) for g in glyphs}
        have = emoji_build.pick(found, None)
        only = set(wanted.values())
        missing = [g for g, key in wanted.items() if key not in have]
        if missing:
            raise EsphomeError(f"daruma_text: {style} {version} has no {', '.join(missing)}")
    packed = emoji_build.build(
        found, size, config[CONF_EDGES], config[CONF_SKIN_TONE], mask=style == "noto_mono", only=only, mode=mode
    )
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(packed.__dict__))
    return packed


def _array(kind: str, name: str, values) -> None:
    cg.add_global(cg.RawStatement(f"static const {kind} {name}[] = {{{','.join(map(str, values))}}};"))


def _declare_set(packed: emoji_build.Packed, size: int, bits: int) -> cg.RawExpression:
    n = f"daruma_emoji_{size}"
    _array("uint32_t", f"{n}_keys", packed.keys or [0])
    _array("uint32_t", f"{n}_key_at", packed.key_at)
    glyphs = ",".join(f"{{{w},{h},{c},{o}}}" for w, h, c, o in packed.glyphs) or "{0,0,0,0}"
    cg.add_global(cg.RawStatement(f"static const Daruma::EmojiGlyph {n}_glyphs[] = {{{glyphs}}};"))
    _array("uint8_t", f"{n}_data", packed.data or [0])
    cg.add_global(
        cg.RawStatement(
            f"static const Daruma::EmojiSet {n}{{{n}_keys, {n}_key_at, {n}_glyphs, {len(packed.glyphs)}, "
            f"{n}_data, {bits}, {packed.max_len}, {size}}};"
        )
    )
    return cg.RawExpression(f"&{n}")


def _emoji_size(entry) -> int:
    return entry.get(CONF_EMOJI_SIZE) or _font_size(entry[CONF_FONT]) + 1


async def to_code(config):
    fonts = config[CONF_FONTS]
    bits = emoji_build.EDGES[config[CONF_EDGES]]
    sets: dict[int, cg.RawExpression] = {}
    for entry in fonts:
        base = await cg.get_variable(entry[CONF_FONT])
        if config[CONF_EMOJI] == "none":
            cg.new_Pvariable(entry[CONF_ID], base, cg.RawExpression("nullptr"))
            continue
        size = _emoji_size(entry)
        built = max(map(_emoji_size, fonts)) if config[CONF_SHRINK] else size
        if built not in sets:
            sets[built] = _declare_set(_built(config, built), built, bits)
        cg.new_Pvariable(entry[CONF_ID], base, sets[built], size)
