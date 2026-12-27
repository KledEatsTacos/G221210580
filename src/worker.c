/*
 * worker.c - Üretici ve tüketicinin ortak yardımcıları.
 */
#include "worker.h"
#include "common/utils.h"

#include <stdlib.h>

#define MAX_BACKOFF_MS 10

void worker_backoff(Worker *w)
{
    /* Rastgele süre, aynı iş parçacıklarının hemen yeniden aynı anda
     * çakışma olasılığını azaltır. */
    sleep_ms(1 + rand_r(&w->seed) % MAX_BACKOFF_MS);
}

void wait_stats_add(WaitStats *s, double seconds)
{
    s->count++;
    s->total += seconds;
    if (seconds > s->max)
        s->max = seconds;
}
