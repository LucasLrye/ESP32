#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/event_groups.h"

#include "esp_log.h"
#include "esp_err.h"
#include "esp_event.h"
#include "esp_wifi.h"
#include "esp_netif.h"

#include "wifi.h"
#include "http_server.h"
#include "gatt_svr.h"
#include "obtain_time.h"

static const char *TAG_WIFI = "WIFI";

static EventGroupHandle_t s_wifi_event_group;
static QueueHandle_t      s_wifi_queue;

static int           s_retry_num               = 0;
static volatile bool s_applying_credentials    = false;
static TaskHandle_t  s_wifi_config_task_handle = NULL;

static portMUX_TYPE s_wifi_lock =
   portMUX_INITIALIZER_UNLOCKED;

static char wifi_status[32] = "DISCONNECTED";

static esp_netif_t *s_sta_netif = NULL;

static wifi_config_t s_previous_config;
static bool          s_previous_config_valid = false;
static bool          s_rollback_in_progress  = false;

typedef struct
{
   char ssid[33];
   char password[65];
} wifi_credentials_t;


/* WiFi event handler */
void event_handler(void *arg,
                   esp_event_base_t event_base,
                   int32_t event_id,
                   void *event_data)
{
   if (event_base == WIFI_EVENT &&
       event_id == WIFI_EVENT_STA_START)
   {
      ESP_LOGI(TAG_WIFI, "WiFi started");

      strcpy(wifi_status, "CONNECTING");
      gatt_wifi_notify("CONNECTING");

      wifi_config_t config = { 0 };
      esp_wifi_get_config(WIFI_IF_STA, &config);

      if (strlen((char *)config.sta.ssid) > 0)
      {
         esp_wifi_connect();
      }
      else
      {
         ESP_LOGI(TAG_WIFI, "No WiFi credentials configured yet");
         gatt_wifi_notify("No credentials");
      }
   }
   else if (event_base == WIFI_EVENT &&
            event_id == WIFI_EVENT_STA_DISCONNECTED)
   {
      http_server_stop();

      xEventGroupClearBits(
         s_wifi_event_group,
         WIFI_CONNECTED_BIT
         );

      /*
       * Was this disconnect requested by our configuration task?
       */
      bool intentional_disconnect;

      portENTER_CRITICAL(&s_wifi_lock);

      intentional_disconnect = s_applying_credentials;

      if (intentional_disconnect)
      {
         s_applying_credentials = false;
      }

      portEXIT_CRITICAL(&s_wifi_lock);

      if (intentional_disconnect)
      {
         ESP_LOGI(TAG_WIFI,
                  "Intentional disconnect: ready to apply new credentials");

         /*
          * Wake up wifi_config_task.
          */
         xTaskNotifyGive(s_wifi_config_task_handle);

         return;
      }

      /*
       * Normal unexpected disconnection.
       */
      if (s_retry_num < EXAMPLE_ESP_MAXIMUM_RETRY)
      {
         s_retry_num++;

         strcpy(wifi_status, "CONNECTING");
         gatt_wifi_notify("CONNECTING");

         ESP_LOGI(TAG_WIFI, "Retrying WiFi connection");

         esp_wifi_connect();
      }
      else
      {
         if (s_previous_config_valid && !s_rollback_in_progress)
         {
            ESP_LOGW(TAG_WIFI,
                     "New WiFi credentials failed. Restoring previous configuration.");

            s_rollback_in_progress = true;

            esp_err_t err = esp_wifi_set_config(
               WIFI_IF_STA,
               &s_previous_config
               );

            if (err == ESP_OK)
            {
               s_retry_num = 0;

               strcpy(wifi_status, "ROLLBACK");
               gatt_wifi_notify("ROLLBACK");

               esp_wifi_connect();
            }
            else
            {
               ESP_LOGE(TAG_WIFI,
                        "Unable to restore previous configuration: %s",
                        esp_err_to_name(err));

               strcpy(wifi_status, "FAILED");
               gatt_wifi_notify("FAILED");
            }
         }
         else
         {
            // Rollback also failed.
            strcpy(wifi_status, "FAILED");
            gatt_wifi_notify("FAILED");

            xEventGroupSetBits(
               s_wifi_event_group,
               WIFI_FAIL_BIT
               );

            ESP_LOGW(TAG_WIFI, "WiFi connection failed");

            s_rollback_in_progress  = false;
            s_previous_config_valid = false;
         }
      }
   }
   else if (event_base == IP_EVENT &&
            event_id == IP_EVENT_STA_GOT_IP)
   {
      ip_event_got_ip_t *event =
         (ip_event_got_ip_t *)event_data;

      ESP_LOGI(
         TAG_WIFI,
         "Got IP: " IPSTR,
         IP2STR(&event->ip_info.ip)
         );

      s_retry_num = 0;

      strcpy(wifi_status, "CONNECTED");
      gatt_wifi_notify("CONNECTED");

      xEventGroupClearBits(
         s_wifi_event_group,
         WIFI_FAIL_BIT
         );

      xEventGroupSetBits(
         s_wifi_event_group,
         WIFI_CONNECTED_BIT
         );

      // Start time synchronization
      if (!sntp_is_init())
      {
         time_sync_init();
      }

      http_server_start();

      if (s_rollback_in_progress)
      {
         ESP_LOGW(TAG_WIFI,
                  "Previous WiFi connection restored successfully");
         gatt_wifi_notify("CONNECTED (last credentials)");

         s_rollback_in_progress = false;
      }
      else
      {
         ESP_LOGI(TAG_WIFI,
                  "WiFi connected with current credentials");

         s_previous_config_valid = false;
      }
   }
}

