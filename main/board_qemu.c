#include "board.h"

#include "esp_log.h"
#include "esp_rom_sys.h"
#include "sdkconfig.h"
#include "soc/interrupts.h"
#include "soc/soc.h"
#include "soc/system_reg.h"

static const char *TAG = "board";
static void (*s_on_drawn)(void);

// Each start routes every interrupt to nowhere. When one is active at that moment, QEMU (9.2.2) leaves its old line on for
// ever, also after the next restarts: the handler that gets this line is called for nothing. The one of the task watchdog
// is not ready for that and crashes. An inactive interrupt that goes through every line turns them off.
__attribute__((constructor)) static void release_interrupt_lines(void)
{
    for (int line = 0; line < 32; line++) {
        esp_rom_route_intr_matrix(0, ETS_FROM_CPU_INTR0_SOURCE, line);
        REG_WRITE(SYSTEM_CPU_INTR_FROM_CPU_0_REG, 0);
    }
    esp_rom_route_intr_matrix(0, ETS_FROM_CPU_INTR0_SOURCE, ETS_INVALID_INUM);
}

void board_init(void (*on_drawn)(void))
{
    s_on_drawn = on_drawn;
}

void board_draw(int x, int y, int width, int height, const void *pixels)
{
    s_on_drawn();
}

#ifdef CONFIG_DISPLAY_SMALL
bool board_button(void)
{
    return false;
}

void board_flip(bool flipped)
{
    ESP_LOGI(TAG, "%s", flipped ? "upside down" : "upright");
}
#else
int board_touch(int *x, int *y)
{
    return 0;
}
#endif

void board_backlight(int percent, int ramp_ms)
{
    ESP_LOGI(TAG, "brightness %d%%", percent);
}

void board_led(uint32_t rgb)
{
}

void board_play(sound_t sound, int volume)
{
    static const char *const NAMES[] = {
        [SOUND_RED] = "red", [SOUND_ORANGE] = "orange", [SOUND_START] = "start", [SOUND_LOST] = "lost"};
    ESP_LOGI(TAG, "%s sound at %d%%", NAMES[sound], volume);
}
