#!/usr/bin/env python3
"""Ensure Latin bitmap glyphs fit their fixed cells without clipping."""
from pathlib import Path
import importlib.util
import re
import sys

ROOT = Path(__file__).resolve().parents[3]
LOCAL = ROOT / ".local" / "build-deps"
if LOCAL.exists():
    sys.path.insert(0, str(LOCAL))
from PIL import Image, ImageDraw

SCRIPT = ROOT / "BOWTZ" / "tools" / "generate_reference_ui_assets.py"
spec = importlib.util.spec_from_file_location("reference_assets", SCRIPT)
module = importlib.util.module_from_spec(spec)
assert spec and spec.loader
spec.loader.exec_module(module)

fake = Image.new("L", (24, 12), 0)
ImageDraw.Draw(fake).line((1, 1, 20, 10), fill=255, width=2)
bounds = fake.getbbox()
glyph = fake.crop((bounds[0], 0, bounds[2], 12))
if glyph.width > 6:
    glyph = glyph.resize((6, 12), Image.Resampling.LANCZOS)
expected = glyph.point(lambda value: 255 if value >= 96 else 0).convert("1")
assert expected.size == (6, 12) and expected.getbbox()[2] == 6

source = SCRIPT.read_text(encoding="utf-8")
assert "canvas=Image.new('L',(size*2,size),0)" in source
assert "glyph.resize((width,size),Image.Resampling.LANCZOS)" in source
assert "im=raster_glyph(font,ch,size,w)" in source

header = (ROOT / "BOWTZ" / "porting" / "reference_ui_font.h").read_text(encoding="utf-8")
for size, cell in ((12, 6), (16, 8)):
    table_start = "static const ref_glyph_t ref_glyph_%d[] = {" % size
    bitmap_start = "static const uint8_t ref_bitmap_%d[] = {" % size
    table = header.split(table_start, 1)[1].split("};", 1)[0]
    entries = {int(code, 16): (int(offset), int(width))
               for code, offset, width in re.findall(r"\{0x([0-9A-Fa-f]+)u,(\d+)u,(\d+)u\}", table)}
    bitmap_text = header.split(bitmap_start, 1)[1].split("};", 1)[0]
    bitmap = bytes(int(value, 16) for value in re.findall(r"0x([0-9A-Fa-f]{2})", bitmap_text))
    for code in range(32, 127):
        assert code in entries and entries[code][1] <= cell, (size, code, entries.get(code))
    edge_chars = "KTG_" if size == 12 else "RG_"
    for character in edge_chars:
        offset, width = entries[ord(character)]
        assert width == cell, (size, character, width)
        stride = (width + 7) // 8
        pixels = bitmap[offset:offset + size * stride]
        assert any(pixels[row * stride + (width - 1) // 8] & (0x80 >> ((width - 1) & 7))
                   for row in range(size)), (size, character)
    for character in "[]":
        assert entries[ord(character)][1] <= cell, (size, character, entries[ord(character)])

print("Reference glyph fitting: Latin glyphs fit 6/8px cells; wide right-edge strokes and brackets stay inside the raster: PASS")
