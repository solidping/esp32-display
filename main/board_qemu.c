#include "board.h"

#include "esp_log.h"

static const char *TAG = "board";
static void (*s_on_drawn)(void);

void board_init(void (*on_drawn)(void))
{
    s_on_drawn = on_drawn;
}

void board_draw(int x, int y, int width, int height, const void *pixels)
{
    s_on_drawn();
}

bool board_touch(int *x, int *y)
{
    return false;
}

void board_backlight(int percent, int ramp_ms)
{
    ESP_LOGI(TAG, "brightness %d%%", percent);
}

void board_led(uint32_t rgb)
{
}

void board_play(bool red, int volume)
{
    ESP_LOGI(TAG, "%s sound at %d%%", red ? "red" : "orange", volume);
}
