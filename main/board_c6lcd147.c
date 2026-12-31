// Waveshare ESP32-C6-LCD-1.47: ST7789 screen of 172x320 used lying down, one WS2812 LED, the BOOT button.
#include "board.h"

#include <math.h>

#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/rmt_tx.h"
#include "driver/spi_master.h"
#include "esp_check.h"
#include "esp_lcd_panel_io.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define PIN_LCD_MOSI 6
#define PIN_LCD_CLOCK 7
#define PIN_LCD_SELECT 14
#define PIN_LCD_DATA 15 // data or command
#define PIN_LCD_RESET 21
#define PIN_BACKLIGHT 22
#define PIN_LED 8
#define PIN_BUTTON 9
#define PIN_CARD_SELECT 4 // the memory card shares the wires of the screen
#define LCD_HZ (40 * 1000 * 1000)
#define LCD_TRANSFER_MAX (320 * 20 * 2)
#define LCD_FIRST_ROW 34 // the controller has 240 rows, the glass shows the 172 in the middle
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

void board_flip(bool flipped)
{
    // Lying down, red first. The other way up, both directions turn round.
    uint8_t direction = flipped ? 0xa0 : 0x60;
    ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(s_lcd, 0x36, &direction, 1));
}

static void output(int pin, int level)
{
    ESP_ERROR_CHECK(gpio_set_level(pin, level));
    ESP_ERROR_CHECK(gpio_set_direction(pin, GPIO_MODE_OUTPUT));
}

static void lcd_init(void)
{
    // Command, number of parameters, parameters. Power, timing and gamma stay those of the controller.
    static const uint8_t setup[] = {
        0x3a, 1, 0x55, // 16 bits per pixel
        0x21, 0,       // inverted colours, normal for this panel
        0x13, 0,       // the whole panel
    };
    output(PIN_CARD_SELECT, 1); // a card in the slot must not listen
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

    output(PIN_LCD_RESET, 0);
    vTaskDelay(pdMS_TO_TICKS(10));
    output(PIN_LCD_RESET, 1);
    vTaskDelay(pdMS_TO_TICKS(120));
    ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(s_lcd, 0x11, NULL, 0)); // out of sleep
    vTaskDelay(pdMS_TO_TICKS(120));
    for (size_t i = 0; i < sizeof(setup); i += 2 + setup[i + 1]) {
        ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(s_lcd, setup[i], &setup[i + 2], setup[i + 1]));
    }
    board_flip(false);
    ESP_ERROR_CHECK(esp_lcd_panel_io_tx_param(s_lcd, 0x29, NULL, 0)); // on
}

void board_draw(int x, int y, int width, int height, const void *pixels)
{
    int right = x + width - 1;
    int top = y + LCD_FIRST_ROW;
    int bottom = top + height - 1;
    uint8_t columns[] = {x >> 8, x & 0xff, right >> 8, right & 0xff};
    uint8_t rows[] = {top >> 8, top & 0xff, bottom >> 8, bottom & 0xff};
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
    // The eye sees ratios.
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
    data[0] = rgb >> 16; // red first, unlike most of these LEDs
    data[1] = rgb >> 8;
    data[2] = rgb;
    rmt_transmit(s_led, s_led_encoder, data, sizeof(data), &(rmt_transmit_config_t){0});
}

bool board_button(void)
{
    return gpio_get_level(PIN_BUTTON) == 0;
}

void board_play(sound_t sound, int volume)
{
    // No speaker.
}

void board_init(void (*on_drawn)(void))
{
    s_on_drawn = on_drawn;
    backlight_init(); // off until the first picture
    lcd_init();
    led_init();
    board_led(0);
    ESP_ERROR_CHECK(gpio_set_direction(PIN_BUTTON, GPIO_MODE_INPUT));
    ESP_ERROR_CHECK(gpio_set_pull_mode(PIN_BUTTON, GPIO_PULLUP_ONLY));
}
