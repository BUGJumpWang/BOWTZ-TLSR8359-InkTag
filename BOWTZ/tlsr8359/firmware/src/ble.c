#include <stdint.h>
#include "tl_common.h"
#include "main.h"
#include "drivers.h"
#include "vendor/common/user_config.h"
#include "app_config.h"
#include "drivers/8258/gpio_8258.h"
#include "stack/ble/ble.h"
#include "vendor/common/blt_common.h"
#include "ota.h"

#include "ble.h"
#include "cmd_parser.h"
#include "flash.h"
#include "inktag_telink_ble.h"

RAM uint8_t ble_connected = 0;
RAM uint8_t ota_started = 0;
static RAM uint32_t ble_connection_started;
static RAM uint32_t ble_hello_queued_at;
static RAM uint8_t ble_connection_warming_up;
static RAM uint8_t ble_connection_params_pending;
extern uint8_t my_tempVal[2];
extern uint8_t my_batVal[1];

RAM uint8_t blt_rxfifo_b[64 * 8] = {0};
RAM my_fifo_t blt_rxfifo = {
	64,
	8,
	0,
	0,
	blt_rxfifo_b,
};

RAM uint8_t blt_txfifo_b[40 * 16] = {0};
RAM my_fifo_t blt_txfifo = {
	40,
	16,
	0,
	0,
	blt_txfifo_b,
};

/* The OTA page patches the six ASCII suffix bytes before recomputing BIN CRC32. */
const uint8_t bowtz_ble_name_suffix_marker[10] = "BNM2------";
RAM uint8_t inktag_device_name_plain[INKTAG_DEVICE_NAME_MAX_BYTES] = "IKT_TL_000000";
RAM uint8_t inktag_device_name_length=13u;
RAM uint8_t ble_name[20];
RAM uint8_t advertising_data[28];

uint8_t bowtz_ble_apply_suffix(const uint8_t suffix[6])
{
    uint8_t data[sizeof(advertising_data)];
    uint8_t length=(uint8_t)(11u+inktag_device_name_length);
    memcpy(data,advertising_data,length);
    memcpy(data+12u,suffix,6u);
    if(bls_ll_setAdvData(data,length)!=BLE_SUCCESS) return 0u;
    memcpy(advertising_data,data,length);
    memcpy(ble_name+9u,suffix,6u);
    memcpy(inktag_device_name_plain+7u,suffix,6u);
    return 1u;
}

RAM uint8_t inktag_scan_rsp[] = {
    17, 0x07,
    0xec,0x5a,0x67,0x1c,0xc1,0xb6,0x46,0xfb,0x8d,0x91,0x28,0xd8,0x01,0x00,0x75,0x62
};
RAM uint8_t mac_public[6];

_attribute_ram_code_ void app_switch_to_indirect_adv(uint8_t e, uint8_t *p, int n)
{
	bls_ll_setAdvParam(ADVERTISING_INTERVAL, ADVERTISING_INTERVAL + 50, ADV_TYPE_CONNECTABLE_UNDIRECTED, OWN_ADDRESS_PUBLIC, 0, NULL, BLT_ENABLE_ADV_ALL, ADV_FP_NONE);
	bls_ll_setAdvEnable(1);
}

_attribute_ram_code_ void ble_disconnect_callback(uint8_t e, uint8_t *p, int n)
{
	ble_connected = 0;
	ble_connection_warming_up = 0;
	ble_connection_params_pending = 0u;
	inktag_telink_ble_disconnect();
	/* Do not clear ota_started here: the SDK may still be in its OTA timeout /
	 * failure-recovery path. Keeping the app loop quiescent avoids starting an
	 * EPD waveform while the native OTA server is finalizing or rebooting. */
	printf("BLE disconnected\r\n");
}

_attribute_ram_code_ void user_set_rf_power(uint8_t e, uint8_t *p, int n)
{
	rf_set_power_level_index(RF_POWER_P3p01dBm);
}

