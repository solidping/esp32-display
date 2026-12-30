#pragma once

#include "icons.h"
#include "lang.h"
#include "lvgl.h"
#include "store.h"

LV_FONT_DECLARE(font_num);
LV_FONT_DECLARE(font_xl);
LV_FONT_DECLARE(font_lg);
LV_FONT_DECLARE(font_md);
LV_FONT_DECLARE(font_sm);
LV_FONT_DECLARE(font_icon);
LV_FONT_DECLARE(font_icon_big);
LV_IMAGE_DECLARE(logo);

// The dashboard's dark colours, moved to values that 16 bits hold exactly. Their roles: docs/ui.md.
#define C_BG 0x080810
#define C_PANEL 0x101c29
#define C_LINE 0x212839
#define C_INPUT 0x29344a
#define C_FG 0xeff3f7
#define C_MUTED 0x94a2b5
#define C_PRIMARY 0x5aaaff
#define C_PRIMARY_FILL 0x2965e7
#define C_DOWN 0xef4d4a
#define C_DOWN_FILL 0xc64142
#define C_DOWN_TINT 0x311821
#define C_DEGRADED 0xff8639
#define C_DEGRADED_TINT 0x392418
#define C_WARN 0xf7c763
#define C_WARN_TINT 0x312c10
#define C_LOST 0xb58aff
#define C_LOST_TINT 0x211442
#define C_OK 0x42ba52
#define C_OK_TINT 0x102418
#define C_WHITE 0xffffff

// How an incident or a check looks.
typedef struct {
    uint32_t color;
    uint32_t tint;
    uint32_t fill;    // solid block
    uint32_t on_fill; // text on it
    const char *icon;
    text_id_t word;
} look_t;

const look_t *incident_look(const incident_t *incident);
const look_t *check_look(check_status_t status);

// A rectangle without border nor padding, not clickable, not scrollable.
lv_obj_t *box(lv_obj_t *parent, int x, int y, int w, int h);
lv_obj_t *panel(lv_obj_t *parent, int x, int y, int w, int h, uint32_t color); // rounded and filled

// One line, cut with dots, centred on the height h. w 0: as wide as the text.
lv_obj_t *text(lv_obj_t *parent, int x, int y, int w, int h, const lv_font_t *font, uint32_t color, const char *value);
// Several lines, cut with dots after max_lines. As high as its text.
lv_obj_t *paragraph(lv_obj_t *parent, int x, int y, int w, int max_lines, const lv_font_t *font, uint32_t color,
                    const char *value);
lv_obj_t *align_center(lv_obj_t *label);
lv_obj_t *align_right(lv_obj_t *label);
int text_width(const lv_font_t *font, const char *value);

lv_obj_t *icon(lv_obj_t *parent, int x, int y, uint32_t color, const char *symbol);     // 20 px
lv_obj_t *icon_big(lv_obj_t *parent, int x, int y, uint32_t color, const char *symbol); // 64 px
lv_obj_t *spinner(lv_obj_t *parent, int x, int y, int size);

void on_click(lv_obj_t *obj, lv_event_cb_t callback, void *user);
// An invisible area that takes the touches of something small.
lv_obj_t *hit_area(lv_obj_t *parent, int x, int y, int w, int h, lv_event_cb_t callback, void *user);

typedef enum { BUTTON_MAIN, BUTTON_PLAIN, BUTTON_DANGER } button_t;
lv_obj_t *button(lv_obj_t *parent, int x, int y, int w, int h, button_t kind, const char *label, lv_event_cb_t callback,
                 void *user);
void set_fill(lv_obj_t *obj, uint32_t color);
