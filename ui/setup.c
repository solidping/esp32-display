// First steps: network, server, approval. Also reached from the settings, to change the network.
#include <stdio.h>
#include <string.h>

#include "keyboard.h"
#include "pages.h"

#define PASSWORD_LEAST 8 // of WPA

static char s_ssid[33];
static char s_password[65];
static bool s_wrong; // the password was refused
static char s_server[201];

void message(lv_obj_t *root, const char *symbol, const char *title, const char *details)
{
    if (symbol != NULL) {
        icon_big(root, 128, 12, C_MUTED, symbol);
    } else {
        spinner(root, 140, 24, 40);
    }
    align_center(text(root, 16, 84, 288, 24, &font_lg, C_FG, title));
    align_center(paragraph(root, 16, 114, 288, 3, &font_md, C_MUTED, details));
}

void message_buttons(lv_obj_t *root, const char *left, lv_event_cb_t on_left, const char *right, lv_event_cb_t on_right)
{
    if (left != NULL) {
        button(root, 8, 188, 148, 44, BUTTON_PLAIN, left, on_left, NULL);
    }
    button(root, left != NULL ? 164 : 8, 188, left != NULL ? 148 : 304, 44, BUTTON_MAIN, right, on_right, NULL);
}

void page_boot(lv_obj_t *root)
{
    const store_t *store = plat_store();
    lv_obj_t *image = lv_image_create(root);
    lv_image_set_src(image, &logo);
    lv_obj_set_pos(image, 112, 20);
    align_center(text(root, 8, 120, 304, 34, &font_xl, C_FG, "SolidPing"));
    char value[64];
    if (store->online || store->ssid[0] == '\0') {
        snprintf(value, sizeof(value), "%s", tr(T_LOADING));
    } else {
        int length = snprintf(value, sizeof(value), tr(T_CONNECTING_TO), store->ssid);
        snprintf(value + length, sizeof(value) - length, "…");
    }
    align_center(text(root, 8, 158, 304, 20, &font_md, C_MUTED, value));
    if (ui_page_age_ms() >= 30000 && store->ssid[0] != '\0') {
        button(root, 8, 188, 304, 44, BUTTON_PLAIN, tr(store->online ? T_OPEN_SETTINGS : T_CHANGE_NETWORK), on_open,
               (void *)(intptr_t)(store->online ? PAGE_SETTINGS : PAGE_NETWORKS));
    }
}

// Network

static void on_join(lv_event_t *event)
{
    plat_join(s_ssid, s_password);
    ui_redraw();
}

static void join(void)
{
    plat_join(s_ssid, s_password);
    ui_open(PAGE_JOINING, NULL);
}

static void on_network(lv_event_t *event)
{
    int index = (int)(intptr_t)lv_event_get_user_data(event);
    const store_t *store = plat_store();
    if (index >= store->networks_count) {
        return;
    }
    const network_t *network = &store->networks[index];
    if (strcmp(s_ssid, network->ssid) != 0) {
        s_password[0] = '\0';
    }
    s_wrong = false;
    lv_strlcpy(s_ssid, network->ssid, sizeof(s_ssid));
    if (network->secured) {
        ui_open(PAGE_PASSWORD, NULL);
    } else {
        s_password[0] = '\0';
        join();
    }
}

static void on_scan(lv_event_t *event)
{
    plat_scan();
    ui_redraw();
}

static lv_obj_t *network_row(lv_obj_t *area, int y)
{
    lv_obj_t *obj = panel(area, 8, y, 304, 44, C_PANEL);
    lv_obj_set_style_bg_color(obj, lv_color_hex(C_INPUT), LV_STATE_PRESSED);
    return obj;
}

