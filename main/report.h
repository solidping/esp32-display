#pragma once

// Sends the reports of a problem, in a task of its own: live updates go on. plat_report (plat.h) asks for one.
void report_init(void);

// Forgets the report that is not sent yet, on sign-out. The caller holds the lock of the state.
void report_drop(void);

// The server answers again: the report that waits can go.
void report_server_back(void);
