#include "esp_log.h"
#include <driver/ledc.h>
#include <stdbool.h>



// Tag for LOG message
static const char *TAG = "LEDC";



/// LED
#define LED_PIN      25
#define LED_PIN_1    26

//Configuration
void configure_ledc()
{
   // Configurer le canal LEDC
   ledc_timer_config_t ledc_timer =
   {
      .speed_mode      = LEDC_HIGH_SPEED_MODE,
      .timer_num       = LEDC_TIMER_0,
      .duty_resolution = LEDC_TIMER_8_BIT,
      .freq_hz         =                 5000, // Fréquence PWM (5 kHz)
   };

   ledc_timer_config(&ledc_timer);

   /// LED 0
   ledc_channel_config_t ledc_channel =
   {
      .gpio_num   = LED_PIN,
      .speed_mode = LEDC_HIGH_SPEED_MODE,
      .channel    = LEDC_CHANNEL_0,
      .intr_type  = LEDC_INTR_DISABLE,
      .timer_sel  = LEDC_TIMER_0,
      .duty       =                    0, // Initial duty cycle (0 to 255)
      .hpoint     =                    0,
   };
   ledc_channel_config(&ledc_channel);

   /// LED 1
   ledc_channel_config_t ledc_channel1 =
   {
      .gpio_num   = LED_PIN_1,
      .speed_mode = LEDC_HIGH_SPEED_MODE,
      .channel    = LEDC_CHANNEL_0,
      .intr_type  = LEDC_INTR_DISABLE,
      .timer_sel  = LEDC_TIMER_0,
      .duty       =                    0, // Initial duty cycle (0 to 255)
      .hpoint     =                    0,
   };
   ledc_channel_config(&ledc_channel1);
}

void set_led_brightness(uint8_t brightness)
{
   // Configurer la luminosité de la LED en utilisant le canal LEDC
   ledc_set_duty(LEDC_HIGH_SPEED_MODE, LEDC_CHANNEL_0, brightness);
   ledc_update_duty(LEDC_HIGH_SPEED_MODE, LEDC_CHANNEL_0);
   ledc_set_duty(LEDC_HIGH_SPEED_MODE, LEDC_CHANNEL_1, brightness);
   ledc_update_duty(LEDC_HIGH_SPEED_MODE, LEDC_CHANNEL_1);
}
