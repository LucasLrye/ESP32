#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#include "esp_log.h"
#include "esp_err.h"

#include "freertos/FreeRTOS.h"
#include "freertos/portmacro.h"

#include "nimble/nimble_port.h"

#include "host/ble_gatt.h"
#include "os/os_mbuf.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

#include "wifi.h"
#include "gatt_svr.h"

static const char *TAG = "GATT_WIFI";

/* Maximum Wi-Fi credential lengths */
#define WIFI_SSID_MAX_LEN        32
#define WIFI_PASSWORD_MAX_LEN    64

/* --------------------------------------------------------------------------
 * UUID definitions
 * -------------------------------------------------------------------------- */

/* Wi-Fi Provisioning Service */
static const ble_uuid128_t wifi_service_uuid =
   BLE_UUID128_INIT(
      0x2d, 0x71, 0xa2, 0x59,
      0xb4, 0x58, 0xc8, 0x12,
      0x99, 0x99, 0x43, 0x95,
      0x12, 0x2f, 0x46, 0x59
      );

/* SSID */
static const ble_uuid128_t wifi_ssid_uuid =
   BLE_UUID128_INIT(
      0x2d, 0x71, 0xa2, 0x59,
      0xb4, 0x58, 0xc8, 0x12,
      0x99, 0x99, 0x43, 0x95,
      0x12, 0x2f, 0x46, 0x60
      );

/* PASSWORD */
static const ble_uuid128_t wifi_password_uuid =
   BLE_UUID128_INIT(
      0x2d, 0x71, 0xa2, 0x59,
      0xb4, 0x58, 0xc8, 0x12,
      0x99, 0x99, 0x43, 0x95,
      0x12, 0x2f, 0x46, 0x61
      );

/* APPLY */
static const ble_uuid128_t wifi_apply_uuid =
   BLE_UUID128_INIT(
      0x2d, 0x71, 0xa2, 0x59,
      0xb4, 0x58, 0xc8, 0x12,
      0x99, 0x99, 0x43, 0x95,
      0x12, 0x2f, 0x46, 0x62
      );

/* STATUS */
static const ble_uuid128_t wifi_status_uuid =
   BLE_UUID128_INIT(
      0x2d, 0x71, 0xa2, 0x59,
      0xb4, 0x58, 0xc8, 0x12,
      0x99, 0x99, 0x43, 0x95,
      0x12, 0x2f, 0x46, 0x63
      );

// HTTP information
static const ble_uuid128_t gatt_chr_http_info_uuid =
   BLE_UUID128_INIT(
      0x64, 0x46, 0x2f, 0x12,
      0x95, 0x43, 0x99, 0x99,
      0x12, 0xc8, 0x58, 0xb4,
      0x59, 0xa2, 0x71, 0x2d
      );

/* --------------------------------------------------------------------------
 * Characteristic handles
 * -------------------------------------------------------------------------- */

static uint16_t wifi_ssid_handle;
static uint16_t wifi_password_handle;
static uint16_t wifi_apply_handle;
static uint16_t wifi_status_handle;
static uint16_t http_info_handle;

/* --------------------------------------------------------------------------
 * Credential staging
 * -------------------------------------------------------------------------- */

static char staged_ssid[WIFI_SSID_MAX_LEN + 1]         = { 0 };
static char staged_password[WIFI_PASSWORD_MAX_LEN + 1] = { 0 };

static bool ssid_received     = false;
static bool password_received = false;

/* --------------------------------------------------------------------------
 * Wi-Fi status and notification scheduling
 *
 * gatt_wifi_notify() can be called from another task, such as the Wi-Fi
 * event task. The actual GATT update is scheduled on the NimBLE host queue.
 * -------------------------------------------------------------------------- */

static char wifi_status[32] = "DISCONNECTED";

static portMUX_TYPE status_lock = portMUX_INITIALIZER_UNLOCKED;

static char pending_status[32] = "DISCONNECTED";

static struct ble_npl_event status_event;

static bool status_event_initialized = false;

static void wifi_status_event_cb(struct ble_npl_event *event)
{
   char new_status[sizeof(wifi_status)];

   (void)event;

   portENTER_CRITICAL(&status_lock);
   strlcpy(new_status, pending_status, sizeof(new_status));
   portEXIT_CRITICAL(&status_lock);

   strlcpy(wifi_status, new_status, sizeof(wifi_status));

   if (wifi_status_handle != 0)
   {
      ble_gatts_chr_updated(wifi_status_handle);
   }

   ESP_LOGI(TAG, "Wi-Fi status updated: %s", wifi_status);
}

/*
 * Call this function when the Wi-Fi state changes.
 *
 * It is safe to call from a task other than the NimBLE host task.
 */
void gatt_wifi_notify(const char *status)
{
   if (status == NULL || !status_event_initialized)
   {
      return;
   }

   portENTER_CRITICAL(&status_lock);
   strlcpy(pending_status, status, sizeof(pending_status));
   portEXIT_CRITICAL(&status_lock);

   ble_npl_eventq_put(
      nimble_port_get_dflt_eventq(),
      &status_event
      );
}

