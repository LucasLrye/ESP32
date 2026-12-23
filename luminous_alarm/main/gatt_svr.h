#pragma once

#include <stdint.h>

#include "host/ble_hs.h"

int gatt_svr_init(void);

void gatt_svr_register_cb(
   struct ble_gatt_register_ctxt *ctxt,
   void *arg
   );

void gatt_wifi_notify(const char *status);