_attribute_ram_code_ void ble_connect_callback(uint8_t e, uint8_t *p, int n)
{
	ble_connected = 1;
	inktag_telink_ble_connect();
	/* ota_started is cleared only by an OTA failure callback or a reboot.
	 * A reconnect during an in-progress OTA must not resume display/Flash work. */
	ble_connection_started = clock_time();
	ble_connection_warming_up = 1u;
	ble_connection_params_pending = 1u;
	bls_pm_setSuspendMask(SUSPEND_DISABLE);
}

_attribute_ram_code_ void ble_note_handshake_complete(void)
{
    if (ble_connected && ble_connection_params_pending == 1u) {
        /* This hook runs only after Telink queues the first HELLO reply. */
        ble_hello_queued_at = clock_time();
        ble_connection_params_pending = 2u;
    }
}

_attribute_ram_code_ void ble_set_connection_speed(uint16_t speed)
{
	bls_l2cap_requestConnParamUpdate(speed, speed + 2, 0, 2000);
}

_attribute_ram_code_ int RxTxWrite(void *p)
{
	cmd_parser(p);
	return 0;
}

_attribute_ram_code_ void blt_pm_proc(void)
{
	if (ble_connection_warming_up) {
		if (!clock_time_exceed(ble_connection_started, 2000u*CLOCK_16M_SYS_TIMER_CLK_1MS)) {
			bls_pm_setSuspendMask(SUSPEND_DISABLE);
			return;
		}
		ble_connection_warming_up = 0u;
	}
	if (inktag_telink_hello_pending()) {
		bls_pm_setSuspendMask(SUSPEND_DISABLE);
		return;
	}
	if (ble_connection_params_pending == 2u &&
	    clock_time_exceed(ble_hello_queued_at, 1000u*CLOCK_16M_SYS_TIMER_CLK_1MS)) {
		ble_connection_params_pending = 0u;
		if (bls_ll_getConnectionInterval() > BOWTZ_CONN_MAX || bls_ll_getConnectionLatency())
			bls_l2cap_requestConnParamUpdate(BOWTZ_CONN_MIN, BOWTZ_CONN_MAX, 0, BOWTZ_CONN_TIMEOUT);
	}
	bls_pm_setSuspendMask(SUSPEND_ADV | DEEPSLEEP_RETENTION_ADV | SUSPEND_CONN | DEEPSLEEP_RETENTION_CONN);
}

