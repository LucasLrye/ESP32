#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include <freertos/semphr.h>
#include <driver/gpio.h>
#include "time.h"
#include <driver/ledc.h>
#include <stdatomic.h>
#include "driver/i2c.h"


#include "btn_push.h"
#include "ledc.h"
#include "buzzer.h"

// Tag for LOG message
static const char *TAG = "ALARM";


#define LED_TIME_BEFORE_AFTER_ALARM    5

// Hour and minutes of the alarm --> good way is to use a struct but flemme
int *hours;
int *minutes;

// It use malloc just for fun.
// static variable would be better.
void initialize_time_variables(void)
{
   // Allocate memory for hours and minutes
   hours   = (int *)malloc(sizeof(int));
   minutes = (int *)malloc(sizeof(int));

   if (hours == NULL || minutes == NULL)
   {
      ESP_LOGE(TAG, "Memory allocation failed");
      // Handle memory allocation failure as needed
   }

   // Initialize values
   *hours   = 00;
   *minutes = 00;
}

void update_time(int new_hours, int new_minutes)
{
   // Update the time values
   *hours   = new_hours;
   *minutes = new_minutes;
}

// Useless in my case, since ESP32 reclaim memory on restart or power off..
// And the variable live for the entire programm life.
void cleanup_time_variables(void)
{
   // Free allocated memory
   free(hours);
   free(minutes);
}

//Ajustement de la LED
void alarm_task(void *pvParameters)
{
   uint8_t brightness     = 0;
   int8_t  fade_direction = 1;   // 1 pour augmenter la luminosité, -1 pour diminuer

   while (1)
   {
      vTaskDelay(1000 / portTICK_PERIOD_MS); // Delay of 1s
      // on connait l'heure et la minute et la seconde, on veut lorsque on arrive à l'Heure atendu brighness = 255
      //on prend l'Heure moins 255/60=4.25;4minutes et on augmente de +1 toutes les secondes
      time_t    now;
      struct tm timeinfo;
      time(&now);
      localtime_r(&now, &timeinfo);

      int seconde_time = timeinfo.tm_sec;
      int minute_time  = timeinfo.tm_min;
      int hour_time    = timeinfo.tm_hour;

      // Convertir l'heure attendue en secondes pour faciliter la comparaison
      int expected_time_in_seconds_before = (*hours * 3600) + ((*minutes - LED_TIME_BEFORE_AFTER_ALARM) * 60);
      int expected_time_in_seconds_after  = (*hours * 3600) + ((*minutes + LED_TIME_BEFORE_AFTER_ALARM) * 60);
      int expected_time_exact             = (*hours * 3600) + (*minutes * 60);
      int actual_time_in_sec = (hour_time * 3600 + minute_time * 60 + seconde_time);

      // Vérifier si l'heure actuelle est dans la plage souhaitée
      if (actual_time_in_sec >= expected_time_in_seconds_before && actual_time_in_sec <= expected_time_in_seconds_after)
      {
         // Set the alarm if it's the same time as the alarm
         if (type_of_alarm == ALARM_ENABLE && actual_time_in_sec == expected_time_exact)
         {
            atomic_store(&acknowledge, false);
            xTaskCreate(music_play_task, "music_play_task", 4096, NULL, 4, NULL);
         }
         // Augmenter ou diminuer la luminosité
         set_led_brightness(brightness);
         // Due to task delay being 1s
         brightness += fade_direction * LED_TIME_BEFORE_AFTER_ALARM / 4.25;
         // Changer la direction si la luminosité atteint ses limites
         if (brightness == 255 || brightness == 0)
         {
            fade_direction = -fade_direction;
         }
      }
      else
      {
         set_led_brightness(0);
      }
   }
}
