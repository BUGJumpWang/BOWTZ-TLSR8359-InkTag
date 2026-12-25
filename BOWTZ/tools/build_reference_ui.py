#!/usr/bin/env python3
"""Clean-build checked BOWTZ reference-UI firmware variants with bundled TC32."""
from pathlib import Path
import argparse,datetime as dt,hashlib,json,os,shutil,struct,subprocess,sys
from check_telink_ota_bin import validate
BOWTZ=Path(__file__).resolve().parents[1]
FW=BOWTZ/'tlsr8359/firmware'
VERSION='5.3.8'
RELEASE=BOWTZ/('release/v'+VERSION)

def main():
    p=argparse.ArgumentParser()
    p.add_argument('--variant',choices=['official'],default='official')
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
    variants=[('official',1)]
    for label,partial in variants:
        stem='BOWTZ_InkTag_v'+VERSION
        command=[str(FW/'makeit.exe'),'all','-B','-j'+str(args.jobs),'SHELL=cmd.exe',
                 'BOWTZ_CLOCK_PARTIAL_REFRESH='+str(partial),
                 'BOWTZ_CLOCK_PARTIAL_RED_SAFE_FULL=0',
                 'BOWTZ_ENABLE_WZBZ_WEBUI=0']
        log=Path(__file__).resolve().parents[2]/'.local'/'build-logs'/(stem+'_build.log')
        log.parent.mkdir(parents=True,exist_ok=True)
        print('Building',label,flush=True)
        with log.open('w',encoding='utf-8') as f:
            proc=subprocess.run(command,cwd=FW,env=env,stdout=f,stderr=subprocess.STDOUT,text=True)
        if proc.returncode:
            print(log.read_text(encoding='utf-8')[-10000:]);raise SystemExit(proc.returncode)
        total,declared=validate(FW/'BOWTZ_ESL.bin')
        binary=RELEASE/(stem+'.bin');shutil.copy2(FW/'BOWTZ_ESL.bin',binary)
        data=binary.read_bytes()
        size=subprocess.run([str(FW/'tc32_windows/bin/tc32-elf-size.exe'),str(FW/'out/BOWTZ_ESL.elf')],env=env,capture_output=True,text=True,check=True).stdout.strip()
        entry={'file':binary.name,'variant':label,'partial_refresh':bool(partial),'bytes':total,'header_bytes':declared,'sha256':hashlib.sha256(data).hexdigest(),'crc32':'%08X'%struct.unpack('>I',data[-4:])[0],'elf_size':size,'startup_header_valid':True,'crc_valid':True}
        results.append(entry);print(json.dumps(entry,ensure_ascii=False,indent=2),flush=True)
    manifest = {
        'firmware': 'BOWTZ InkTag ' + VERSION,
        'timekeeping': {'clock_time_hz': 16000000, 'factory_trim_ticks_per_second': 0, 'set_time_resets_tick_phase': True, 'handler_catches_up_elapsed_whole_seconds': True},
        'target': 'TLSR8359 / HINK-E042A31-A1 / 400x300 BWR',
        'built_at': dt.datetime.now().astimezone().isoformat(),
        'hardware_tested': False,
        'recommended': 'BOWTZ_InkTag_v' + VERSION + '.bin',
        'telemetry_display': {
            'voltage_pages': ['clock', 'calendar', 'device_info', 'ota'],
            'temperature_pages': ['ota'],
            'source_label': 'SoC internal temperature sensor; not ambient or panel temperature',
            'temperature_unit_display_c': 0.1, 'voltage_unit_display_v': 0.01,
            'voltage_checkpoint': {
                'pages': ['clock', 'calendar', 'device_info'],
                'interval_seconds': 7 * 24 * 60 * 60,
                'latest_valid_adc_reading': True,
                'compare_rounded_display_mv': 10,
                'changed_value_refresh': 'one full refresh of the current native page',
                'unchanged_value_refresh': False,
                'timestamp_and_value_persisted': True,
            },
            'native_device_info_display_mode': 0,
            'static_uploaded_pages_overlaid': False,
        },
        'clock_digit_style': {
            'type': 'local seven-segment reconstruction from measured reference metrics',
            'height_px': 120, 'standard_width_px': 70, 'one_width_px': 14,
            'colon_width_px': 13, 'digit_cell_step_px': 86, 'top_y': 83,
            'embedded_reference_glyph_bitmaps': False,
        },
        'clock_partial': {
            'experimental': False,
            'bw_write_extent': [0, 0, 400, 296], 'red_write_extent': [0, 0, 400, 300],
            'ram_command': 'Clock page has an all-white 0x26 plane; each C7 update preloads raw 0xff across the full red RAM, then writes the current 0x24 B/W frame',
            'lut_data_bytes': 227, 'activation': '0x21 80 00, 0x22 C7, 0x20 (WZBZ v1.1 clock profile)',
            'full_refresh_interval_hours': 24, 'full_refresh_on_unix_day_change': False,
            'partial_clock_refreshes_per_day': 'unlimited', 'partial_clock_red_safe_full_fallback': False,
            'busy_start_check_ms': 0, 'sample_busy_immediately_after_activation': False,
            'minimum_busy_ms': 0, 'busy_timeout_ms': 0,
            'fixed_settle_ms': 200,
            'latch_full_fallback_until_reboot': False,
            'busy_fault_fallback': 'disabled for C7 clock refresh; use WZBZ-style fixed settle and finish sequence',
            'clock_page_red_content': 'none; OTA progress is black-and-white, calendar and device info retain their separate three-colour rendering',
            'red_sentinel_polarity_on_hardware_verified': False,
        },
        'offline_native_refresh': {
            'clock_calendar_continue_after_ble_disconnect': True,
            'deep_retention_spi_gpio_restore_before_command': True,
            'restore_scope': 'CS/RESET output direction and high idle level before the next EPD command',
            'static_direct_image_and_clear_hold': True,
            'host_gpio_loss_regression': True,
            'physical_hink_verified': False,
        },
        'ble_first_hello': {
            'stale_disconnect_rx_race_reset_on_connect': True,
            'dedicated_pending_transaction': True,
            'notify_retry_interval_ms': 20, 'notify_expiry_ms': 3000,
            'conn_param_update_after_successful_notify_enqueue': True,
            'initial_no_suspend_ms': 2000, 'conn_param_update_cooldown_ms': 1000,
        },
        'wzbz_webui_prototype_enabled': False,
        'native_ota_cap_bytes': 192 * 1024,
        'recovery_ota': {
            'enabled_in_normal_firmware': True,
            'recovery_name_suffix': '_OTA',
            'client_action': 'InkTag V2 SYSTEM_ACTION OTA_RECOVERY',
            'client_flow': 'BOWTZ OTA page submits the same complete release BIN using the legacy OTA service',
            'dedicated_ota_firmware': False,
            'writer': 'Telink Legacy BLE OTA dual-bank with staged BIN CRC32 before END',
            'max_full_bin_bytes': 192 * 1024,
            'image_crc32_included': True,
            'progress_total_from_telink_header_plus_crc32': True,
            'recovery_marker_flash_address': '0x78150',
            'publisher_signature_verification': False,
            'webui_ota_zip_generated': False,
            'running_image_crc32_readback': True,
            'webui_recovery_gatt_implemented': False,
            'webui_ota_hardware_verified': False,
            'webui_source_in_checkout': False,
            'browser_reconnect_verified': False,
            'physical_handoff_verified': False,
        },
        'variants': results,
    }
    (RELEASE/'manifest.json').write_text(json.dumps(manifest,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
    sums=''.join(x['sha256']+'  '+x['file']+'\n' for x in results)
    (RELEASE/'SHA256SUMS.txt').write_text(sums,encoding='ascii')
    print('Checked firmware written to',RELEASE)
    return 0
if __name__=='__main__':raise SystemExit(main())
