#ifndef AGYMONITOR_TYPES_H
#define AGYMONITOR_TYPES_H

#include <windows.h>
#include <stdbool.h>
#include <time.h>

#define MAX_QUOTAS 16

#define DEFAULT_WEEKLY_WINDOW_SEC (7 * 24 * 3600)
#define DEFAULT_MIN_POLL_SEC 300        /* 5 minutes */
#define DEFAULT_MAX_POLL_SEC 1800       /* 30 minutes */
#define DEFAULT_AWAY_MIN_POLL_SEC 900   /* 15 minutes */
#define DEFAULT_IDLE_AWAY_SEC 180       /* 3 minutes */
#define DEFAULT_AGY_TIMEOUT_MS 20000    /* 20 seconds */
#define DEFAULT_SNOOZE_1_SEC 3600       /* 1 hour */
#define DEFAULT_SNOOZE_2_SEC (4 * 3600) /* 4 hours */
#define DEFAULT_FIVE_HOUR_WINDOW_SEC (5 * 3600)
#define DEFAULT_CHANGE_WINDOW_SEC 3600 /* 1 hour */
#define DEFAULT_STARTUP_POPUP_SEC 4

typedef enum {
    TRAY_MODE_CIRCLE = 0,
    TRAY_MODE_DELTA = 1
} TrayIconMode;

typedef struct {
    int min_poll_sec;
    int max_poll_sec;
    int away_min_poll_sec;
    int idle_away_sec;
    int agy_timeout_ms;
    int snooze_1_sec;
    int snooze_2_sec;
    int weekly_window_sec;
    int change_window_sec;

    TrayIconMode tray_icon_mode;
    bool tray_show_sign;
    char tray_track[32];
    bool tray_bg_transparent;
    COLORREF tray_bg_color;
    COLORREF tray_color_ok;
    COLORREF tray_color_warn;
    COLORREF tray_color_err;
    int startup_popup_sec;
} AppConfig;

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
    AppConfig cfg;

    UsageSnapshot current;
    UsageSnapshot previous;
    bool has_previous;

    bool has_change[MAX_QUOTAS];
    int change_pct[MAX_QUOTAS];
    int change_sec[MAX_QUOTAS];

    int next_interval_sec;
    time_t next_check_utc;
    bool check_in_progress;

    SnoozeEntry snoozes[MAX_QUOTAS];
    int snooze_count;

    bool pending_alert_popup;
    bool pending_error_popup;
    bool show_launch_popup;
    time_t launch_popup_close_utc;
    bool session_locked;

    IconState icon_state;
} AppState;

#endif /* AGYMONITOR_TYPES_H */
