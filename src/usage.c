#include "usage.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <math.h>

static void safe_copy(char *dst, size_t dst_sz, const char *src, size_t len) {
    if (dst_sz == 0) return;
    size_t n = (len < dst_sz - 1) ? len : (dst_sz - 1);
    memcpy(dst, src, n);
    dst[n] = '\0';
}

static void trim_ws(char *s) {
    size_t len = strlen(s);
    while (len > 0 && (s[len - 1] == ' ' || s[len - 1] == '\t' ||
                       s[len - 1] == '\r' || s[len - 1] == '\n')) {
        s[--len] = '\0';
    }
    size_t start = 0;
    while (s[start] == ' ' || s[start] == '\t') {
        start++;
    }
    if (start > 0) {
        memmove(s, s + start, len - start + 1);
    }
}

static bool contains_icase(const char *haystack, const char *needle) {
    size_t nlen = strlen(needle);
    if (nlen == 0) return true;
    for (const char *p = haystack; *p; p++) {
        size_t i = 0;
        while (i < nlen && p[i] &&
               tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i])) {
            i++;
        }
        if (i == nlen) return true;
    }
    return false;
}

static bool parse_iso8601_utc(const char *iso, time_t *out_utc) {
    int y, m, d, H, M, S;
    /* Accept YYYY-MM-DDTHH:MM:SSZ or YYYY-MM-DDTHH:MM:SS.fffZ */
    if (sscanf(iso, "%4d-%2d-%2dT%2d:%2d:%2d", &y, &m, &d, &H, &M, &S) != 6) {
        return false;
    }
    if (y < 1970 || y > 2100 || m < 1 || m > 12 || d < 1 || d > 31 ||
        H < 0 || H > 23 || M < 0 || M > 59 || S < 0 || S > 60) {
        return false;
    }
    size_t len = strlen(iso);
    if (len < 20 || iso[len - 1] != 'Z') {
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
    if (res == (time_t)-1) {
        return false;
    }
    *out_utc = res;
    return true;
}

static bool parse_pct(const char *s, int *out_pct) {
    char *end = NULL;
    long val = strtol(s, &end, 10);
    if (end == s) return false;
    while (*end == ' ' || *end == '\t') end++;
    if (*end != '%') return false;
    end++;
    while (*end == ' ' || *end == '\t') end++;
    if (*end != '\0') return false;
    if (val < 0 || val > 100) return false;
    *out_pct = (int)val;
    return true;
}

bool parse_agy_usage(const char *output, time_t now_utc, const AppConfig *cfg, UsageSnapshot *out) {
    int weekly_window_sec = (cfg && cfg->weekly_window_sec > 0)
                                ? cfg->weekly_window_sec
                                : DEFAULT_WEEKLY_WINDOW_SEC;
    memset(out, 0, sizeof(*out));
    out->fetched_utc = now_utc;
    safe_copy(out->raw_output, sizeof(out->raw_output), output ? output : "",
              output ? strlen(output) : 0);

    if (!output || output[0] == '\0') {
        snprintf(out->error_msg, sizeof(out->error_msg),
                 "agy usage returned empty output.");
        return false;
    }

    const char *p = output;
    int line_no = 0;
    while (*p) {
        const char *eol = strchr(p, '\n');
        size_t line_len = eol ? (size_t)(eol - p) : strlen(p);
        line_no++;

        char line[512];
        if (line_len >= sizeof(line)) {
            snprintf(out->error_msg, sizeof(out->error_msg),
                     "Line %d exceeds maximum length (API format changed?).", line_no);
            return false;
        }
        safe_copy(line, sizeof(line), p, line_len);
        trim_ws(line);

        if (line[0] != '\0') {
            if (out->count >= MAX_QUOTAS) {
                snprintf(out->error_msg, sizeof(out->error_msg),
                         "Too many quota lines (>%d).", MAX_QUOTAS);
                return false;
            }

            /* Split by tab into 4 columns */
            char *cols[4] = {0};
            int col_idx = 0;
            char *cur = line;
            cols[col_idx++] = cur;
            for (char *q = cur; *q; q++) {
                if (*q == '\t') {
                    *q = '\0';
                    if (col_idx < 4) {
                        cols[col_idx++] = q + 1;
                    } else {
                        snprintf(out->error_msg, sizeof(out->error_msg),
                                 "Unexpected extra column on line %d (API format changed?).", line_no);
                        return false;
                    }
                }
            }
            if (col_idx != 4) {
                snprintf(out->error_msg, sizeof(out->error_msg),
                         "Expected 4 tab-separated columns on line %d, got %d.",
                         line_no, col_idx);
                return false;
            }

            for (int i = 0; i < 4; i++) trim_ws(cols[i]);

            QuotaEntry *e = &out->entries[out->count];
            safe_copy(e->model, sizeof(e->model), cols[0], strlen(cols[0]));
            safe_copy(e->limit_type, sizeof(e->limit_type), cols[1], strlen(cols[1]));
            safe_copy(e->reset_iso, sizeof(e->reset_iso), cols[3], strlen(cols[3]));

            if (e->model[0] == '\0' || e->limit_type[0] == '\0') {
                snprintf(out->error_msg, sizeof(out->error_msg),
                         "Empty model or limit type on line %d.", line_no);
                return false;
            }
            if (!parse_pct(cols[2], &e->remaining_pct)) {
                snprintf(out->error_msg, sizeof(out->error_msg),
                         "Invalid percentage '%s' on line %d.", cols[2], line_no);
                return false;
            }
            if (!parse_iso8601_utc(cols[3], &e->reset_utc)) {
                snprintf(out->error_msg, sizeof(out->error_msg),
                         "Invalid UTC timestamp '%s' on line %d.", cols[3], line_no);
                return false;
            }

            e->is_weekly = contains_icase(e->limit_type, "weekly");
            if (e->is_weekly) {
                if (e->reset_utc == 0) {
                    /* Epoch 0 (1970-01-01T00:00:00Z) means the quota window hasn't started yet */
                    e->baseline_pct = 100.0;
                    e->delta_pct = (double)e->remaining_pct - 100.0;
                    e->below_baseline = (e->remaining_pct < 100);
                } else {
                    double rem_sec = difftime(e->reset_utc, now_utc);
                    if (rem_sec < 0.0) rem_sec = 0.0;
                    if (rem_sec > (double)weekly_window_sec) rem_sec = (double)weekly_window_sec;
                    e->baseline_pct = (rem_sec / (double)weekly_window_sec) * 100.0;
                    e->delta_pct = (double)e->remaining_pct - e->baseline_pct;
                    e->below_baseline = ((double)e->remaining_pct < e->baseline_pct);
                }
            } else {
                e->baseline_pct = 0.0;
                e->delta_pct = 0.0;
                e->below_baseline = false;
            }

            out->count++;
        }

        if (!eol) break;
        p = eol + 1;
    }

    if (out->count == 0) {
        snprintf(out->error_msg, sizeof(out->error_msg),
                 "No quota rows parsed from agy usage output.");
        return false;
    }

    out->valid = true;
    return true;
}

void fetch_and_parse_usage(const AppConfig *cfg, UsageSnapshot *out) {
    int timeout_ms = (cfg && cfg->agy_timeout_ms > 0)
                         ? cfg->agy_timeout_ms
                         : DEFAULT_AGY_TIMEOUT_MS;
    memset(out, 0, sizeof(*out));
    time_t now_utc = time(NULL);
    out->fetched_utc = now_utc;

    SECURITY_ATTRIBUTES sa = {0};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE read_pipe = NULL, write_pipe = NULL;
    if (!CreatePipe(&read_pipe, &write_pipe, &sa, 0)) {
        snprintf(out->error_msg, sizeof(out->error_msg),
                 "Failed to create pipe (err=%lu).", GetLastError());
        return;
    }
    SetHandleInformation(read_pipe, HANDLE_FLAG_INHERIT, 0);

    HANDLE h_nul = CreateFileW(L"NUL", GENERIC_READ,
                               FILE_SHARE_READ | FILE_SHARE_WRITE,
                               &sa, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);

    HDESK hdesk = CreateDesktopW(L"AgyMonitorHiddenDesktop", NULL, NULL, 0, GENERIC_ALL, NULL);

    STARTUPINFOW si = {0};
    si.cb = sizeof(si);
    si.lpDesktop = hdesk ? L"AgyMonitorHiddenDesktop" : NULL;
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdOutput = write_pipe;
    si.hStdError = write_pipe;
    si.hStdInput = (h_nul != INVALID_HANDLE_VALUE) ? h_nul : NULL;

    PROCESS_INFORMATION pi = {0};
    wchar_t cmd[] = L"agy usage";

    BOOL ok = CreateProcessW(
        NULL,
        cmd,
        NULL,
        NULL,
        TRUE,
        CREATE_NO_WINDOW,
        NULL,
        NULL,
        &si,
        &pi
    );

    CloseHandle(write_pipe);
    if (h_nul != INVALID_HANDLE_VALUE) CloseHandle(h_nul);

    if (!ok) {
        DWORD err = GetLastError();
        CloseHandle(read_pipe);
        if (hdesk) CloseDesktop(hdesk);
        snprintf(out->error_msg, sizeof(out->error_msg),
                 "Failed to launch 'agy usage' (Win32 error %lu). Is agy in PATH?", err);
        return;
    }

    char buf[4096];
    size_t total = 0;
    DWORD bytes_read = 0;
    while (total < sizeof(buf) - 1) {
        if (!ReadFile(read_pipe, buf + total, (DWORD)(sizeof(buf) - 1 - total), &bytes_read, NULL) ||
            bytes_read == 0) {
            break;
        }
        total += bytes_read;
    }
    buf[total] = '\0';
    CloseHandle(read_pipe);

    DWORD wait_res = WaitForSingleObject(pi.hProcess, (DWORD)timeout_ms);
    if (wait_res == WAIT_TIMEOUT) {
        TerminateProcess(pi.hProcess, 1);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        if (hdesk) CloseDesktop(hdesk);
        safe_copy(out->raw_output, sizeof(out->raw_output), buf, total);
        snprintf(out->error_msg, sizeof(out->error_msg),
                 "'agy usage' timed out after %ds.", timeout_ms / 1000);
        return;
    }

    DWORD exit_code = 1;
    GetExitCodeProcess(pi.hProcess, &exit_code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    if (hdesk) CloseDesktop(hdesk);

    if (exit_code != 0) {
        safe_copy(out->raw_output, sizeof(out->raw_output), buf, total);
        snprintf(out->error_msg, sizeof(out->error_msg),
                 "'agy usage' exited with code %lu.", exit_code);
        return;
    }

    parse_agy_usage(buf, time(NULL), cfg, out);
}

int compute_next_interval_sec(const UsageSnapshot *cur, const UsageSnapshot *prev,
                              bool has_prev, bool user_present, const AppConfig *cfg) {
    int min_poll = (cfg && cfg->min_poll_sec > 0) ? cfg->min_poll_sec : DEFAULT_MIN_POLL_SEC;
    int max_poll = (cfg && cfg->max_poll_sec >= min_poll) ? cfg->max_poll_sec : DEFAULT_MAX_POLL_SEC;
    int away_min = (cfg && cfg->away_min_poll_sec >= min_poll) ? cfg->away_min_poll_sec : DEFAULT_AWAY_MIN_POLL_SEC;
    if (away_min > max_poll) away_min = max_poll;

    if (!cur || !cur->valid) {
        return min_poll;
    }

    double max_burn_per_hr = 0.0;
    if (has_prev && prev && prev->valid) {
        double elapsed_sec = difftime(cur->fetched_utc, prev->fetched_utc);
        if (elapsed_sec >= 60.0) {
            double elapsed_hr = elapsed_sec / 3600.0;
            for (int i = 0; i < cur->count; i++) {
                const QuotaEntry *c = &cur->entries[i];
                for (int j = 0; j < prev->count; j++) {
                    const QuotaEntry *p = &prev->entries[j];
                    if (strcmp(c->model, p->model) == 0 &&
                        strcmp(c->limit_type, p->limit_type) == 0 &&
                        strcmp(c->reset_iso, p->reset_iso) == 0) {
                        int drop = p->remaining_pct - c->remaining_pct;
                        if (drop > 0) {
                            double rate = (double)drop / elapsed_hr;
                            if (rate > max_burn_per_hr) {
                                max_burn_per_hr = rate;
                            }
                        }
                        break;
                    }
                }
            }
        }
    }

    /* Map burn rate (0 %/hr -> MAX_POLL_SEC, >= 8 %/hr -> MIN_POLL_SEC) */
    double t = max_burn_per_hr / 8.0;
    if (t > 1.0) t = 1.0;
    if (t < 0.0) t = 0.0;

    int interval = (int)(max_poll - t * (max_poll - min_poll));

    /* If user is away/idle, poll slower to save resources */
    if (!user_present && interval < away_min) {
        interval = away_min;
    }

    if (interval < min_poll) interval = min_poll;
    if (interval > max_poll) interval = max_poll;
    return interval;
}

static bool entry_matches_tray_track(const QuotaEntry *e, const char *track) {
    if (!track || track[0] == '\0' || _stricmp(track, "weekly") == 0) {
        return e->is_weekly;
    }
    if (_stricmp(track, "five_hour") == 0 || _stricmp(track, "5h") == 0) {
        return !e->is_weekly;
    }
    if (_stricmp(track, "all") == 0) {
        return true;
    }
    char combined[140];
    snprintf(combined, sizeof(combined), "%s %s", e->model, e->limit_type);

    /* Token-based AND matching so "gemini weekly" or "claude 5h" matches */
    char copy[64];
    safe_copy(copy, sizeof(copy), track, strlen(track));
    char *p = copy;
    bool any_token = false;
    while (*p) {
        while (*p == ' ' || *p == '\t') p++;
        if (*p == '\0') break;
        char *tok = p;
        while (*p && *p != ' ' && *p != '\t') p++;
        if (*p) *p++ = '\0';
        any_token = true;

        if (_stricmp(tok, "5h") == 0) {
            if (!contains_icase(combined, "five hour") && !contains_icase(combined, "5h")) {
                return false;
            }
        } else if (!contains_icase(combined, tok)) {
            return false;
        }
    }
    return any_token;
}

bool compute_tray_delta(const UsageSnapshot *snap, const AppConfig *cfg,
                        int *out_delta, bool *out_found) {
    if (out_delta) *out_delta = 0;
    if (out_found) *out_found = false;
    if (!snap || !snap->valid) return false;

    const char *track = (cfg && cfg->tray_track[0]) ? cfg->tray_track : "weekly";
    bool found = false;
    double min_delta = 0.0;

    for (int i = 0; i < snap->count; i++) {
        const QuotaEntry *e = &snap->entries[i];
        if (e->reset_utc == 0) continue; /* skip unstarted windows */
        if (!entry_matches_tray_track(e, track)) continue;

        double delta = 0.0;
        if (e->is_weekly) {
            delta = e->delta_pct;
        } else {
            double rem_sec = difftime(e->reset_utc, snap->fetched_utc);
            if (rem_sec < 0.0) rem_sec = 0.0;
            if (rem_sec > (double)DEFAULT_FIVE_HOUR_WINDOW_SEC) {
                rem_sec = (double)DEFAULT_FIVE_HOUR_WINDOW_SEC;
            }
            double baseline = (rem_sec / (double)DEFAULT_FIVE_HOUR_WINDOW_SEC) * 100.0;
            delta = (double)e->remaining_pct - baseline;
        }

        if (!found || delta < min_delta) {
            min_delta = delta;
            found = true;
        }
    }

    if (out_found) *out_found = found;
    if (found && out_delta) {
        *out_delta = (int)llround(min_delta);
    }
    return true;
}
