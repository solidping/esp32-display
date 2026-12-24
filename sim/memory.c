// LVGL's memory, on a computer. components/lvgl/memory.c does the same on the display.
#include <stdlib.h>

#include "lvgl.h"

void lv_mem_init(void) {}
void lv_mem_deinit(void) {}
void *lv_malloc_core(size_t size) { return malloc(size); }
void *lv_realloc_core(void *memory, size_t size) { return realloc(memory, size); }
void lv_free_core(void *memory) { free(memory); }
lv_result_t lv_mem_test_core(void) { return LV_RESULT_OK; }

void lv_mem_monitor_core(lv_mem_monitor_t *monitor) {}
