#include "obtain_time.h"
#include <time.h>
#include <stdlib.h>
#include <stdbool.h>

#include "esp_netif_sntp.h"
#include "esp_sntp.h"
#include "esp_err.h"
#include "esp_log.h"


static const char *TAG_TIME = "TIME";


#define NTP_SERVER        "pool.ntp.org"
#define GMT_OFFSET_SEC    3600
//#define DAYLIGHT_OFFSET_SEC 3600

static bool s_sntp_initialized = false;
static bool s_time_valid       = false;


static void time_sync_notification_cb(struct timeval *tv)
{
   time_t    now;
   struct tm timeinfo;
   char      time_buffer[64];

   time(&now);
   localtime_r(&now, &timeinfo);

   strftime(time_buffer, sizeof(time_buffer),
            "%A %d/%m/%Y %H:%M:%S", &timeinfo);

   s_time_valid = true;

   ESP_LOGI(TAG_TIME, "Time synchronized: %s", time_buffer);
}

esp_err_t time_sync_init(void)
{
   if (s_sntp_initialized)
   {
      return(ESP_OK);
   }

   // French timezone: Paris
   setenv("TZ", "CET-1CEST,M3.5.0/2,M10.5.0/3", 1);
   tzset();

   esp_sntp_config_t config =
      ESP_NETIF_SNTP_DEFAULT_CONFIG(NTP_SERVER);

   config.sync_cb = time_sync_notification_cb;

   esp_err_t err = esp_netif_sntp_init(&config);

   if (err != ESP_OK)
   {
      ESP_LOGE(TAG_TIME, "SNTP init failed: %s",
               esp_err_to_name(err));
      return(err);
   }

   s_sntp_initialized = true;

   ESP_LOGI(TAG_TIME, "SNTP started");

   return(ESP_OK);
}

bool time_is_valid(void)
{
   return(s_time_valid);
}

bool sntp_is_init(void)
{
   return(s_sntp_initialized);
}