/* Task processing WiFi credential updates */
static void wifi_config_task(void *arg)
{
   wifi_credentials_t credentials;

   while (1)
   {
      /*
       * Wait until BLE submits new credentials.
       */
      if (xQueueReceive(
             s_wifi_queue,
             &credentials,
             portMAX_DELAY) != pdTRUE)
      {
         continue;
      }

      ESP_LOGI(TAG_WIFI, "Updating WiFi credentials");

      strcpy(wifi_status, "CONNECTING");
      gatt_wifi_notify("CONNECTING");

      s_retry_num = 0;

      xEventGroupClearBits(
         s_wifi_event_group,
         WIFI_CONNECTED_BIT | WIFI_FAIL_BIT
         );

      /*
       * Mark the disconnect as intentional BEFORE
       * calling esp_wifi_disconnect().
       */
      portENTER_CRITICAL(&s_wifi_lock);
      s_applying_credentials = true;
      portEXIT_CRITICAL(&s_wifi_lock);

      memset(&s_previous_config, 0, sizeof(s_previous_config));

      if (esp_wifi_get_config(WIFI_IF_STA, &s_previous_config) == ESP_OK &&
          strlen((char *)s_previous_config.sta.ssid) > 0)
      {
         s_previous_config_valid = true;
         ESP_LOGI(TAG_WIFI, "Previous WiFi configuration saved");
      }
      else
      {
         s_previous_config_valid = false;
      }

      esp_err_t err = esp_wifi_disconnect();

      if (err == ESP_OK)
      {
         /*
          * Wait until WIFI_EVENT_STA_DISCONNECTED.
          *
          * The event handler wakes us with xTaskNotifyGive().
          * Task notifications are retained, so this also
          * works if the event arrives before we start waiting.
          */
         ESP_LOGI(TAG_WIFI, "Waiting for WiFi disconnect");

         if (ulTaskNotifyTake(
                pdTRUE,
                pdMS_TO_TICKS(5000)) == 0)
         {
            ESP_LOGE(TAG_WIFI, "Disconnect event timeout");

            portENTER_CRITICAL(&s_wifi_lock);
            s_applying_credentials = false;
            portEXIT_CRITICAL(&s_wifi_lock);

            strcpy(wifi_status, "FAILED");
            gatt_wifi_notify("FAILED");

            memset(&credentials, 0, sizeof(credentials));
            continue;
         }
      }
      else if (err == ESP_ERR_WIFI_NOT_CONNECT)
      {
         /*
          * Already disconnected: no disconnect event
          * is expected, so we can proceed immediately.
          */
         ESP_LOGI(TAG_WIFI, "Already disconnected");

         portENTER_CRITICAL(&s_wifi_lock);
         s_applying_credentials = false;
         portEXIT_CRITICAL(&s_wifi_lock);
      }
      else
      {
         ESP_LOGE(TAG_WIFI,
                  "Disconnect failed: %s",
                  esp_err_to_name(err));

         portENTER_CRITICAL(&s_wifi_lock);
         s_applying_credentials = false;
         portEXIT_CRITICAL(&s_wifi_lock);

         strcpy(wifi_status, "FAILED");
         gatt_wifi_notify("FAILED");

         memset(&credentials, 0, sizeof(credentials));
         continue;
      }

      /*
       * Now the previous connection is disconnected.
       * Apply the new configuration.
       */
      wifi_config_t config = { 0 };

      strlcpy(
         (char *)config.sta.ssid,
         credentials.ssid,
         sizeof(config.sta.ssid)
         );

      strlcpy(
         (char *)config.sta.password,
         credentials.password,
         sizeof(config.sta.password)
         );

      /*
       * WIFI_AUTH_OPEN is the minimum security threshold.
       * This also permits WPA/WPA2 networks.
       */
      config.sta.threshold.authmode = WIFI_AUTH_OPEN;

      config.sta.pmf_cfg.capable  = true;
      config.sta.pmf_cfg.required = false;

      err = esp_wifi_set_config(WIFI_IF_STA, &config);

      if (err == ESP_OK)
      {
         ESP_LOGI(TAG_WIFI, "New WiFi configuration applied");

         err = esp_wifi_connect();
      }

      if (err != ESP_OK)
      {
         ESP_LOGE(TAG_WIFI,
                  "Unable to start connection: %s",
                  esp_err_to_name(err));

         strcpy(wifi_status, "FAILED");
         gatt_wifi_notify("FAILED");
      }

      memset(&credentials, 0, sizeof(credentials));
   }
}

