#ifndef AGYMONITOR_LOGGER_H
#define AGYMONITOR_LOGGER_H

#include "types.h"

void ensure_logs_dir(const wchar_t *exe_dir, wchar_t *out_logs_dir, size_t out_cch);
void log_usage_snapshot(const wchar_t *exe_dir, const UsageSnapshot *snap);
void log_error_message(const wchar_t *exe_dir, const char *err_msg, const char *raw_output);
bool logger_get_quota_change(const wchar_t *exe_dir, const QuotaEntry *e,
                             time_t now_utc, int window_sec,
                             int *out_delta_pct, int *out_elapsed_sec);

#endif /* AGYMONITOR_LOGGER_H */
