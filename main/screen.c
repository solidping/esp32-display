#include "screen.h"

#include <string.h>

#include "board.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lvgl.h"
#include "plat.h"
#include "state.h"
#include "ui.h"

#define BUFFER_SIZE (SCREEN_WIDTH * 40 * sizeof(uint16_t))
#define REMOTE_HOLD_MS 2000 // a viewer that disappears while touching must not press for ever

typedef struct {
    int16_t x;
    int16_t y;
    bool down;
} touch_t;

static BIG uint16_t s_picture[SCREEN_PIXELS]; // what the screen shows, for screen_copy
static volatile unsigned s_frame;
static SemaphoreHandle_t s_drawn;
static QueueHandle_t s_touches;
static bool s_finger_down;
static prefs_t s_prefs;

static void on_drawn(void)
{
    if (xPortInIsrContext()) {
        BaseType_t woken = pdFALSE;
        xSemaphoreGiveFromISR(s_drawn, &woken);
        portYIELD_FROM_ISR(woken);
    } else {
        xSemaphoreGive(s_drawn);
    }
}

static void wait_drawn(lv_display_t *display)
{
    xSemaphoreTake(s_drawn, portMAX_DELAY);
}

static void flush(lv_display_t *display, const lv_area_t *area, uint8_t *pixels)
{
    int width = lv_area_get_width(area);
    int height = lv_area_get_height(area);
    for (int row = 0; row < height; row++) {
        memcpy(&s_picture[(area->y1 + row) * SCREEN_WIDTH + area->x1], pixels + row * width * 2, width * 2);
    }
    if (lv_display_flush_is_last(display)) {
        s_frame++;
    }
    lv_draw_sw_rgb565_swap(pixels, width * height);
    board_draw(area->x1, area->y1, width, height, pixels);
}

static void read_finger(lv_indev_t *indev, lv_indev_data_t *data)
{
    static lv_point_t last;
    int x;
    int y;
    int points = board_touch(&x, &y);
    s_finger_down = points > 0;
    if (s_finger_down) {
        last = (lv_point_t){x, y};
    }
    // Two fingers: a report. s_picture is whole here, the drawing happens in the same task.
    bool pressed = ui_finger(indev, points, s_picture);
    data->point = last;
    data->state = pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

static void read_remote(lv_indev_t *indev, lv_indev_data_t *data)
{
    static touch_t touch;
    static int64_t since;
    if (xQueueReceive(s_touches, &touch, 0)) {
        since = plat_uptime_ms();
        // A short tap is two of them. What it opens is drawn before the next one.
        data->continue_reading = touch.down && uxQueueMessagesWaiting(s_touches) > 0;
    } else if (plat_uptime_ms() - since > REMOTE_HOLD_MS) {
        touch.down = false;
    }
    data->point = (lv_point_t){touch.x, touch.y};
    data->state = touch.down && !s_finger_down ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

static void add_touch(lv_indev_read_cb_t read)
{
    lv_indev_t *indev = lv_indev_create();
    lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
    lv_indev_set_read_cb(indev, read);
}

static uint32_t get_tick(void)
{
    return (uint32_t)plat_uptime_ms();
}

// Not after an update or a crash: they come at any hour.
static bool was_switched_on(void)
{
    esp_reset_reason_t reason = esp_reset_reason();
    return reason == ESP_RST_POWERON || reason == ESP_RST_USB;
}

static void run(void *arg)
{
    lv_init();
    lv_tick_set_cb(get_tick);
    lv_display_t *display = lv_display_create(SCREEN_WIDTH, SCREEN_HEIGHT);
    void *first = heap_caps_malloc(BUFFER_SIZE, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    void *second = heap_caps_malloc(BUFFER_SIZE, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
    assert(first != NULL && second != NULL);
    lv_display_set_buffers(display, first, second, BUFFER_SIZE, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(display, flush);
    lv_display_set_flush_wait_cb(display, wait_drawn);
    add_touch(read_finger); // first: read_remote needs to know about the finger
    add_touch(read_remote);

    state_lock();
    ui_init(&s_prefs);
    state_unlock();
    bool plays_start = s_prefs.sound && was_switched_on();
    while (true) {
        state_lock();
        uint32_t wait_ms = lv_timer_handler();
        state_unlock();
        if (plays_start && s_frame > 0) { // with the logo
            plays_start = false;
            plat_play(SOUND_START, s_prefs.volume);
        }
        vTaskDelay(pdMS_TO_TICKS(LV_CLAMP(1, wait_ms, 30)));
    }
}

int screen_idle_ms(void)
{
    state_lock();
    uint32_t idle = lv_display_get_inactive_time(NULL);
    state_unlock();
    return (int)idle;
}

unsigned screen_frame(void)
{
    return s_frame;
}

void screen_copy(uint16_t *pixels)
{
    state_lock(); // the interface draws under it
    memcpy(pixels, s_picture, sizeof(s_picture));
    state_unlock();
}

void screen_report(void)
{
    state_lock(); // the interface runs under it
    ui_report(s_picture);
    state_unlock();
}

void screen_touch(int x, int y, bool down)
{
    touch_t touch = {LV_CLAMP(0, x, SCREEN_WIDTH - 1), LV_CLAMP(0, y, SCREEN_HEIGHT - 1), down};
    if (!xQueueSend(s_touches, &touch, 0)) {
        ESP_LOGW("screen", "too many remote touches");
    }
}

void plat_backlight(int percent, int ramp_ms)
{
    board_backlight(percent, ramp_ms);
}

void plat_led(uint32_t rgb)
{
    board_led(rgb);
}

void plat_play(sound_t sound, int volume)
{
    board_play(sound, volume);
}

void screen_init(const prefs_t *prefs)
{
    s_prefs = *prefs;
    s_drawn = xSemaphoreCreateBinary();
    s_touches = xQueueCreate(64, sizeof(touch_t));
    board_init(on_drawn);
    // On the second core: the network has the first one.
    xTaskCreatePinnedToCore(run, "screen", 12288, NULL, 5, NULL, portNUM_PROCESSORS - 1);
}
