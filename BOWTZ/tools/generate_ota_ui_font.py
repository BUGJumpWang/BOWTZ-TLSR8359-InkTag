from pathlib import Path
import argparse
import shutil
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / '.local/build-deps'))
from PIL import Image, ImageDraw, ImageFont


def generate(path):
    font = ImageFont.truetype(str(path), 22)
    chars = sorted(set('INKTAG OTA RECEIVING FIRMWARE READY TO WRITE VERIFYING FIRMWARE '
                       'OTA Complete. Resetting. UPDATE FAILED 0123456789% KiB -V℃'))
    bitmap, table = [], []
    for char in chars:
        canvas = Image.new('L', (40, 32))
        ImageDraw.Draw(canvas).text((4, 22), char, font=font, fill=255, anchor='ls')
        mono = canvas.point(lambda p: 255 if p >= 128 else 0).convert('1')
        bounds = mono.getbbox()
        if bounds:
            left, top, right, bottom = bounds
            assert 0 < left < right < 40 and 3 <= top < bottom <= 29
            cell = mono.crop((left, 3, right, 29))
        else:
            assert char == ' '
            cell = Image.new('1', (5, 26))
        table.append((ord(char), len(bitmap), cell.width))
        bitmap.extend(cell.tobytes())
    lines = ['/* Noto Sans SC Bold, SIL OFL 1.1. See NOTO_SANS_SC_OFL.txt. */',
             '#pragma once', '#define OTA_GLYPH_HEIGHT 26u', 'static const uint8_t ota_bitmap[] = {']
    for i in range(0, len(bitmap), 20):
        lines.append('    ' + ','.join('0x%02x' % b for b in bitmap[i:i+20]) + ',')
    lines.extend(['};', 'static const ref_glyph_t ota_glyphs[] = {'])
    lines.extend('    {0x%04xu,%du,%du},' % row for row in table)
    lines.append('};')
    out = ROOT / 'BOWTZ/porting/ota_ui_font.h'
    out.write_bytes(('\n'.join(lines) + '\n').encode('utf-8'))
    shutil.copyfile(out, ROOT / 'BOWTZ/tlsr8359/firmware/src' / out.name)
    widths = {chr(code): width for code, _, width in table}
    for text in ['INKTAG OTA','-123.0℃ 3.00V','RECEIVING FIRMWARE','READY TO WRITE','VERIFYING FIRMWARE','OTA Complete. Resetting.','100%','192 KiB']:
        print(text, sum(widths[c]+3 for c in text)-3)


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--font', type=Path, default=Path('C:/Windows/Fonts/Noto Sans SC Bold (TrueType).otf'))
    generate(parser.parse_args().font)
