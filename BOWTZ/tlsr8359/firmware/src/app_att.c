#include "tl_common.h"

#include "main.h"
#include "stack/ble/ble.h"
#include "stack/ble/attr/gatt_uuid.h"
#include "stack/ble/service/ble_ll_ota.h"
#include "epd_ble_service.h"
#include "ble.h"
#include "battery.h"
#include "app_config.h"
#include "inktag_telink_ble.h"
#include "inktag_ota_ui.h"
#include "wzbz_compat.h"
#include "wzbz_legacy_ota.h"

#ifndef EPD_BLE_CHAR_UUID
#define EPD_BLE_CHAR_UUID 0xfe, 0x82, 0xea, 0x56, 0x53, 0xe6, 0x41, 0x89, 0xa7, 0xf3, 0x64, 0x62, 0x63, 0x60, 0x64, 0x4b
#endif

typedef struct
{
  /** Minimum value for the connection event (interval. 0x0006 - 0x0C80 * 1.25 ms) */
  u16 intervalMin;
  /** Maximum value for the connection event (interval. 0x0006 - 0x0C80 * 1.25 ms) */
  u16 intervalMax;
  /** Number of LL latency connection events (0x0000 - 0x03e8) */
  u16 latency;
  /** Connection Timeout (0x000A - 0x0C80 * 10 ms) */
  u16 timeout;
} gap_periConnectParams_t;

static const u16 clientCharacterCfgUUID = GATT_UUID_CLIENT_CHAR_CFG;

static const u16 extReportRefUUID = GATT_UUID_EXT_REPORT_REF;

static const u16 reportRefUUID = GATT_UUID_REPORT_REF;

static const u16 characterPresentFormatUUID = GATT_UUID_CHAR_PRESENT_FORMAT;

static const u16 userdesc_UUID	= GATT_UUID_CHAR_USER_DESC;

static const u16 serviceChangeUUID = GATT_UUID_SERVICE_CHANGE;

static const u16 my_primaryServiceUUID = GATT_UUID_PRIMARY_SERVICE;

static const u16 my_characterUUID = GATT_UUID_CHARACTER;

static const u16 my_devServiceUUID = SERVICE_UUID_DEVICE_INFORMATION;

static const u16 my_PnPUUID = CHARACTERISTIC_UUID_PNP_ID;

static const u16 my_devNameUUID = GATT_UUID_DEVICE_NAME;

static const u16 my_gapServiceUUID = SERVICE_UUID_GENERIC_ACCESS;

static const u16 my_appearanceUIID = GATT_UUID_APPEARANCE;

static const u16 my_periConnParamUUID = GATT_UUID_PERI_CONN_PARAM;

static const u16 my_appearance = GAP_APPEARE_UNKNOWN;

static const u16 my_gattServiceUUID = SERVICE_UUID_GENERIC_ATTRIBUTE;

static const gap_periConnectParams_t my_periConnParameters = {BOWTZ_CONN_MIN, BOWTZ_CONN_MAX, 0, BOWTZ_CONN_TIMEOUT};

static u16 serviceChangeVal[2] = {0};

static u8 serviceChangeCCC[2] = {0,0};

extern u8 inktag_device_name_plain[INKTAG_DEVICE_NAME_MAX_BYTES];
extern u8 inktag_device_name_length;

static const u8 my_PnPtrs [] = {0x02, 0x8a, 0x24, 0x66, 0x82, 0x01, 0x00};

//////////////////////// Battery /////////////////////////////////////////////////
static const u16 my_batServiceUUID        = SERVICE_UUID_BATTERY;
static const u16 my_batCharUUID       	  = CHARACTERISTIC_UUID_BATTERY_LEVEL;
static u8 batteryValueInCCC[2];
RAM u8 my_batVal[1] 	= {BATTERY_PERCENT_UNKNOWN};

