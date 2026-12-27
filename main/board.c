// Freenove ESP32-S3 Display 2.8" (FNK0104B): ILI9341V screen, FT6336U touch, ES8311 sound, one WS2812 LED.
#include "board.h"

#include <math.h>

#include "driver/i2c_master.h"
#include "driver/ledc.h"
#include "driver/rmt_tx.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_lcd_panel_io.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sound.h"
#include "touch.h"

#define PIN_LCD_MOSI 11
#define PIN_LCD_CLOCK 12
#define PIN_LCD_SELECT 10
#define PIN_LCD_DATA 46 // data or command
#define PIN_BACKLIGHT 45
#define PIN_SDA 16
#define PIN_SCL 15
#define PIN_LED 42
#define LCD_HZ (40 * 1000 * 1000)
#define LCD_TRANSFER_MAX (320 * 40 * 2)
#define DUTY_BITS 13

static esp_lcd_panel_io_handle_t s_lcd;
static void (*s_on_drawn)(void);
static rmt_channel_handle_t s_led;
static rmt_encoder_handle_t s_led_encoder;

static bool on_transfer_done(esp_lcd_panel_io_handle_t io, esp_lcd_panel_io_event_data_t *event, void *arg)
{
    s_on_drawn();
    return false;
}

static void lcd_init(void)
{
    // Command, number of parameters, parameters. Power, timing and gamma are those of this panel.
    static const uint8_t setup[] = {
        0xcf, 3, 0x00, 0xc1, 0x30,
        0xed, 4, 0x64, 0x03, 0x12, 0x81,
        0xe8, 3, 0x85, 0x00, 0x78,
        0xcb, 5, 0x39, 0x2c, 0x00, 0x34, 0x02,
        0xf7, 1, 0x20,
        0xea, 2, 0x00, 0x00,
        0xc0, 1, 0x10,
        0xc1, 1, 0x00,
        0xc5, 2, 0x30, 0x30,
        0xc7, 1, 0xb7,
        0x3a, 1, 0x55, // 16 bits per pixel
        0x36, 1, 0x28, // landscape, blue first
        0xb1, 2, 0x00, 0x1a,
        0xb6, 3, 0x08, 0x82, 0x27,
        0xf2, 1, 0x00,
        0x26, 1, 0x01,
        0xe0, 15, 0x0f, 0x2a, 0x28, 0x08, 0x0e, 0x08, 0x54, 0xa9, 0x43, 0x0a, 0x0f, 0x00, 0x00, 0x00, 0x00,
        0xe1, 15, 0x00, 0x15, 0x17, 0x07, 0x11, 0x06, 0x2b, 0x56, 0x3c, 0x05, 0x10, 0x0f, 0x3f, 0x3f, 0x0f,
        0x21, 0, // inverted colours, normal for this panel
    };
    spi_bus_config_t bus = {
        .mosi_io_num = PIN_LCD_MOSI,
        .miso_io_num = -1,
        .sclk_io_num = PIN_LCD_CLOCK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = LCD_TRANSFER_MAX,
    };
    ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO));
    esp_lcd_panel_io_spi_config_t config = {
        .cs_gpio_num = PIN_LCD_SELECT,
        .dc_gpio_num = PIN_LCD_DATA,
        .pclk_hz = LCD_HZ,
        .trans_queue_depth = 4,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
        .on_color_trans_done = on_transfer_done,
    };
    ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi(SPI2_HOST, &config, &s_lcd));

    ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(s_lcd, 0x01, NULL, 0)); // reset
    vTaskDelay(pdMS_TO_TICKS(120));
    for (size_t i = 0; i < sizeof(setup); i += 2 + setup[i + 1]) {
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(s_lcd, setup[i], &setup[i + 2], setup[i + 1]));
    }
    ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(s_lcd, 0x11, NULL, 0)); // out of sleep
    vTaskDelay(pdMS_TO_TICKS(120));
    ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(s_lcd, 0x29, NULL, 0)); // on
}

