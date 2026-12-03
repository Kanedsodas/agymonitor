#include "../src/usage.h"
#include <stdio.h>
#include <assert.h>
#include <math.h>
#include <string.h>

int main(void) {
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

    UsageSnapshot snap;
    assert(parse_agy_usage(sample, now, &snap));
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
    assert(parse_agy_usage(half_sample, now2, &snap));
    assert(fabs(snap.entries[0].baseline_pct - 50.0) < 0.01);
    assert(snap.entries[0].below_baseline == true);

    /* 3. Changed API format -> must fail with descriptive error */
    UsageSnapshot bad;
    assert(!parse_agy_usage("New API JSON: {\"quota\": 50}", now, &bad));
    assert(!bad.valid);
    assert(bad.error_msg[0] != '\0');

    assert(!parse_agy_usage("", now, &bad));
    assert(!bad.valid);

    /* 4. Adaptive interval */
    UsageSnapshot prev = snap;
    prev.fetched_utc = now2 - 1800; /* 30 min earlier */
    prev.entries[0].remaining_pct = 53; /* dropped 4% in 0.5h = 8%/hr -> MIN_POLL_SEC */
    assert(compute_next_interval_sec(&snap, &prev, true, true) == MIN_POLL_SEC);
    assert(compute_next_interval_sec(&snap, &snap, true, true) == MAX_POLL_SEC);
    assert(compute_next_interval_sec(&snap, &prev, true, false) >= 900);

    printf("All parser, baseline, and scheduler tests passed!\n");
    return 0;
}