/* --------------------------------------------------------------------------
 * Helpers
 * -------------------------------------------------------------------------- */

/*
 * Copy an incoming BLE write into a bounded buffer.
 *
 * Returns:
 *   0                         Success
 *   BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN  Invalid length
 *   BLE_ATT_ERR_UNLIKELY     Other error
 */
static int copy_write_data(
   struct os_mbuf *om,
   char *destination,
   size_t max_length,
   size_t *received_length)
{
   uint16_t length = 0;

   if (om == NULL || destination == NULL || received_length == NULL)
   {
      return(BLE_ATT_ERR_UNLIKELY);
   }

   if (OS_MBUF_PKTLEN(om) > max_length)
   {
      return(BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN);
   }

   int rc = ble_hs_mbuf_to_flat(
      om,
      destination,
      max_length,
      &length
      );

   if (rc != 0)
   {
      return(BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN);
   }

   /* Wi-Fi credentials are treated as strings, not binary data. */
   if (memchr(destination, '\0', length) != NULL)
   {
      return(BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN);
   }

   destination[length] = '\0';
   *received_length    = length;

   return(0);
}

/* --------------------------------------------------------------------------
 * GATT access callback
 * -------------------------------------------------------------------------- */

static int gatt_svc_access(
   uint16_t conn_handle,
   uint16_t attr_handle,
   struct ble_gatt_access_ctxt *ctxt,
   void *arg)
{
   int rc;

   (void)conn_handle;
   (void)arg;

   ESP_LOGI("GATT_WIFI",
            "GATT access: op=%d, attr_handle=%d",
            ctxt->op,
            attr_handle);

   switch (ctxt->op)
   {
   /* ----------------------------------------------------------------------
    * READ CHARACTERISTIC
    * ---------------------------------------------------------------------- */

   case BLE_GATT_ACCESS_OP_READ_CHR:

      if (attr_handle == wifi_status_handle)
      {
         rc = os_mbuf_append(
            ctxt->om,
            wifi_status,
            strlen(wifi_status)
            );

         return((rc == 0) ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES);
      }

      /* ----------------------------------------------------------------------
       * HTTP information
       * ---------------------------------------------------------------------- */
      if (ble_uuid_cmp(ctxt->chr->uuid,
                       &gatt_chr_http_info_uuid.u) == 0)
      {
         char http_info[64] = { 0 };

         esp_err_t err = wifi_manager_get_ip(
            http_info,
            sizeof(http_info)
            );

         if (err != ESP_OK)
         {
            snprintf(http_info, sizeof(http_info),
                     "DISCONNECTED");
         }

         ESP_LOGI(TAG, "HTTP_INFO read: %s", http_info);

         rc = os_mbuf_append(
            ctxt->om,
            http_info,
            strlen(http_info)
            );

         return((rc == 0) ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES);
      }

      /* SSID and password are not readable. */
      return(BLE_ATT_ERR_READ_NOT_PERMITTED);

   /* ----------------------------------------------------------------------
    * WRITE CHARACTERISTIC
    * ---------------------------------------------------------------------- */

   case BLE_GATT_ACCESS_OP_WRITE_CHR:

      /* SSID */
      if (attr_handle == wifi_ssid_handle)
      {
         size_t length = 0;

         memset(staged_ssid, 0, sizeof(staged_ssid));

         rc = copy_write_data(
            ctxt->om,
            staged_ssid,
            WIFI_SSID_MAX_LEN,
            &length
            );

         if (rc != 0)
         {
            return(rc);
         }

         if (length == 0)
         {
            return(BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN);
         }

         ssid_received = true;

         ESP_LOGI(TAG, "SSID received (%u bytes)", (unsigned)length);

         return(0);
      }

      /* PASSWORD */
      if (attr_handle == wifi_password_handle)
      {
         size_t length = 0;

         memset(staged_password, 0, sizeof(staged_password));

         rc = copy_write_data(
            ctxt->om,
            staged_password,
            WIFI_PASSWORD_MAX_LEN,
            &length
            );

         if (rc != 0)
         {
            return(rc);
         }

         /*
          * Empty password is permitted for open Wi-Fi networks.
          * Password contents are never logged.
          */
         password_received = true;

         ESP_LOGI(TAG, "Wi-Fi password received");

         return(0);
      }

      /* APPLY */
      if (attr_handle == wifi_apply_handle)
      {
         uint8_t  command = 0;
         uint16_t length  = OS_MBUF_PKTLEN(ctxt->om);

         if (length != 1)
         {
            return(BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN);
         }

         rc = ble_hs_mbuf_to_flat(
            ctxt->om,
            &command,
            sizeof(command),
            NULL
            );

         if (rc != 0)
         {
            return(BLE_ATT_ERR_UNLIKELY);
         }

         /* Only command 0x01 is supported. */
         if (command != 0x01)
         {
            return(BLE_ATT_ERR_VALUE_NOT_ALLOWED);
         }

         if (!ssid_received || !password_received)
         {
            return(BLE_ATT_ERR_UNLIKELY);
         }

         ESP_LOGI(TAG, "Applying new Wi-Fi credentials");

         /*
          * wifi_manager_set_credentials() copies the credentials
          * into its own queue. Do not retain pointers to these buffers.
          */
         esp_err_t err = wifi_manager_set_credentials(
            staged_ssid,
            staged_password
            );

         if (err != ESP_OK)
         {
            ESP_LOGE(
               TAG,
               "Unable to queue Wi-Fi credentials: %s",
               esp_err_to_name(err)
               );

            return(BLE_ATT_ERR_UNLIKELY);
         }

         /* Clear staged credentials after successful submission. */
         memset(staged_ssid, 0, sizeof(staged_ssid));
         memset(staged_password, 0, sizeof(staged_password));

         ssid_received     = false;
         password_received = false;

         gatt_wifi_notify("CONNECTING");

         return(0);
      }

      return(BLE_ATT_ERR_WRITE_NOT_PERMITTED);

   default:
      return(BLE_ATT_ERR_UNLIKELY);
   }
}