//////////////////////// Temp /////////////////////////////////////////////////
static const u16 my_tempServiceUUID       = 0x181A;
static const u16 my_tempCharUUID       	  = 0x2A6E;
static u8 tempValueInCCC[2];
RAM u8 my_tempVal[2] 	= {0x00, 0x80};

/////////////////////////////////////////////////////////
/* Telink native OTA service. The UUID byte order here is the SDK's
 * on-air little-endian initializer, not a hand-written 16-bit UUID.
 */
static const u8 my_OtaServiceUUID[16] = TELINK_OTA_UUID_SERVICE;
static const u8 my_OtaUUID[16] = TELINK_SPP_DATA_OTA;
static u8 my_OtaData[20] = {0};
static int bowtz_ota_read(void *packet)
{
    inktag_ota_ui_status(my_OtaData);
    return otaRead(packet);
}
static u8 my_OtaCCC[2] = {0, 0};
uint8_t bowtz_ota_notify_status(uint8_t token)
{
    uint8_t status[20];
    if(!(my_OtaCCC[0]&1u)) return 0u;
    inktag_ota_ui_status(status);
    status[2]='N';status[3]=token;
    return (uint8_t)(bls_att_pushNotifyData(OTA_CMD_OUT_DP_H,status,sizeof(status))==BLE_SUCCESS);
}

// RxTx Char
static const  u16 my_RxTxUUID				= 0x1f1f;
static const  u16 my_RxTx_ServiceUUID		= 0x1f10;
static u8 	  my_RxTx_Data 					= 0x00;
static u8 RxTxValueInCCC[2];

// InkTag App V2 service and characteristics (UUID bytes are little-endian).
static const u8 my_EPD_BLEUUID[16] = {
    0xec,0x5a,0x67,0x1c,0xc1,0xb6,0x46,0xfb,0x8d,0x91,0x28,0xd8,0x02,0x00,0x75,0x62
};
static const u8 my_EPD_BLE_ServiceUUID[16] = {
    0xec,0x5a,0x67,0x1c,0xc1,0xb6,0x46,0xfb,0x8d,0x91,0x28,0xd8,0x01,0x00,0x75,0x62
};
static const u8 my_EPD_BLEVersionUUID[16] = {
    0xec,0x5a,0x67,0x1c,0xc1,0xb6,0x46,0xfb,0x8d,0x91,0x28,0xd8,0x03,0x00,0x75,0x62
};
static u8 my_EPD_BLE_Data[247];
u8 my_EPD_BLE_CCC[2] = {0u, 0u};
static const u8 my_EPD_BLE_VersionValue[4] = {0x10u, FW_VERSION_MAJOR, FW_VERSION_MINOR, FW_VERSION_PATCH};
static const u8 my_EPD_BLECmdCharVal[19] = {
    CHAR_PROP_WRITE | CHAR_PROP_WRITE_WITHOUT_RSP | CHAR_PROP_NOTIFY,
    U16_LO(EPD_BLE_CMD_OUT_DP_H), U16_HI(EPD_BLE_CMD_OUT_DP_H),
    0xec,0x5a,0x67,0x1c,0xc1,0xb6,0x46,0xfb,0x8d,0x91,0x28,0xd8,0x02,0x00,0x75,0x62
};
static const u8 my_EPD_BLEVersionCharVal[19] = {
    CHAR_PROP_READ,
    U16_LO(EPD_BLE_VER_DP_H), U16_HI(EPD_BLE_VER_DP_H),
    0xec,0x5a,0x67,0x1c,0xc1,0xb6,0x46,0xfb,0x8d,0x91,0x28,0xd8,0x03,0x00,0x75,0x62
};
static int wzbz_inktag_att_write(void *packet)
{
#if BOWTZ_ENABLE_WZBZ_WEBUI
    wzbz_compat_deactivate();
#endif
    return inktag_telink_ble_write(packet);
}
#if BOWTZ_ENABLE_WZBZ_WEBUI
static const u8 my_WZBZ_ServiceUUID[16] = {0x38,0x9a,0x7d,0x21,0xd3,0x83,0x4e,0x04,0xba,0xa3,0xa9,0xeb,0x10,0x7b,0x18,0x13};
static const u8 my_WZBZ_CharUUID[16] = {0xfe,0x82,0xea,0x56,0x53,0xe6,0x41,0x89,0xa7,0xf3,0x64,0x62,0x63,0x60,0x64,0x4b};
static const u8 my_WZBZ_CharVal[19] = {CHAR_PROP_READ|CHAR_PROP_WRITE|CHAR_PROP_WRITE_WITHOUT_RSP|CHAR_PROP_NOTIFY,U16_LO(WZBZ_CMD_OUT_DP_H),U16_HI(WZBZ_CMD_OUT_DP_H),0xfe,0x82,0xea,0x56,0x53,0xe6,0x41,0x89,0xa7,0xf3,0x64,0x62,0x63,0x60,0x64,0x4b};
static u8 my_WZBZ_Data[247];
static const u16 my_WZBZ_OTA_ServiceUUID = 0x221fu;
static const u16 my_WZBZ_OTA_CharUUID = 0x331fu;
static u8 my_WZBZ_OTA_Data[247];
static u8 my_WZBZ_OTA_CCC[2] = {0u,0u};
static const u8 my_WZBZ_OTA_CharVal[5] = {CHAR_PROP_READ|CHAR_PROP_WRITE|CHAR_PROP_WRITE_WITHOUT_RSP|CHAR_PROP_NOTIFY,U16_LO(WZBZ_OTA_CMD_DP_H),U16_HI(WZBZ_OTA_CMD_DP_H),U16_LO(0x331fu),U16_HI(0x331fu)};
static int wzbz_legacy_ota_att_write(void *packet)
{
    wzbz_legacy_ota_write(packet);
    return 0;
}

