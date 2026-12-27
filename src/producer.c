/*
 * producer.c - Üretici iş parçacığı.
 *
 * Her period_ms milisaniyede bir tamsayı üretir ve çıkış tamponuna ekler.
 * Tampon doluysa buffer_put içinde bekler.
 */
#include "common/logger.h"
#include "common/utils.h"
#include "monitor.h"
#include "worker.h"

/* Her üreticiye ayrı bir değer aralığı verilir; böylece sistemdeki bütün
 * tamsayılar benzersiz olur ve günlükten tek tek izlenebilir. */
#define VALUES_PER_PRODUCER 100000000LL

void *producer_main(void *arg)
{
    Worker *w = arg;
    long long next = (w->id + 1) * VALUES_PER_PRODUCER;

    while (sleep_ms(w->cfg->period_ms)) { /* üretim süresini simüle et */
        long long value = ++next;
        OpResult result = buffer_put(w->out, w, value);
        if (result == OP_ABORTED) {
            /* Kilitlenmeyi çözmek için bekleme iptal edildi: öğe bırakılır. */
            w->stats.aborted++;
            w->stats.dropped++;
            log_event("BIRAKILDI", w->cfg->name, "%lld (kilitlenmeden kurtulma)", value);
        } else if (result == OP_STOPPED) {
            w->stats.in_hand++;
        }
    }
    monitor_finished(w->id);
    return NULL;
}
