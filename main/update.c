#include "update.h"

#include <stdio.h>
#include <string.h>

#include "api.h"
#include "esp_app_desc.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_random.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "health.h"
#include "mbedtls/base64.h"
#include "monocypher-ed25519.h"
#include "parse.h"
#include "plat.h"
#include "psa/crypto.h"
#include "screen.h"
#include "sdkconfig.h"
#include "settings.h"
#include "state.h"

#define HOUR_S (60 * 60)
#define DEFAULT_EVERY_H 24
#define RETRY_S HOUR_S
#define CONFIRM_RETRY_MS 20000 // each one logs its error, and the log kept in memory is short
#define TRIES_MAX 2 // the first failure may be somebody who unplugged the display
#define UNUSED_MS (60 * 1000)        // without a touch: nobody uses the display
#define UNUSED_SETUP_MS (600 * 1000) // someone looks for a password, or approves the display on a phone

static const char *TAG = "update";

// {CONFIG_DISPLAY_UPDATE_URL}/{board}.json, or {board}-alpha.json for the version being tested, written by
// scripts/publish.mjs. The signature covers the board and the two other values: neither the site nor who answers in its
// place can choose what the display runs.
typedef struct {
    char version[32];
    char sha256[65];
} release_t;

// The last version installed, kept beside the settings.
typedef struct {
    char version[32];
    uint8_t times;
} tried_t;

static uint8_t s_key[32];
static esp_timer_handle_t s_deadline;
static volatile bool s_requested;
static volatile bool s_on_trial;

static bool parse_version(const char *text, unsigned out[3])
{
    char rest;
    return sscanf(text, "%u.%u.%u%c", &out[0], &out[1], &out[2], &rest) == 3;
}

static bool is_newer(const char *version, const char *than)
{
    unsigned a[3], b[3];
    if (!parse_version(version, a) || !parse_version(than, b)) {
        return false;
    }
    for (int i = 0; i < 3; i++) {
        if (a[i] != b[i]) {
            return a[i] > b[i];
        }
    }
    return false;
}

int update_tries(const char *version)
{
    tried_t tried = {0};
    settings_load("tried", &tried, sizeof(tried));
    return strcmp(tried.version, version) == 0 ? tried.times : 0;
}

static void count_try(const char *version)
{
    tried_t tried = {.times = update_tries(version) + 1};
    strlcpy(tried.version, version, sizeof(tried.version));
    settings_store("tried", &tried, sizeof(tried));
}

void update_given_up(char out[32])
{
    esp_app_desc_t failed;
    const esp_partition_t *partition = esp_ota_get_last_invalid_partition();
    out[0] = '\0';
    if (partition != NULL && esp_ota_get_partition_description(partition, &failed) == ESP_OK &&
        is_newer(failed.version, esp_app_get_description()->version) && update_tries(failed.version) >= TRIES_MAX) {
        strlcpy(out, failed.version, 32);
    }
}

bool update_is_on_trial(void)
{
    return s_on_trial;
}

static bool decode(const char *text, uint8_t *out, size_t size)
{
    size_t written;
    return mbedtls_base64_decode(out, size, &written, (const uint8_t *)text, strlen(text)) == 0 && written == size;
}

// Reads what the site offers to this kind of display. False without a valid answer.
static bool look(release_t *release)
{
    static api_t api;
    state_lock();
    bool alpha = state.update.alpha;
    state_unlock();
    if (!api_request(&api, alpha ? CONFIG_DISPLAY_UPDATE_URL "/" CONFIG_DISPLAY_BOARD_ID "-alpha.json"
                                 : CONFIG_DISPLAY_UPDATE_URL "/" CONFIG_DISPLAY_BOARD_ID ".json", NULL, NULL)) {
        return false;
    }
    char encoded[96];
    uint8_t signature[64];
    bool usable = api.status == 200 && parse_text(api.body, "version", release->version, sizeof(release->version)) &&
                  parse_text(api.body, "sha256", release->sha256, sizeof(release->sha256)) &&
                  parse_text(api.body, "signature", encoded, sizeof(encoded));
    api_close(&api);
    if (!usable) {
        ESP_LOGW(TAG, "no usable answer, HTTP status %d", api.status);
        return false;
    }
    char message[192];
    int len = snprintf(message, sizeof(message), "solidping-esp32-display|" CONFIG_DISPLAY_BOARD_ID "|%s|%s",
                       release->version, release->sha256);
    if (!decode(encoded, signature, sizeof(signature)) ||
        crypto_ed25519_check(signature, s_key, (const uint8_t *)message, len) != 0) {
        ESP_LOGE(TAG, "version %s refused: wrong signature", release->version);
        return false;
    }
    return true;
}