void board_draw(int x, int y, int width, int height, const void *pixels)
{
    int right = x + width - 1;
    int bottom = y + height - 1;
    uint8_t columns[] = {x >> 8, x & 0xff, right >> 8, right & 0xff};
    uint8_t rows[] = {y >> 8, y & 0xff, bottom >> 8, bottom & 0xff};
    ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(s_lcd, 0x2a, columns, sizeof(columns)));
    ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(s_lcd, 0x2b, rows, sizeof(rows)));
    ESP_ERROR_CHECK(esp_lcd_panel_io_tx_color(s_lcd, 0x2c, pixels, width * height * 2));
}

static void backlight_init(void)
{
    ledc_timer_config_t timer = {
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .duty_resolution = DUTY_BITS,
        .timer_num = LEDC_TIMER_0,
        .freq_hz = 5000,
        .clk_cfg = LEDC_AUTO_CLK,
    };
    ESP_ERROR_CHECK(ledc_timer_config(&timer));
    ledc_channel_config_t channel = {
        .gpio_num = PIN_BACKLIGHT,
        .speed_mode = LEDC_LOW_SPEED_MODE,
        .channel = LEDC_CHANNEL_0,
        .timer_sel = LEDC_TIMER_0,
        .duty = 0,
    };
    ESP_ERROR_CHECK(ledc_channel_config(&channel));
    ESP_ERROR_CHECK(ledc_fade_func_install(0));
}

void board_backlight(int percent, int ramp_ms)
{
    // The eye sees ratios: the same step of the slider must look the same at both ends.
    float level = 0.01f + 0.99f * powf(percent / 100.0f, 2.2f);
    uint32_t duty = (uint32_t)(level * ((1 << DUTY_BITS) - 1));
    ledc_fade_stop(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
    if (ramp_ms > 0) {
        ledc_set_fade_time_and_start(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duty, ramp_ms, LEDC_FADE_NO_WAIT);
    } else {
        ledc_set_duty_and_update(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duty, 0);
    }
}

// Each bit of a WS2812 LED is a pulse, in ticks of 0.1 us.
static void led_init(void)
{
    rmt_tx_channel_config_t channel = {
        .gpio_num = PIN_LED,
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = 10 * 1000 * 1000,
        .mem_block_symbols = SOC_RMT_MEM_WORDS_PER_CHANNEL,
        .trans_queue_depth = 1,
    };
    ESP_ERROR_CHECK(rmt_new_tx_channel(&channel, &s_led));
    rmt_bytes_encoder_config_t encoder = {
        .bit0 = {.level0 = 1, .duration0 = 3, .level1 = 0, .duration1 = 9},
        .bit1 = {.level0 = 1, .duration0 = 9, .level1 = 0, .duration1 = 3},
        .flags.msb_first = 1,
    };
    ESP_ERROR_CHECK(rmt_new_bytes_encoder(&encoder, &s_led_encoder));
    ESP_ERROR_CHECK(rmt_enable(s_led));
}

void board_led(uint32_t rgb)
{
    static uint8_t data[3]; // must stay there while it is sent
    rmt_tx_wait_all_done(s_led, 10);
    data[0] = rgb >> 8; // green first
    data[1] = rgb >> 16;
    data[2] = rgb;
    rmt_transmit(s_led, s_led_encoder, data, sizeof(data), &(rmt_transmit_config_t){0});
}

bool board_touch(int *x, int *y)
{
    return touch_read(x, y);
}

void board_play(sound_t sound, int volume)
{
    sound_play(sound, volume);
}

void board_init(void (*on_drawn)(void))
{
    s_on_drawn = on_drawn;
    backlight_init(); // off until the first picture
    lcd_init();
    led_init();
    board_led(0);
    i2c_master_bus_config_t config = {
        .i2c_port = I2C_NUM_0,
        .sda_io_num = PIN_SDA,
        .scl_io_num = PIN_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    i2c_master_bus_handle_t bus;
    ESP_ERROR_CHECK(i2c_new_master_bus(&config, &bus));
    touch_init(bus);
    sound_init(bus);
}
