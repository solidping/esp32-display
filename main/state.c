#include "state.h"

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "plat.h"

BIG store_t state;
static SemaphoreHandle_t s_lock;

void state_init(void)
{
    s_lock = xSemaphoreCreateMutex();
}

void state_lock(void)
{
    xSemaphoreTake(s_lock, portMAX_DELAY);
}

void state_unlock(void)
{
    xSemaphoreGive(s_lock);
}

void state_show(void)
{
    state.version++;
    state_unlock();
}

const store_t *plat_store(void)
{
    return &state;
}