void page_networks(lv_obj_t *root)
{
    const store_t *store = plat_store();
    header(root, tr(T_CHOOSE_NETWORK));
    if (store->scan == STEP_RUNNING) {
        spinner(root, 140, 100, 40);
        align_center(text(root, 16, 146, 288, 20, &font_md, C_MUTED, tr(T_LOOKING_FOR_NETWORKS)));
        return;
    }
    icon(root, 286, 10, C_FG, ICON_REFRESH_CW);
    hit_area(root, 272, 0, 48, 44, on_scan, NULL);
    if (store->networks_count == 0) {
        paragraph(root, 16, 60, 288, 3, &font_md, C_MUTED, tr(T_NO_NETWORK));
        button(root, 8, 188, 304, 44, BUTTON_MAIN, tr(T_SEARCH_AGAIN), on_scan, NULL);
        return;
    }
    lv_obj_t *area = scroll_area(root);
    int y = 0;
    for (int i = 0; i < store->networks_count; i++, y += 48) {
        const network_t *network = &store->networks[i];
        lv_obj_t *obj = network_row(area, y);
        icon(obj, 12, 12, C_FG,
             network->rssi >= -60   ? ICON_WIFI
             : network->rssi >= -70 ? ICON_WIFI_HIGH
             : network->rssi >= -80 ? ICON_WIFI_LOW
                                    : ICON_WIFI_ZERO);
        text(obj, 44, 12, network->supported ? 204 : 140, 20, &font_md, C_FG, network->ssid);
        if (!network->supported) {
            align_right(text(obj, 184, 13, 108, 18, &font_sm, C_MUTED, tr(T_NOT_SUPPORTED)));
            lv_obj_set_style_opa_layered(obj, LV_OPA_40, 0);
        } else {
            if (network->secured) {
                icon(obj, 272, 12, C_MUTED, ICON_LOCK);
            }
            on_click(obj, on_network, (void *)(intptr_t)i);
        }
    }
    lv_obj_t *other = network_row(area, y);
    text(other, 44, 12, 204, 20, &font_md, C_FG, tr(T_OTHER_NETWORK));
    on_click(other, on_open, (void *)PAGE_NETWORK_NAME);
    box(area, 0, y + 48, 1, 4);
}

static void name_typed(void)
{
    s_password[0] = '\0';
    s_wrong = false;
    ui_open(PAGE_PASSWORD, NULL);
}

void page_network_name(lv_obj_t *root)
{
    keyboard_page(root, KEYBOARD_TEXT, tr(T_NETWORK_NAME), false, s_ssid, sizeof(s_ssid), 1, true, name_typed);
}

void page_password(lv_obj_t *root)
{
    char title[80];
    snprintf(title, sizeof(title), tr(s_wrong ? T_WRONG_PASSWORD_FOR : T_PASSWORD_FOR), s_ssid);
    keyboard_page(root, KEYBOARD_PASSWORD, title, s_wrong, s_password, sizeof(s_password), PASSWORD_LEAST, s_wrong, join);
}

static void on_join_cancel(lv_event_t *event)
{
    plat_join_cancel();
    ui_back_to(PAGE_NETWORKS);
}

static void on_networks(lv_event_t *event)
{
    ui_back_to(PAGE_NETWORKS);
}

void page_joining(lv_obj_t *root)
{
    const store_t *store = plat_store();
    char title[80];
    switch (store->join) {
    case STEP_DONE:
        s_password[0] = '\0';
        if (store->signed_in) { // from the settings
            ui_home(store->loaded ? PAGE_OVERVIEW : PAGE_BOOT);
        } else {
            ui_back_to(PAGE_NETWORKS);
            ui_open(PAGE_SERVER, NULL);
        }
        break;
    case STEP_REFUSED:
        s_wrong = true;
        ui_back_to(PAGE_PASSWORD);
        break;
    case STEP_NO_ANSWER:
        snprintf(title, sizeof(title), tr(T_CANNOT_JOIN), s_ssid);
        message(root, ICON_WIFI_OFF, title, tr(T_CANNOT_JOIN_TEXT));
        message_buttons(root, tr(T_NETWORKS), on_networks, tr(T_TRY_AGAIN), on_join);
        break;
    default:
        snprintf(title, sizeof(title), tr(T_CONNECTING_TO), s_ssid);
        message(root, NULL, title, "");
        button(root, 8, 188, 304, 44, BUTTON_PLAIN, tr(T_CANCEL), on_join_cancel, NULL);
    }
}

// Server

static void check_server(void)
{
    if (strstr(s_server, "://") == NULL) {
        char typed[sizeof(s_server)];
        lv_strlcpy(typed, s_server, sizeof(typed));
        snprintf(s_server, sizeof(s_server), "https://%.*s", (int)sizeof(s_server) - 9, typed);
    }
    plat_check_server(s_server);
}

static void on_server(lv_event_t *event)
{
    check_server();
    ui_open(PAGE_SERVER_CHECK, NULL);
}

static void on_server_again(lv_event_t *event)
{
    check_server();
    ui_redraw();
}

static void on_change_address(lv_event_t *event)
{
    ui_back_to(PAGE_SERVER);
    ui_open(PAGE_SERVER_ADDRESS, NULL);
}

static void address_typed(void)
{
    check_server();
    ui_back_to(PAGE_SERVER);
    ui_open(PAGE_SERVER_CHECK, NULL);
}

static void default_server(void)
{
    if (s_server[0] == '\0') {
        lv_strlcpy(s_server, plat_store()->server, sizeof(s_server));
    }
}

