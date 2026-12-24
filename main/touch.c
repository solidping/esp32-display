// FT6336U touch controller.
#include "touch.h"

#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define PIN_RESET 18
#define ADDRESS 0x38
#define REG_POINTS 0x02 // then x and y of the first one, 12 bits each
#define TIMEOUT_MS 20
#define WIDTH 320
#define HEIGHT 240

static const char *TAG = "touch";
static i2c_master_dev_handle_t s_device; // NULL: no touch panel

void touch_init(i2c_master_bus_handle_t bus)
{
    gpio_config_t reset = {.pin_bit_mask = 1ULL << PIN_RESET, .mode = GPIO_MODE_OUTPUT};
    ESP_ERROR_CHECK(gpio_config(&reset));
    gpio_set_level(PIN_RESET, 0);
    vTaskDelay(pdMS_TO_TICKS(10));
    gpio_set_level(PIN_RESET, 1);
    vTaskDelay(pdMS_TO_TICKS(300)); // it does not answer before
    if (i2c_master_probe(bus, ADDRESS, 100) != ESP_OK) {
        ESP_LOGW(TAG, "no touch panel: is this the version without touch?");
        return;
    }
    i2c_device_config_t config = {.device_address = ADDRESS, .scl_speed_hz = 400000};
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus, &config, &s_device));
}

bool touch_read(int *x, int *y)
{
    uint8_t reg = REG_POINTS;
    uint8_t data[5];
    if (s_device == NULL || i2c_master_transmit_receive(s_device, &reg, 1, data, sizeof(data), TIMEOUT_MS) != ESP_OK) {
        return false;
    }
    int points = data[0] & 0x0f;
    if (points == 0 || points > 2) {
        return false;
    }
    // The panel counts from the corner of the portrait position, the screen is used in landscape.
    int across = (data[1] & 0x0f) << 8 | data[2];
    int down = (data[3] & 0x0f) << 8 | data[4];
    *x = down < WIDTH ? down : WIDTH - 1;
    *y = across < HEIGHT ? HEIGHT - 1 - across : 0;
    return true;
}
