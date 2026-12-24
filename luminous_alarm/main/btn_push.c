/// Bouton Poussoir

#include "btn_push.h"
#include "obtain_time.h"

// Tag for LOG message
static const char *TAG_BTN = "BTN_PUSH";

extern bool alarm_set;
extern SemaphoreHandle_t alarmset_Mutex;
extern bool lcd_off;

// alarm hours
extern int *hours;
extern int *minutes;

// Button of the alarm
void bouton_alarme(void)
{
   int etatBouton_1 = gpio_get_level(BOUTON_PIN_1);
   int etatBouton_2 = gpio_get_level(BOUTON_PIN_2);
   int etatBouton_3 = gpio_get_level(BOUTON_PIN_3);
   int cpt          = 2;

   struct LcdTime lcd_time;

   if (etatBouton_3 == 0)
   {
      // Prendre le mutex avant de modifier la variable
      xSemaphoreTake(alarmset_Mutex, portMAX_DELAY);
      alarm_set = !alarm_set;
      ESP_LOGI(TAG_BTN, "Alarme is now set to  %s\n", alarm_set ? "true" : "false");
      //affiche sur LED
      lcd_clear();
      lcd_put_cur(0, 0);
      lcd_send_string("Alarm clock is : ");
      lcd_put_cur(1, 0);
      char alarmset_txt[64];
      if (alarm_set)
      {
         snprintf(alarmset_txt, sizeof(alarmset_txt), "ACTIVATED");
      }
      else
      {
         snprintf(alarmset_txt, sizeof(alarmset_txt), "NOT ACTIVATED");
      }
      lcd_send_string(alarmset_txt);
      xSemaphoreGive(alarmset_Mutex);
      vTaskDelay(pdMS_TO_TICKS(1500));   // Attendre pour que le user puisse voir
      // Put the time again to the LCD screen
      if (lcd_clear() == 1)
      {
         lcd_off = 1;
      }
      else
      {
         get_time(&lcd_time);
         lcd_send_string(lcd_time.date_buffer);
         lcd_put_cur(1, 0);
         lcd_send_string(lcd_time.time_buffer);
      }
   }

   // if we push blue button -> Reset LCD
   if (etatBouton_2 == 0)
   {
      ESP_LOGI(TAG_BTN, "Reset LCD");
      lcd_off = lcd_init();
      if (lcd_off == 0)
      {
         lcd_clear();
         vTaskDelay(pdMS_TO_TICKS(1000)); // Attendre un court moment pour éviter les rebonds du bouton
         // Put the time again to the LCD screen

         get_time(&lcd_time);
         lcd_send_string(lcd_time.date_buffer);
         lcd_put_cur(1, 0);
         lcd_send_string(lcd_time.time_buffer);
      }
      ESP_LOGI(TAG_BTN, "LCD is now  %s\n", lcd_off ? "false" : "true");
   }


   if (etatBouton_1 == 0)   //declenche setting
   {
      cpt = 0;
      ESP_LOGI(TAG_BTN, "compteur: %d", cpt);
      //affiche sur LED si ON sinon return
      if (lcd_clear() == 1)
      {
         lcd_off = 1;
         return;
      }
      vTaskDelay(pdMS_TO_TICKS(500));       // Attendre un court moment pour éviter les rebonds du bouton
   }


   bool choice = true;
   while (cpt < 2)
   {
      char alarme_txt[16] = { 0 };
      etatBouton_1 = gpio_get_level(BOUTON_PIN_1);
      etatBouton_2 = gpio_get_level(BOUTON_PIN_2);
      etatBouton_3 = gpio_get_level(BOUTON_PIN_3);
      if (cpt == 0 && etatBouton_2 == 0)  //augmente heure
      {
         *hours += 1;
         if (*hours > 24)
         {
            *hours = 00;
         }
         vTaskDelay(pdMS_TO_TICKS(50));       // Attendre un court moment pour éviter les rebonds du bouton
      }
      else if (cpt == 0 && etatBouton_3 == 0) //diminue heure
      {
         *hours -= 1;
         if (*hours < 0)
         {
            *hours = 24;
         }
         vTaskDelay(pdMS_TO_TICKS(50));       // Attendre un court moment pour éviter les rebonds du bouton
      }
      else if (cpt == 1 && etatBouton_2 == 0) //augmente minutes
      {
         *minutes += 1;
         if (*minutes >= 60)
         {
            *minutes = 00;     //ne met pas vraiment 00 mais 0
         }
         vTaskDelay(pdMS_TO_TICKS(50));
      }
      else if (cpt == 1 && etatBouton_3 == 0) // diminue minutes
      {
         *minutes -= 1;
         if (*minutes < 00)
         {
            *minutes = 59;
         }
         vTaskDelay(pdMS_TO_TICKS(50));
      }
      if (etatBouton_1 == 0)   //change
      {
         cpt += 1;
         ESP_LOGI(TAG_BTN, "compteur: %d", cpt);

         if (cpt == 2)
         {
            lcd_clear();

            get_time(&lcd_time);
            lcd_send_string(lcd_time.date_buffer);
            lcd_put_cur(1, 0);
            lcd_send_string(lcd_time.time_buffer);
            vTaskDelay(pdMS_TO_TICKS(500));
            return;
         }
      }
      //affiche sur LED
      if (cpt == 0)
      {
         lcd_put_cur(0, 0);
         lcd_send_string("Alarm set to (h) : ");
         lcd_put_cur(1, 0);
         if (choice)
         {
            snprintf(alarme_txt, sizeof(alarme_txt), "%5dh : %2dmin ", *hours, *minutes);
            choice = false;
         }
         else
         {
            snprintf(alarme_txt, sizeof(alarme_txt), "     h : %2dmin ", *minutes);
            choice = true;
         }
         lcd_send_string(alarme_txt);
      }
      else
      {
         lcd_put_cur(0, 0);
         lcd_send_string("Alarm set to (m) : ");
         lcd_put_cur(1, 0);
         if (choice)
         {
            snprintf(alarme_txt, sizeof(alarme_txt), "%5dh : %2dmin ", *hours, *minutes);
            choice = false;
         }
         else
         {
            snprintf(alarme_txt, sizeof(alarme_txt), "%5dh :   min ", *hours);
            choice = true;
         }
         lcd_send_string(alarme_txt);
      }

      vTaskDelay(pdMS_TO_TICKS(500));
   }
}

/// Task concerning Button
void bouton_task(void *pvParameters)
{
   while (1)
   {
      bouton_alarme();
      vTaskDelay(100 / portTICK_PERIOD_MS);   // Update every 1 seconds
   }
}