void page_server(lv_obj_t *root)
{
    default_server();
    header(root, tr(T_SOLIDPING_SERVER));
    lv_obj_t *card = panel(root, 8, 48, 304, 56, C_PANEL);
    text(card, 12, 18, 280, 20, &font_md, C_FG, s_server);
    paragraph(root, 16, 116, 288, 2, &font_sm, C_MUTED, tr(T_OWN_SERVER));
    message_buttons(root, tr(T_CHANGE), on_change_address, tr(T_CONTINUE), on_server);
}

void page_server_address(lv_obj_t *root)
{
    default_server();
    keyboard_page(root, KEYBOARD_ADDRESS, tr(T_SERVER_ADDRESS), false, s_server, sizeof(s_server), 4, true, address_typed);
}

static void server_unreachable(lv_obj_t *root, bool foreign, lv_event_cb_t again)
{
    char value[300];
    if (foreign) {
        snprintf(value, sizeof(value), tr(T_NOT_SOLIDPING_TEXT), s_server);
    } else {
        snprintf(value, sizeof(value), tr(T_CANNOT_REACH_TEXT), s_server);
    }
    message(root, ICON_CLOUD_OFF, tr(foreign ? T_NOT_SOLIDPING : T_CANNOT_REACH), value);
    message_buttons(root, tr(T_CHANGE_ADDRESS), on_change_address, tr(T_TRY_AGAIN), again);
}

void page_server_check(lv_obj_t *root)
{
    step_t step = plat_store()->server_check;
    if (step == STEP_DONE) {
        ui_replace(PAGE_APPROVE);
    } else if (step == STEP_REFUSED || step == STEP_NO_ANSWER) {
        server_unreachable(root, step == STEP_REFUSED, on_server_again);
    } else {
        message(root, NULL, tr(T_LOOKING_FOR_SOLIDPING), s_server);
        button(root, 8, 188, 304, 44, BUTTON_PLAIN, tr(T_CANCEL), on_back, NULL);
    }
}

// Approval

static void on_ask_again(lv_event_t *event)
{
    plat_ask_access();
    ui_redraw();
}

static void on_connect_again(lv_event_t *event)
{
    ui_home(PAGE_NETWORKS);
    ui_open(PAGE_SERVER, NULL);
    ui_open(PAGE_APPROVE, NULL);
}

void page_access_lost(lv_obj_t *root)
{
    message(root, ICON_KEY_ROUND, tr(T_NOT_SIGNED_IN), tr(T_NOT_SIGNED_IN_TEXT));
    message_buttons(root, NULL, NULL, tr(T_CONNECT_AGAIN), on_connect_again);
}

void page_approve(lv_obj_t *root)
{
    const store_t *store = plat_store();
    default_server();
    if (store->approval == STEP_DONE) {
        ui_home(PAGE_BOOT);
        return;
    }
    if (store->approval == STEP_REFUSED) {
        message(root, ICON_CIRCLE_X, tr(T_ACCESS_REFUSED), tr(T_ACCESS_REFUSED_TEXT));
        message_buttons(root, NULL, NULL, tr(T_TRY_AGAIN), on_ask_again);
        return;
    }
    if (store->approval == STEP_NO_ANSWER) {
        server_unreachable(root, false, on_ask_again);
        return;
    }

    header(root, tr(T_APPROVE_ACCESS));
    if (store->approval_code[0] == '\0') {
        spinner(root, 140, 100, 40);
        return;
    }
    lv_obj_t *paper = panel(root, 8, 48, 148, 148, C_WHITE);
    lv_obj_set_style_radius(paper, 4, 0);
    lv_obj_t *qr = lv_qrcode_create(paper);
    lv_qrcode_set_size(qr, 136);
    lv_qrcode_set_dark_color(qr, lv_color_hex(C_BG));
    lv_qrcode_set_light_color(qr, lv_color_hex(C_WHITE));
    lv_qrcode_update(qr, store->approval_link, strlen(store->approval_link));
    lv_obj_center(qr);

    text(root, 164, 48, 148, 18, &font_sm, C_MUTED, tr(T_SCAN));
    lv_obj_t *url = paragraph(root, 164, 66, 148, 2, &font_sm, C_FG, store->approval_url);
    text(root, 164, 68 + lv_obj_get_style_height(url, 0), 148, 18, &font_sm, C_MUTED, tr(T_ENTER_CODE));
    lv_obj_t *advice = paragraph(root, 164, 142, 148, 4, &font_sm, C_WARN, tr(T_PICK_NO_EXPIRATION));
    lv_obj_set_y(advice, LV_MIN(142, 198 - lv_obj_get_style_height(advice, 0))); // one more line in some languages
    text(root, 8, 202, 240, 34, &font_xl, C_FG, store->approval_code);
    spinner(root, 288, 209, 20);
}
