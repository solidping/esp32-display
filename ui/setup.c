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
        snprintf(value, sizeof(value), "Loading…");
    } else {
        snprintf(value, sizeof(value), "Connecting to %s…", store->ssid);
    }
    align_center(text(root, 8, 158, 304, 20, &font_md, C_MUTED, value));
    if (ui_page_age_ms() >= 30000 && store->ssid[0] != '\0') {
        button(root, 8, 188, 304, 44, BUTTON_PLAIN, store->online ? "Open settings" : "Change network", on_open,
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
    header(root, "Choose a network");
    if (store->scan == STEP_RUNNING) {
        spinner(root, 140, 100, 40);
        align_center(text(root, 16, 146, 288, 20, &font_md, C_MUTED, "Looking for networks…"));
        return;
    }
    icon(root, 286, 10, C_FG, ICON_REFRESH_CW);
    hit_area(root, 272, 0, 48, 44, on_scan, NULL);
    if (store->networks_count == 0) {
        paragraph(root, 16, 60, 288, 3, &font_md, C_MUTED, "No network found. This display only sees 2.4 GHz networks.");
        button(root, 8, 188, 304, 44, BUTTON_MAIN, "Search again", on_scan, NULL);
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
            align_right(text(obj, 184, 13, 108, 18, &font_sm, C_MUTED, "Not supported"));
            lv_obj_set_style_opa_layered(obj, LV_OPA_40, 0);
        } else {
            if (network->secured) {
                icon(obj, 272, 12, C_MUTED, ICON_LOCK);
            }
            on_click(obj, on_network, (void *)(intptr_t)i);
        }
    }
    lv_obj_t *other = network_row(area, y);
    text(other, 44, 12, 204, 20, &font_md, C_FG, "Other network…");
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
    keyboard_page(root, KEYBOARD_TEXT, "Network name", false, s_ssid, sizeof(s_ssid), 1, true, name_typed);
}

void page_password(lv_obj_t *root)
{
    char title[80];
    snprintf(title, sizeof(title), s_wrong ? "Wrong password for %s" : "Password for %s", s_ssid);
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
    char title[64];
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
        snprintf(title, sizeof(title), "Cannot join %s", s_ssid);
        message(root, ICON_WIFI_OFF, title, "It does not answer. Move closer, or choose another network.");
        message_buttons(root, "Networks", on_networks, "Try again", on_join);
        break;
    default:
        snprintf(title, sizeof(title), "Connecting to %s", s_ssid);
        message(root, NULL, title, "");
        button(root, 8, 188, 304, 44, BUTTON_PLAIN, "Cancel", on_join_cancel, NULL);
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
    header(root, "SolidPing server");
    lv_obj_t *card = panel(root, 8, 48, 304, 56, C_PANEL);
    text(card, 12, 18, 280, 20, &font_md, C_FG, s_server);
    paragraph(root, 16, 116, 288, 2, &font_sm, C_MUTED, "Running your own SolidPing? Change the address.");
    message_buttons(root, "Change", on_change_address, "Continue", on_server);
}

void page_server_address(lv_obj_t *root)
{
    default_server();
    keyboard_page(root, KEYBOARD_ADDRESS, "Server address", false, s_server, sizeof(s_server), 4, true, address_typed);
}

static void server_unreachable(lv_obj_t *root, bool foreign, lv_event_cb_t again)
{
    char value[300];
    snprintf(value, sizeof(value), foreign ? "%s answers, but it is not SolidPing." : "%s does not answer. Check the address.",
             s_server);
    message(root, ICON_CLOUD_OFF, foreign ? "Not a SolidPing server" : "Cannot reach the server", value);
    message_buttons(root, "Change address", on_change_address, "Try again", again);
}

void page_server_check(lv_obj_t *root)
{
    step_t step = plat_store()->server_check;
    if (step == STEP_DONE) {
        ui_replace(PAGE_APPROVE);
    } else if (step == STEP_REFUSED || step == STEP_NO_ANSWER) {
        server_unreachable(root, step == STEP_REFUSED, on_server_again);
    } else {
        message(root, NULL, "Looking for SolidPing", s_server);
        button(root, 8, 188, 304, 44, BUTTON_PLAIN, "Cancel", on_back, NULL);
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
    message(root, ICON_KEY_ROUND, "Not signed in",
            "The access of this display expired or was revoked. It shows nothing until you connect it again.");
    message_buttons(root, NULL, NULL, "Connect again", on_connect_again);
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
        message(root, ICON_CIRCLE_X, "Access refused", "Someone refused this display in SolidPing.");
        message_buttons(root, NULL, NULL, "Try again", on_ask_again);
        return;
    }
    if (store->approval == STEP_NO_ANSWER) {
        server_unreachable(root, false, on_ask_again);
        return;
    }

    header(root, "Approve access");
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

    text(root, 164, 48, 148, 18, &font_sm, C_MUTED, "Scan, or open");
    lv_obj_t *url = paragraph(root, 164, 66, 148, 2, &font_sm, C_FG, store->approval_url);
    text(root, 164, 68 + lv_obj_get_style_height(url, 0), 148, 18, &font_sm, C_MUTED, "and enter this code.");
    paragraph(root, 164, 142, 148, 3, &font_sm, C_WARN, "Pick “No expiration”, or this display stops after 90 days.");
    text(root, 8, 202, 240, 34, &font_xl, C_FG, store->approval_code);
    spinner(root, 288, 209, 20);
}