#endif

// Include attribute (Battery service)
static const u16 include[3] = {BATT_PS_H, BATT_LEVEL_INPUT_CCB_H, SERVICE_UUID_BATTERY};


//// GAP attribute values
static const u8 my_devNameCharVal[5] = {
	CHAR_PROP_READ | CHAR_PROP_NOTIFY,
	U16_LO(GenericAccess_DeviceName_DP_H), U16_HI(GenericAccess_DeviceName_DP_H),
	U16_LO(GATT_UUID_DEVICE_NAME), U16_HI(GATT_UUID_DEVICE_NAME)
};
static const u8 my_appearanceCharVal[5] = {
	CHAR_PROP_READ,
	U16_LO(GenericAccess_Appearance_DP_H), U16_HI(GenericAccess_Appearance_DP_H),
	U16_LO(GATT_UUID_APPEARANCE), U16_HI(GATT_UUID_APPEARANCE)
};
static const u8 my_periConnParamCharVal[5] = {
	CHAR_PROP_READ,
	U16_LO(CONN_PARAM_DP_H), U16_HI(CONN_PARAM_DP_H),
	U16_LO(GATT_UUID_PERI_CONN_PARAM), U16_HI(GATT_UUID_PERI_CONN_PARAM)
};

//// GATT attribute values
static const u8 my_serviceChangeCharVal[5] = {
	CHAR_PROP_INDICATE,
	U16_LO(GenericAttribute_ServiceChanged_DP_H), U16_HI(GenericAttribute_ServiceChanged_DP_H),
	U16_LO(GATT_UUID_SERVICE_CHANGE), U16_HI(GATT_UUID_SERVICE_CHANGE)
};

//// Battery attribute values
static const u8 my_batCharVal[5] = {
	CHAR_PROP_READ | CHAR_PROP_NOTIFY,
	U16_LO(BATT_LEVEL_INPUT_DP_H), U16_HI(BATT_LEVEL_INPUT_DP_H),
	U16_LO(CHARACTERISTIC_UUID_BATTERY_LEVEL), U16_HI(CHARACTERISTIC_UUID_BATTERY_LEVEL)
};

