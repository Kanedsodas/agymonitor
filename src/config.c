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

    cfg->tray_icon_mode = TRAY_MODE_CIRCLE;
    cfg->tray_show_sign = true;
    snprintf(cfg->tray_track, sizeof(cfg->tray_track), "weekly");
    cfg->tray_bg_transparent = false;
    cfg->tray_bg_color = RGB(24, 24, 27);   /* #18181B */
    cfg->tray_color_ok = RGB(34, 197, 94);  /* #22C55E */
    cfg->tray_color_warn = RGB(245, 158, 11); /* #F59E0B */
    cfg->tray_color_err = RGB(239, 68, 68); /* #EF4444 */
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
            "weekly_window_sec=%d\n\n"
            "[tray]\n"
            "; icon_mode: circle | delta\n"
            "icon_mode=circle\n"
            "; show_sign: 1 to show +/- on delta, 0 to omit sign for larger digits\n"
            "show_sign=1\n"
            "; track: weekly | five_hour | all | or filter text (e.g. gemini weekly)\n"
            "track=weekly\n"
            "; bg_color: #RRGGBB or transparent\n"
            "bg_color=#18181B\n"
            "color_ok=#22C55E\n"
            "color_warn=#F59E0B\n"
            "color_err=#EF4444\n",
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

static void ensure_ini_key_w(const wchar_t *ini_path, const wchar_t *section,
                             const wchar_t *key, const wchar_t *default_val) {
    wchar_t buf[64];
    GetPrivateProfileStringW(section, key, L"__MISSING__", buf, ARRAYSIZE(buf), ini_path);
    if (wcscmp(buf, L"__MISSING__") == 0) {
        WritePrivateProfileStringW(section, key, default_val, ini_path);
    }
}

static void ensure_all_ini_keys(const wchar_t *ini_path, const AppConfig *def) {
    wchar_t num[32];
    _snwprintf(num, ARRAYSIZE(num), L"%d", def->min_poll_sec);
    ensure_ini_key_w(ini_path, L"polling", L"min_poll_sec", num);
    _snwprintf(num, ARRAYSIZE(num), L"%d", def->max_poll_sec);
    ensure_ini_key_w(ini_path, L"polling", L"max_poll_sec", num);
    _snwprintf(num, ARRAYSIZE(num), L"%d", def->away_min_poll_sec);
    ensure_ini_key_w(ini_path, L"polling", L"away_min_poll_sec", num);
    _snwprintf(num, ARRAYSIZE(num), L"%d", def->agy_timeout_ms);
    ensure_ini_key_w(ini_path, L"polling", L"agy_timeout_ms", num);

    _snwprintf(num, ARRAYSIZE(num), L"%d", def->idle_away_sec);
    ensure_ini_key_w(ini_path, L"presence", L"idle_away_sec", num);

    _snwprintf(num, ARRAYSIZE(num), L"%d", def->snooze_1_sec);
    ensure_ini_key_w(ini_path, L"snooze", L"snooze_1_sec", num);
    _snwprintf(num, ARRAYSIZE(num), L"%d", def->snooze_2_sec);
    ensure_ini_key_w(ini_path, L"snooze", L"snooze_2_sec", num);

    _snwprintf(num, ARRAYSIZE(num), L"%d", def->weekly_window_sec);
    ensure_ini_key_w(ini_path, L"quota", L"weekly_window_sec", num);

    ensure_ini_key_w(ini_path, L"tray", L"icon_mode", L"circle");
    ensure_ini_key_w(ini_path, L"tray", L"show_sign", L"1");
    ensure_ini_key_w(ini_path, L"tray", L"track", L"weekly");
    ensure_ini_key_w(ini_path, L"tray", L"bg_color", L"#18181B");
    ensure_ini_key_w(ini_path, L"tray", L"color_ok", L"#22C55E");
    ensure_ini_key_w(ini_path, L"tray", L"color_warn", L"#F59E0B");
    ensure_ini_key_w(ini_path, L"tray", L"color_err", L"#EF4444");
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

    ensure_all_ini_keys(ini_path, cfg);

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

    wchar_t wbuf[64];
    GetPrivateProfileStringW(L"tray", L"icon_mode", L"circle", wbuf, ARRAYSIZE(wbuf), ini_path);
    trim_w(wbuf);
    if (_wcsicmp(wbuf, L"delta") == 0) {
        cfg->tray_icon_mode = TRAY_MODE_DELTA;
    } else {
        cfg->tray_icon_mode = TRAY_MODE_CIRCLE;
    }

    cfg->tray_show_sign = (GetPrivateProfileIntW(L"tray", L"show_sign", 1, ini_path) != 0);

    GetPrivateProfileStringW(L"tray", L"track", L"weekly", wbuf, ARRAYSIZE(wbuf), ini_path);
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
