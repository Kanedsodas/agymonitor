#include "config.h"
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

static int clamp_int(int v, int lo, int hi) {
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static bool parse_hex_color(const wchar_t *s, COLORREF *out) {
    if (!s) return false;
    if (s[0] == L'#') s++;
    if (wcslen(s) != 6) return false;
    wchar_t *end = NULL;
    unsigned long rgb = wcstoul(s, &end, 16);
    if (!end || *end != L'\0') return false;
    BYTE r = (BYTE)((rgb >> 16) & 0xFF);
    BYTE g = (BYTE)((rgb >> 8) & 0xFF);
    BYTE b = (BYTE)(rgb & 0xFF);
    *out = RGB(r, g, b);
    return true;
}

static void trim_w(wchar_t *s) {
    size_t len = wcslen(s);
    while (len > 0 && (s[len - 1] == L' ' || s[len - 1] == L'\t')) {
        s[--len] = L'\0';
    }
    size_t start = 0;
    while (s[start] == L' ' || s[start] == L'\t') start++;
    if (start > 0) memmove(s, s + start, (len - start + 1) * sizeof(wchar_t));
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
    cfg->change_window_sec = DEFAULT_CHANGE_WINDOW_SEC;

    cfg->tray_icon_mode = TRAY_MODE_CIRCLE;
    cfg->tray_show_sign = true;
    snprintf(cfg->tray_track, sizeof(cfg->tray_track), "gemini weekly");
    cfg->tray_bg_transparent = false;
    cfg->tray_bg_color = RGB(24, 24, 27);   /* #18181B */
    cfg->tray_color_ok = RGB(34, 197, 94);  /* #22C55E */
    cfg->tray_color_warn = RGB(245, 158, 11); /* #F59E0B */
    cfg->tray_color_err = RGB(239, 68, 68); /* #EF4444 */
    cfg->startup_popup_sec = DEFAULT_STARTUP_POPUP_SEC;
}

static void write_ini_with_comments(const wchar_t *ini_path, const AppConfig *cfg) {
    FILE *f = _wfopen(ini_path, L"w");
    if (!f) return;

    char bg_str[16];
    if (cfg->tray_bg_transparent) {
        snprintf(bg_str, sizeof(bg_str), "transparent");
    } else {
        snprintf(bg_str, sizeof(bg_str), "#%02X%02X%02X",
                 GetRValue(cfg->tray_bg_color),
                 GetGValue(cfg->tray_bg_color),
                 GetBValue(cfg->tray_bg_color));
    }

    fprintf(f,
            "; Agy Quota Monitor configuration\n"
            "; Edits are picked up automatically on the next check (or via Check Now).\n\n"
            "[polling]\n"
            "; Fastest check interval in seconds (10-86400, default: 300 = 5m)\n"
            "min_poll_sec=%d\n"
            "; Slowest check interval in seconds (min_poll_sec-86400, default: 1800 = 30m)\n"
            "max_poll_sec=%d\n"
            "; Minimum check interval in seconds when idle/locked (default: 900 = 15m)\n"
            "away_min_poll_sec=%d\n"
            "; Timeout for 'agy usage' command in milliseconds (1000-120000, default: 20000)\n"
            "agy_timeout_ms=%d\n\n"
            "[presence]\n"
            "; Seconds without mouse/keyboard input before considered away (5-86400, default: 180 = 3m)\n"
            "idle_away_sec=%d\n\n"
            "[snooze]\n"
            "; First snooze button duration in seconds (60-604800, default: 3600 = 1h)\n"
            "snooze_1_sec=%d\n"
            "; Second snooze button duration in seconds (60-604800, default: 14400 = 4h)\n"
            "snooze_2_sec=%d\n\n"
            "[quota]\n"
            "; Weekly quota window length in seconds (3600-2678400, default: 604800 = 7d)\n"
            "weekly_window_sec=%d\n"
            "; Lookback window in seconds for change indicator in status popup (60-604800, default: 3600 = 1h)\n"
            "change_window_sec=%d\n\n"
            "[tray]\n"
            "; Icon style: circle (colored dot) | delta (numeric delta vs baseline)\n"
            "icon_mode=%s\n"
            "; Delta sign: 1 (show +/-) | 0 (omit sign for larger 2-digit numbers)\n"
            "show_sign=%d\n"
            "; Which quota(s) to show in delta mode: weekly | five_hour | all | or filter text (default: gemini weekly)\n"
            "track=%s\n"
            "; Delta icon background: #RRGGBB hex | transparent\n"
            "bg_color=%s\n"
            "; Delta icon text colors (#RRGGBB hex)\n"
            "color_ok=#%02X%02X%02X\n"
            "color_warn=#%02X%02X%02X\n"
            "color_err=#%02X%02X%02X\n"
            "; Brief non-activating status popup on launch in seconds (0 to disable, 0-30, default: 4)\n"
            "startup_popup_sec=%d\n",
            cfg->min_poll_sec,
            cfg->max_poll_sec,
            cfg->away_min_poll_sec,
            cfg->agy_timeout_ms,
            cfg->idle_away_sec,
            cfg->snooze_1_sec,
            cfg->snooze_2_sec,
            cfg->weekly_window_sec,
            cfg->change_window_sec,
            (cfg->tray_icon_mode == TRAY_MODE_DELTA) ? "delta" : "circle",
            cfg->tray_show_sign ? 1 : 0,
            cfg->tray_track,
            bg_str,
            GetRValue(cfg->tray_color_ok), GetGValue(cfg->tray_color_ok), GetBValue(cfg->tray_color_ok),
            GetRValue(cfg->tray_color_warn), GetGValue(cfg->tray_color_warn), GetBValue(cfg->tray_color_warn),
            GetRValue(cfg->tray_color_err), GetGValue(cfg->tray_color_err), GetBValue(cfg->tray_color_err),
            cfg->startup_popup_sec);
    fclose(f);
}

static bool has_missing_ini_key(const wchar_t *ini_path, const wchar_t *section, const wchar_t *key) {
    wchar_t buf[64];
    GetPrivateProfileStringW(section, key, L"__MISSING__", buf, ARRAYSIZE(buf), ini_path);
    return wcscmp(buf, L"__MISSING__") == 0;
}

static bool any_ini_key_missing(const wchar_t *ini_path) {
    return has_missing_ini_key(ini_path, L"polling", L"min_poll_sec") ||
           has_missing_ini_key(ini_path, L"polling", L"max_poll_sec") ||
           has_missing_ini_key(ini_path, L"polling", L"away_min_poll_sec") ||
           has_missing_ini_key(ini_path, L"polling", L"agy_timeout_ms") ||
           has_missing_ini_key(ini_path, L"presence", L"idle_away_sec") ||
           has_missing_ini_key(ini_path, L"snooze", L"snooze_1_sec") ||
           has_missing_ini_key(ini_path, L"snooze", L"snooze_2_sec") ||
           has_missing_ini_key(ini_path, L"quota", L"weekly_window_sec") ||
           has_missing_ini_key(ini_path, L"quota", L"change_window_sec") ||
           has_missing_ini_key(ini_path, L"tray", L"icon_mode") ||
           has_missing_ini_key(ini_path, L"tray", L"show_sign") ||
           has_missing_ini_key(ini_path, L"tray", L"track") ||
           has_missing_ini_key(ini_path, L"tray", L"bg_color") ||
           has_missing_ini_key(ini_path, L"tray", L"color_ok") ||
           has_missing_ini_key(ini_path, L"tray", L"color_warn") ||
           has_missing_ini_key(ini_path, L"tray", L"color_err") ||
           has_missing_ini_key(ini_path, L"tray", L"startup_popup_sec");
}

void config_load_or_create(const wchar_t *exe_dir, AppConfig *cfg) {
    config_set_defaults(cfg);

    wchar_t ini_path[MAX_PATH];
    _snwprintf(ini_path, MAX_PATH, L"%s\\agymonitor.ini", exe_dir);
    ini_path[MAX_PATH - 1] = L'\0';

    if (GetFileAttributesW(ini_path) == INVALID_FILE_ATTRIBUTES) {
        write_ini_with_comments(ini_path, cfg);
        return;
    }

    bool rewrite_needed = any_ini_key_missing(ini_path);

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
    cfg->change_window_sec = clamp_int(
        (int)GetPrivateProfileIntW(L"quota", L"change_window_sec", DEFAULT_CHANGE_WINDOW_SEC, ini_path),
        60, 7 * 86400);

    wchar_t wbuf[64];
    GetPrivateProfileStringW(L"tray", L"icon_mode", L"circle", wbuf, ARRAYSIZE(wbuf), ini_path);
    trim_w(wbuf);
    if (_wcsicmp(wbuf, L"delta") == 0) {
        cfg->tray_icon_mode = TRAY_MODE_DELTA;
    } else {
        cfg->tray_icon_mode = TRAY_MODE_CIRCLE;
    }

    cfg->tray_show_sign = (GetPrivateProfileIntW(L"tray", L"show_sign", 1, ini_path) != 0);

    GetPrivateProfileStringW(L"tray", L"track", L"gemini weekly", wbuf, ARRAYSIZE(wbuf), ini_path);
    trim_w(wbuf);
    if (wbuf[0] != L'\0') {
        WideCharToMultiByte(CP_UTF8, 0, wbuf, -1, cfg->tray_track, sizeof(cfg->tray_track), NULL, NULL);
    }

    GetPrivateProfileStringW(L"tray", L"bg_color", L"#18181B", wbuf, ARRAYSIZE(wbuf), ini_path);
    trim_w(wbuf);
    if (_wcsicmp(wbuf, L"transparent") == 0) {
        cfg->tray_bg_transparent = true;
    } else {
        cfg->tray_bg_transparent = false;
        parse_hex_color(wbuf, &cfg->tray_bg_color);
    }

    GetPrivateProfileStringW(L"tray", L"color_ok", L"#22C55E", wbuf, ARRAYSIZE(wbuf), ini_path);
    trim_w(wbuf);
    parse_hex_color(wbuf, &cfg->tray_color_ok);

    GetPrivateProfileStringW(L"tray", L"color_warn", L"#F59E0B", wbuf, ARRAYSIZE(wbuf), ini_path);
    trim_w(wbuf);
    parse_hex_color(wbuf, &cfg->tray_color_warn);

    GetPrivateProfileStringW(L"tray", L"color_err", L"#EF4444", wbuf, ARRAYSIZE(wbuf), ini_path);
    trim_w(wbuf);
    parse_hex_color(wbuf, &cfg->tray_color_err);

    cfg->startup_popup_sec = clamp_int(
        (int)GetPrivateProfileIntW(L"tray", L"startup_popup_sec", DEFAULT_STARTUP_POPUP_SEC, ini_path),
        0, 30);

    if (rewrite_needed) {
        write_ini_with_comments(ini_path, cfg);
    }
}

void config_save_tray_mode(const wchar_t *exe_dir, TrayIconMode mode) {
    AppConfig tmp;
    config_load_or_create(exe_dir, &tmp);

    wchar_t ini_path[MAX_PATH];
    _snwprintf(ini_path, MAX_PATH, L"%s\\agymonitor.ini", exe_dir);
    ini_path[MAX_PATH - 1] = L'\0';

    WritePrivateProfileStringW(L"tray", L"icon_mode",
                               mode == TRAY_MODE_DELTA ? L"delta" : L"circle",
                               ini_path);
}

void config_open_file(const wchar_t *exe_dir) {
    AppConfig tmp;
    config_load_or_create(exe_dir, &tmp);

    wchar_t ini_path[MAX_PATH];
    _snwprintf(ini_path, MAX_PATH, L"%s\\agymonitor.ini", exe_dir);
    ini_path[MAX_PATH - 1] = L'\0';
    ShellExecuteW(NULL, L"open", ini_path, NULL, NULL, SW_SHOWNORMAL);
}