//// Temp attribute values
static const u8 my_tempCharVal[5] = {
	CHAR_PROP_READ | CHAR_PROP_NOTIFY,
	U16_LO(TEMP_LEVEL_INPUT_DP_H), U16_HI(TEMP_LEVEL_INPUT_DP_H),
	U16_LO(0x2A6E), U16_HI(0x2A6E)
};

//// OTA attribute values (Telink native legacy OTA protocol)
static const u8 my_OtaCharVal[19] = {
    CHAR_PROP_READ | CHAR_PROP_NOTIFY | CHAR_PROP_WRITE_WITHOUT_RSP,
    U16_LO(OTA_CMD_OUT_DP_H), U16_HI(OTA_CMD_OUT_DP_H),
    0x12,0x2B,0x0d,0x0c,0x0b,0x0a,0x09,0x08,
    0x07,0x06,0x05,0x04,0x03,0x02,0x01,0x00
};

//// RxTx attribute values
static const u8 my_RxTxCharVal[5] = {
	CHAR_PROP_NOTIFY | CHAR_PROP_WRITE,
	U16_LO(RxTx_CMD_OUT_DP_H), U16_HI(RxTx_CMD_OUT_DP_H),
	U16_LO(0x1f1f), U16_HI(0x1f1f)
};

//// EPD_BLE attribute values
static const u8 my_EPD_BLECharVal[19] = {
	CHAR_PROP_READ | CHAR_PROP_WRITE,
	U16_LO(EPD_BLE_CMD_OUT_DP_H), U16_HI(EPD_BLE_CMD_OUT_DP_H),
	EPD_BLE_CHAR_UUID,
};

