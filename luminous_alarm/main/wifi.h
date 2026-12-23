#pragma once

#include <stdio.h>
#include <string.h>
#include <stdint.h>

#include "esp_log.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_err.h"
#include "esp_http_server.h"

#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"

/* The event group allows multiple bits for each event, but we only care about two events:
 * - we are connected to the AP with an IP
 * - we failed to connect after the maximum amount of retries */
#define WIFI_CONNECTED_BIT           BIT0
#define WIFI_FAIL_BIT                BIT1

#define EXAMPLE_ESP_MAXIMUM_RETRY    5

esp_err_t wifi_init_sta(void);

void event_handler(
   void *arg,
   esp_event_base_t event_base,
   int32_t event_id,
   void *event_data
   );

/* Called by BLE */
esp_err_t wifi_manager_set_credentials(
   const char *ssid,
   const char *password
   );

/* Get current connection status */
const char *wifi_manager_get_status(void);

void event_handler(
   void *arg,
   esp_event_base_t event_base,
   int32_t event_id,
   void *event_data
   );
