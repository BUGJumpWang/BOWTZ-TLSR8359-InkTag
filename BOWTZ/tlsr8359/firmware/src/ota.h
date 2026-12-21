#pragma once

/* Configure the Telink multi-address boot map before BLE/system init. */
void bowtz_ota_configure_early(void);

/* Register callbacks and clear the inactive OTA bank on cold boot. */
void bowtz_ota_init(void);
