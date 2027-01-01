idf_component_register(SRCS "reveil.c" "i2c-lcd.c" "wifi.c" "btn_push.c" "http_server.c" "bleprph.c" "gatt_svr.c" "obtain_time.c" "buzzer.c" "alarm.c" "ledc.c"
                    INCLUDE_DIRS "."
                    REQUIRES bt nvs_flash nimble_peripheral_utils esp_http_server esp_driver_i2c esp_driver_ledc driver
                )



