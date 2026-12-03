#include "logger.h"
#include <stdio.h>
#include <string.h>
#include <ctype.h>

void ensure_logs_dir(const wchar_t *exe_dir, wchar_t *out_logs_dir, size_t out_cch) {
    _snwprintf(out_logs_dir, out_cch, L"%s\\logs", exe_dir);
    out_logs_dir[out_cch - 1] = L'\0';
    CreateDirectoryW(out_logs_dir, NULL);
}

static void sanitize_token(const char *src, char *dst, size_t dst_sz) {
    size_t j = 0;
    for (size_t i = 0; src[i] && j + 1 < dst_sz; i++) {
        unsigned char c = (unsigned char)src[i];
        if (isalnum(c) || c == '-' || c == '_') {
            dst[j++] = (char)tolower(c);
        } else if (c == ' ' || c == '\t') {
            if (j > 0 && dst[j - 1] != '_') {
                dst[j++] = '_';
            }
        }
    }
    while (j > 0 && dst[j - 1] == '_') j--;
    dst[j] = '\0';
}

static void format_utc_iso(time_t t, char *buf, size_t sz) {
    struct tm tm_utc;
    if (gmtime_s(&tm_utc, &t) == 0) {
        strftime(buf, sz, "%Y-%m-%dT%H:%M:%SZ", &tm_utc);
    } else {
        snprintf(buf, sz, "unknown");
    }
}

static void format_local_iso(time_t t, char *buf, size_t sz) {
    struct tm tm_loc;
    if (localtime_s(&tm_loc, &t) == 0) {
        strftime(buf, sz, "%Y-%m-%d %H:%M:%S", &tm_loc);
    } else {
        snprintf(buf, sz, "unknown");
    }
}

void log_usage_snapshot(const wchar_t *exe_dir, const UsageSnapshot *snap) {
    if (!snap || !snap->valid) return;

    wchar_t logs_dir[MAX_PATH];
    ensure_logs_dir(exe_dir, logs_dir, MAX_PATH);

    char ts_utc[32], ts_local[32];
    format_utc_iso(snap->fetched_utc, ts_utc, sizeof(ts_utc));
    format_local_iso(snap->fetched_utc, ts_local, sizeof(ts_local));

    for (int i = 0; i < snap->count; i++) {
        const QuotaEntry *e = &snap->entries[i];

        char m_tok[64], l_tok[64], r_tok[32];
        sanitize_token(e->model, m_tok, sizeof(m_tok));
        sanitize_token(e->limit_type, l_tok, sizeof(l_tok));
        sanitize_token(e->reset_iso, r_tok, sizeof(r_tok));

        char fname_utf8[200];
        snprintf(fname_utf8, sizeof(fname_utf8), "%s__%s__%s.csv",
                 r_tok, m_tok, l_tok);

        wchar_t fname_w[200];
        MultiByteToWideChar(CP_UTF8, 0, fname_utf8, -1, fname_w, 200);

        wchar_t full_path[MAX_PATH];
        _snwprintf(full_path, MAX_PATH, L"%s\\%s", logs_dir, fname_w);
        full_path[MAX_PATH - 1] = L'\0';

        BOOL exists = (GetFileAttributesW(full_path) != INVALID_FILE_ATTRIBUTES);
        FILE *f = _wfopen(full_path, L"a");
        if (!f) continue;

        if (!exists) {
            fprintf(f, "timestamp_utc,timestamp_local,model,limit_type,remaining_pct,baseline_pct,delta_pct,reset_utc\n");
        }
        if (e->is_weekly) {
            fprintf(f, "%s,%s,\"%s\",\"%s\",%d,%.2f,%.2f,%s\n",
                    ts_utc, ts_local, e->model, e->limit_type,
                    e->remaining_pct, e->baseline_pct, e->delta_pct, e->reset_iso);
        } else {
            fprintf(f, "%s,%s,\"%s\",\"%s\",%d,,,%s\n",
                    ts_utc, ts_local, e->model, e->limit_type,
                    e->remaining_pct, e->reset_iso);
        }
        fclose(f);
    }
}

void log_error_message(const wchar_t *exe_dir, const char *err_msg, const char *raw_output) {
    wchar_t logs_dir[MAX_PATH];
    ensure_logs_dir(exe_dir, logs_dir, MAX_PATH);

    wchar_t err_path[MAX_PATH];
    _snwprintf(err_path, MAX_PATH, L"%s\\errors.log", logs_dir);
    err_path[MAX_PATH - 1] = L'\0';

    FILE *f = _wfopen(err_path, L"a");
    if (!f) return;

    char ts_local[32];
    format_local_iso(time(NULL), ts_local, sizeof(ts_local));
    fprintf(f, "[%s] ERROR: %s\n", ts_local, err_msg ? err_msg : "(null)");
    if (raw_output && raw_output[0] != '\0') {
        fprintf(f, "  RAW OUTPUT:\n%s\n", raw_output);
    }
    fprintf(f, "----------------------------------------\n");
    fclose(f);
}
