#pragma once

#include <stdbool.h>
#include <stdint.h>

// Everything the interface shows. The network task writes it, the interface reads it, both under one lock
// (plat.h). Times are Unix seconds, 0 when there is none.

#ifdef ESP_PLATFORM
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "sdkconfig.h"
#define BIG EXT_RAM_BSS_ATTR // for the large variables: the internal memory is for the network and the screen
#ifdef CONFIG_SPIRAM
#define BIG_CAPS MALLOC_CAP_SPIRAM // the same, for heap_caps_malloc
#else
#define BIG_CAPS MALLOC_CAP_8BIT
#endif
#else
#define BIG
#endif

#ifdef UI_SMALL
#define LISTED_MAX 6 // rows asked from the server, of each list. There is no external memory.
#else
#define LISTED_MAX 50
#endif
#define NETWORKS_MAX 20
#define UID_SIZE 40
#define NAME_SIZE 200

typedef enum {
    KIND_DOWN,
    KIND_DEGRADED,
    KIND_SLO_BURN,
    KIND_CRITICAL, // the last three are declared by a person
    KIND_MAJOR,
    KIND_MINOR,
} incident_kind_t;

typedef struct {
    char uid[UID_SIZE];
    int number;
    incident_kind_t kind;
    char name[NAME_SIZE];
    char region[48];
    char reason[600];
    int failures;
    int64_t started;
    int64_t acknowledged;
    int64_t escalated;
} incident_t;

typedef enum {
    CHECK_DOWN,
    CHECK_DEGRADED,
    CHECK_VALIDATING,
    CHECK_WARNING,
    CHECK_NO_DATA,
    CHECK_UP,
    CHECK_STATUSES,
} check_status_t;

typedef struct {
    char uid[UID_SIZE];
    check_status_t status;
    char name[NAME_SIZE];
    char type[24];
    char place[48]; // what runs it: its agent, or its region when it has only one
    int64_t since;  // CHECK_NO_DATA: its last result, or its creation when it never had one
} check_t;

typedef struct {
    int incidents_total; // open ones. The list holds the first LISTED_MAX.
    int incidents_count;
    incident_t incidents[LISTED_MAX]; // not acknowledged first, then newest first
    int checks[CHECK_STATUSES];       // how many enabled checks have each status
    int failing_count;
    check_t failing[LISTED_MAX]; // down, then degraded
    int others_count;
    check_t others[LISTED_MAX]; // validating, warning
    int silent_count;
    check_t silent[LISTED_MAX]; // no data
} board_t;

typedef enum {
    DETAILS_LOADING,
    DETAILS_READY,
    DETAILS_FAILED,
    DETAILS_GONE, // the check was deleted
} details_state_t;

// The check whose page is open.
typedef struct {
    details_state_t state;
    check_t check;
    char message[600];
    char result[16];
    char target[NAME_SIZE];
    char regions[NAME_SIZE];
    char agent[48];        // the one agent that runs it, if it has one
    char agent_status[16]; // online, offline, revoked, deleted
    int64_t checked;
    int duration_ms; // below 0: unknown
    int period_s;
} check_details_t;

typedef enum {
    LINK_DOWN,    // no websocket: trying again
    LINK_LIVE,
    LINK_POLLING, // the server has live updates disabled
} link_t;

typedef enum {
    STEP_IDLE,
    STEP_RUNNING,
    STEP_DONE,
    STEP_REFUSED, // wrong password, not a SolidPing server, access refused
    STEP_NO_ANSWER,
} step_t;

typedef struct {
    char ssid[33];
    int8_t rssi;
    bool secured;
    bool supported; // false for the networks that need a user name
} network_t;

typedef struct {
    bool possible;    // false for a build that does not update itself
    int every_h;      // hours between two looks for a new version, 0: only when asked
    bool alpha;       // takes the versions being tested too
    bool health;      // sends health reports
    step_t step;      // STEP_DONE: this is the latest version. STEP_REFUSED: the new one could not be installed.
    bool installing;  // the display restarts at the end
    char version[32]; // the one that is or was being installed
    int percent;
} update_t;

typedef struct {
    unsigned version; // goes up with every change that can be seen

    // Wi-Fi
    char ssid[33]; // of the network in use, empty before the first setup
    bool online;
    int8_t rssi;
    char address[16];

    // Server
    char server[201];
    char server_version[32];
    bool signed_in;   // has an access token
    bool access_lost; // the server refused it
    char org_name[80];

    // Data
    link_t link;
    int64_t heard_ms; // uptime when the server was last heard
    bool loaded;      // board was filled at least once
    board_t board;
    check_details_t details;

    update_t update;

    // The last report of a problem. STEP_NO_ANSWER: it waits for the server. STEP_REFUSED: see report_status.
    step_t report;
    int report_status; // of the answer of the server, 0 without one

    // Setup, one step at a time
    step_t scan;
    int networks_count;
    network_t networks[NETWORKS_MAX];
    step_t join;
    step_t server_check;
    bool hotspot;          // the setup from a phone is open (UI_SMALL)
    char hotspot_name[33]; // empty until the phone can join it
    step_t approval; // STEP_RUNNING: the code is shown and waits
    char approval_code[16];
    char approval_url[200]; // to type
    char approval_link[300]; // for the QR code
} store_t;

typedef struct {
    bool sound;
    uint8_t volume;              // 10 to 100
    uint8_t brightness;          // 5 to 100
    uint8_t brightness_incident; // while an incident is open
    uint8_t language;            // language_t
    bool show_heard;             // the time since the server was last heard, on the overview
    bool flipped;                // the picture is upside down (UI_SMALL)
    // New fields go at the end: a display keeps what an older firmware saved.
} prefs_t;

#define PREFS_DEFAULT {.sound = true, .volume = 50, .brightness = 40, .brightness_incident = 100}