// TM : to modify
static attribute_t my_Attributes[] = {
	{ATT_END_H - 1, 0,0,0,0,0},	// total num of attribute
	// 0001 - 0007  gap
	{7,ATT_PERMISSIONS_READ,2,2,(u8*)(&my_primaryServiceUUID), 	(u8*)(&my_gapServiceUUID), 0},
	{0,ATT_PERMISSIONS_READ,2,sizeof(my_devNameCharVal),(u8*)(&my_characterUUID), (u8*)(my_devNameCharVal), 0},
	{0,ATT_PERMISSIONS_READ,2,INKTAG_DEVICE_NAME_MAX_BYTES - 1u, (u8*)(&my_devNameUUID), (u8*)(inktag_device_name_plain), 0},
	{0,ATT_PERMISSIONS_READ,2,sizeof(my_appearanceCharVal),(u8*)(&my_characterUUID), (u8*)(my_appearanceCharVal), 0},
	{0,ATT_PERMISSIONS_READ,2,sizeof (my_appearance), (u8*)(&my_appearanceUIID), 	(u8*)(&my_appearance), 0},
	{0,ATT_PERMISSIONS_READ,2,sizeof(my_periConnParamCharVal),(u8*)(&my_characterUUID), (u8*)(my_periConnParamCharVal), 0},
	{0,ATT_PERMISSIONS_READ,2,sizeof (my_periConnParameters),(u8*)(&my_periConnParamUUID), 	(u8*)(&my_periConnParameters), 0},
	// 0008 - 000b gatt
	{4,ATT_PERMISSIONS_READ,2,2,(u8*)(&my_primaryServiceUUID), 	(u8*)(&my_gattServiceUUID), 0},
	{0,ATT_PERMISSIONS_READ,2,sizeof(my_serviceChangeCharVal),(u8*)(&my_characterUUID), 		(u8*)(my_serviceChangeCharVal), 0},
	{0,ATT_PERMISSIONS_READ,2,sizeof (serviceChangeVal), (u8*)(&serviceChangeUUID), 	(u8*)(&serviceChangeVal), 0},
	{0,ATT_PERMISSIONS_RDWR,2,sizeof (serviceChangeCCC),(u8*)(&clientCharacterCfgUUID), (u8*)(serviceChangeCCC), 0},
	////////////////////////////////////// Battery Service /////////////////////////////////////////////////////
	// 002a - 002d
	{4,ATT_PERMISSIONS_READ,2,2,(u8*)(&my_primaryServiceUUID), 	(u8*)(&my_batServiceUUID), 0},
	{0,ATT_PERMISSIONS_READ,2,sizeof(my_batCharVal),(u8*)(&my_characterUUID), (u8*)(my_batCharVal), 0},				//prop
	{0,ATT_PERMISSIONS_READ,2,sizeof(my_batVal),(u8*)(&my_batCharUUID), 	(u8*)(my_batVal), 0},	//value
	{0,ATT_PERMISSIONS_RDWR,2,sizeof(batteryValueInCCC),(u8*)(&clientCharacterCfgUUID), 	(u8*)(batteryValueInCCC), 0},	//value
	////////////////////////////////////// Temp Service /////////////////////////////////////////////////////
	// 002a - 002d
	{4,ATT_PERMISSIONS_READ,2,2,(u8*)(&my_primaryServiceUUID), 	(u8*)(&my_tempServiceUUID), 0},
	{0,ATT_PERMISSIONS_READ,2,sizeof(my_tempCharVal),(u8*)(&my_characterUUID), (u8*)(my_tempCharVal), 0},				//prop
	{0,ATT_PERMISSIONS_READ,2,sizeof(my_tempVal),(u8*)(&my_tempCharUUID), 	(u8*)(my_tempVal), 0},	//value
	{0,ATT_PERMISSIONS_RDWR,2,sizeof(tempValueInCCC),(u8*)(&clientCharacterCfgUUID), 	(u8*)(tempValueInCCC), 0},	//value
	////////////////////////////////////// Telink native OTA //////////////////////////////////////////
	{4,ATT_PERMISSIONS_READ, 2,16,(u8*)(&my_primaryServiceUUID), (u8*)(my_OtaServiceUUID), 0},
	{0,ATT_PERMISSIONS_READ, 2, sizeof(my_OtaCharVal),(u8*)(&my_characterUUID), (u8*)(my_OtaCharVal), 0},
	{0,ATT_PERMISSIONS_RDWR,16,sizeof(my_OtaData),(u8*)(my_OtaUUID), (u8*)(my_OtaData), &inktag_ota_ui_write, &bowtz_ota_read},
	{0,ATT_PERMISSIONS_RDWR,2,sizeof(my_OtaCCC),(u8*)(&clientCharacterCfgUUID), (u8*)(my_OtaCCC), 0},
	////////////////////////////////////// RxTx ////////////////////////////////////////////////////
	// RxTx Communication
	{4,ATT_PERMISSIONS_READ, 2,2,(u8*)(&my_primaryServiceUUID), 	(u8*)(&my_RxTx_ServiceUUID), 0},
	{0,ATT_PERMISSIONS_READ, 2, sizeof(my_RxTxCharVal),(u8*)(&my_characterUUID), (u8*)(my_RxTxCharVal), 0},				//prop
	{0,ATT_PERMISSIONS_WRITE, 2,sizeof(my_RxTx_Data),(u8*)(&my_RxTxUUID),	(&my_RxTx_Data), &RxTxWrite},			//value
	{0,ATT_PERMISSIONS_RDWR,2,sizeof(RxTxValueInCCC),(u8*)(&clientCharacterCfgUUID), 	(u8*)(RxTxValueInCCC), 0},	//value
	////////////////////////////////////// InkTag App V2 ////////////////////////////////////////////////
    {6,ATT_PERMISSIONS_READ,2,16,(u8*)(&my_primaryServiceUUID),(u8*)(&my_EPD_BLE_ServiceUUID),0},
    {0,ATT_PERMISSIONS_READ,2,sizeof(my_EPD_BLECmdCharVal),(u8*)(&my_characterUUID),(u8*)(my_EPD_BLECmdCharVal),0},
    {0,ATT_PERMISSIONS_WRITE,16,sizeof(my_EPD_BLE_Data),(u8*)(&my_EPD_BLEUUID),(u8*)(my_EPD_BLE_Data),(att_readwrite_callback_t)&wzbz_inktag_att_write},
    {0,ATT_PERMISSIONS_RDWR,2,sizeof(my_EPD_BLE_CCC),(u8*)(&clientCharacterCfgUUID),(u8*)(my_EPD_BLE_CCC),0},
    {0,ATT_PERMISSIONS_READ,2,sizeof(my_EPD_BLEVersionCharVal),(u8*)(&my_characterUUID),(u8*)(my_EPD_BLEVersionCharVal),0},
    {0,ATT_PERMISSIONS_READ,16,sizeof(my_EPD_BLE_VersionValue),(u8*)(&my_EPD_BLEVersionUUID),(u8*)(my_EPD_BLE_VersionValue),0},
#if BOWTZ_ENABLE_WZBZ_WEBUI
    ////////////////////////////////////// WZBZ WebUI ////////////////////////////////////////////////
    {4,ATT_PERMISSIONS_READ,2,16,(u8*)(&my_primaryServiceUUID),(u8*)(my_WZBZ_ServiceUUID),0},
    {0,ATT_PERMISSIONS_READ,2,sizeof(my_WZBZ_CharVal),(u8*)(&my_characterUUID),(u8*)(my_WZBZ_CharVal),0},
    {0,ATT_PERMISSIONS_WRITE,16,sizeof(my_WZBZ_Data),(u8*)(my_WZBZ_CharUUID),(u8*)(my_WZBZ_Data),(att_readwrite_callback_t)&wzbz_compat_write},
    {0,ATT_PERMISSIONS_RDWR,2,sizeof(wzbz_compat_ccc),(u8*)(&clientCharacterCfgUUID),(u8*)(wzbz_compat_ccc),0},
    ////////////////////////////////////// WZBZ legacy OTA ///////////////////////////////////////////
    {4,ATT_PERMISSIONS_READ,2,2,(u8*)(&my_primaryServiceUUID),(u8*)(&my_WZBZ_OTA_ServiceUUID),0},
    {0,ATT_PERMISSIONS_READ,2,sizeof(my_WZBZ_OTA_CharVal),(u8*)(&my_characterUUID),(u8*)(my_WZBZ_OTA_CharVal),0},
    {0,ATT_PERMISSIONS_WRITE,2,sizeof(my_WZBZ_OTA_Data),(u8*)(&my_WZBZ_OTA_CharUUID),(u8*)(my_WZBZ_OTA_Data),(att_readwrite_callback_t)&wzbz_legacy_ota_att_write},
    {0,ATT_PERMISSIONS_RDWR,2,sizeof(wzbz_legacy_ota_ccc),(u8*)(&clientCharacterCfgUUID),(u8*)(wzbz_legacy_ota_ccc),0},
#endif
};

void my_att_init(void)
{
    my_Attributes[3].attrLen=inktag_device_name_length;
	bls_att_setAttributeTable ((u8 *)my_Attributes);
}

/* Keep readable values current even when notifications are not subscribed. */
void ble_update_telemetry(void)
{
    const battery_reading_t *reading = battery_get_reading();
    uint16_t temperature = (uint16_t)reading->temperature_centi_c;
    uint8_t temp_changed = (uint8_t)(my_tempVal[0] != (uint8_t)temperature ||
                                   my_tempVal[1] != (uint8_t)(temperature >> 8));
    uint8_t battery_changed = (uint8_t)(my_batVal[0] != reading->percent);
    my_tempVal[0] = (uint8_t)temperature;
    my_tempVal[1] = (uint8_t)(temperature >> 8);
    my_batVal[0] = reading->percent;
    if (!ble_get_connected()) return;
    if (temp_changed && (tempValueInCCC[0] & 1u))
        ble_send_temp(reading->temperature_centi_c);
    if (battery_changed && (batteryValueInCCC[0] & 1u))
        ble_send_battery(reading->percent);
}


