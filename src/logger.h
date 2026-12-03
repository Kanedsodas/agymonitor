#ifndef AGYMONITOR_LOGGER_H
#define AGYMONITOR_LOGGER_H

#include "types.h"

void ensure_logs_dir(const wchar_t *exe_dir, wchar_t *out_logs_dir, size_t out_cch);
void log_usage_snapshot(const wchar_t *exe_dir, const UsageSnapshot *snap);
void log_error_message(const wchar_t *exe_dir, const char *err_msg, const char *raw_output);

#endif /* AGYMONITOR_LOGGER_H */