// STEP_RUNNING: to install. STEP_DONE: nothing newer. STEP_REFUSED: newer, but it did not work here.
static step_t compare(const release_t *release)
{
    const char *running = esp_app_get_description()->version;
    if (!is_newer(release->version, running)) {
        ESP_LOGI(TAG, "version %s is up to date", running);
        return STEP_DONE;
    }
    char given_up[32];
    update_given_up(given_up);
    if (strcmp(given_up, release->version) == 0) {
        ESP_LOGW(TAG, "version %s did not work on this display, waiting for the next one", release->version);
        return STEP_REFUSED;
    }
    return STEP_RUNNING;
}

static bool is_online(void)
{
    state_lock();
    bool online = state.online;
    state_unlock();
    return online;
}

static void show_received(int64_t received, int64_t total)
{
    int percent = total > 0 ? (int)(received * 100 / total) : 0;
    if (percent != state.update.percent) { // only this task changes it
        state_lock();
        state.update.percent = percent;
        state_show();
    }
}

static void show_result(step_t step)
{
    state_lock();
    state.update.step = step;
    state.update.installing = false;
    state_show();
}

// Copies the answer into the partition and hashes it on the way.
static bool receive(esp_http_client_handle_t client, esp_ota_handle_t ota, uint8_t hash[32])
{
    static char buffer[4096];
    psa_hash_operation_t sha256 = PSA_HASH_OPERATION_INIT;
    bool ok = psa_hash_setup(&sha256, PSA_ALG_SHA_256) == PSA_SUCCESS;
    int64_t total = esp_http_client_get_content_length(client);
    int64_t received = 0;
    int len = 0;
    while (ok && (len = esp_http_client_read(client, buffer, sizeof(buffer))) > 0) {
        ok = psa_hash_update(&sha256, (const uint8_t *)buffer, len) == PSA_SUCCESS &&
             esp_ota_write(ota, buffer, len) == ESP_OK;
        received += len;
        show_received(received, total);
    }
    size_t written;
    ok = ok && len == 0 && esp_http_client_is_complete_data_received(client) &&
         psa_hash_finish(&sha256, hash, 32, &written) == PSA_SUCCESS;
    psa_hash_abort(&sha256);
    return ok;
}

static bool download(const char *url, const esp_partition_t *partition, uint8_t hash[32])
{
    esp_http_client_config_t config = {
        .url = url,
        .timeout_ms = 10000,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .user_agent = "solidping-display",
    };
    esp_http_client_handle_t client = esp_http_client_init(&config);
    if (client == NULL) {
        return false;
    }
    bool ok = false;
    esp_ota_handle_t ota;
    if (esp_http_client_open(client, 0) == ESP_OK && esp_http_client_fetch_headers(client) >= 0 &&
        esp_http_client_get_status_code(client) == 200 &&
        esp_ota_begin(partition, OTA_WITH_SEQUENTIAL_WRITES, &ota) == ESP_OK) {
        ok = receive(client, ota, hash);
        if (ok) {
            ok = esp_ota_end(ota) == ESP_OK; // also checks that this is a firmware for this chip
        } else {
            esp_ota_abort(ota);
        }
    }
    esp_http_client_cleanup(client);
    return ok;
}

// Restarts on the new firmware. Returns only when it failed.
static void install(const release_t *release)
{
    const esp_partition_t *partition = esp_ota_get_next_update_partition(NULL);
    char url[256];
    snprintf(url, sizeof(url), CONFIG_DISPLAY_UPDATE_URL "/" CONFIG_DISPLAY_BOARD_ID "-%s.bin", release->version);
    ESP_LOGI(TAG, "downloading version %s", release->version);

    uint8_t hash[32];
    if (!download(url, partition, hash)) {
        ESP_LOGW(TAG, "the download failed");
        return;
    }
    char text[65];
    for (int i = 0; i < 32; i++) {
        sprintf(text + 2 * i, "%02x", hash[i]);
    }
    // The version inside the file must be the announced one, otherwise the display would install it again and again.
    esp_app_desc_t description;
    if (strcmp(text, release->sha256) != 0 || esp_ota_get_partition_description(partition, &description) != ESP_OK ||
        strncmp(description.version, release->version, sizeof(description.version)) != 0) {
        ESP_LOGE(TAG, "version %s refused: not the signed file", release->version);
        return;
    }
    if (esp_ota_set_boot_partition(partition) == ESP_OK) {
        count_try(release->version);
        ESP_LOGI(TAG, "restarting on version %s", release->version);
        esp_restart();
    }
}

static void give_up(void *arg)
{
    ESP_LOGE(TAG, "this version cannot look for updates, going back to the previous one");
    esp_ota_mark_app_invalid_rollback_and_reboot();
}

