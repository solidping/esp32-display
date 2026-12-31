#include "status.h"

#include "cJSON.h"
#include "esp_heap_caps.h"
#include "esp_system.h"
#include "plat.h"
#include "screen.h"
#include "state.h"

char *status_json(void)
{
    static const char *const LINKS[] = {"down", "live", "polling"};
    static const char *const RESULTS[] = {
        [STEP_IDLE] = "", [STEP_RUNNING] = "looking", [STEP_DONE] = "latest version", [STEP_REFUSED] = "not installed",
        [STEP_NO_ANSWER] = "no answer",
    };
    static const char *const REPORTS[] = {
        [STEP_IDLE] = "", [STEP_RUNNING] = "sending", [STEP_DONE] = "sent", [STEP_REFUSED] = "refused",
        [STEP_NO_ANSWER] = "waiting",
    };
    cJSON *status = cJSON_CreateObject();
    cJSON_AddStringToObject(status, "name", plat_name());
    cJSON_AddStringToObject(status, "version", plat_version());
    cJSON_AddNumberToObject(status, "uptimeS", plat_uptime_ms() / 1000);
    cJSON_AddNumberToObject(status, "time", plat_time());
    cJSON_AddNumberToObject(status, "resetReason", esp_reset_reason());
    cJSON_AddNumberToObject(status, "freeInternal", heap_caps_get_free_size(MALLOC_CAP_INTERNAL));
    cJSON_AddNumberToObject(status, "lowestInternal", heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL));
    cJSON_AddNumberToObject(status, "freeExternal", heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    cJSON_AddNumberToObject(status, "frame", screen_frame());
    state_lock();
    cJSON_AddStringToObject(status, "network", state.ssid);
    cJSON_AddBoolToObject(status, "online", state.online);
    cJSON_AddNumberToObject(status, "rssi", state.rssi);
    cJSON_AddStringToObject(status, "address", state.address);
    cJSON_AddStringToObject(status, "server", state.server);
    cJSON_AddStringToObject(status, "serverVersion", state.server_version);
    cJSON_AddBoolToObject(status, "signedIn", state.signed_in);
    cJSON_AddBoolToObject(status, "accessLost", state.access_lost);
    cJSON_AddStringToObject(status, "approvalCode", state.approval == STEP_RUNNING ? state.approval_code : "");
    cJSON_AddStringToObject(status, "organization", state.org_name);
    cJSON_AddStringToObject(status, "link", LINKS[state.link]);
    cJSON_AddStringToObject(status, "report", REPORTS[state.report]);
    cJSON_AddNumberToObject(status, "heardMsAgo", plat_uptime_ms() - state.heard_ms);
    cJSON_AddNumberToObject(status, "openIncidents", state.board.incidents_total);
    cJSON_AddNumberToObject(status, "failingChecks", state.board.checks[CHECK_DOWN] + state.board.checks[CHECK_DEGRADED]);
    cJSON_AddBoolToObject(status, "updating", state.update.installing);
    cJSON_AddNumberToObject(status, "updateEveryHours", state.update.every_h);
    cJSON_AddBoolToObject(status, "testVersions", state.update.alpha);
    cJSON_AddBoolToObject(status, "healthReports", state.update.health);
    cJSON_AddStringToObject(status, "updateResult", RESULTS[state.update.step]);
    cJSON_AddNumberToObject(status, "updatePercent", state.update.percent);
    state_unlock();
    char *text = cJSON_PrintUnformatted(status);
    cJSON_Delete(status);
    return text;
}
