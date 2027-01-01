#include "esp_log.h"
#include "driver/i2c.h"

#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "nvs_flash.h"
#include "time.h"
#include <freertos/semphr.h>
#include <driver/gpio.h>
#include <driver/ledc.h>
#include <freertos/semphr.h>
#include <stdbool.h>

#include "bleprph.h"
#include "i2c-lcd.h"
#include "wifi.h"
#include "btn_push.h"
#include "obtain_time.h"
#include "buzzer.h"
#include "ledc.h"
#include "alarm.h"


// Tag for LOG message
static const char *TAG = "REVEIL";
/// To know if the LCD is on or off
bool lcd_off     = false;
bool first_epoch = true;

#define I2C_MASTER_SCL_IO            CONFIG_I2C_MASTER_SCL     /*!< GPIO number used for I2C master clock 22*/
#define I2C_MASTER_SDA_IO            CONFIG_I2C_MASTER_SDA     /*!< GPIO number used for I2C master data  21*/
#define I2C_MASTER_NUM               0                         /*!< I2C master i2c port number, the number of i2c peripheral interfaces available will depend on the chip */
#define I2C_MASTER_FREQ_HZ           400000                    /*!< I2C master clock frequency */
#define I2C_MASTER_TX_BUF_DISABLE    0                         /*!< I2C master doesn't need buffer */
#define I2C_MASTER_RX_BUF_DISABLE    0                         /*!< I2C master doesn't need buffer */
#define I2C_MASTER_TIMEOUT_MS        1000



#define TCP_SUCESS     1 << 0
#define TCP_FAILURE    1 << 1



/// LCD Part
int display_time_on_monitor(void)
{
   // test the connexion to the lcd
   if (lcd_put_cur(0, 0) == 1)
   {
      return(1);
   }

   time_t    now;
   struct tm timeinfo;
   time(&now);
   localtime_r(&now, &timeinfo);
   int seconde_time = timeinfo.tm_sec;
   if (seconde_time != 0 && !first_epoch)
   {
      ESP_LOGI(TAG, "Waiting delay %i", first_epoch);
      vTaskDelay((60000 - (seconde_time * 1000)) / portTICK_PERIOD_MS); // Délai de 60-seconde
   }
   else if (first_epoch)
   {
      ESP_LOGI(TAG, "Init LCD first epoch %i", first_epoch);
      lcd_init();
   }

   lcd_clear();
   lcd_put_cur(0, 0);
   // Get the current time avec seconde à 00
   struct LcdTime lcd_time;
   get_time(&lcd_time);
   lcd_send_string(lcd_time.date_buffer);
   lcd_put_cur(1, 0);
   lcd_send_string(lcd_time.time_buffer);

   return(0);
}

void display_time_on_monitor_task(void *pvParameters)
{
   while (1)
   {
      if (lcd_off == 0)
      {
         lcd_off = display_time_on_monitor();
         if (lcd_off == 0 && !first_epoch)
         {
            vTaskDelay(60000 / portTICK_PERIOD_MS);      // Attendre 1 minute entre les affichages
         }
         else
         {
            if (first_epoch)
            {
               first_epoch = false;
            }
            vTaskDelay(1000 / portTICK_PERIOD_MS);     // Update every 1 seconds
         }
      }
      else
      {
         first_epoch = true;
         lcd_off     = lcd_init();
         lcd_off     = lcd_clear();
         ESP_LOGI(TAG, "LCD is off, testing each 1s to reconnect");
         vTaskDelay(1000 / portTICK_PERIOD_MS);    // Update every 1 seconds
      }
   }
}

////////////////////////////////////////////////////////
//LCD init (autre partie dans affichage pour time)
static esp_err_t i2c_master_init(void)
{
   int i2c_master_port = I2C_NUM_0;

   i2c_config_t conf =
   {
      .mode             = I2C_MODE_MASTER,
      .sda_io_num       = GPIO_NUM_21,
      .scl_io_num       = GPIO_NUM_22,
      .sda_pullup_en    = GPIO_PULLUP_DISABLE,
      .scl_pullup_en    = GPIO_PULLUP_DISABLE,
      .master.clk_speed =              100000,
   };

   i2c_param_config(i2c_master_port, &conf);

   return(i2c_driver_install(i2c_master_port, conf.mode, 0, 0, 0));
}

/////////////////////////////////////////////////////
// INIT
void init_gpio()
{
   gpio_config_t bouton_config_1 =
   {
      .pin_bit_mask = (1ULL << BOUTON_PIN_1),
      .mode         = GPIO_MODE_INPUT,
      .intr_type    = GPIO_INTR_ANYEDGE,
      .pull_up_en   = GPIO_PULLUP_ENABLE,
      .pull_down_en = GPIO_PULLDOWN_DISABLE
   };

   gpio_config(&bouton_config_1);

   gpio_config_t bouton_config_2 =
   {
      .pin_bit_mask = (1ULL << BOUTON_PIN_2),
      .mode         = GPIO_MODE_INPUT,
      .intr_type    = GPIO_INTR_ANYEDGE,
      .pull_up_en   = GPIO_PULLUP_ENABLE,
      .pull_down_en = GPIO_PULLDOWN_DISABLE
   };

   gpio_config(&bouton_config_2);

   gpio_config_t bouton_config_3 =
   {
      .pin_bit_mask = (1ULL << BOUTON_PIN_3),
      .mode         = GPIO_MODE_INPUT,
      .intr_type    = GPIO_INTR_ANYEDGE,
      .pull_up_en   = GPIO_PULLUP_ENABLE,
      .pull_down_en = GPIO_PULLDOWN_DISABLE
   };

   gpio_config(&bouton_config_3);
}

void app_main(void)
{
   // WIFI
   //Initialize NVS
   esp_err_t ret = nvs_flash_init();

   if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND)
   {
      ESP_ERROR_CHECK(nvs_flash_erase());
      ret = nvs_flash_init();
   }
   ESP_ERROR_CHECK(ret);

   ESP_LOGI(TAG, "ESP_WIFI_MODE_STA");

   //Connected to Wireless AP

   ESP_ERROR_CHECK(wifi_init_sta());

   // 3. Initialize BLE
   ESP_ERROR_CHECK(bleprph_init());

   // Configuration de les broches (25) en mode analogique pour la LED
   configure_ledc();
   // Configuration des boutons
   init_gpio();

   // buzzer
   init_buzzer();

   //initialise LCD
   ESP_LOGI(TAG, "initialized time variable");
   initialize_time_variables();
   update_time(12, 25);
   ESP_ERROR_CHECK(i2c_master_init());

   ESP_LOGI(TAG, "I2C initialized");
   lcd_off = lcd_init();
   lcd_off = lcd_clear();
   ESP_LOGI(TAG, "Fin initialized LCD");
   ESP_LOGI(TAG, "LCD is %i", lcd_off);


   // Delay for test because i got first epoch and nothing is displaying might be too fast
   vTaskDelay(500 / portTICK_PERIOD_MS);

   //Tache BTN
   xTaskCreate(bouton_task, "alarme setting", 4096, NULL, 2, NULL);

   // Créer la tâche pour l'affichage du temps sur le moniteur et LCD
   xTaskCreate(display_time_on_monitor_task, "DisplayTimeTask", 4096, NULL, 3, NULL);

   //////////////////////////////////////////////////////

   /*
    * Make some lib to have separated fct because the reveil.c is kinda big
    *
    * Get the T° ??
    * ajouter d'autre LED avec leurs resistance pour plus de lumière
    *
    * cleanup_time_variables();
    * //////////////////////////////////////////////////////
    */
}
