#!/usr/bin/env python3
"""Turn the production C renderer's B/W and red plane dumps into PNG previews."""
from pathlib import Path
import argparse,sys
ROOT=Path(__file__).resolve().parents[2]
sys.path.append(str(ROOT/'.local/build-deps'))
from PIL import Image

def render(prefix):
    for mode in ('clock','calendar','ota','device_info','recovery'):
        black_path=Path(str(prefix)+'_'+mode+'_black.bin')
        if mode in ('device_info','recovery') and not black_path.is_file():
            continue
        black=black_path.read_bytes()
        red=Path(str(prefix)+'_'+mode+'_red.bin').read_bytes()
        assert len(black)==len(red)==15000
        im=Image.new('RGB',(400,300),(244,242,232))
        p=im.load()
        for y in range(300):
            for x in range(400):
                i=y*50+x//8;b=0x80>>(x%8)
                if red[i]&b:p[x,y]=(218,42,36)
                elif black[i]&b:p[x,y]=(15,15,15)
        dest=Path(str(prefix)+'_'+mode+'.png')
        im.save(dest)
        im.resize((800,600),Image.Resampling.NEAREST).save(dest.with_stem(dest.stem+'_2x'))
        print(dest)
    if Path(str(prefix)+'_ota_step_0.bin').is_file():
        sheet=Image.new('RGB',(830,630),'#babbb5')
        for index,step in enumerate((0,1,4,6)):
            raw=Path(str(prefix)+f'_ota_step_{step}.bin').read_bytes()
            ink=Image.frombytes('1',(400,300),raw)
            frame=Image.new('RGB',ink.size,'#f5f4ee')
            frame.paste('#101110',(0,0,400,300),ink)
            sheet.paste(frame,(10+410*(index%2),10+310*(index//2)))
        sheet.save(Path(str(prefix)+'_ota_sequence.png'))

if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('prefix',type=Path);render(p.parse_args().prefix)
