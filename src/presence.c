#include "presence.h"
#include <stdio.h>
#include <string.h>

bool is_user_present(const AppState *state) {
    if (state->session_locked) {
        return false;
    }
    LASTINPUTINFO lii = {0};
    lii.cbSize = sizeof(lii);
    if (!GetLastInputInfo(&lii)) {
        return true;
    }
    DWORD idle_ms = GetTickCount() - lii.dwTime;
    DWORD threshold_ms = (DWORD)(state->cfg.idle_away_sec > 0 ? state->cfg.idle_away_sec : DEFAULT_IDLE_AWAY_SEC) * 1000u;
    return idle_ms < threshold_ms;
}

static void make_quota_key(const QuotaEntry *e, char *buf, size_t sz) {
    snprintf(buf, sz, "%s|%s", e->model, e->limit_type);
}

bool is_quota_snoozed(const AppState *state, const QuotaEntry *e, time_t now_utc) {
    char key[130];
    make_quota_key(e, key, sizeof(key));

    for (int i = 0; i < state->snooze_count; i++) {
        if (strcmp(state->snoozes[i].key, key) == 0) {
            /* If the quota window reset since we snoozed, snooze expires */
            if (state->snoozes[i].snooze_reset_utc != 0 &&
                e->reset_utc != state->snoozes[i].snooze_reset_utc) {
                return false;
            }
            if (now_utc < state->snoozes[i].snooze_until_utc) {
                return true;
            }
            return false;
        }
    }
    return false;
}

static void set_quota_snooze(AppState *state, const QuotaEntry *e, time_t until_utc) {
    char key[130];
    make_quota_key(e, key, sizeof(key));

    for (int i = 0; i < state->snooze_count; i++) {
        if (strcmp(state->snoozes[i].key, key) == 0) {
            state->snoozes[i].snooze_until_utc = until_utc;
            state->snoozes[i].snooze_reset_utc = e->reset_utc;
            return;
        }
    }
    if (state->snooze_count < MAX_QUOTAS) {
        SnoozeEntry *s = &state->snoozes[state->snooze_count++];
        snprintf(s->key, sizeof(s->key), "%s", key);
        s->snooze_until_utc = until_utc;
        s->snooze_reset_utc = e->reset_utc;
    }
}

void snooze_below_baseline_quotas(AppState *state, int duration_sec, bool until_reset) {
    if (!state->current.valid) return;
    time_t now_utc = time(NULL);
    for (int i = 0; i < state->current.count; i++) {
        const QuotaEntry *e = &state->current.entries[i];
        if (e->is_weekly && e->below_baseline) {
            time_t until = until_reset ? e->reset_utc : (now_utc + duration_sec);
            if (until > e->reset_utc && e->reset_utc > now_utc) {
                until = e->reset_utc;
            }
            set_quota_snooze(state, e, until);
        }
    }
    state->pending_alert_popup = false;
}

void clear_all_snoozes(AppState *state) {
    state->snooze_count = 0;
}

bool has_unsnoozed_alert(const AppState *state, time_t now_utc) {
    if (!state->current.valid) return false;
    for (int i = 0; i < state->current.count; i++) {
        const QuotaEntry *e = &state->current.entries[i];
        if (e->is_weekly && e->below_baseline && !is_quota_snoozed(state, e, now_utc)) {
            return true;
        }
    }
    return false;
}
