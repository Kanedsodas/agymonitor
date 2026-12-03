#ifndef AGYMONITOR_TYPES_H
#define AGYMONITOR_TYPES_H

#include <windows.h>
#include <stdbool.h>
#include <time.h>

#define MAX_QUOTAS 16
#define WEEKLY_WINDOW_SEC (7 * 24 * 3600)
#define MIN_POLL_SEC 300   /* 5 minutes */
#define MAX_POLL_SEC 1800  /* 30 minutes */
#define IDLE_AWAY_MS 180000 /* 3 minutes */

typedef enum {
    ICON_STATE_OK = 0,
    ICON_STATE_WARN = 1,
    ICON_STATE_ERROR = 2
} IconState;

typedef struct {
    char model[64];
    char limit_type[64];
    int remaining_pct;
    char reset_iso[32];
    time_t reset_utc;
    bool is_weekly;
    double baseline_pct;
    double delta_pct;
    bool below_baseline;
} QuotaEntry;

typedef struct {
    time_t fetched_utc;
    int count;
    QuotaEntry entries[MAX_QUOTAS];
    bool valid;
    char error_msg[512];
    char raw_output[2048];
} UsageSnapshot;

typedef struct {
    char key[130]; /* "model|limit_type" */
    time_t snooze_until_utc;
    time_t snooze_reset_utc;
} SnoozeEntry;

typedef struct {
    wchar_t exe_dir[MAX_PATH];
    wchar_t exe_path[MAX_PATH];

    UsageSnapshot current;
    UsageSnapshot previous;
    bool has_previous;

    int next_interval_sec;
    time_t next_check_utc;
    bool check_in_progress;

    SnoozeEntry snoozes[MAX_QUOTAS];
    int snooze_count;

    bool pending_alert_popup;
    bool pending_error_popup;
    bool session_locked;

    IconState icon_state;
} AppState;

#endif /* AGYMONITOR_TYPES_H */
