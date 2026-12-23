#include "wifi.h"
#include "http_server.h"
#include "gatt_svr.h"

static const char *TAG_WIFI = "WIFI";

static EventGroupHandle_t s_wifi_event_group;
static QueueHandle_t      s_wifi_queue;

static int           s_retry_num            = 0;
static volatile bool s_applying_credentials = false;

static char wifi_status[32] = "DISCONNECTED";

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

      gatt_wifi_notify("DISCONNECTED");

      if (s_applying_credentials)
      {
         return;
      }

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
         strcpy(wifi_status, "FAILED");
         gatt_wifi_notify("FAILED");

         xEventGroupSetBits(
            s_wifi_event_group,
            WIFI_FAIL_BIT
            );

         ESP_LOGW(TAG_WIFI, "WiFi connection failed");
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

      http_server_start();
   }
}

/* Task processing WiFi credential updates */
static void wifi_config_task(void *arg)
{
   wifi_credentials_t credentials;

   while (1)
   {
      if (xQueueReceive(
             s_wifi_queue,
             &credentials,
             portMAX_DELAY) == pdTRUE)
      {
         ESP_LOGI(TAG_WIFI, "Updating WiFi credentials");

         s_applying_credentials = true;

         strcpy(wifi_status, "CONNECTING");
         gatt_wifi_notify("CONNECTING");

         s_retry_num = 0;

         xEventGroupClearBits(
            s_wifi_event_group,
            WIFI_CONNECTED_BIT | WIFI_FAIL_BIT
            );

         // Disconnect from the previous network.
         esp_wifi_disconnect();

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

         config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;

         config.sta.pmf_cfg.capable  = true;
         config.sta.pmf_cfg.required = false;

         esp_err_t err = esp_wifi_set_config(
            WIFI_IF_STA,
            &config
            );

         if (err == ESP_OK)
         {
            err = esp_wifi_connect();
         }

         s_applying_credentials = false;

         if (err != ESP_OK)
         {
            ESP_LOGE(
               TAG_WIFI,
               "Unable to apply credentials: %s",
               esp_err_to_name(err)
               );

            strcpy(wifi_status, "FAILED");
         }

         memset(&credentials, 0, sizeof(credentials));
      }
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

   esp_netif_create_default_wifi_sta();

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

   xTaskCreate(
      wifi_config_task,
      "wifi_config_task",
      4096,
      NULL,
      5,
      NULL
      );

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
