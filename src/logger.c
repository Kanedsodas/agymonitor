#include "logger.h"
#include <stdio.h>
#include <stdlib.h>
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

static bool parse_csv_utc(const char *iso, time_t *out_utc) {
    int y, m, d, H, M, S;
    if (sscanf(iso, "%4d-%2d-%2dT%2d:%2d:%2dZ", &y, &m, &d, &H, &M, &S) != 6) {
        return false;
    }
    struct tm t = {0};
    t.tm_year = y - 1900;
    t.tm_mon = m - 1;
    t.tm_mday = d;
    t.tm_hour = H;
    t.tm_min = M;
    t.tm_sec = S;
    time_t res = _mkgmtime(&t);
    if (res == (time_t)-1) return false;
    *out_utc = res;
    return true;
}

bool logger_get_quota_change(const wchar_t *exe_dir, const QuotaEntry *e,
                             time_t now_utc, int window_sec,
                             int *out_delta_pct, int *out_elapsed_sec) {
    if (!exe_dir || !e || window_sec <= 0) return false;

    wchar_t logs_dir[MAX_PATH];
    ensure_logs_dir(exe_dir, logs_dir, MAX_PATH);

    char m_tok[64], l_tok[64], r_tok[32];
    sanitize_token(e->model, m_tok, sizeof(m_tok));
    sanitize_token(e->limit_type, l_tok, sizeof(l_tok));
    sanitize_token(e->reset_iso, r_tok, sizeof(r_tok));

    char fname_utf8[200];
    snprintf(fname_utf8, sizeof(fname_utf8), "%s__%s__%s.csv", r_tok, m_tok, l_tok);
    wchar_t fname_w[200];
    MultiByteToWideChar(CP_UTF8, 0, fname_utf8, -1, fname_w, 200);

    wchar_t full_path[MAX_PATH];
    _snwprintf(full_path, MAX_PATH, L"%s\\%s", logs_dir, fname_w);
    full_path[MAX_PATH - 1] = L'\0';

    FILE *f = _wfopen(full_path, L"rb");
    if (!f) return false;

    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return false;
    }
    long fsize = ftell(f);
    if (fsize <= 0) {
        fclose(f);
        return false;
    }

    long offset = (fsize > 16384) ? (fsize - 16384) : 0;
    fseek(f, offset, SEEK_SET);
    size_t to_read = (size_t)(fsize - offset);
    char *buf = (char *)malloc(to_read + 1);
    if (!buf) {
        fclose(f);
        return false;
    }
    size_t nread = fread(buf, 1, to_read, f);
    buf[nread] = '\0';
    fclose(f);

    time_t target_utc = now_utc - window_sec;
    bool has_before = false;
    time_t best_before_ts = 0;
    int best_before_pct = 0;

    bool has_oldest = false;
    time_t oldest_ts = 0;
    int oldest_pct = 0;

    char *p = buf;
    if (offset > 0) {
        /* Skip partial first line when seeking into middle of file */
        char *nl = strchr(p, '\n');
        p = nl ? (nl + 1) : (buf + nread);
    }

    while (*p) {
        char *nl = strchr(p, '\n');
        if (nl) *nl = '\0';

        /* Format: timestamp_utc,timestamp_local,"model","limit_type",remaining_pct,... */
        char *c1 = strchr(p, ',');
        if (c1) {
            *c1 = '\0';
            time_t ts = 0;
            if (parse_csv_utc(p, &ts)) {
                /* Find 4th comma (after "limit_type") */
                char *q = c1 + 1;
                int commas = 1;
                while (*q && commas < 4) {
                    if (*q == ',') commas++;
                    q++;
                }
                if (commas == 4 && isdigit((unsigned char)*q)) {
                    int pct = atoi(q);
                    if (!has_oldest || ts < oldest_ts) {
                        has_oldest = true;
                        oldest_ts = ts;
                        oldest_pct = pct;
                    }
                    if (ts <= target_utc && (!has_before || ts > best_before_ts)) {
                        has_before = true;
                        best_before_ts = ts;
                        best_before_pct = pct;
                    }
                }
            }
        }

        if (!nl) break;
        p = nl + 1;
    }

    free(buf);

    time_t ref_ts = 0;
    int ref_pct = 0;
    if (has_before) {
        ref_ts = best_before_ts;
        ref_pct = best_before_pct;
    } else if (has_oldest && (now_utc - oldest_ts) >= 60) {
        ref_ts = oldest_ts;
        ref_pct = oldest_pct;
    } else {
        return false;
    }

    if (out_delta_pct) *out_delta_pct = e->remaining_pct - ref_pct;
    if (out_elapsed_sec) *out_elapsed_sec = (int)(now_utc - ref_ts);
    return true;
}
