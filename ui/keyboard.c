#include "keyboard.h"

#include <stdio.h>
#include <string.h>

#include "pages.h"

#define SHIFT ICON_ARROW_BIG_UP
#define ERASE ICON_DELETE

// The last row has other keys when an address is typed.
#define LAST_TEXT "-", " ", ".", "OK", ""
#define LAST_ADDRESS ":", "/", "-", ".", ".com", "OK", ""
#define LOWER                                                                                                          \
    "q", "w", "e", "r", "t", "y", "u", "i", "o", "p", "\n", " ", "a", "s", "d", "f", "g", "h", "j", "k", "l", " ",     \
        "\n", SHIFT, "z", "x", "c", "v", "b", "n", "m", ERASE, "\n", "123"
#define UPPER                                                                                                          \
    "Q", "W", "E", "R", "T", "Y", "U", "I", "O", "P", "\n", " ", "A", "S", "D", "F", "G", "H", "J", "K", "L", " ",     \
        "\n", SHIFT, "Z", "X", "C", "V", "B", "N", "M", ERASE, "\n", "123"
#define DIGITS "1", "2", "3", "4", "5", "6", "7", "8", "9", "0", "\n"

static const char *const MAP_LOWER[] = {LOWER, LAST_TEXT};
static const char *const MAP_UPPER[] = {UPPER, LAST_TEXT};
static const char *const MAP_LOWER_ADDRESS[] = {LOWER, LAST_ADDRESS};
static const char *const MAP_UPPER_ADDRESS[] = {UPPER, LAST_ADDRESS};
static const char *const MAP_SYMBOLS_1[] = {DIGITS, "@", "#", "$", "_", "&", "-", "+", "(", ")", "/", "\n",
                                            "#+=", "*", "\"", "'", ":", ";", "!", "?", ERASE, "\n",
                                            "abc", ",", " ", ".", "OK", ""};
static const char *const MAP_SYMBOLS_2[] = {DIGITS, "~", "`", "|", "^", "[", "]", "{", "}", "<", ">", "\n",
                                            "123", " ", "%", "=", "\\", " ", ERASE, "\n",
                                            "abc", ",", " ", ".", "OK", ""};

// Widths, out of 20 for each row.
#define KEY (2 | LV_BUTTONMATRIX_CTRL_POPOVER | LV_BUTTONMATRIX_CTRL_NO_REPEAT)
#define KEYS_7 KEY, KEY, KEY, KEY, KEY, KEY, KEY
#define KEYS_10 KEYS_7, KEY, KEY, KEY
#define WIDE(n) (n | LV_BUTTONMATRIX_CTRL_NO_REPEAT | LV_BUTTONMATRIX_CTRL_CLICK_TRIG)
#define SPACE (8 | LV_BUTTONMATRIX_CTRL_NO_REPEAT)
#define GAP(n) (n | LV_BUTTONMATRIX_CTRL_HIDDEN)
#define CTRL_LETTERS KEYS_10, GAP(1), KEYS_7, KEY, KEY, GAP(1), WIDE(3), KEYS_7, 3
#define CTRL_LAST WIDE(3), KEY, SPACE, KEY, WIDE(5)

static const lv_buttonmatrix_ctrl_t CTRL_TEXT[] = {CTRL_LETTERS, CTRL_LAST};
static const lv_buttonmatrix_ctrl_t CTRL_ADDRESS[] = {CTRL_LETTERS, WIDE(3), KEY, KEY, KEY, KEY, WIDE(4), WIDE(5)};
static const lv_buttonmatrix_ctrl_t CTRL_SYMBOLS_1[] = {KEYS_10, KEYS_10, WIDE(3), KEYS_7, 3, CTRL_LAST};
static const lv_buttonmatrix_ctrl_t CTRL_SYMBOLS_2[] = {KEYS_10, KEYS_10, WIDE(3), GAP(4), KEY, KEY, KEY, GAP(4), 3,
                                                        CTRL_LAST};

typedef enum { MODE_LOWER, MODE_UPPER, MODE_LOCKED, MODE_SYMBOLS_1, MODE_SYMBOLS_2 } mode_keys_t;

static keyboard_t s_kind;
static mode_keys_t s_mode;
static int64_t s_shift_ms;
static char *s_value;
static size_t s_size;
static int s_least;
static void (*s_done)(void);
static lv_obj_t *s_title;
static lv_obj_t *s_field;
static lv_obj_t *s_keys;
static lv_obj_t *s_eye;

static uint32_t ok_key(void)
{
    uint32_t last = 0;
    while (strcmp(lv_buttonmatrix_get_button_text(s_keys, last), "OK") != 0) {
        last++;
    }
    return last;
}