void init_ble(void)
{
	////////////////// BLE stack initialization ////////////////////////////////////
	uint8_t generated[3];
    if (!bowtz_ble_identity_load(mac_public))
    {
        generateRandomNum(3, generated);
        mac_public[0]=generated[0];
        mac_public[1]=generated[1];
        mac_public[2]=generated[2];
        mac_public[3]=0x38u;
        mac_public[4]=0xc1u;
        mac_public[5]=0xa4u;
        if (!bowtz_ble_identity_store(mac_public))
            printf("BLE identity Flash write failed\r\n");
    }

	// InkTag TLSR discovery name: IKT_TL_ plus the last three MAC bytes.
    const char *hex_ascii="0123456789ABCDEF";
    static const uint8_t manufacturer[]={5u,0xffu,0xf7u,0x04u,0x02u,0x03u};
    inktag_device_name_plain[7]=hex_ascii[mac_public[2]>>4];
    inktag_device_name_plain[8]=hex_ascii[mac_public[2]&0x0fu];
    inktag_device_name_plain[9]=hex_ascii[mac_public[1]>>4];
    inktag_device_name_plain[10]=hex_ascii[mac_public[1]&0x0fu];
    inktag_device_name_plain[11]=hex_ascii[mac_public[0]>>4];
    inktag_device_name_plain[12]=hex_ascii[mac_public[0]&0x0fu];
    bowtz_ble_resolve_suffix(inktag_device_name_plain+7u,bowtz_ble_name_suffix_marker);
    inktag_device_name_length=13u;
    memset(inktag_device_name_plain+13u,0,INKTAG_DEVICE_NAME_MAX_BYTES-13u);
    if (bowtz_ota_recovery_active()) {
        memcpy(inktag_device_name_plain+13u,"_OTA",4u);
        inktag_device_name_length=17u;
    }
    memset(ble_name,0,sizeof(ble_name));
    ble_name[0]=(uint8_t)(inktag_device_name_length+1u);ble_name[1]=0x09u;
    memcpy(ble_name+2u,inktag_device_name_plain,inktag_device_name_length);
    memset(advertising_data,0,sizeof(advertising_data));
    advertising_data[0]=2u;advertising_data[1]=0x01u;advertising_data[2]=0x06u;
    advertising_data[3]=(uint8_t)(inktag_device_name_length+1u);advertising_data[4]=0x09u;
    memcpy(advertising_data+5u,inktag_device_name_plain,inktag_device_name_length);
    memcpy(advertising_data+5u+inktag_device_name_length,manufacturer,sizeof(manufacturer));

    ////// Controller Initialization  //////////
	blc_ll_initBasicMCU();					   // must
	blc_ll_initStandby_module(mac_public);	   // must
	blc_ll_initAdvertising_module(mac_public); // adv module: 		 must for BLE slave,
	blc_ll_initConnection_module();			   // connection module  must for BLE slave/master
	blc_ll_initSlaveRole_module();			   // slave module: 	 must for BLE slave,
	blc_ll_initPowerManagement_module();	   // pm module:      	 optional

	////// Host Initialization  //////////
	blc_gap_peripheral_init();
	/* Register OTA handlers and erase only the now-resolved inactive bank. */
	bowtz_ota_init();
	extern void my_att_init();
	my_att_init(); // gatt initialization
	blc_l2cap_register_handler(blc_l2cap_packet_receive);
	blc_smp_setSecurityLevel(No_Security);

	///////////////////// USER application initialization ///////////////////
	bls_ll_setAdvData((uint8_t *)advertising_data,
                      (uint8_t)(11u+inktag_device_name_length));
	bls_ll_setScanRspData((uint8_t *)inktag_scan_rsp, sizeof(inktag_scan_rsp));
	bls_ll_setAdvParam(ADVERTISING_INTERVAL, ADVERTISING_INTERVAL + 50, ADV_TYPE_CONNECTABLE_UNDIRECTED, OWN_ADDRESS_PUBLIC, 0, NULL, BLT_ENABLE_ADV_ALL, ADV_FP_NONE);
	bls_ll_setAdvEnable(1);
	user_set_rf_power(0, 0, 0);
	bls_app_registerEventCallback(BLT_EV_FLAG_SUSPEND_EXIT, &user_set_rf_power);
	bls_app_registerEventCallback(BLT_EV_FLAG_CONNECT, &ble_connect_callback);
	bls_app_registerEventCallback(BLT_EV_FLAG_TERMINATE, &ble_disconnect_callback);

	///////////////////// Power Management initialization///////////////////
	blc_ll_initPowerManagement_module();
	bls_pm_setSuspendMask(SUSPEND_ADV | DEEPSLEEP_RETENTION_ADV | SUSPEND_CONN | DEEPSLEEP_RETENTION_CONN);
	blc_pm_setDeepsleepRetentionThreshold(95, 95);
	blc_pm_setDeepsleepRetentionEarlyWakeupTiming(240);
	blc_pm_setDeepsleepRetentionType(DEEPSLEEP_MODE_RET_SRAM_LOW32K);
	blc_att_setRxMtuSize(250);
}

_attribute_ram_code_ bool ble_get_connected(void)
{
	return ble_connected;
}

_attribute_ram_code_ bool ble_get_ota_started(void)
{
	return ota_started;
}

_attribute_ram_code_ void set_adv_data(int16_t temp, uint8_t battery_level, uint16_t battery_mv)
{
    /* Preserve the fixed InkTag discovery marker. Telemetry is available
     * through GET_STATUS and the standard GATT characteristics.
     */
    (void)temp;
    (void)battery_level;
    (void)battery_mv;
}

_attribute_ram_code_ void ble_send_temp(int16_t temp)
{
	my_tempVal[0] = temp & 0xFF;
	my_tempVal[1] = temp >> 8;
	bls_att_pushNotifyData(TEMP_LEVEL_INPUT_DP_H, my_tempVal, 2);
}

_attribute_ram_code_ void ble_send_battery(uint8_t value)
{
	my_batVal[0] = value;
	bls_att_pushNotifyData(BATT_LEVEL_INPUT_DP_H, (uint8_t *)my_batVal, 1);
}
