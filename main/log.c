#include "log.h"

#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "store.h"

static BIG char s_log[LOG_SIZE];
static size_t s_end; // where the next byte goes, modulo LOG_SIZE
static SemaphoreHandle_t s_lock;
static vprintf_like_t s_console;

static int print(const char *format, va_list args)
{
    static char line[256];
    va_list copy;
    va_copy(copy, args);
    // Shared by all tasks, whose stacks are small.
    bool locked = xSemaphoreTake(s_lock, pdMS_TO_TICKS(100));
    if (locked) {
        int length = vsnprintf(line, sizeof(line), format, copy);
        for (int i = 0; i < length && i < (int)sizeof(line) - 1; i++) {
            s_log[s_end++ % LOG_SIZE] = line[i];
        }
    }
    va_end(copy);
    int written = s_console(format, args);
    if (locked) {
        xSemaphoreGive(s_lock);
    }
    return written;
}

void log_answer(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    xSemaphoreTake(s_lock, portMAX_DELAY);
    vprintf(format, args);
    fflush(stdout);
    xSemaphoreGive(s_lock);
    va_end(args);
}

void log_init(void)
{
    s_lock = xSemaphoreCreateMutex();
    s_console = esp_log_set_vprintf(print);
}

size_t log_copy(char *out, size_t size)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
    size_t length = s_end < LOG_SIZE ? s_end : LOG_SIZE;
    length = length < size ? length : size - 1;
    for (size_t i = 0; i < length; i++) {
        out[i] = s_log[(s_end - length + i) % LOG_SIZE];
    }
    xSemaphoreGive(s_lock);
    out[length] = '\0';
    return length;
}
