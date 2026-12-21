#!/usr/bin/env python3
"""Clean-build checked BOWTZ reference-UI firmware variants with bundled TC32."""
from pathlib import Path
import argparse,datetime as dt,hashlib,json,os,shutil,struct,subprocess,sys
from check_telink_ota_bin import validate
BOWTZ=Path(__file__).resolve().parents[1]
FW=BOWTZ/'tlsr8359/firmware'
VERSION='5.3.5'
RELEASE=BOWTZ/('release/v'+VERSION)

def main():
    p=argparse.ArgumentParser()
    p.add_argument('--variant',choices=['both','full','partial'],default='both')
    p.add_argument('--jobs',type=int,default=2)
    args=p.parse_args()
    if os.name!='nt':raise SystemExit('This entry point uses Windows TC32 tools; see BUILD_WINDOWS.bat and BOWTZ_TELINK_SDK_ROOT.')
    if not (FW/'makeit.exe').is_file() or not (FW/'tc32_windows/bin/tc32-elf-gcc.exe').is_file():
        raise SystemExit('Local TC32 dependencies are missing. From a licensed Telink SDK copy set BOWTZ_TELINK_SDK_ROOT and run BOWTZ/BUILD_WINDOWS.bat first.')
    RELEASE.mkdir(parents=True,exist_ok=True)
    env=os.environ.copy()
    env['PATH']=str(Path(sys.executable).parent)+os.pathsep+str(FW/'tc32_windows/bin')+os.pathsep+env['PATH']
    for name in ['C_INCLUDE_PATH','CPATH']:
        env[name]=str(FW/'tc32_windows/tc32-elf/include')+(os.pathsep+env[name] if env.get(name) else '')
    env['SHELL']='cmd.exe'
    results=[]
    # Finish on the recommended full-refresh variant, also at the legacy BIN path.
    variants=[('partial_experimental',1),('full',0)] if args.variant=='both' else [('full',0)] if args.variant=='full' else [('partial_experimental',1)]
    for label,partial in variants:
        stem='BOWTZ_InkTag_v'+VERSION+'_'+label
        command=[str(FW/'makeit.exe'),'all','-B','-j'+str(args.jobs),'SHELL=cmd.exe','BOWTZ_CLOCK_PARTIAL_REFRESH='+str(partial)]
        log=RELEASE/(stem+'_build.log')
        print('Building',label,flush=True)
        with log.open('w',encoding='utf-8') as f:
            proc=subprocess.run(command,cwd=FW,env=env,stdout=f,stderr=subprocess.STDOUT,text=True)
        if proc.returncode:
            print(log.read_text(encoding='utf-8')[-10000:]);raise SystemExit(proc.returncode)
        total,declared=validate(FW/'BOWTZ_ESL.bin')
        binary=RELEASE/(stem+'.bin');shutil.copy2(FW/'BOWTZ_ESL.bin',binary)
        shutil.copy2(FW/'out/BOWTZ_ESL.elf',RELEASE/(stem+'.elf'))
        data=binary.read_bytes()
        size=subprocess.run([str(FW/'tc32_windows/bin/tc32-elf-size.exe'),str(FW/'out/BOWTZ_ESL.elf')],env=env,capture_output=True,text=True,check=True).stdout.strip()
        entry={'file':binary.name,'variant':label,'partial_refresh':bool(partial),'bytes':total,'header_bytes':declared,'sha256':hashlib.sha256(data).hexdigest(),'crc32':'%08X'%struct.unpack('>I',data[-4:])[0],'elf_size':size,'startup_header_valid':True,'crc_valid':True}
        results.append(entry);print(json.dumps(entry,ensure_ascii=False,indent=2),flush=True)
    manifest={'firmware':'BOWTZ InkTag reference UI '+VERSION,'target':'BOWTZ ED0420R045W / HINK-E042A31-A1 / TLSR8359 / 400x300 BWR','built_at':dt.datetime.now().astimezone().isoformat(),'hardware_tested':False,'recommended':'BOWTZ_InkTag_v'+VERSION+'_full.bin','clock_partial_window':[48,88,304,144],'full_every_clock_updates':60,'clock_digit_style':{'type':'rounded capsule seven-segment','stroke_width_native_pixels':12,'cap_radius_native_pixels':6,'horizontal_capsule_length_native_pixels':45,'vertical_stroke_width_native_pixels':12,'digit_one':'centered continuous vertical capsule','junction':'rounded capsule strokes overlap; inner vertical ends are flat and embedded into the center segment','scanline_texture':False},'ble_identity':{'address_type':'public','stored_mac_bytes':6,'store_address':'0x78120','settings_sector':'0x78000..0x78fff','outside_ota_erase_range':'0x40000..0x77fff','record_bytes':12,'record':'BOW + schema byte + MAC6 + CRC16','first_boot_generation':'three random bytes plus existing company suffix 38:C1:A4','name_suffix':'IKT_TL_ plus reversed display of mac_public[2], mac_public[1], mac_public[0]','settings_sector_save':'validated record is cached and restored after settings-sector rewrite','ota_clear_safety_tested':True},'partial_refresh_recovery':{'previous_bw_command':'0x26 raw source ink bits','current_bw_command':'0x24 inverted B/W encoding','reset_on_partial':False,'busy_active_level':'high','busy_start_check_ms':2,'fallback':'No BUSY after differential activation triggers controller reset and a full B/W/R refresh in the same update.','hardware_retested':False},'ble_identity':{'address_type':'public','stored_mac_bytes':6,'store_address':'0x78120','settings_sector':'0x78000..0x78fff','outside_ota_erase_range':'0x40000..0x77fff','record_bytes':12,'record':'BOW + schema byte + MAC6 + CRC16','first_boot_generation':'three random bytes plus existing company suffix 38:C1:A4','name_suffix':'IKT_TL_ plus reversed display of mac_public[2], mac_public[1], mac_public[0]','settings_sector_save':'validated record is cached and restored after settings-sector rewrite','ota_clear_safety_tested':True},'telemetry':{'voltage_source':'MCU supply via SDK PB7 GPIO-high ADC, prescaler 1/8','temperature_source':'TLSR8359 internal differential sensor','adc_reference_mv':1175,'temperature_offset_centi_c':0,'sample_seconds':300,'retry_seconds':30,'calibrated_on_hardware':False,'battery_estimate_endpoints_mv':[2200,3100],'partial_header_change_forces_full_refresh':True},'variants':results}
    (RELEASE/'manifest.json').write_text(json.dumps(manifest,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
    (RELEASE/'SHA256SUMS.txt').write_text(''.join(x['sha256']+'  '+x['file']+'\n' for x in results),encoding='ascii')
    print('Checked firmware written to',RELEASE)
    return 0
if __name__=='__main__':raise SystemExit(main())
