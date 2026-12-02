/**
 ****************************************************************************************************
 * @file        bsp_ble.c
 * @brief       NimBLE GATT 服务：FFE0/FFE1，手机写数据、手表 Notify 回复
 ****************************************************************************************************
 */

#include "config.h"
#include "bsp_ble.h"

#include <string.h>

#include "esp_log.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

#define TAG "BSP_BLE"

static ble_raw_cb_t s_raw_cb = NULL;
static uint16_t s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
static uint16_t s_chr_val_handle = 0;
static uint8_t s_own_addr_type = 0;

static ble_uuid16_t s_svc_uuid = BLE_UUID16_INIT(BLE_SVC_UUID);

static int ble_gap_event_cb(struct ble_gap_event *event, void *arg);
static int ble_gatt_access_cb(uint16_t conn_handle, uint16_t attr_handle,
                              struct ble_gatt_access_ctxt *ctxt, void *arg);

static const struct ble_gatt_svc_def s_gatt_svcs[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = BLE_UUID16_DECLARE(BLE_SVC_UUID),
        .characteristics = (struct ble_gatt_chr_def[]) {
            {
                .uuid = BLE_UUID16_DECLARE(BLE_CHR_UUID),
                .access_cb = ble_gatt_access_cb,
                .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_NO_RSP | BLE_GATT_CHR_F_NOTIFY,
                .val_handle = &s_chr_val_handle,
            },
            { 0 },
        },
    },
    { 0 },
};

static int ble_gatt_access_cb(uint16_t conn_handle, uint16_t attr_handle,
                              struct ble_gatt_access_ctxt *ctxt, void *arg)
{
    (void)conn_handle;
    (void)attr_handle;
    (void)arg;

    if (ctxt->op != BLE_GATT_ACCESS_OP_WRITE_CHR)
    {
        return BLE_ATT_ERR_UNLIKELY;
    }

    ble_raw_event_t evt = {0};
    evt.type = BLE_RAW_DATA;

    uint16_t out_len = 0;
    int rc = ble_hs_mbuf_to_flat(ctxt->om, evt.data, sizeof(evt.data), &out_len);
    if (rc != 0)
    {
        return BLE_ATT_ERR_UNLIKELY;
    }

    evt.len = out_len;
    ESP_LOGI(TAG, "收到手机数据, len=%u", evt.len);

    if (s_raw_cb != NULL)
    {
        s_raw_cb(&evt);
    }

    return 0;
}

static void bsp_ble_start_advertising(void)
{
    struct ble_hs_adv_fields fields = {0};
    fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    fields.uuids16 = &s_svc_uuid;
    fields.num_uuids16 = 1;
    fields.uuids16_is_complete = 1;

    int rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0)
    {
        ESP_LOGE(TAG, "设置广播字段失败: %d", rc);
        return;
    }

    struct ble_hs_adv_fields rsp_fields = {0};
    rsp_fields.name = (uint8_t *)BLE_DEVICE_NAME;
    rsp_fields.name_len = (uint8_t)strlen(BLE_DEVICE_NAME);
    rsp_fields.name_is_complete = 1;

    rc = ble_gap_adv_rsp_set_fields(&rsp_fields);
    if (rc != 0)
    {
        ESP_LOGE(TAG, "设置扫描响应失败: %d", rc);
        return;
    }

    struct ble_gap_adv_params adv_params = {0};
    adv_params.conn_mode = BLE_GAP_CONN_MODE_UND;
    adv_params.disc_mode = BLE_GAP_DISC_MODE_GEN;

    rc = ble_gap_adv_start(s_own_addr_type, NULL, BLE_HS_FOREVER,
                           &adv_params, ble_gap_event_cb, NULL);
    if (rc != 0 && rc != BLE_HS_EALREADY)
    {
        ESP_LOGE(TAG, "开始广播失败: %d", rc);
    }
    else
    {
        ESP_LOGI(TAG, "开始广播, 设备名: %s", BLE_DEVICE_NAME);
    }
}

