#include "console.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "cJSON.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "log.h"
#include "mbedtls/base64.h"
#include "plat.h"
#include "png.h"
#include "screen.h"
#include "settings.h"
#include "state.h"
#include "status.h"

#define STEP_MS 30 // between two points of a swipe: as often as the interface reads the finger

#ifndef CONFIG_DISPLAY_SMALL
typedef struct {
    size_t length;
    unsigned char data[57]; // 76 characters
} line_t;

static void print_line(line_t *line)
{
    char text[80];
    size_t length;
    mbedtls_base64_encode((unsigned char *)text, sizeof(text), &length, line->data, line->length);
    log_answer("%s\n", text);
    line->length = 0;
}

static void add(void *user, const void *data, size_t size)
{
    line_t *line = user;
    for (size_t i = 0; i < size; i++) {
        line->data[line->length++] = ((const unsigned char *)data)[i];
        if (line->length == sizeof(line->data)) {
            print_line(line);
        }
    }
}

// The marks let a program find the picture between the lines of the log.
static void print_screen(void)
{
    uint16_t *pixels = heap_caps_malloc(SCREEN_PIXELS * sizeof(uint16_t), BIG_CAPS);
    if (pixels == NULL) {
        log_answer("not enough memory\n");
        return;
    }
    line_t line = {0};
    screen_copy(pixels);
    log_answer("-----BEGIN PNG-----\n");
    png_encode(pixels, SCREEN_WIDTH, SCREEN_HEIGHT, add, &line);
    if (line.length > 0) {
        print_line(&line);
    }
    log_answer("-----END PNG-----\n");
    heap_caps_free(pixels);
}

static void swipe(int x1, int y1, int x2, int y2)
{
    const int steps = 10;
    for (int i = 0; i <= steps; i++) {
        screen_touch(x1 + (x2 - x1) * i / steps, y1 + (y2 - y1) * i / steps, true);
        vTaskDelay(pdMS_TO_TICKS(STEP_MS));
    }
    screen_touch(x2, y2, false);
}
#endif

static void print_status(void)
{
    char *status = status_json();
    log_answer("%s\n", status);
    cJSON_free(status);
}

static void print_log(void)
{
    char *text = heap_caps_malloc(LOG_SIZE + 1, BIG_CAPS);
    if (text == NULL) {
        log_answer("not enough memory\n");
        return;
    }
    log_copy(text, LOG_SIZE + 1);
    log_answer("-----BEGIN LOG-----\n%s\n-----END LOG-----\n", text);
    heap_caps_free(text);
}

static void handle(const char *line)
{
#ifndef CONFIG_DISPLAY_SMALL
    int x1, y1, x2, y2;
#endif
    if (strcmp(line, "status") == 0) {
        print_status();
#ifdef CONFIG_DISPLAY_SMALL
    } else if (strcmp(line, "press") == 0 || strcmp(line, "hold") == 0) {
        screen_press(line[0] == 'p' ? 100 : 5500);
        log_answer("ok\n");
#else
    } else if (strcmp(line, "screen") == 0) {
        print_screen();
    } else if (sscanf(line, "tap %d %d", &x1, &y1) == 2) {
        screen_touch(x1, y1, true);
        vTaskDelay(pdMS_TO_TICKS(2 * STEP_MS));
        screen_touch(x1, y1, false);
        log_answer("ok\n");
    } else if (sscanf(line, "swipe %d %d %d %d", &x1, &y1, &x2, &y2) == 4) {
        swipe(x1, y1, x2, y2);
        log_answer("ok\n");
    } else if (strcmp(line, "report") == 0) {
        screen_report();
        log_answer("ok\n");
#endif
    } else if (strcmp(line, "log") == 0) {
        print_log();
    } else if (strcmp(line, "update") == 0) {
        state_lock();
        plat_update();
        state_unlock();
        log_answer("ok\n");
    } else if (strcmp(line, "erase") == 0) {
        log_answer("erasing the settings\n");
        settings_erase();
        esp_restart();
    } else if (strcmp(line, "restart") == 0) {
        esp_restart();
    } else {
#ifdef CONFIG_DISPLAY_SMALL
        log_answer("status | press | hold | log | update | erase | restart\n");
#else
        log_answer("status | screen | tap x y | swipe x1 y1 x2 y2 | report | log | update | erase | restart\n");
#endif
    }
}

static void run(void *arg)
{
    char line[64];
    size_t length = 0;
    while (true) {
        int c = getchar(); // does not wait
        if (c == EOF) {
            clearerr(stdin);
            vTaskDelay(pdMS_TO_TICKS(20));
        } else if (c != '\n' && c != '\r') {
            if (length < sizeof(line) - 1) {
                line[length++] = (char)c;
            }
        } else if (length > 0) {
            line[length] = '\0';
            length = 0;
            handle(line);
        }
    }
}

void console_init(void)
{
    xTaskCreate(run, "console", 5120, NULL, 2, NULL);
}
