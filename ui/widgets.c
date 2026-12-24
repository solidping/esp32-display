#include "widgets.h"

const look_t *incident_look(const incident_t *incident)
{
    static const look_t looks[] = {
        [KIND_DOWN] = {C_DOWN, C_DOWN_TINT, C_DOWN_FILL, C_WHITE, ICON_CIRCLE_X, "Down"},
        [KIND_DEGRADED] = {C_DEGRADED, C_DEGRADED_TINT, C_DEGRADED, C_BG, ICON_TRIANGLE_ALERT, "Degraded"},
        [KIND_SLO_BURN] = {C_DEGRADED, C_DEGRADED_TINT, C_DEGRADED, C_BG, ICON_FLAME, "SLO burn"},
        [KIND_CRITICAL] = {C_DOWN, C_DOWN_TINT, C_DOWN_FILL, C_WHITE, ICON_MEGAPHONE, "Critical"},
        [KIND_MAJOR] = {C_DOWN, C_DOWN_TINT, C_DOWN_FILL, C_WHITE, ICON_MEGAPHONE, "Major"},
        [KIND_MINOR] = {C_DEGRADED, C_DEGRADED_TINT, C_DEGRADED, C_BG, ICON_MEGAPHONE, "Minor"},
    };
    return &looks[incident->kind];
}

const look_t *check_look(check_status_t status)
{
    static const look_t looks[] = {
        [CHECK_DOWN] = {C_DOWN, C_DOWN_TINT, C_DOWN_FILL, C_WHITE, ICON_CIRCLE_X, "Down"},
        [CHECK_DEGRADED] = {C_DEGRADED, C_DEGRADED_TINT, C_DEGRADED, C_BG, ICON_TRIANGLE_ALERT, "Degraded"},
        [CHECK_VALIDATING] = {C_WARN, C_WARN_TINT, C_WARN, C_BG, ICON_CIRCLE_DASHED, "Validating"},
        [CHECK_WARNING] = {C_WARN, C_WARN_TINT, C_WARN, C_BG, ICON_CIRCLE_ALERT, "Warning"},
        [CHECK_NO_DATA] = {C_MUTED, C_PANEL, C_PANEL, C_FG, ICON_CLOCK, "No data"},
        [CHECK_UP] = {C_OK, C_OK_TINT, C_OK, C_BG, ICON_CIRCLE_CHECK, "Up"},
    };
    return &looks[status];
}

lv_obj_t *box(lv_obj_t *parent, int x, int y, int w, int h)
{
    lv_obj_t *obj = lv_obj_create(parent);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, h);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE);
    return obj;
}

void set_fill(lv_obj_t *obj, uint32_t color)
{
    lv_obj_set_style_bg_color(obj, lv_color_hex(color), 0);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
}

lv_obj_t *panel(lv_obj_t *parent, int x, int y, int w, int h, uint32_t color)
{
    lv_obj_t *obj = box(parent, x, y, w, h);
    set_fill(obj, color);
    lv_obj_set_style_radius(obj, 8, 0);
    return obj;
}

static lv_obj_t *label(lv_obj_t *parent, const lv_font_t *font, uint32_t color, const char *value)
{
    lv_obj_t *obj = lv_label_create(parent);
    lv_obj_set_style_text_font(obj, font, 0);
    lv_obj_set_style_text_color(obj, lv_color_hex(color), 0);
    lv_label_set_text(obj, value);
    return obj;
}

lv_obj_t *text(lv_obj_t *parent, int x, int y, int w, int h, const lv_font_t *font, uint32_t color, const char *value)
{
    lv_obj_t *obj = label(parent, font, color, value);
    int line = lv_font_get_line_height(font);
    lv_obj_set_pos(obj, x, y + (h - line) / 2);
    if (w > 0) {
        lv_label_set_long_mode(obj, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_size(obj, w, line);
    }
    return obj;
}

lv_obj_t *paragraph(lv_obj_t *parent, int x, int y, int w, int max_lines, const lv_font_t *font, uint32_t color,
                    const char *value)
{
    lv_obj_t *obj = label(parent, font, color, value);
    lv_point_t size;
    lv_text_get_size(&size, value, font, 0, 0, w, LV_TEXT_FLAG_NONE);
    lv_label_set_long_mode(obj, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, w, LV_MIN(size.y, max_lines * lv_font_get_line_height(font)));
    return obj;
}

lv_obj_t *align_center(lv_obj_t *label)
{
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, 0);
    return label;
}

lv_obj_t *align_right(lv_obj_t *label)
{
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_RIGHT, 0);
    return label;
}

int text_width(const lv_font_t *font, const char *value)
{
    lv_point_t size;
    lv_text_get_size(&size, value, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    return size.x;
}

lv_obj_t *icon(lv_obj_t *parent, int x, int y, uint32_t color, const char *symbol)
{
    lv_obj_t *obj = label(parent, &font_icon, color, symbol);
    lv_obj_set_pos(obj, x, y);
    return obj;
}

lv_obj_t *icon_big(lv_obj_t *parent, int x, int y, uint32_t color, const char *symbol)
{
    lv_obj_t *obj = label(parent, &font_icon_big, color, symbol);
    lv_obj_set_pos(obj, x, y + (64 - lv_font_get_line_height(&font_icon_big)) / 2);
    return obj;
}

lv_obj_t *spinner(lv_obj_t *parent, int x, int y, int size)
{
    lv_obj_t *obj = lv_spinner_create(parent);
    lv_obj_set_pos(obj, x, y);
    lv_obj_set_size(obj, size, size);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    int width = size > 24 ? 4 : 2;
    lv_obj_set_style_arc_width(obj, width, LV_PART_MAIN);
    lv_obj_set_style_arc_color(obj, lv_color_hex(C_INPUT), LV_PART_MAIN);
    lv_obj_set_style_arc_width(obj, width, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(obj, lv_color_hex(C_PRIMARY), LV_PART_INDICATOR);
    return obj;
}

void on_click(lv_obj_t *obj, lv_event_cb_t callback, void *user)
{
    lv_obj_add_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(obj, callback, LV_EVENT_CLICKED, user);
}

lv_obj_t *hit_area(lv_obj_t *parent, int x, int y, int w, int h, lv_event_cb_t callback, void *user)
{
    lv_obj_t *obj = box(parent, x, y, w, h);
    lv_obj_set_style_radius(obj, 8, 0);
    lv_obj_set_style_bg_color(obj, lv_color_hex(C_WHITE), LV_STATE_PRESSED);
    lv_obj_set_style_bg_opa(obj, LV_OPA_10, LV_STATE_PRESSED);
    on_click(obj, callback, user);
    return obj;
}

lv_obj_t *button(lv_obj_t *parent, int x, int y, int w, int h, button_t kind, const char *value, lv_event_cb_t callback,
                 void *user)
{
    static const uint32_t fills[] = {C_PRIMARY_FILL, C_PANEL, C_DOWN_FILL};
    lv_obj_t *obj = panel(parent, x, y, w, h, fills[kind]);
    if (kind == BUTTON_PLAIN) {
        lv_obj_set_style_bg_color(obj, lv_color_hex(C_INPUT), LV_STATE_PRESSED);
    } else {
        lv_obj_set_style_bg_opa(obj, LV_OPA_80, LV_STATE_PRESSED);
    }
    lv_obj_t *caption = label(obj, &font_md, kind == BUTTON_PLAIN ? C_FG : C_WHITE, value);
    lv_obj_center(caption);
    on_click(obj, callback, user);
    return obj;
}
