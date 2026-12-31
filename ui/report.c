// Report a problem: the gesture that opens it, the page with the picture and the reasons, and what became of it.
#include <string.h>

#include "pages.h"
#include "ui.h"

#define WIDTH 320
#define HEIGHT 240
#define HOLD_MS 2000
#define DEAF_MS 600 // a finger on its way must not send a report

static BIG uint16_t s_picture[WIDTH * HEIGHT];       // the screen when the second finger came
static BIG uint16_t s_half[WIDTH / 2 * HEIGHT / 2]; // the same, for the report page
static const char *s_from = "boot";

static const char *const NAMES[PAGES] = {
    [PAGE_BOOT] = "boot",
    [PAGE_OVERVIEW] = "overview",
    [PAGE_INCIDENTS] = "incidents",
    [PAGE_CHECKS] = "checks",
    [PAGE_SILENT] = "silent",
    [PAGE_INCIDENT] = "incident",
    [PAGE_CHECK] = "check",
    [PAGE_SETTINGS] = "settings",
    [PAGE_SOUND] = "sound",
    [PAGE_BRIGHTNESS] = "brightness",
    [PAGE_LANGUAGE] = "language",
    [PAGE_WIFI] = "wifi",
    [PAGE_SOLIDPING] = "solidping",
    [PAGE_SIGN_OUT] = "sign-out",
    [PAGE_UPDATES] = "updates",
    [PAGE_TEST_VERSIONS] = "test-versions",
    [PAGE_ABOUT] = "about",
    [PAGE_ACCESS_LOST] = "access-lost",
    [PAGE_NETWORKS] = "networks",
    [PAGE_SETUP_LANGUAGE] = "setup-language",
    [PAGE_NETWORK_NAME] = "network-name",
    [PAGE_JOINING] = "joining",
    [PAGE_SERVER] = "server",
    [PAGE_SERVER_ADDRESS] = "server-address",
    [PAGE_SERVER_CHECK] = "server-check",
};

const uint16_t *ui_report_picture(void)
{
    return s_picture;
}

const char *ui_report_page(void)
{
    return s_from;
}

// Not where a password or a code that gives access is shown, nor where nothing may be touched.
static bool can_report(void)
{
    page_t page = ui_page();
    return page != PAGE_PASSWORD && page != PAGE_APPROVE && page != PAGE_INSTALLING && page != PAGE_REPORT &&
           page != PAGE_REPORT_SENT;
}

// Half the size: the average of 2x2 pixels.
static void halve(void)
{
    for (int y = 0; y < HEIGHT / 2; y++) {
        for (int x = 0; x < WIDTH / 2; x++) {
            const uint16_t *from = &s_picture[2 * y * WIDTH + 2 * x];
            const uint16_t pixels[4] = {from[0], from[1], from[WIDTH], from[WIDTH + 1]};
            int red = 2;
            int green = 2;
            int blue = 2;
            for (int i = 0; i < 4; i++) {
                red += pixels[i] >> 11;
                green += pixels[i] >> 5 & 0x3f;
                blue += pixels[i] & 0x1f;
            }
            s_half[y * WIDTH / 2 + x] = (uint16_t)(red / 4 << 11 | green / 4 << 5 | blue / 4);
        }
    }
}

static void take_picture(const uint16_t *screen)
{
    memcpy(s_picture, screen, sizeof(s_picture));
    s_from = NAMES[ui_page()];
}

static void open_report(void)
{
    if (!can_report()) {
        return;
    }
    halve();
    alert_dismiss();
    // The 120 s without a touch start now: the console opens this page too.
    lv_display_trigger_activity(lv_display_get_default());
    ui_open(PAGE_REPORT, NULL);
}

void ui_report(const uint16_t *screen)
{
    if (can_report()) {
        take_picture(screen);
        open_report();
    }
}

bool ui_finger(lv_indev_t *indev, int points, const uint16_t *screen)
{
    static bool hidden; // a second finger came: LVGL sees none until all are lifted
    static int64_t since; // of the hold. 0: given up, or done.
    if (points == 0) {
        hidden = false;
        return false;
    }
    if (!hidden) {
        if (points < 2 || !can_report()) {
            return true;
        }
        hidden = true;
        since = plat_uptime_ms();
        take_picture(screen);            // before the page can change
        lv_indev_wait_release(indev);    // what is under the first finger is not clicked
    } else if (points < 2) {
        since = 0;
    } else if (since != 0 && plat_uptime_ms() - since >= HOLD_MS) {
        since = 0;
        open_report();
    }
    lv_display_trigger_activity(lv_display_get_default()); // someone is there, although LVGL sees no finger
    return false;
}

static void on_reason(lv_event_t *event)
{
    if (ui_page_age_ms() < DEAF_MS) {
        return;
    }
    plat_report((report_reason_t)(intptr_t)lv_event_get_user_data(event));
    ui_replace(PAGE_REPORT_SENT);
}

void page_report(lv_obj_t *root)
{
    static const text_id_t REASONS[REPORT_REASONS] = {
        [REPORT_LOOKS_WRONG] = T_LOOKS_WRONG,
        [REPORT_WRONG_DATA] = T_WRONG_DATA,
        [REPORT_NOT_RESPONDING] = T_NOT_RESPONDING,
        [REPORT_OTHER] = T_OTHER,
    };
    static const lv_image_dsc_t half = {
        .header = {.magic = LV_IMAGE_HEADER_MAGIC, .cf = LV_COLOR_FORMAT_RGB565, .w = WIDTH / 2, .h = HEIGHT / 2,
                   .stride = WIDTH},
        .data_size = sizeof(s_half),
        .data = (const uint8_t *)s_half,
    };
    header(root, tr(T_REPORT));
    lv_image_cache_drop(&half); // its pixels change from one report to the next
    lv_obj_t *image = lv_image_create(root);
    lv_image_set_src(image, &half);
    lv_obj_set_pos(image, 8, 48);
    lv_obj_set_style_outline_width(image, 1, 0);
    lv_obj_set_style_outline_color(image, lv_color_hex(C_LINE), 0);
    paragraph(root, 8, 176, 160, 3, &font_sm, C_MUTED, tr(T_REPORT_TEXT));
    for (int i = 0; i < REPORT_REASONS; i++) {
        button(root, 176, 48 + 47 * i, 136, 44, BUTTON_PLAIN, tr(REASONS[i]), on_reason, (void *)(intptr_t)i);
    }
}

void page_report_sent(lv_obj_t *root)
{
    const store_t *store = plat_store();
    switch (store->report) {
    case STEP_DONE:
        message(root, ICON_CIRCLE_CHECK, tr(T_REPORT_SENT), tr(T_THANK_YOU));
        break;
    case STEP_NO_ANSWER:
        message(root, ICON_CLOUD_OFF, tr(T_NOT_SENT_YET), tr(T_NOT_SENT_YET_TEXT));
        break;
    case STEP_REFUSED:
        if (store->report_status == 404) {
            message(root, ICON_CIRCLE_X, tr(T_NOT_AVAILABLE), tr(T_NO_REPORTS_TEXT));
        } else if (store->report_status == 429 || store->report_status == 413) {
            message(root, ICON_CIRCLE_X, tr(T_NOT_SENT), tr(T_TOO_MANY_REPORTS_TEXT));
        } else {
            message(root, ICON_CIRCLE_X, tr(T_NOT_SENT), tr(T_REPORT_REFUSED_TEXT));
        }
        break;
    default:
        message(root, NULL, tr(T_REPORT_SENDING), "");
        break;
    }
    message_buttons(root, NULL, NULL, tr(T_CLOSE), on_back);
}
