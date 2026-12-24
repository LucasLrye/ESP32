#pragma once

#include "esp_err.h"
#include <stdbool.h>

// Start time synchronization
esp_err_t time_sync_init(void);

// Check whether time has been synchronized
bool time_is_valid(void);


// Check whether sntp has been init
bool sntp_is_init(void);


struct LcdTime
{
   char date_buffer[16];
   char time_buffer[16];
};

// Get the time
void get_time(struct LcdTime *lcd_time);
