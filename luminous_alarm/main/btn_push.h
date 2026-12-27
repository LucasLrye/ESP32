#pragma once


// Broches du bouton poussoir et de la LED
// Color Green -> modify alarm clock -> h, m, show now()
#define BOUTON_PIN_1    GPIO_NUM_2
// Color Blue -> To reset the LCD because backlight doesn't work, so we are using a interruptor
#define BOUTON_PIN_2    GPIO_NUM_4
// Color White -> activated/deactivated alarm clock
#define BOUTON_PIN_3    GPIO_NUM_5


// Function to handle what is happening when pressing a button
void bouton_alarme(void);

/// Task concerning Button
void bouton_task(void *pvParameters);

typedef enum alarm_type
{
   ALARM_DISABLE,
   ALARM_TYPE_LUMINOUS,
   ALARM_ENABLE,
}alarm_type;

extern alarm_type type_of_alarm;
