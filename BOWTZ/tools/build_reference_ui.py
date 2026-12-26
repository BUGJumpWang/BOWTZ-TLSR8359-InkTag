#!/usr/bin/env python3
"""Clean-build checked BOWTZ reference-UI firmware variants with bundled TC32."""
from pathlib import Path
import argparse,datetime as dt,hashlib,json,os,shutil,struct,subprocess,sys
from check_telink_ota_bin import validate
BOWTZ=Path(__file__).resolve().parents[1]
FW=BOWTZ/'tlsr8359/firmware'
VERSION='5.3.10'
RELEASE=BOWTZ/('release/v'+VERSION)
BASELINE=BOWTZ/'development/v5.3.11/gallery-board-test/BOWTZ_InkTag_v5.3.11.bin'
BASELINE_SHA256='841fb040a3237cbb92799d64d3fb8e051108f539f82f0523708cc8ed3081129d'
RELEASE_SHA256='b8b5565fb1b4a36491179a5ed3ddf442bb4ce7d59c6086e7558a1aa6f9c7de24'
VERSION_BYTE_OFFSETS=(0x9834,0xab7c,0xd01c,0x181bf)

def main():
    p=argparse.ArgumentParser()
    p.add_argument('--variant',choices=['official'],default='official')
    p.add_argument('--jobs',type=int,default=2)
    args=p.parse_args()
    if os.name!='nt':raise SystemExit('This entry point uses Windows TC32 tools; see BUILD_WINDOWS.bat and BOWTZ_TELINK_SDK_ROOT.')
    if not (FW/'makeit.exe').is_file() or not (FW/'tc32_windows/bin/tc32-elf-gcc.exe').is_file():
        raise SystemExit('Local TC32 dependencies are missing. From a licensed Telink SDK copy set BOWTZ_TELINK_SDK_ROOT and run BOWTZ/BUILD_WINDOWS.bat first.')
    defines = (FW/'src/main.h').read_text(encoding='utf-8').splitlines()
    version = '.'.join(next(line.split()[2] for line in defines if line.startswith('#define FW_VERSION_'+part+' ')) for part in ('MAJOR','MINOR','PATCH'))
    if version != VERSION: raise SystemExit('Firmware and release version mismatch: '+version+' / '+VERSION)
    release=RELEASE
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
                 'BOWTZ_ENABLE_WZBZ_WEBUI=0',
                 'BOWTZ_GALLERY_STORE_ENABLE=1',
                 'BOWTZ_GALLERY_EXPECTED_JEDEC=0']
        log=Path(__file__).resolve().parents[2]/'.local'/'build-logs'/(stem+'_stable_build.log')
        log.parent.mkdir(parents=True,exist_ok=True)
        print('Building',label,flush=True)
        with log.open('w',encoding='utf-8') as f:
            proc=subprocess.run(command,cwd=FW,env=env,stdout=f,stderr=subprocess.STDOUT,text=True)
        if proc.returncode:
            print(log.read_text(encoding='utf-8')[-10000:]);raise SystemExit(proc.returncode)
        total,declared=validate(FW/'BOWTZ_ESL.bin')
        data=(FW/'BOWTZ_ESL.bin').read_bytes()
        if hashlib.sha256(data).hexdigest()!=RELEASE_SHA256:
            raise SystemExit('Build differs from the pinned v5.3.10 release image')
        if BASELINE.is_file():
            baseline=BASELINE.read_bytes()
            if hashlib.sha256(baseline).hexdigest()!=BASELINE_SHA256 or len(data)!=len(baseline):
                raise SystemExit('Unexpected original v5.3.11 baseline SHA-256 or size')
            changes=tuple((i,old,new) for i,(old,new) in enumerate(zip(baseline[:-4],data[:-4])) if old!=new)
            if changes!=tuple((i,11,10) for i in VERSION_BYTE_OFFSETS):
                raise SystemExit(f'Unexpected differences from v5.3.11: {changes[:16]}')
            print('Version byte offsets:', ', '.join(hex(i) for i,_,_ in changes),flush=True)
        if data.count(b'BNM2------')!=1: raise SystemExit('Missing or duplicate BLE name marker')
        release.mkdir(parents=True,exist_ok=True)
        binary=release/(stem+'.bin');shutil.copy2(FW/'BOWTZ_ESL.bin',binary)
        size=subprocess.run([str(FW/'tc32_windows/bin/tc32-elf-size.exe'),str(FW/'out/BOWTZ_ESL.elf')],env=env,capture_output=True,text=True,check=True).stdout.strip().replace(str(FW/'out/BOWTZ_ESL.elf'),'BOWTZ_ESL.elf')
        entry={'file':binary.name,'variant':label,'partial_refresh':bool(partial),'bytes':total,'header_bytes':declared,'sha256':hashlib.sha256(data).hexdigest(),'crc32':'%08X'%struct.unpack('>I',data[-4:])[0],'elf_size':size,'startup_header_valid':True,'crc_valid':True}
        results.append(entry);print(json.dumps(entry,ensure_ascii=False,indent=2),flush=True)
    manifest = {
        'firmware': 'BOWTZ InkTag ' + VERSION,
        'timekeeping': {'clock_time_hz': 16000000, 'factory_trim_ticks_per_second': 0, 'set_time_resets_tick_phase': True, 'handler_catches_up_elapsed_whole_seconds': True},
        'target': 'TLSR8359 / HINK-E042A31-A1 / 400x300 BWR',
        'built_at': dt.datetime.now().astimezone().isoformat(),
        'channel': 'stable',
        'hardware_tested': False,
        'validation_scope': 'Renumbered original v5.3.11. Only application version constants and the image CRC32 differ; no physical reflash of this release BIN.',
        'inktag_board_id': 'BOWTZ',
        'baseline_sha256': BASELINE_SHA256,
        'renumbered_version_byte_offsets': list(VERSION_BYTE_OFFSETS),
        'recommended': 'BOWTZ_InkTag_v' + VERSION + '.bin',
        'telemetry_display': {
            'voltage_pages': ['clock', 'calendar', 'device_info', 'ota'],
            'temperature_pages': ['clock', 'ota'],
            'source_label': 'SSD1683-compatible panel sensor for UI; BLE ITT v1 reports MCU and last panel sample separately',
            'temperature_unit_display_c': 1, 'voltage_unit_display_v': 0.01,
            'panel_sampling': {'range_c': [-25, 50], 'unavailable': '--℃', 'busy_wait_limit_ms': 32,
                               'trigger': 'existing clock and OTA frames only', 'verified_in_predecessor': 'development/v5.3.10'},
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
            'initial_no_suspend_ms': 32000, 'conn_param_update_cooldown_ms': 16000,
        },
        'wzbz_webui_prototype_enabled': False,
        'board_pin_config': {'screen_wiring': 'qualified profile only', 'rgb': 'persistent LED sink allowlist, active-low; restores factory defaults', 'verified_on_hardware': False},
        'gallery': {'enabled': True, 'hardware_verified': False,
                    'expected_jedec': None,
                    'candidate_range': [0x30000, 0x40000], 'slot_bytes': 32768, 'maximum_slots': 2,
                    'admission': 'allowlisted JEDEC and both original slots blank or owned; WZBZ region untouched',
                    'slideshow': 'survives BLE disconnect; not persisted across cold boot'},
        'native_ota_cap_bytes': 192 * 1024,
        'native_ota_display': {'font': 'Noto Sans SC Bold 22 px', 'progress': 'additive five-segment monochrome'},
        'ble_name_suffix_override': {
            'format': 'IKT_TL_ plus six uppercase hexadecimal ASCII characters',
            'firmware_bin_marker': 'BNM2------; explicit six hex digits override older settings',
            'online_override_binding': 'running image CRC32',
            'persisted_settings_address': '0x78160',
            'storage_crc16': True,
            'default_suffix': 'valid saved ID or last three public MAC bytes',
        },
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
            'ota_status_readback': 'BZO3: MTU-aware grouped transfers, one outstanding group, correlated receipts, 180s inactivity timeout',
            'webui_recovery_gatt_implemented': False,
            'webui_ota_hardware_verified': False,
            'webui_source_in_checkout': False,
            'browser_reconnect_verified': False,
            'physical_handoff_verified': False,
        },
        'variants': results,
    }
    (release/'manifest.json').write_text(json.dumps(manifest,ensure_ascii=False,indent=2)+'\n',encoding='utf-8')
    sums=''.join(x['sha256']+'  '+x['file']+'\n' for x in results)
    (release/'SHA256SUMS.txt').write_bytes(sums.encode('ascii'))
    print('Checked firmware written to',release)
    return 0
if __name__=='__main__':raise SystemExit(main())
