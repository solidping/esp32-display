// Made-up data for the simulators.
#include "fake.h"

#include <stdio.h>
#include <string.h>

#include "plat.h"
#include "text.h"

#define MIN 60

store_t fake_store;

const store_t *plat_store(void) { return &fake_store; }
const char *plat_version(void) { return "1.0.0"; }
const char *plat_name(void) { return "solidping-display-fnk0104-a71c"; }
int plat_free_memory(void) { return 5347737; }

void add_incident(incident_kind_t kind, const char *name, const char *region, int minutes, bool acknowledged)
{
    board_t *board = &fake_store.board;
    incident_t *incident = &board->incidents[board->incidents_count];
    int number = 42 - board->incidents_count;
    *incident = (incident_t){.number = number, .kind = kind, .started = plat_time() - minutes * MIN - 20};
    snprintf(incident->uid, UID_SIZE, "i%d", number);
    text_clean(incident->name, NAME_SIZE, name);
    snprintf(incident->region, sizeof(incident->region), "%s", region);
    incident->acknowledged = acknowledged ? plat_time() - (minutes - 4) * MIN : 0;
    board->incidents_total = ++board->incidents_count;
}

void add_check(check_status_t status, const char *name, const char *type, int minutes)
{
    board_t *board = &fake_store.board;
    bool failing = status <= CHECK_DEGRADED;
    bool silent = status == CHECK_NO_DATA;
    int *count = failing ? &board->failing_count : silent ? &board->silent_count : &board->others_count;
    check_t *check = &(failing ? board->failing : silent ? board->silent : board->others)[(*count)++];
    *check = (check_t){.status = status, .since = plat_time() - minutes * MIN - 20};
    snprintf(check->uid, UID_SIZE, "c%d-%d", failing ? 1 : silent ? 2 : 0, *count);
    snprintf(check->name, NAME_SIZE, "%s", name);
    snprintf(check->type, sizeof(check->type), "%s", type);
    board->checks[status]++;
}

void add_database_incident(void)
{
    add_incident(KIND_DOWN, "Paris - Base de données", "Paris", 12, false);
    incident_t *incident = &fake_store.board.incidents[fake_store.board.incidents_count - 1];
    strcpy(incident->reason, "connect tcp 10.0.4.12:5432: connection refused after 3 attempts");
    incident->failures = 7;
}

void add_three_incidents(void)
{
    add_database_incident();
    add_incident(KIND_SLO_BURN, "api.acme.com /search", "", 47, false);
    add_incident(KIND_DEGRADED, "Checkout API", "Kansas City", 185, true);
}

void add_failing_checks(void)
{
    add_check(CHECK_DOWN, "api.acme.com /health", "http", 12);
    add_check(CHECK_DEGRADED, "Checkout API", "browser", 185);
}

void add_others(void)
{
    add_check(CHECK_VALIDATING, "shop.acme.com", "http", 1);
    add_check(CHECK_WARNING, "Certificate of acme.com", "ssl", 1500);
    add_check(CHECK_WARNING, "backup.acme.com disk", "ssh", 330);
    add_check(CHECK_NO_DATA, "Nightly backup", "heartbeat", 640);
}

void open_check_details(void)
{
    check_details_t *details = &fake_store.details;
    *details = (check_details_t){
        .state = DETAILS_READY,
        .check = fake_store.board.failing[0],
        .message = "expected status 200, got 503 Service Unavailable",
        .result = "Down",
        .target = "https://api.acme.com/health",
        .regions = "Paris, Kansas City",
        .checked = plat_time() - 70,
        .duration_ms = 5240,
        .period_s = 60,
    };
}

void fake_connected(void)
{
    fake_store = (store_t){
        .version = 1,
        .ssid = "acme-office",
        .online = true,
        .rssi = -52,
        .address = "192.168.1.42",
        .update = {.possible = true, .automatic = true},
        .server = "https://solidping.io",
        .server_version = "0.70.0",
        .signed_in = true,
        .org_name = "acme",
        .link = LINK_LIVE,
        .heard_ms = plat_uptime_ms(),
        .loaded = true,
    };
}

void fake_new_device(void)
{
    fake_store = (store_t){.version = fake_store.version + 1, .server = "https://solidping.io"};
}

void fake_networks(void)
{
    static const network_t networks[] = {
        {"acme-office", -52, true, true}, {"acme-guest", -58, false, true},      {"acme-home", -67, true, true},
        {"acme-corp", -71, true, false},  {"DIRECT-42-Printer", -79, true, true}, {"Bakery", -86, true, true},
    };
    memcpy(fake_store.networks, networks, sizeof(networks));
    fake_store.networks_count = 6;
    fake_store.scan = STEP_DONE;
}

void fake_approval(void)
{
    fake_store.approval = STEP_RUNNING;
    strcpy(fake_store.approval_code, "K7QF-2MXP");
    strcpy(fake_store.approval_url, "solidping.io/d/device");
    strcpy(fake_store.approval_link, "https://solidping.io/d/device?user_code=K7QF-2MXP");
}
