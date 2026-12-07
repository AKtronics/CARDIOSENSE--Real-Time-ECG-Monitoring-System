#include "packet.h"
#include "bluetooth.h"
#include <esp_bt.h>
#include <esp_bt_main.h>
#include <esp_gap_bt_api.h>
#include <esp_bt_device.h>
#include <esp_spp_api.h>
#include <esp_log.h>
#include <string.h>
#include <inttypes.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "BLUETOOTH";
static bool device_connected = false;
static bool device_streaming = false;
static uint32_t g_spp_handle = 0;
static bool spp_congested = false;

//Parse and handle SPP connection and ASCII control commands received over SPP
static void process_incoming_command(uint32_t handle, uint8_t *data, int len){
    if(len <= 0 || data == NULL) return;
    char cmd[64] = {0};
    if (len >= (int)sizeof(cmd)) len = sizeof(cmd) - 1;
    memcpy(cmd, data, len);
    cmd[len] = '\0';
    cmd[strcspn(cmd, "\r\n")] = 0;
    ESP_LOGI(TAG, "Command received: [%s]", cmd);
    if ((strstr(cmd, "PING")!= NULL) || (strstr(cmd, "?")!= NULL))
    {
        const char *resp = "ESP32_READY\n";
        esp_spp_write(handle, strlen(resp),(uint8_t *)resp);
    }
    
    else if (strstr(cmd, "START")!= NULL)
    {
        device_streaming = true;
        ESP_LOGI(TAG,"Streaming ON");
    }
    
    else if (strstr(cmd, "STOP")!= NULL)
    {
        device_streaming = false;
        const char *eof_msg = "EOF\n";
        esp_spp_write(handle, strlen(eof_msg),(uint8_t *)eof_msg);
        ESP_LOGI(TAG,"Streaming OFF");
    }
}

//GAP callback for pairing, authentication, and Secure Simple Pairing (SSP)
static void esp_bt_gap_cb(esp_bt_gap_cb_event_t event, esp_bt_gap_cb_param_t *param){
    switch (event){
        case ESP_BT_GAP_AUTH_CMPL_EVT:
            if (param->auth_cmpl.stat == ESP_BT_STATUS_SUCCESS) ESP_LOGI(TAG, "Auth success");
            else ESP_LOGE(TAG, "Auth failed: %d", param->auth_cmpl.stat);
            break;

        case ESP_BT_GAP_CFM_REQ_EVT:
            ESP_LOGI(TAG, "SSP Confirm Req - auto accept");
            esp_bt_gap_ssp_confirm_reply(param->cfm_req.bda, true);
            break;

        case ESP_BT_GAP_KEY_NOTIF_EVT:
            ESP_LOGI(TAG, "Passkey: %06" PRIu32, param->key_notif.passkey);
            break;

        case ESP_BT_GAP_KEY_REQ_EVT:
            esp_bt_gap_ssp_passkey_reply(param->key_req.bda, true, 0);
            break;

        default:break;
    }
}