static void allow_ok(void)
{
    bool allowed = (int)strlen(s_value) >= s_least;
    if (allowed) {
        lv_buttonmatrix_clear_button_ctrl(s_keys, ok_key(), LV_BUTTONMATRIX_CTRL_DISABLED);
    } else {
        lv_buttonmatrix_set_button_ctrl(s_keys, ok_key(), LV_BUTTONMATRIX_CTRL_DISABLED);
    }
}

static void set_mode(mode_keys_t mode)
{
    bool address = s_kind == KEYBOARD_ADDRESS;
    s_mode = mode;
    switch (mode) {
    case MODE_LOWER:
        lv_buttonmatrix_set_map(s_keys, address ? MAP_LOWER_ADDRESS : MAP_LOWER);
        break;
    case MODE_UPPER:
    case MODE_LOCKED:
        lv_buttonmatrix_set_map(s_keys, address ? MAP_UPPER_ADDRESS : MAP_UPPER);
        break;
    case MODE_SYMBOLS_1:
        lv_buttonmatrix_set_map(s_keys, MAP_SYMBOLS_1);
        break;
    case MODE_SYMBOLS_2:
        lv_buttonmatrix_set_map(s_keys, MAP_SYMBOLS_2);
        break;
    }
    lv_buttonmatrix_set_ctrl_map(s_keys, mode == MODE_SYMBOLS_1   ? CTRL_SYMBOLS_1
                                         : mode == MODE_SYMBOLS_2 ? CTRL_SYMBOLS_2
                                         : address                ? CTRL_ADDRESS
                                                                  : CTRL_TEXT);
    allow_ok();
}

static void on_key(lv_event_t *event)
{
    uint32_t index = lv_buttonmatrix_get_selected_button(s_keys);
    if (index == LV_BUTTONMATRIX_BUTTON_NONE) {
        return;
    }
    const char *key = lv_buttonmatrix_get_button_text(s_keys, index);
    if (strcmp(key, "OK") == 0) {
        s_done();
    } else if (strcmp(key, SHIFT) == 0) {
        int64_t now = plat_uptime_ms();
        set_mode(s_mode == MODE_UPPER && now - s_shift_ms < 500 ? MODE_LOCKED : s_mode == MODE_LOWER ? MODE_UPPER : MODE_LOWER);
        s_shift_ms = now;
    } else if (strcmp(key, "123") == 0) {
        set_mode(MODE_SYMBOLS_1);
    } else if (strcmp(key, "#+=") == 0) {
        set_mode(MODE_SYMBOLS_2);
    } else if (strcmp(key, "abc") == 0) {
        set_mode(MODE_LOWER);
    } else {
        if (strcmp(key, ERASE) == 0) {
            lv_textarea_delete_char(s_field);
        } else {
            lv_textarea_add_text(s_field, key);
        }
        lv_obj_set_style_text_color(s_title, lv_color_hex(C_FG), 0);
        lv_strlcpy(s_value, lv_textarea_get_text(s_field), s_size);
        if (s_mode == MODE_UPPER) {
            set_mode(MODE_LOWER);
        } else {
            allow_ok();
        }
    }
}

// The keys that do something else than typing look different.
static void on_draw(lv_event_t *event)
{
    lv_draw_task_t *task = lv_event_get_draw_task(event);
    lv_draw_dsc_base_t *base = lv_draw_task_get_draw_dsc(task);
    lv_draw_fill_dsc_t *fill = lv_draw_task_get_fill_dsc(task);
    if (base->part != LV_PART_ITEMS) {
        return;
    }
    const char *key = lv_buttonmatrix_get_button_text(s_keys, base->id1);
    bool enabled = !lv_buttonmatrix_has_button_ctrl(s_keys, base->id1, LV_BUTTONMATRIX_CTRL_DISABLED);
    if (fill == NULL) {
        lv_draw_label_dsc_t *label = lv_draw_task_get_label_dsc(task);
        if (label != NULL && !enabled) {
            label->opa = LV_OPA_40;
        }
        return;
    }
    if (lv_buttonmatrix_get_selected_button(s_keys) == base->id1 && lv_obj_has_state(s_keys, LV_STATE_PRESSED)) {
        return;
    }
    bool function = strcmp(key, SHIFT) == 0 || strcmp(key, ERASE) == 0 || strcmp(key, "123") == 0 ||
                    strcmp(key, "abc") == 0 || strcmp(key, "#+=") == 0;
    if (strcmp(key, "OK") == 0 || (strcmp(key, SHIFT) == 0 && s_mode == MODE_LOCKED)) {
        fill->color = lv_color_hex(C_PRIMARY_FILL);
        fill->opa = enabled ? LV_OPA_COVER : LV_OPA_40;
    } else if (function) {
        fill->color = lv_color_hex(strcmp(key, SHIFT) == 0 && s_mode == MODE_UPPER ? C_MUTED : C_LINE);
    }
}

