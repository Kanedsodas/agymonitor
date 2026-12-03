#ifndef AGYMONITOR_USAGE_H
#define AGYMONITOR_USAGE_H

#include "types.h"

bool parse_agy_usage(const char *output, time_t now_utc, const AppConfig *cfg, UsageSnapshot *out);
void fetch_and_parse_usage(const AppConfig *cfg, UsageSnapshot *out);
int compute_next_interval_sec(const UsageSnapshot *cur, const UsageSnapshot *prev,
                              bool has_prev, bool user_present, const AppConfig *cfg);
bool compute_tray_delta(const UsageSnapshot *snap, const AppConfig *cfg,
                        int *out_delta, bool *out_found);

#endif /* AGYMONITOR_USAGE_H */
