#ifndef AGYMONITOR_PRESENCE_H
#define AGYMONITOR_PRESENCE_H

#include "types.h"

bool is_user_present(const AppState *state);
bool is_quota_snoozed(const AppState *state, const QuotaEntry *e, time_t now_utc);
void snooze_below_baseline_quotas(AppState *state, int duration_sec, bool until_reset);
void clear_all_snoozes(AppState *state);
bool has_unsnoozed_alert(const AppState *state, time_t now_utc);

#endif /* AGYMONITOR_PRESENCE_H */
