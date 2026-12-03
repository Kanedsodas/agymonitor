#include "../src/usage.h"
#include <stdio.h>
#include <assert.h>
#include <math.h>
#include <string.h>

int main(int argc, char **argv) {
    if (argc > 1 && strcmp(argv[1], "--live") == 0) {
        AppConfig live_cfg = {
            .agy_timeout_ms = DEFAULT_AGY_TIMEOUT_MS,
            .weekly_window_sec = DEFAULT_WEEKLY_WINDOW_SEC
        };
        UsageSnapshot live;
        fetch_and_parse_usage(&live_cfg, &live);
        if (!live.valid) {
            fprintf(stderr, "Live test failed: %s\n", live.error_msg);
            return 1;
        }
        printf("Live test passed (%d quotas parsed on hidden desktop)!\n", live.count);
        return 0;
    }
    /* 1. Valid output test */
    const char *sample =
        "Gemini Models\tWeekly Limit Remaining\t87%\t2026-12-08T12:33:44Z\n"
        "Gemini Models\tFive Hour Limit Remaining\t93%\t2026-12-03T05:49:21Z\n"
        "Claude and GPT models\tWeekly Limit Remaining\t39%\t2026-12-04T08:45:48Z\n"
        "Claude and GPT models\tFive Hour Limit Remaining\t99%\t2026-12-03T03:12:59Z\n";

    /* Set now_utc = 2026-12-05T00:00:00Z -> Gemini has ~3.52d left (~50.3% baseline),
       Claude/GPT has negative time left -> 0% baseline */
    struct tm t = {0};
    t.tm_year = 2026 - 1900;
    t.tm_mon = 12 - 1;
    t.tm_mday = 5;
    time_t now = _mkgmtime(&t);

    AppConfig cfg = {
        .min_poll_sec = DEFAULT_MIN_POLL_SEC,
        .max_poll_sec = DEFAULT_MAX_POLL_SEC,
        .away_min_poll_sec = DEFAULT_AWAY_MIN_POLL_SEC,
        .idle_away_sec = DEFAULT_IDLE_AWAY_SEC,
        .agy_timeout_ms = DEFAULT_AGY_TIMEOUT_MS,
        .snooze_1_sec = DEFAULT_SNOOZE_1_SEC,
        .snooze_2_sec = DEFAULT_SNOOZE_2_SEC,
        .weekly_window_sec = DEFAULT_WEEKLY_WINDOW_SEC
    };

    UsageSnapshot snap;
    assert(parse_agy_usage(sample, now, &cfg, &snap));
    assert(snap.valid);
    assert(snap.count == 4);
    assert(snap.entries[0].is_weekly == true);
    assert(snap.entries[0].remaining_pct == 87);
    assert(snap.entries[0].below_baseline == false);
    assert(fabs(snap.entries[0].baseline_pct - 50.33) < 0.1);
    assert(snap.entries[1].is_weekly == false);

    /* 2. Exactly 3.5 days before reset -> 50% baseline, 49% remaining -> below_baseline */
    struct tm t2 = {0};
    t2.tm_year = 2026 - 1900;
    t2.tm_mon = 12 - 1;
    t2.tm_mday = 1;
    t2.tm_hour = 12;
    time_t now2 = _mkgmtime(&t2);
    const char *half_sample = "Claude and GPT models\tWeekly Limit Remaining\t49%\t2026-12-05T00:00:00Z\n";
    assert(parse_agy_usage(half_sample, now2, &cfg, &snap));
    assert(fabs(snap.entries[0].baseline_pct - 50.0) < 0.01);
    assert(snap.entries[0].below_baseline == true);

    /* 2b. Unstarted window (1970-01-01T00:00:00Z) at 100% -> valid, not below baseline */
    const char *epoch_sample =
        "Gemini Models\tWeekly Limit Remaining\t85%\t2026-12-08T06:07:05Z\n"
        "Claude and GPT models\tWeekly Limit Remaining\t100%\t1970-01-01T00:00:00Z\n"
        "Claude and GPT models\tFive Hour Limit Remaining\t100%\t1970-01-01T00:00:00Z\n";
    assert(parse_agy_usage(epoch_sample, now, &cfg, &snap));
    assert(snap.count == 3);
    assert(snap.entries[1].reset_utc == 0);
    assert(snap.entries[1].below_baseline == false);
    assert(fabs(snap.entries[1].baseline_pct - 100.0) < 0.01);

    /* 3. Changed API format -> must fail with descriptive error */
    UsageSnapshot bad;
    assert(!parse_agy_usage("New API JSON: {\"quota\": 50}", now, &cfg, &bad));
    assert(!bad.valid);
    assert(bad.error_msg[0] != '\0');

    assert(!parse_agy_usage("", now, &cfg, &bad));
    assert(!bad.valid);

    /* 4. Adaptive interval */
    UsageSnapshot prev = snap;
    prev.fetched_utc = now2 - 1800; /* 30 min earlier */
    prev.entries[0].remaining_pct = 53; /* dropped 4% in 0.5h = 8%/hr -> min_poll_sec */
    assert(compute_next_interval_sec(&snap, &prev, true, true, &cfg) == cfg.min_poll_sec);
    assert(compute_next_interval_sec(&snap, &snap, true, true, &cfg) == cfg.max_poll_sec);
    assert(compute_next_interval_sec(&snap, &prev, true, false, &cfg) >= cfg.away_min_poll_sec);

    /* 5. Tray delta calculation (weekly, five_hour, all, unstarted skip, filter) */
    const char *tray_sample =
        "Gemini Models\tWeekly Limit Remaining\t85%\t2026-12-08T12:00:00Z\n"
        "Gemini Models\tFive Hour Limit Remaining\t40%\t2026-12-05T02:30:00Z\n"
        "Claude and GPT models\tWeekly Limit Remaining\t100%\t1970-01-01T00:00:00Z\n";
    /* At now = 2026-12-05T00:00:00Z:
       - Gemini Weekly: 3.5d left -> 50% baseline -> +35% delta
       - Gemini 5h: 2.5h left -> 50% baseline -> -10% delta
       - Claude Weekly: unstarted (skipped!) */
    assert(parse_agy_usage(tray_sample, now, &cfg, &snap));

    int tdelta = 0;
    bool tfound = false;
    snprintf(cfg.tray_track, sizeof(cfg.tray_track), "weekly");
    assert(compute_tray_delta(&snap, &cfg, &tdelta, &tfound));
    assert(tfound && tdelta == 35);

    snprintf(cfg.tray_track, sizeof(cfg.tray_track), "five_hour");
    assert(compute_tray_delta(&snap, &cfg, &tdelta, &tfound));
    assert(tfound && tdelta == -10);

    snprintf(cfg.tray_track, sizeof(cfg.tray_track), "all");
    assert(compute_tray_delta(&snap, &cfg, &tdelta, &tfound));
    assert(tfound && tdelta == -10);

    snprintf(cfg.tray_track, sizeof(cfg.tray_track), "claude");
    assert(compute_tray_delta(&snap, &cfg, &tdelta, &tfound));
    assert(!tfound); /* only Claude entry is unstarted */

    snprintf(cfg.tray_track, sizeof(cfg.tray_track), "gemini weekly");
    assert(compute_tray_delta(&snap, &cfg, &tdelta, &tfound));
    assert(tfound && tdelta == 35);

    snprintf(cfg.tray_track, sizeof(cfg.tray_track), "gemini 5h");
    assert(compute_tray_delta(&snap, &cfg, &tdelta, &tfound));
    assert(tfound && tdelta == -10);

    printf("All parser, baseline, and scheduler tests passed!\n");
    return 0;
}