//SPP callback for server startup, client sessions, flow control, and incoming data.
static void esp_spp_cb(esp_spp_cb_event_t event, esp_spp_cb_param_t *param){
    switch (event){
        case ESP_SPP_INIT_EVT:
            if (param->init.status == ESP_SPP_SUCCESS)
            {
                // FIX WIN+LINUX: AUTHENTICATE not NONE
                esp_spp_start_srv(ESP_SPP_SEC_AUTHENTICATE, ESP_SPP_ROLE_SLAVE, 0, "ESP32SPP");
            } 
            
            else
            {
                ESP_LOGE(TAG, "SPP init failed %d", param->init.status);
            }
            break;

        case ESP_SPP_START_EVT:
            if (param->start.status == ESP_SPP_SUCCESS)
            {
                esp_bt_gap_set_device_name(BT_DEVICE_NAME);
                vTaskDelay(pdMS_TO_TICKS(100));
                esp_bt_gap_set_scan_mode(ESP_BT_CONNECTABLE, ESP_BT_GENERAL_DISCOVERABLE);
                ESP_LOGI(TAG, "Discoverable as %s SCN=%d", BT_DEVICE_NAME, param->start.scn);
            }
            break;

        case ESP_SPP_SRV_OPEN_EVT:
            device_connected = true;
            spp_congested = false;
            g_spp_handle = param->srv_open.handle;
            ESP_LOGI(TAG, "Dashboard Connected! handle=%lu", g_spp_handle);
            break;

        case ESP_SPP_CLOSE_EVT:
            ESP_LOGW(TAG, "Dashboard Disconnected status=%d", param->close.status);
            device_connected = false;
            device_streaming = false;
            spp_congested = false;
            g_spp_handle = 0;
            vTaskDelay(pdMS_TO_TICKS(200));
            esp_bt_gap_set_scan_mode(ESP_BT_CONNECTABLE, ESP_BT_GENERAL_DISCOVERABLE);
            break;

        case ESP_SPP_CONG_EVT:
            spp_congested = param->cong.cong;
            break;

        case ESP_SPP_DATA_IND_EVT:
            process_incoming_command(param->data_ind.handle, param->data_ind.data, param->data_ind.len);
            break;

        default: break;
    }
}

bool bluetooth_init(void){
    esp_err_t ret;
    ret = esp_bt_controller_mem_release(ESP_BT_MODE_BLE);
    if (ret!= ESP_OK && ret!= ESP_ERR_INVALID_STATE) {
        ESP_LOGW(TAG, "BLE mem release: %s", esp_err_to_name(ret));
    }
    esp_bt_controller_config_t bt_cfg = BT_CONTROLLER_INIT_CONFIG_DEFAULT();
    if (esp_bt_controller_init(&bt_cfg)!= ESP_OK) return false;
    if (esp_bt_controller_enable(ESP_BT_MODE_CLASSIC_BT)!= ESP_OK) return false;
    if (esp_bluedroid_init()!= ESP_OK) return false;
    if (esp_bluedroid_enable()!= ESP_OK) return false;
    if (esp_bt_gap_register_callback(esp_bt_gap_cb)!= ESP_OK) return false;
    if (esp_spp_register_callback(esp_spp_cb)!= ESP_OK) return false;

    esp_spp_cfg_t bt_spp_cfg = {
     .mode = ESP_SPP_MODE_CB,
     .enable_l2cap_ertm = true,
     .tx_buffer_size = 0,
    };
    if (esp_spp_enhanced_init(&bt_spp_cfg)!= ESP_OK)
    {
        return false;
    }

    esp_bt_cod_t cod = {0};
    cod.major = 0x01;
    cod.minor = 0x04;
    cod.service = 0x01;
    esp_bt_gap_set_cod(cod, ESP_BT_SET_COD_ALL);

    // FIX WIN+LINUX: JustWorks, no PIN popup
    esp_bt_io_cap_t iocap = ESP_BT_IO_CAP_NONE;
    esp_bt_gap_set_security_param(ESP_BT_SP_IOCAP_MODE, &iocap, sizeof(esp_bt_io_cap_t));

    // DELETE pin code - causes fail on Win11
    // esp_bt_gap_set_pin() REMOVED

    return true;
}

bool bluetooth_connected(void){ 
    return device_connected;//bluetooth connected with client
}

bool bluetooth_start(void){ 
    return device_streaming;//bluetooth starts transmitting
} 

void bluetooth_send_packet(const ecg_packet_t *packet){
    if (!device_connected ||!device_streaming || g_spp_handle == 0 || packet == NULL) return;
    if (spp_congested) return;
    char tx_buffer[PACKET_MAX_STR_LEN];
    size_t len = packet_format_payload(packet, tx_buffer, sizeof(tx_buffer));
    if (len > 0) {
        esp_spp_write(g_spp_handle, len, (uint8_t *)tx_buffer);
    }
}

void bluetooth_stop(void){
    device_streaming = false;
    if (g_spp_handle!= 0){
        const char *eof_msg = "EOF\n";
        esp_spp_write(g_spp_handle, strlen(eof_msg), (uint8_t *)eof_msg);
    }
}