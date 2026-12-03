#include "config.h"
#include <shellapi.h>
#include <stdio.h>

static int clamp_int(int v, int lo, int hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

void config_set_defaults(AppConfig *cfg) {
    cfg->min_poll_sec = DEFAULT_MIN_POLL_SEC;
    cfg->max_poll_sec = DEFAULT_MAX_POLL_SEC;
    cfg->away_min_poll_sec = DEFAULT_AWAY_MIN_POLL_SEC;
    cfg->idle_away_sec = DEFAULT_IDLE_AWAY_SEC;
    cfg->agy_timeout_ms = DEFAULT_AGY_TIMEOUT_MS;
    cfg->snooze_1_sec = DEFAULT_SNOOZE_1_SEC;
    cfg->snooze_2_sec = DEFAULT_SNOOZE_2_SEC;
    cfg->weekly_window_sec = DEFAULT_WEEKLY_WINDOW_SEC;
}

static void write_default_ini(const wchar_t *ini_path, const AppConfig *cfg) {
    FILE *f = _wfopen(ini_path, L"w");
    if (!f) return;
    fprintf(f,
            "; Agy Quota Monitor configuration\n"
            "; Edits are picked up automatically on the next check (or via Check Now).\n\n"
            "[polling]\n"
            "min_poll_sec=%d\n"
            "max_poll_sec=%d\n"
            "away_min_poll_sec=%d\n"
            "agy_timeout_ms=%d\n\n"
            "[presence]\n"
            "idle_away_sec=%d\n\n"
            "[snooze]\n"
            "snooze_1_sec=%d\n"
            "snooze_2_sec=%d\n\n"
            "[quota]\n"
            "weekly_window_sec=%d\n",
            cfg->min_poll_sec,
            cfg->max_poll_sec,
            cfg->away_min_poll_sec,
            cfg->agy_timeout_ms,
            cfg->idle_away_sec,
            cfg->snooze_1_sec,
            cfg->snooze_2_sec,
            cfg->weekly_window_sec);
    fclose(f);
}

void config_load_or_create(const wchar_t *exe_dir, AppConfig *cfg) {
    config_set_defaults(cfg);

    wchar_t ini_path[MAX_PATH];
    _snwprintf(ini_path, MAX_PATH, L"%s\\agymonitor.ini", exe_dir);
    ini_path[MAX_PATH - 1] = L'\0';

    if (GetFileAttributesW(ini_path) == INVALID_FILE_ATTRIBUTES) {
        write_default_ini(ini_path, cfg);
        return;
    }

    cfg->min_poll_sec = clamp_int(
        (int)GetPrivateProfileIntW(L"polling", L"min_poll_sec", DEFAULT_MIN_POLL_SEC, ini_path),
        10, 86400);
    cfg->max_poll_sec = clamp_int(
        (int)GetPrivateProfileIntW(L"polling", L"max_poll_sec", DEFAULT_MAX_POLL_SEC, ini_path),
        cfg->min_poll_sec, 86400);
    cfg->away_min_poll_sec = clamp_int(
        (int)GetPrivateProfileIntW(L"polling", L"away_min_poll_sec", DEFAULT_AWAY_MIN_POLL_SEC, ini_path),
        cfg->min_poll_sec, 86400);
    cfg->agy_timeout_ms = clamp_int(
        (int)GetPrivateProfileIntW(L"polling", L"agy_timeout_ms", DEFAULT_AGY_TIMEOUT_MS, ini_path),
        1000, 120000);

    cfg->idle_away_sec = clamp_int(
        (int)GetPrivateProfileIntW(L"presence", L"idle_away_sec", DEFAULT_IDLE_AWAY_SEC, ini_path),
        5, 86400);

    cfg->snooze_1_sec = clamp_int(
        (int)GetPrivateProfileIntW(L"snooze", L"snooze_1_sec", DEFAULT_SNOOZE_1_SEC, ini_path),
        60, 7 * 86400);
    cfg->snooze_2_sec = clamp_int(
        (int)GetPrivateProfileIntW(L"snooze", L"snooze_2_sec", DEFAULT_SNOOZE_2_SEC, ini_path),
        60, 7 * 86400);

    cfg->weekly_window_sec = clamp_int(
        (int)GetPrivateProfileIntW(L"quota", L"weekly_window_sec", DEFAULT_WEEKLY_WINDOW_SEC, ini_path),
        3600, 31 * 86400);
}

void config_open_file(const wchar_t *exe_dir) {
    AppConfig tmp;
    config_load_or_create(exe_dir, &tmp);

    wchar_t ini_path[MAX_PATH];
    _snwprintf(ini_path, MAX_PATH, L"%s\\agymonitor.ini", exe_dir);
    ini_path[MAX_PATH - 1] = L'\0';
    ShellExecuteW(NULL, L"open", ini_path, NULL, NULL, SW_SHOWNORMAL);
}