static int ble_gap_event_cb(struct ble_gap_event *event, void *arg)
{
    (void)arg;

    switch (event->type)
    {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status == 0)
        {
            s_conn_handle = event->connect.conn_handle;
            ESP_LOGI(TAG, "手机已连接");
            if (s_raw_cb != NULL)
            {
                ble_raw_event_t evt = {.type = BLE_RAW_CONNECTED};
                s_raw_cb(&evt);
            }
        }
        else
        {
            ESP_LOGW(TAG, "连接失败, status=%d", event->connect.status);
            bsp_ble_start_advertising();
        }
        break;

    case BLE_GAP_EVENT_DISCONNECT:
        s_conn_handle = BLE_HS_CONN_HANDLE_NONE;
        ESP_LOGI(TAG, "手机已断开, reason=%d", event->disconnect.reason);
        if (s_raw_cb != NULL)
        {
            ble_raw_event_t evt = {.type = BLE_RAW_DISCONNECTED};
            s_raw_cb(&evt);
        }
        bsp_ble_start_advertising();
        break;

    case BLE_GAP_EVENT_ADV_COMPLETE:
        bsp_ble_start_advertising();
        break;

    case BLE_GAP_EVENT_MTU:
        ESP_LOGI(TAG, "MTU=%d", event->mtu.value);
        break;

    default:
        break;
    }

    return 0;
}

static void ble_app_on_sync(void)
{
    int rc = ble_hs_util_ensure_addr(0);
    if (rc != 0)
    {
        ESP_LOGE(TAG, "ble_hs_util_ensure_addr failed: %d", rc);
        return;
    }

    rc = ble_hs_id_infer_auto(0, &s_own_addr_type);
    if (rc != 0)
    {
        ESP_LOGE(TAG, "ble_hs_id_infer_auto failed: %d", rc);
        return;
    }

    bsp_ble_start_advertising();
}

static void ble_app_on_reset(int reason)
{
    ESP_LOGW(TAG, "NimBLE reset, reason=%d", reason);
}

static void ble_host_task(void *param)
{
    (void)param;
    nimble_port_run();
    nimble_port_freertos_deinit();
}

static esp_err_t bsp_ble_init(ble_raw_cb_t cb)
{
    s_raw_cb = cb;

    esp_err_t ret = nimble_port_init();
    if (ret != ESP_OK)
    {
        ESP_LOGE(TAG, "nimble_port_init failed: %s", esp_err_to_name(ret));
        return ret;
    }

    ble_hs_cfg.sync_cb = ble_app_on_sync;
    ble_hs_cfg.reset_cb = ble_app_on_reset;

    ble_svc_gap_device_name_set(BLE_DEVICE_NAME);
    ble_svc_gap_init();
    ble_svc_gatt_init();

    int rc = ble_gatts_count_cfg(s_gatt_svcs);
    if (rc != 0)
    {
        ESP_LOGE(TAG, "ble_gatts_count_cfg failed: %d", rc);
        return ESP_FAIL;
    }

    rc = ble_gatts_add_svcs(s_gatt_svcs);
    if (rc != 0)
    {
        ESP_LOGE(TAG, "ble_gatts_add_svcs failed: %d", rc);
        return ESP_FAIL;
    }

    nimble_port_freertos_init(ble_host_task);
    ESP_LOGI(TAG, "NimBLE 初始化完成");
    return ESP_OK;
}

static bool bsp_ble_send(const uint8_t *data, uint16_t len)
{
    if (s_conn_handle == BLE_HS_CONN_HANDLE_NONE || s_chr_val_handle == 0 ||
        data == NULL || len == 0)
    {
        return false;
    }

    struct os_mbuf *om = ble_hs_mbuf_from_flat(data, len);
    if (om == NULL)
    {
        return false;
    }

    int rc = ble_gatts_notify_custom(s_conn_handle, s_chr_val_handle, om);
    if (rc != 0)
    {
        ESP_LOGW(TAG, "notify failed: %d", rc);
        return false;
    }

    return true;
}

static const ble_ops_t s_ops = {
    .init = bsp_ble_init,
    .send = bsp_ble_send,
};

const ble_ops_t *bsp_ble_get_ops(void)
{
    return &s_ops;
}
