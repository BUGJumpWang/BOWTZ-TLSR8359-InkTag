#!/usr/bin/env python3
"""Generate the small bitmap subset and 1999..2100 Chinese calendar tables.
Build-time only: pip install Pillow lunar_python==1.4.9. The firmware needs neither.
The font is rasterised from the explicitly supplied local font file.
"""
from pathlib import Path
import argparse, datetime as dt, sys, hashlib, json, shutil, os
ROOT=Path(__file__).resolve().parents[2]
local_deps=ROOT/'.local/build-deps'
if local_deps.exists():sys.path.insert(0,str(local_deps))
from PIL import Image,ImageDraw,ImageFont
from lunar_python import Solar,LunarYear
from lunar_python.util import HolidayUtil
EPOCH=dt.date(1970,1,1)
TERMS='小寒 大寒 立春 雨水 惊蛰 春分 清明 谷雨 立夏 小满 芒种 夏至 小暑 大暑 立秋 处暑 白露 秋分 寒露 霜降 立冬 小雪 大雪 冬至'.split()
def ordinal(s):return (dt.date(s.getYear(),s.getMonth(),s.getDay())-EPOCH).days

def raster_glyph(font,ch,size,width):
 if ch=='-':
  cell=Image.new('L',(width,size),0)
  ImageDraw.Draw(cell).rectangle((0,size//2,width-1,size//2),fill=255)
  return cell.point(lambda value:255 if value>=96 else 0).convert('1')
 if ch=='-':
  cell=Image.new('L',(width,size),0)
  ImageDraw.Draw(cell).rectangle((0,size//2,width-1,size//2),fill=255)
  return cell.point(lambda value:255 if value>=96 else 0).convert('1')
 if ord(ch)<128 or ch=='°':
  canvas=Image.new('L',(size*2,size),0)
  ImageDraw.Draw(canvas).text((0,0),ch,font=font,fill=255,anchor='lt')
  bounds=canvas.getbbox();cell=Image.new('L',(width,size),0)
  if bounds:
   glyph=canvas.crop((bounds[0],0,bounds[2],size))
   if glyph.width>width:glyph=glyph.resize((width,size),Image.Resampling.LANCZOS)
   cell.paste(glyph,((width-glyph.width)//2,0))
  return cell.point(lambda value:255 if value>=96 else 0).convert('1')
 im=Image.new('1',(width,size));ImageDraw.Draw(im).text((0,0),ch,font=font,fill=1,anchor='lt')
 return im

def generate(font_path):
 out=ROOT/'BOWTZ/porting'
 sources=''.join(p.read_text(encoding='utf-8') for p in out.glob('reference_*.c'))
 chars=sorted(set(chr(i) for i in range(32,127))|{c for c in sources if ord(c)>127})
 chars=[c for c in chars if ord(c)<0x10000]
 lines=['/* Generated from Noto Sans SC under SIL OFL 1.1. See NOTO_SANS_SC_OFL.txt. */','/* Regenerate with tools/generate_reference_ui_assets.py. */','#pragma once','typedef struct { uint16_t code; uint16_t offset; uint8_t width; } ref_glyph_t;']
 for size in (12,16):
  font=ImageFont.truetype(str(font_path),size)
  bitmap=[];glyphs=[]
  for ch in chars:
   w=size//2 if ord(ch)<128 or ch=='°' else size
   im=raster_glyph(font,ch,size,w)
   glyphs.append((ord(ch),len(bitmap),w))
   for y in range(size):
    for bx in range((w+7)//8):
     value=0
     for b in range(8):
      x=bx*8+b
      if x<w and im.getpixel((x,y)):value|=0x80>>b
     bitmap.append(value)
  lines.append('static const uint8_t ref_bitmap_%d[] = {'%size)
  lines.extend('    '+','.join('0x%02X'%b for b in bitmap[i:i+24])+',' for i in range(0,len(bitmap),24))
  lines.extend(['};','static const ref_glyph_t ref_glyph_%d[] = {'%size])
  lines.extend('    {0x%04Xu,%du,%du},'%g for g in glyphs);lines.append('};')
 lines.append('#define REF_GLYPH_COUNT %du'%len(chars))
 (out/'reference_ui_font.h').write_text(chr(10).join(lines)+chr(10),encoding='utf-8')
 data=['/* Generated using lunar_python 1.4.9 (MIT, 6tail). Dates use the Chinese calendar. */','#pragma once','typedef struct { uint16_t new_year; uint16_t month_bits; uint8_t leap; } ref_lunar_year_t;','static const ref_lunar_year_t ref_lunar_years[] = {']
 for year in range(1999,2101):
  months=[m for m in LunarYear.fromYear(year).getMonths() if m.getYear()==year]
  cny=ordinal(Solar.fromJulianDay(months[0].getFirstJulianDay()));bits=sum((m.getDayCount()-29)<<i for i,m in enumerate(months));leap=next((-m.getMonth() for m in months if m.getMonth()<0),0)
  data.append('    {%du,0x%04Xu,%du}, /* %d */'%(cny,bits,leap,year))
 data.extend(['};','static const uint16_t ref_solar_term_days[101][24] = {'])
 for year in range(2000,2101):
  table=Solar.fromYmd(year,6,15).getLunar().getJieQiTable();dates={name:ordinal(s) for name,s in table.items() if s.getYear()==year}
  dates['冬至']=ordinal(table['DONG_ZHI']);jan=(dt.date(year,1,1)-EPOCH).days
  data.append('    {'+','.join(str(dates[t]-jan)+'u' for t in TERMS)+'}, /* %d */'%year)
 data.extend(['};','typedef struct { uint16_t month_day; uint8_t work; } ref_holiday_t;','static const ref_holiday_t ref_holidays_2026[] = {'])
 for n in range(365):
  d=dt.date(2026,1,1)+dt.timedelta(days=n);holiday=HolidayUtil.getHoliday(d.year,d.month,d.day)
  if holiday:data.append('    {%du,%du},'%(d.month*100+d.day,1 if holiday.isWork() else 0))
 data.extend(['};','#define REF_HOLIDAY_COUNT (sizeof(ref_holidays_2026)/sizeof(ref_holidays_2026[0]))'])
 (out/'reference_calendar_data.h').write_text(chr(10).join(data)+chr(10),encoding='utf-8')
 license_src=local_deps/'lunar_python-1.4.9.dist-info/licenses/LICENSE'
 if license_src.exists():shutil.copy2(license_src,out/'LUNAR_PYTHON_LICENSE.txt')
 for name in ['reference_ui_font.h','reference_calendar_data.h']:
  shutil.copy2(out/name,ROOT/'BOWTZ/tlsr8359/firmware/src'/name)
 print('Generated',len(chars),'glyphs at 12/16 px; lunar years 1999..2100; solar terms 2000..2100; official 2026 holiday overrides.')
if __name__=='__main__':
 p=argparse.ArgumentParser();p.add_argument('--font',type=Path,default=Path(os.environ.get('BOWTZ_UI_FONT','C:/Windows/Fonts/Noto Sans SC (TrueType).otf')));a=p.parse_args();generate(a.font)
