#include "http_server.h"

#include "esp_http_server.h"
#include "esp_log.h"

static const char *TAG = "HTTP";

static httpd_handle_t server = NULL;


static esp_err_t on_url_hit(httpd_req_t *req){
    char* resp_str = "ESP32 de Lucas, pour de grand projet";
    httpd_resp_send(req, resp_str, strlen(resp_str));
    return ESP_OK;
}


static const httpd_uri_t root = {
    .uri = "/",
    .method = HTTP_GET,
    .handler = on_url_hit,
    .user_ctx = NULL
};

void http_server_start(void)
{
    if (server != NULL) {
        return;
    }

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();

    if (httpd_start(&server, &config) == ESP_OK) {

        httpd_register_uri_handler(server, &root);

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
