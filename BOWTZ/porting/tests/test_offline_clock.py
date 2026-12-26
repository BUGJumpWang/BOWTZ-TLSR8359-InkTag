"""Exercise native page selection through the GPIO edges, not mocked SPI writes."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile

here = Path(__file__).resolve().parent
src = here.parents[1] / 'tlsr8359/firmware/src'
units = ['app', 'time', 'inktag_telink_ble', 'inktag_protocol_core', 'inktag_packbits',
         'inktag_display_completion', 'epd', 'epd_spi', 'epd_uc8176', 'epd_calendar',
         'reference_ui', 'reference_calendar', 'bowtz_board', 'bowtz_gallery_store', 'inktag_gallery']
with tempfile.TemporaryDirectory(prefix='bowtz-offline-') as tmp:
    stage = Path(tmp)
    for name in units:
        shutil.copyfile(src / (name + '.c'), stage / (name + '.c'))
    shutil.copyfile(src / 'main.h', stage / 'main.h')
    shutil.copyfile(src / 'app.h', stage / 'app.h')
    for header in ['drivers.h', 'drivers/8258/flash.h', 'drivers/8258/gpio_8258.h',
                   'stack/ble/ble.h', 'stack/ble/ble_common.h', 'vendor/common/blt_common.h']:
        p = stage / header
        p.parent.mkdir(parents=True, exist_ok=True)
        p.touch()
    shutil.copyfile(here / 'offline_clock_sdk.h', stage / 'tl_common.h')
    (stage / 'app_config.h').write_text('#include "tl_common.h"\n')
    ble = (src / 'ble.c').read_text(encoding='utf-8')
    callbacks = ble[ble.index('RAM uint8_t ble_connected'):ble.index('extern uint8_t my_tempVal')]
    for name in ['ble_connect_callback', 'ble_disconnect_callback', 'ble_note_handshake_complete',
                 'ble_get_connected', 'ble_get_ota_started', 'blt_pm_proc']:
        start = ble.index(name + '(')
        callbacks += ble[ble.rfind('\n', 0, start)+1:ble.index('\n}', start)+2] + '\n'
    (stage / 'ble_lifecycle.inc').write_text(callbacks, encoding='utf-8')
    (stage/'drivers/8258/flash.h').write_text('''#include <stdint.h>
void flash_read_mid(uint8_t*);
void flash_read_page(unsigned long,unsigned long,uint8_t*);
void flash_write_page(unsigned long,unsigned long,uint8_t*);
void flash_erase_sector(unsigned long);
''')
    for gallery in (0,1):
        exe = stage / f'offline-{gallery}.exe'
        subprocess.run([os.environ.get('CC', 'gcc'), '-std=c99', '-Wall', '-Werror', '-O2',
                        '-DBOWTZ_CLOCK_PARTIAL_REFRESH=1', '-DBOWTZ_ENABLE_WZBZ_WEBUI=0',
                        f'-DBOWTZ_GALLERY_STORE_ENABLE={gallery}',
                        '-I', stage, '-I', src, here / 'test_offline_clock.c',
                        *(stage / (name + '.c') for name in units), '-o', exe], check=True)
        subprocess.run([exe], check=True)
