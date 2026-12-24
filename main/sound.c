// ES8311 audio codec, then an amplifier and the speaker.
#include "sound.h"

#include <math.h>

#include "driver/gpio.h"
#include "driver/i2s_std.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#define PIN_MCLK 4
#define PIN_BCLK 5
#define PIN_WS 7
#define PIN_OUT 8
#define PIN_AMPLIFIER_OFF 1
#define ADDRESS 0x18
#define RATE 16000
#define AMPLITUDE 24000
#define FADE_MS 8
#define TIMEOUT_MS 100

#define REG_VOLUME 0x32
#define VOLUME_0_DB 0xbf // half a dB per step

typedef struct {
    int hz; // 0: silence. A frequency of -1 ends the tune.
    int ms;
} note_t;

static const note_t RED[] = {{988, 120}, {0, 40},   {1175, 120}, {0, 40},   {1319, 120}, {0, 250},
                             {988, 120}, {0, 40},   {1175, 120}, {0, 40},   {1319, 120}, {-1, 0}};
static const note_t ORANGE[] = {{988, 120}, {0, 40}, {1175, 120}, {-1, 0}};

typedef struct {
    bool red;
    int volume;
} request_t;

static const char *TAG = "sound";
static i2c_master_dev_handle_t s_codec;
static i2s_chan_handle_t s_output;
static QueueHandle_t s_requests;

static esp_err_t write_register(uint8_t reg, uint8_t value)
{
    uint8_t data[] = {reg, value};
    return i2c_master_transmit(s_codec, data, sizeof(data), TIMEOUT_MS);
}

// The codec follows our clocks: 16 bits, I2S format, MCLK of 256 times the rate.
static bool start_codec(void)
{
    static const uint8_t setup[][2] = {
        {0x00, 0x00}, {0x00, 0x80}, // out of reset, powered on
        {0x01, 0x3f},               // clocks on, from MCLK
        {0x02, 0x00}, {0x03, 0x10}, {0x04, 0x10}, {0x05, 0x00}, {0x06, 0x03}, {0x07, 0x00}, {0x08, 0xff}, // dividers
        {0x09, 0x0c}, {0x0a, 0x0c}, // I2S, 16 bits
        {0x0d, 0x01}, {0x0e, 0x02}, {0x12, 0x00}, {0x13, 0x10}, // analog part, converter, output driver
        {0x37, 0x08},               // no equalizer
        {0x31, 0x00},               // not muted
    };
    if (write_register(0x00, 0x1f) != ESP_OK) {
        return false;
    }
    vTaskDelay(pdMS_TO_TICKS(20));
    for (size_t i = 0; i < sizeof(setup) / sizeof(setup[0]); i++) {
        if (write_register(setup[i][0], setup[i][1]) != ESP_OK) {
            return false;
        }
    }
    return true;
}

static void play_note(const note_t *note)
{
    int16_t samples[128][2];
    int total = note->ms * RATE / 1000;
    int fade = FADE_MS * RATE / 1000;
    for (int done = 0; done < total;) {
        int count = 0;
        for (; count < 128 && done < total; count++, done++) {
            int edge = done < total - done ? done : total - done;
            float level = edge < fade ? (float)edge / fade : 1;
            samples[count][0] = samples[count][1] =
                (int16_t)(AMPLITUDE * level * sinf(2 * (float)M_PI * note->hz * done / RATE));
        }
        size_t written;
        i2s_channel_write(s_output, samples, count * sizeof(samples[0]), &written, portMAX_DELAY);
    }
}

static void run(void *arg)
{
    request_t request;
    while (true) {
        xQueueReceive(s_requests, &request, portMAX_DELAY);
        int below_db = (100 - request.volume) * 36 / 90; // 100 is 0 dB, 10 is -36 dB
        write_register(REG_VOLUME, VOLUME_0_DB - 2 * below_db);
        ESP_ERROR_CHECK(i2s_channel_enable(s_output));
        gpio_set_level(PIN_AMPLIFIER_OFF, 0);
        play_note(&(note_t){0, 60}); // the amplifier takes a moment to start
        for (const note_t *note = request.red ? RED : ORANGE; note->hz >= 0; note++) {
            play_note(note);
        }
        play_note(&(note_t){0, 150}); // what is still in the buffers, before the amplifier stops
        gpio_set_level(PIN_AMPLIFIER_OFF, 1);
        ESP_ERROR_CHECK(i2s_channel_disable(s_output));
    }
}

void sound_init(i2c_master_bus_handle_t bus)
{
    gpio_config_t amplifier = {.pin_bit_mask = 1ULL << PIN_AMPLIFIER_OFF, .mode = GPIO_MODE_OUTPUT};
    gpio_set_level(PIN_AMPLIFIER_OFF, 1);
    ESP_ERROR_CHECK(gpio_config(&amplifier));

    i2s_chan_config_t channel = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO, I2S_ROLE_MASTER);
    channel.auto_clear = true;
    ESP_ERROR_CHECK(i2s_new_channel(&channel, &s_output, NULL));
    i2s_std_config_t config = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(RATE),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {.mclk = PIN_MCLK, .bclk = PIN_BCLK, .ws = PIN_WS, .dout = PIN_OUT, .din = I2S_GPIO_UNUSED},
    };
    ESP_ERROR_CHECK(i2s_channel_init_std_mode(s_output, &config));

    i2c_device_config_t device = {.device_address = ADDRESS, .scl_speed_hz = 400000};
    ESP_ERROR_CHECK(i2c_master_bus_add_device(bus, &device, &s_codec));
    if (!start_codec()) {
        ESP_LOGE(TAG, "the audio codec does not answer: no sound");
        return;
    }
    s_requests = xQueueCreate(1, sizeof(request_t));
    xTaskCreate(run, "sound", 4096, NULL, 6, NULL);
}

void sound_play(bool red, int volume)
{
    if (s_requests != NULL) {
        request_t request = {red, volume};
        xQueueOverwrite(s_requests, &request);
    }
}
