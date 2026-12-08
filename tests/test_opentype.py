"""Host tests of the GSUB ligature reader (daruma_text/opentype.py), on
small fonts built here byte by byte."""

from __future__ import annotations

import struct
import unittest

import esphome_components  # noqa: F401
from esphome.components.daruma_text import opentype as ot


def font(tables: dict[bytes, bytes]) -> bytes:
    """An sfnt file: the directory, then the tables."""
    out = struct.pack(">IHHHH", 0x10000, len(tables), 0, 0, 0)
    at = 12 + 16 * len(tables)
    body = b""
    for tag, data in tables.items():
        out += tag + struct.pack(">III", 0xDEAD, at + len(body), len(data))
        body += data
    return out + body


def coverage(firsts: list[int], ranges: bool) -> bytes:
    if not ranges:
        return struct.pack(f">HH{len(firsts)}H", 1, len(firsts), *firsts)
    runs: list[list[int]] = []
    for g in firsts:
        if runs and runs[-1][1] + 1 == g:
            runs[-1][1] = g
        else:
            runs.append([g, g])
    out = struct.pack(">HH", 2, len(runs))
    index = 0
    for start, end in runs:
        out += struct.pack(">HHH", start, end, index)
        index += end - start + 1
    return out


def ligature_subtable(sets: dict[int, list[tuple[tuple[int, ...], int]]], ranges: bool = False) -> bytes:
    """A ligature substitution: first glyph -> [(the other components, joined glyph)]."""
    blobs = []
    for ligs in sets.values():
        head = 2 + 2 * len(ligs)
        body, offsets = b"", []
        for rest, glyph in ligs:
            offsets.append(head + len(body))
            body += struct.pack(f">HH{len(rest)}H", glyph, len(rest) + 1, *rest)
        blobs.append(struct.pack(f">H{len(ligs)}H", len(ligs), *offsets) + body)
    cov = coverage(list(sets), ranges)
    header = 6 + 2 * len(sets)
    at, set_offsets = header + len(cov), []
    for blob in blobs:
        set_offsets.append(at)
        at += len(blob)
    return struct.pack(f">HHH{len(sets)}H", 1, header, len(sets), *set_offsets) + cov + b"".join(blobs)


def extension(kind: int, subtable: bytes) -> bytes:
    return struct.pack(">HHI", 1, kind, 8) + subtable


def lookup(kind: int, subtables: list[bytes]) -> bytes:
    head = 6 + 2 * len(subtables)
    offsets, at = [], head
    for t in subtables:
        offsets.append(at)
        at += len(t)
    return struct.pack(f">HHH{len(subtables)}H", kind, 0, len(subtables), *offsets) + b"".join(subtables)


def gsub(lookups: list[bytes]) -> bytes:
    head = 2 + 2 * len(lookups)
    offsets, at = [], head
    for lk in lookups:
        offsets.append(at)
        at += len(lk)
    lookup_list = struct.pack(f">H{len(lookups)}H", len(lookups), *offsets) + b"".join(lookups)
    return struct.pack(">HHHHH", 1, 0, 0, 0, 10) + lookup_list


# A single substitution (type 1), which isn't a ligature.
SINGLE = struct.pack(">HHHHHH", 1, 6, 5, 1, 1, 7)


class Ligatures(unittest.TestCase):
    def test_a_font_without_gsub_has_none(self):
        self.assertEqual(ot.ligatures(font({b"cmap": b"\0" * 4})), [])

    def test_only_the_directory_counts(self):
        # A record that reads "GSUB" in a table's body, past the two real
        # records, is not a table.
        table = gsub([lookup(ot.LIGATURE, [ligature_subtable({5: [((6,), 40)]})])])
        decoy = b"GSUB" + struct.pack(">III", 0, 12 + 16 * 2 + 16, len(table))
        self.assertEqual(ot.ligatures(font({b"cmap": decoy, b"GSUX": table})), [])

    def test_glyphs_past_0x8000(self):
        sets = {0x9000: [((0x9001, 0x9002), 0x9003)], 0x9001: [((5,), 0x9004)]}
        for ranges in (False, True):
            data = font({b"GSUB": gsub([lookup(ot.LIGATURE, [ligature_subtable(sets, ranges)])])})
            self.assertEqual(ot.ligatures(data), [((0x9000, 0x9001, 0x9002), 0x9003), ((0x9001, 5), 0x9004)])

    def test_the_gsub_table_after_others(self):
        table = gsub([lookup(ot.LIGATURE, [ligature_subtable({5: [((6,), 40)]})])])
        data = font({b"cmap": b"\0" * 6, b"GPOS": b"\0" * 2, b"GSUB": table})
        self.assertEqual(ot.ligatures(data), [((5, 6), 40)])

    def test_every_ligature_of_every_first_glyph_in_order(self):
        sub = ligature_subtable({5: [((6, 7), 40), ((6,), 41)], 9: [((5,), 42)]})
        data = font({b"GSUB": gsub([lookup(ot.LIGATURE, [sub])])})
        self.assertEqual(ot.ligatures(data), [((5, 6, 7), 40), ((5, 6), 41), ((9, 5), 42)])

    def test_coverage_by_ranges(self):
        sets = {5: [((1,), 40)], 6: [((2,), 41)], 9: [((3,), 42)]}
        data = font({b"GSUB": gsub([lookup(ot.LIGATURE, [ligature_subtable(sets, ranges=True)])])})
        self.assertEqual(ot.ligatures(data), [((5, 1), 40), ((6, 2), 41), ((9, 3), 42)])

    def test_every_subtable_and_lookup(self):
        first = lookup(ot.LIGATURE, [ligature_subtable({5: [((6,), 40)]}), ligature_subtable({7: [((8,), 41)]})])
        second = lookup(ot.LIGATURE, [ligature_subtable({9: [((9,), 42)]})])
        data = font({b"GSUB": gsub([first, second])})
        self.assertEqual(ot.ligatures(data), [((5, 6), 40), ((7, 8), 41), ((9, 9), 42)])

    def test_ligatures_in_extension_lookups(self):
        ext = lookup(ot.EXTENSION, [extension(1, SINGLE), extension(ot.LIGATURE, ligature_subtable({5: [((6,), 40)]}))])
        data = font({b"GSUB": gsub([ext])})
        self.assertEqual(ot.ligatures(data), [((5, 6), 40)])

    def test_other_lookups_are_skipped(self):
        data = font({b"GSUB": gsub([lookup(1, [SINGLE]), lookup(ot.LIGATURE, [ligature_subtable({5: [((6,), 40)]})])])})
        self.assertEqual(ot.ligatures(data), [((5, 6), 40)])


if __name__ == "__main__":
    unittest.main()
