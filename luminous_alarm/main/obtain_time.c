#include <stddef.h>
#include <time.h>
#include <stdlib.h>
#include <stdbool.h>

#include "esp_netif_sntp.h"
#include "esp_err.h"
#include "esp_log.h"


#include "i2c-lcd.h"
#include "obtain_time.h"


static const char *TAG_TIME = "TIME";


#define NTP_SERVER        "pool.ntp.org"
#define GMT_OFFSET_SEC    3600
//#define DAYLIGHT_OFFSET_SEC 3600

static bool s_sntp_initialized = false;
static bool s_time_valid       = false;


static void time_sync_notification_cb(struct timeval *tv)
{
   struct LcdTime lcd_time;



   lcd_clear();

   get_time(&lcd_time);
   lcd_send_string(lcd_time.date_buffer);
   lcd_put_cur(1, 0);
   lcd_send_string(lcd_time.time_buffer);

   ESP_LOGI(TAG_TIME, "Time synchronized: %s and %s", lcd_time.date_buffer, lcd_time.time_buffer);
   s_time_valid = true;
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

void get_time(struct LcdTime *lcd_time)
{
   time_t    now;
   struct tm timeinfo;

   time(&now);
   localtime_r(&now, &timeinfo);

   // LOG
   char strftime_buf[64];
   strftime(strftime_buf, sizeof(strftime_buf), "%A %d %B %Y, Week %U, %H:%M:%S", &timeinfo);  // a afficher sur le lcd
   ESP_LOGI(TAG_TIME, "Current time: %s", strftime_buf);


   // Format the date string
   strftime(lcd_time->date_buffer, sizeof(lcd_time->date_buffer), "%A %d/%m", &timeinfo);
   size_t date_len = strlen(lcd_time->date_buffer);
   size_t leftover = 0;
   if (date_len < 16)
   {
      leftover = (16 - date_len) / 2;
      memmove(lcd_time->date_buffer + leftover, lcd_time->date_buffer, strlen(lcd_time->date_buffer) + leftover);
      for (size_t i = 0; i < leftover; i++)
      {
         lcd_time->date_buffer[i] = ' ';
      }
   }
   ESP_LOGI(TAG_TIME, "Date buffer: %s", lcd_time->date_buffer);

   // Format the time string
   strftime(lcd_time->time_buffer, sizeof(lcd_time->time_buffer), "Week %U, %H:%M", &timeinfo);
   size_t time_len = strlen(lcd_time->time_buffer);
   if (time_len < 16)
   {
      leftover = (16 - time_len) / 2;
      memmove(lcd_time->time_buffer + leftover, lcd_time->time_buffer, strlen(lcd_time->time_buffer) + leftover);
      for (size_t i = 0; i < leftover; i++)
      {
         lcd_time->time_buffer[i] = ' ';
      }
   }
   ESP_LOGI(TAG_TIME, "Time buffer: %s", lcd_time->time_buffer);
}
