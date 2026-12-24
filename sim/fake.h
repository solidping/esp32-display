#pragma once

#include "store.h"

extern store_t fake_store;

void fake_connected(void);  // signed in, nothing on the board
void fake_new_device(void); // nothing is set up
void fake_networks(void);
void fake_approval(void);

void add_incident(incident_kind_t kind, const char *name, const char *region, int minutes, bool acknowledged);
void add_check(check_status_t status, const char *name, const char *type, int minutes);
void add_database_incident(void);
void add_three_incidents(void);
void add_failing_checks(void);
void add_others(void);
void open_check_details(void);