// Between two looks.
static void idle(void)
{
    health_tick();
    vTaskDelay(pdMS_TO_TICKS(1000));
}

// The first start of a new firmware: it is kept once it proved that it can be replaced. Not at once: one that crashes
// a little later, at every start, would never get to its next update.
static void confirm(void)
{
    static release_t release;
    while (esp_timer_get_time() < CONFIG_DISPLAY_UPDATE_KEEP_S * 1000000LL) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
    while (!is_online()) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
    while (!look(&release)) {
        vTaskDelay(pdMS_TO_TICKS(CONFIRM_RETRY_MS));
    }
    esp_timer_stop(s_deadline);
    s_on_trial = false;
    ESP_ERROR_CHECK(esp_ota_mark_app_valid_cancel_rollback());
    ESP_LOGI(TAG, "version %s works, it is kept", esp_app_get_description()->version);
}

static int chosen_seconds(void)
{
    state_lock();
    int every_h = state.update.every_h;
    state_unlock();
    return every_h * HOUR_S;
}

// Up to a quarter longer: many displays start at the same instant after a power cut.
// 0: the frequency chosen in the settings, read all along so that a new choice counts at once.
static void wait(int seconds)
{
    int64_t start = esp_timer_get_time();
    int extra = esp_random() % 1000;
    while (!s_requested) {
        int64_t least_s = seconds > 0 ? seconds : chosen_seconds();
        if (esp_timer_get_time() - start >= least_s * 1000000 + least_s * 250 * extra) {
            return;
        }
        idle();
    }
}

// Whoever asked for the update waits for it. Otherwise the display must not go away under someone's finger.
static bool may_look(void)
{
    state_lock();
    bool allowed = state.update.every_h != 0 && state.online;
    int unused_ms = state.signed_in ? UNUSED_MS : UNUSED_SETUP_MS;
    state_unlock();
    return s_requested || (allowed && screen_idle_ms() >= unused_ms);
}

static void run(void *arg)
{
    static release_t release;
    if (s_on_trial) {
        confirm();
    }
    wait(CONFIG_DISPLAY_UPDATE_DELAY_S);
    while (true) {
        while (!may_look()) {
            idle();
        }
        s_requested = false;
        bool answered = look(&release);
        step_t step = answered ? compare(&release) : STEP_NO_ANSWER;
        if (answered) {
            state_lock();
            strcpy(state.update.version, release.version);
            state.update.installing = step == STEP_RUNNING;
            state.update.percent = 0;
            state_show();
        }
        if (step == STEP_RUNNING) {
            install(&release);
            answered = false;
            step = STEP_REFUSED;
        }
        show_result(step);
        wait(answered ? 0 : RETRY_S);
    }
}

void update_init(void)
{
    esp_ota_img_states_t image;
    bool is_new = esp_ota_get_state_partition(esp_ota_get_running_partition(), &image) == ESP_OK &&
                  image == ESP_OTA_IMG_PENDING_VERIFY;
    bool possible = decode(CONFIG_DISPLAY_UPDATE_KEY, s_key, sizeof(s_key));
    state_lock();
    state.update.possible = possible;
    state.update.every_h = settings.manual_updates ? 0 : settings.update_every_h ?: DEFAULT_EVERY_H;
    state.update.alpha = settings.alpha;
    state.update.health = settings.health;
    state_unlock();
    if (!possible) {
        ESP_LOGW(TAG, "built without an update key: no updates");
        esp_ota_mark_app_valid_cancel_rollback();
        return;
    }
    if (is_new) {
        s_on_trial = true;
        // A timer, so that a new firmware whose tasks hang is given up too.
        const esp_timer_create_args_t args = {.callback = give_up, .name = "update"};
        ESP_ERROR_CHECK(esp_timer_create(&args, &s_deadline));
        ESP_ERROR_CHECK(esp_timer_start_once(s_deadline, CONFIG_DISPLAY_UPDATE_CONFIRM_S * 1000000LL));
    }
    // TLS runs on this task. The lowest priority: a download keeps a core busy, and everything else goes on.
    xTaskCreate(run, "update", 8192, NULL, 1, NULL);
}

void plat_update(void)
{
    if (!state.update.possible) {
        return;
    }
    state.update.step = STEP_RUNNING;
    s_requested = true;
}

void plat_set_update_frequency(int every_h)
{
    state.update.every_h = every_h;
    settings.manual_updates = every_h == 0;
    settings.update_every_h = every_h;
    settings_save();
}

void plat_set_test_versions(bool alpha, bool health)
{
    state.update.alpha = settings.alpha = alpha;
    state.update.health = settings.health = health;
    settings_save();
}
