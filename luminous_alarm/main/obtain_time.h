#pragma once

#include "esp_err.h"
#include <stdbool.h>

// Start time synchronization
esp_err_t time_sync_init(void);

// Check whether time has been synchronized
bool time_is_valid(void);


// Check whether sntp has been init
bool sntp_is_init(void);
