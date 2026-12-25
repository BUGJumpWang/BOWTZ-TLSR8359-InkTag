#ifndef INKTAG_DIAG_CONFIG_H
#define INKTAG_DIAG_CONFIG_H

/*
 * Diagnostic profile: restore the original v1.1.1 source path and remove
 * all InkTag adapter objects from the firmware link. This mode is intentionally
 * BLE-free and is used only to determine whether the overlay caused the
 * clock corruption. Set to 0 to use the normal integrated port.
 */
#define INKTAG_DIAG_RESTORE_V1_BASELINE 0
#define INKTAG_DIAG_DISABLE_BLE_RUNTIME 0

#ifndef BOWTZ_DIAG_OFFLINE_AWAKE
#define BOWTZ_DIAG_OFFLINE_AWAKE 0
#endif

#endif
