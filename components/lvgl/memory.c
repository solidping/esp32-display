// LVGL's memory: the external one, the internal one is short. sim/memory.c does the same on a computer.
#include "esp_heap_caps.h"
#include "lvgl.h"

#define CAPS (MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)

void lv_mem_init(void) {}
void lv_mem_deinit(void) {}
void *lv_malloc_core(size_t size) { return heap_caps_malloc(size, CAPS); }
void *lv_realloc_core(void *memory, size_t size) { return heap_caps_realloc(memory, size, CAPS); }
void lv_free_core(void *memory) { heap_caps_free(memory); }
lv_result_t lv_mem_test_core(void) { return LV_RESULT_OK; }
void lv_mem_monitor_core(lv_mem_monitor_t *monitor) {}