/* Initialize WiFi */
esp_err_t wifi_init_sta(void)
{
   ESP_LOGI(TAG_WIFI, "Initializing WiFi");

   s_wifi_event_group = xEventGroupCreate();

   if (s_wifi_event_group == NULL)
   {
      return(ESP_ERR_NO_MEM);
   }

   s_wifi_queue = xQueueCreate(
      1,
      sizeof(wifi_credentials_t)
      );

   if (s_wifi_queue == NULL)
   {
      return(ESP_ERR_NO_MEM);
   }

   ESP_ERROR_CHECK(esp_netif_init());

   ESP_ERROR_CHECK(esp_event_loop_create_default());

   s_sta_netif = esp_netif_create_default_wifi_sta();

   if (s_sta_netif == NULL)
   {
      return(ESP_FAIL);
   }

   wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();

   ESP_ERROR_CHECK(esp_wifi_init(&cfg));

   ESP_ERROR_CHECK(
      esp_event_handler_register(
         WIFI_EVENT,
         ESP_EVENT_ANY_ID,
         event_handler,
         NULL
         )
      );

   ESP_ERROR_CHECK(
      esp_event_handler_register(
         IP_EVENT,
         IP_EVENT_STA_GOT_IP,
         event_handler,
         NULL
         )
      );

   ESP_ERROR_CHECK(
      esp_wifi_set_mode(WIFI_MODE_STA)
      );

   ESP_ERROR_CHECK(
      esp_wifi_set_storage(WIFI_STORAGE_FLASH)
      );
   BaseType_t task_result = xTaskCreate(
      wifi_config_task,
      "wifi_config_task",
      4096,
      NULL,
      5,
      &s_wifi_config_task_handle
      );

   if (task_result != pdPASS)
   {
      return(ESP_ERR_NO_MEM);
   }


   ESP_ERROR_CHECK(esp_wifi_start());

   return(ESP_OK);
}

/* Called from BLE GATT server */
esp_err_t wifi_manager_set_credentials(
   const char *ssid,
   const char *password
   )
{
   if (ssid == NULL || password == NULL)
   {
      return(ESP_ERR_INVALID_ARG);
   }

   size_t ssid_len     = strlen(ssid);
   size_t password_len = strlen(password);

   if (ssid_len == 0 || ssid_len > 32 ||
       password_len > 64)
   {
      return(ESP_ERR_INVALID_ARG);
   }

   wifi_credentials_t credentials = { 0 };

   strlcpy(credentials.ssid, ssid, sizeof(credentials.ssid));
   strlcpy(credentials.password, password,
           sizeof(credentials.password));

   // Replace any pending configuration with the latest one.
   if (xQueueOverwrite(s_wifi_queue, &credentials) != pdTRUE)
   {
      return(ESP_FAIL);
   }

   return(ESP_OK);
}

/* Return connection status */
const char *wifi_manager_get_status(void)
{
   return(wifi_status);
}

/* Called from BLE GATT server */
esp_err_t wifi_manager_get_ip(char *buffer, size_t buffer_size)
{
   if (buffer == NULL || buffer_size == 0)
   {
      return(ESP_ERR_INVALID_ARG);
   }

   if (s_sta_netif == NULL)
   {
      return(ESP_ERR_INVALID_STATE);
   }

   esp_netif_ip_info_t ip_info = { 0 };

   esp_err_t err = esp_netif_get_ip_info(s_sta_netif, &ip_info);

   if (err != ESP_OK || ip_info.ip.addr == 0)
   {
      snprintf(buffer, buffer_size, "DISCONNECTED");
      return(ESP_ERR_INVALID_STATE);
   }

   snprintf(buffer, buffer_size,
            "http://" IPSTR ":80/",
            IP2STR(&ip_info.ip));

   return(ESP_OK);
}
