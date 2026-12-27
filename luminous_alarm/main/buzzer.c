/// Buzzer function


/*
 * Super Mario Bros - Overworld theme
 * Connect a piezo buzzer or speaker to pin 11 or select a new pin.
 * More songs available at https://github.com/robsoncouto/arduino-songs
 *
 *                                            Robson Couto, 2019
 */


#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/ledc.h"

#include <buzzer.h>
#include <melody.h>



#define BUZZER    GPIO_NUM_27
bool        playing     = false;
atomic_bool acknowledge = false;

void init_buzzer(void)
{
   // Configure LEDC timer
   ledc_timer_config_t timer =
   {
      .speed_mode      = LEDC_LOW_SPEED_MODE,
      .timer_num       = LEDC_TIMER_0,
      .duty_resolution = LEDC_TIMER_10_BIT,
      .freq_hz         =                2000,
      .clk_cfg         = LEDC_AUTO_CLK
   };

   ESP_ERROR_CHECK(ledc_timer_config(&timer));

   // Configure LEDC channel
   ledc_channel_config_t channel =
   {
      .gpio_num   = BUZZER,
      .speed_mode = LEDC_LOW_SPEED_MODE,
      .channel    = LEDC_CHANNEL_0,
      .intr_type  = LEDC_INTR_DISABLE,
      .timer_sel  = LEDC_TIMER_0,
      .duty       =                   0,
      .hpoint     = 0
   };

   ESP_ERROR_CHECK(ledc_channel_config(&channel));
}

void playTone(int frequency, int duration)
{
   if (frequency == 0)
   {
      vTaskDelay(pdMS_TO_TICKS(duration));
      return;
   }

   // Set note frequency
   ledc_set_freq(
      LEDC_LOW_SPEED_MODE,
      LEDC_TIMER_0,
      frequency
      );

   // 50% duty cycle
   ledc_set_duty(
      LEDC_LOW_SPEED_MODE,
      LEDC_CHANNEL_0,
      512
      );

   ledc_update_duty(
      LEDC_LOW_SPEED_MODE,
      LEDC_CHANNEL_0
      );

   vTaskDelay(pdMS_TO_TICKS(duration));

   // Stop sound
   ledc_stop(
      LEDC_LOW_SPEED_MODE,
      LEDC_CHANNEL_0,
      0
      );
}

void play_melody()
{
   // change this to make the song slower or faster
   int tempo = 280;
   // sizeof gives the number of bytes, each int value is composed of two bytes (16 bits)
   // there are two values per note (pitch and duration), so for each note there are four bytes
   int notes = sizeof(melody) / sizeof(melody[0]) / 2;

   // this calculates the duration of a whole note in ms
   int wholenote = (60000 * 4) / tempo;

   int divider = 0, noteDuration = 0;

   // iterate over the notes of the melody.
   // Remember, the array is twice the number of notes (notes + durations)
   for (int thisNote = 0; thisNote < notes * 2; thisNote = thisNote + 2)
   {
      // calculates the duration of each note
      divider = melody[thisNote + 1];
      if (divider > 0)
      {
         // regular note, just proceed
         noteDuration = (wholenote) / divider;
      }
      else if (divider < 0)
      {
         // dotted notes are represented with negative durations!!
         noteDuration  = (wholenote) / abs(divider);
         noteDuration *= 1.5;    // increases the duration in half for dotted notes
      }

      // we only play the note for 90% of the duration, leaving 10% as a pause
      playTone(melody[thisNote], noteDuration * 0.9);

      // Wait for the specief duration before playing the next note.
      vTaskDelay(pdMS_TO_TICKS(noteDuration));
      // Some stop again the playing
      if (atomic_load(&acknowledge))
      {
         break;
      }
   }
}

/// Only one song at a time can be played, since only one hardware buzzer is present.
void music_play_task(void *pvParameters)
{
   if (!playing)
   {
      playing = true;
      while (1)
      {
         play_melody();
         playing = false;
         vTaskDelete(NULL);
      }
   }
}