static void on_eye(lv_event_t *event)
{
    bool hide = !lv_textarea_get_password_mode(s_field);
    lv_textarea_set_password_mode(s_field, hide);
    lv_label_set_text(s_eye, hide ? ICON_EYE : ICON_EYE_OFF);
}

void keyboard_page(lv_obj_t *root, keyboard_t kind, const char *title, bool error, char *value, size_t size, int least,
                   bool shown, void (*done)(void))
{
    s_kind = kind;
    s_value = value;
    s_size = size;
    s_least = least;
    s_done = done;

    icon(root, 14, 10, C_FG, ICON_CHEVRON_LEFT);
    hit_area(root, 0, 0, 56, HEADER, on_back, NULL);
    int width = plat_store()->remote_viewers > 0 ? 196 : 264;
    s_title = text(root, 44, 10, width, 20, &font_md, error ? C_DOWN : C_FG, title);

    s_field = lv_textarea_create(root);
    lv_obj_set_pos(s_field, 8, 41);
    lv_textarea_set_one_line(s_field, true);
    lv_obj_set_size(s_field, kind == KEYBOARD_PASSWORD ? 260 : 304, 36);
    lv_textarea_set_max_length(s_field, size - 1);
    set_fill(s_field, C_INPUT);
    lv_obj_set_style_radius(s_field, 6, 0);
    lv_obj_set_style_border_width(s_field, 1, 0);
    lv_obj_set_style_border_color(s_field, lv_color_hex(C_PRIMARY), 0);
    lv_obj_set_style_text_font(s_field, &font_md, 0);
    lv_obj_set_style_text_color(s_field, lv_color_hex(C_FG), 0);
    lv_obj_set_style_pad_hor(s_field, 10, 0);
    lv_obj_set_style_pad_ver(s_field, 7, 0);
    lv_obj_set_scrollbar_mode(s_field, LV_SCROLLBAR_MODE_OFF);
    lv_obj_set_style_border_width(s_field, 2, LV_PART_CURSOR | LV_STATE_FOCUSED);
    lv_obj_set_style_border_side(s_field, LV_BORDER_SIDE_LEFT, LV_PART_CURSOR | LV_STATE_FOCUSED);
    lv_obj_set_style_border_color(s_field, lv_color_hex(C_PRIMARY), LV_PART_CURSOR | LV_STATE_FOCUSED);
    lv_obj_set_style_anim_duration(s_field, 500, LV_PART_CURSOR | LV_STATE_FOCUSED);
    lv_obj_add_state(s_field, LV_STATE_FOCUSED);
    lv_textarea_set_password_show_time(s_field, 1000);
    lv_textarea_set_password_mode(s_field, kind == KEYBOARD_PASSWORD && !shown);
    lv_textarea_set_text(s_field, value);
    if (kind == KEYBOARD_PASSWORD) {
        s_eye = icon(root, 286, 49, C_MUTED, shown ? ICON_EYE_OFF : ICON_EYE);
        hit_area(root, 272, 40, 48, 40, on_eye, NULL);
    }

    s_keys = lv_buttonmatrix_create(root);
    lv_obj_set_pos(s_keys, 0, 80);
    lv_obj_set_size(s_keys, 320, 160);
    lv_obj_remove_flag(s_keys, LV_OBJ_FLAG_CLICK_FOCUSABLE);
    lv_obj_set_style_pad_all(s_keys, 2, 0);
    lv_obj_set_style_pad_gap(s_keys, 4, 0);
    lv_obj_set_style_bg_color(s_keys, lv_color_hex(C_INPUT), LV_PART_ITEMS);
    lv_obj_set_style_bg_opa(s_keys, LV_OPA_COVER, LV_PART_ITEMS);
    lv_obj_set_style_radius(s_keys, 5, LV_PART_ITEMS);
    lv_obj_set_style_text_font(s_keys, &font_lg, LV_PART_ITEMS);
    lv_obj_set_style_text_color(s_keys, lv_color_hex(C_FG), LV_PART_ITEMS);
    lv_obj_set_style_bg_color(s_keys, lv_color_hex(C_PRIMARY_FILL), LV_PART_ITEMS | LV_STATE_PRESSED);
    lv_obj_add_flag(s_keys, LV_OBJ_FLAG_SEND_DRAW_TASK_EVENTS);
    lv_obj_add_event_cb(s_keys, on_draw, LV_EVENT_DRAW_TASK_ADDED, NULL);
    lv_obj_add_event_cb(s_keys, on_key, LV_EVENT_VALUE_CHANGED, NULL);
    set_mode(MODE_LOWER);
}
