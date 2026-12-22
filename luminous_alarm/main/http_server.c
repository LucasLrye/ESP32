#include "http_server.h"

#include "esp_http_server.h"
#include "esp_log.h"

static const char *TAG = "HTTP";

static httpd_handle_t server = NULL;

/*
 * Move your existing root URI handler here.
 *
 * Example:
 *
 * static esp_err_t root_get_handler(httpd_req_t *req)
 * {
 *     ...
 * }
 */

void http_server_start(void)
{
    if (server != NULL) {
        return;
    }

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();

    if (httpd_start(&server, &config) == ESP_OK) {

        // Register your existing root URI handler here:
        // httpd_register_uri_handler(server, &root);

        ESP_LOGI(TAG, "HTTP server started");

    } else {

        ESP_LOGE(TAG, "Unable to start HTTP server");
        server = NULL;
    }
}

void http_server_stop(void)
{
    if (server != NULL) {

        httpd_stop(server);
        server = NULL;

        ESP_LOGI(TAG, "HTTP server stopped");
    }
}