/* --------------------------------------------------------------------------
 * GATT service definition
 * -------------------------------------------------------------------------- */

static const struct ble_gatt_svc_def gatt_svr_svcs[] =
{
   {
      .type = BLE_GATT_SVC_TYPE_PRIMARY,
      .uuid = &wifi_service_uuid.u,

      .characteristics = (struct ble_gatt_chr_def[]){
         /* SSID: WRITE */
         {
            .uuid      = &wifi_ssid_uuid.u,
            .access_cb = gatt_svc_access,
            .flags     = BLE_GATT_CHR_F_WRITE |
                         BLE_GATT_CHR_F_WRITE_ENC,
            .val_handle = &wifi_ssid_handle,
         },

         /* PASSWORD: ENCRYPTED WRITE */
         {
            .uuid      = &wifi_password_uuid.u,
            .access_cb = gatt_svc_access,
            .flags     = BLE_GATT_CHR_F_WRITE |
                         BLE_GATT_CHR_F_WRITE_ENC,
            .val_handle = &wifi_password_handle,
         },

         /* APPLY: ENCRYPTED WRITE */
         {
            .uuid      = &wifi_apply_uuid.u,
            .access_cb = gatt_svc_access,
            .flags     = BLE_GATT_CHR_F_WRITE |
                         BLE_GATT_CHR_F_WRITE_ENC,
            .val_handle = &wifi_apply_handle,
         },

         /* STATUS: READ + NOTIFY */
         {
            .uuid      = &wifi_status_uuid.u,
            .access_cb = gatt_svc_access,
            .flags     = BLE_GATT_CHR_F_READ |
                         BLE_GATT_CHR_F_NOTIFY,
            .val_handle = &wifi_status_handle,
         },
         /* HTTP info */
         {
            .uuid       = &gatt_chr_http_info_uuid.u,
            .access_cb  = gatt_svc_access,
            .flags      = BLE_GATT_CHR_F_READ,
            .val_handle = &http_info_handle,
         },

         {
            0,
         }
      },
   },

   {
      0,
   },
};

/* --------------------------------------------------------------------------
 * GATT registration callback
 * -------------------------------------------------------------------------- */

void gatt_svr_register_cb(
   struct ble_gatt_register_ctxt *ctxt,
   void *arg)
{
   (void)arg;

   switch (ctxt->op)
   {
   case BLE_GATT_REGISTER_OP_SVC:
      ESP_LOGI(TAG, "Service registered");
      break;

   case BLE_GATT_REGISTER_OP_CHR:
      ESP_LOGI(TAG, "Characteristic registered");
      break;

   case BLE_GATT_REGISTER_OP_DSC:
      ESP_LOGI(TAG, "Descriptor registered");
      break;

   default:
      break;
   }
}

/* --------------------------------------------------------------------------
 * Initialize GATT server
 * -------------------------------------------------------------------------- */

int gatt_svr_init(void)
{
   int rc;

   /* Initialize standard GAP and GATT services. */
   ble_svc_gap_init();
   ble_svc_gatt_init();

   /* Initialize the status notification event. */
   ble_npl_event_init(
      &status_event,
      wifi_status_event_cb,
      NULL
      );

   status_event_initialized = true;

   /* Register custom Wi-Fi provisioning service. */
   rc = ble_gatts_count_cfg(gatt_svr_svcs);

   if (rc != 0)
   {
      ESP_LOGE(TAG, "GATT count configuration failed: %d", rc);
      return(rc);
   }

   rc = ble_gatts_add_svcs(gatt_svr_svcs);

   if (rc != 0)
   {
      ESP_LOGE(TAG, "GATT service registration failed: %d", rc);
      return(rc);
   }

   ESP_LOGI(TAG, "Wi-Fi provisioning GATT service initialized");

   return(0);
}
