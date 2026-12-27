/*
 * consumer.c - Tüketici iş parçacığı.
 *
 * İki türü vardır:
 *   A>C1    yalnızca tüketir
 *   B>C3>A  aktarıcı: tükettiği öğeyi işleyip başka bir tampona ekler
 */
#include "common/logger.h"
#include "common/utils.h"
#include "monitor.h"
#include "worker.h"

/* Yalnızca tüketir: öğeyi al, period_ms boyunca "hesapla". */
static void consume_loop(Worker *w)
{
    long long value;
    while (!stop_requested()) {
        OpResult result = buffer_get(w->in, w, &value);
        if (result == OP_ABORTED)
            w->stats.aborted++;
        else if (result == OP_OK)
            sleep_ms(w->cfg->period_ms);
    }
}

/*
 * Normal aktarım: al, işle, ekle. Aynı anda en fazla bir kilit tutulur,
 * dolayısıyla kilitler arasında döngüsel bekleme oluşamaz.
 */
static void relay_loop(Worker *w)
{
    long long value;
    while (!stop_requested()) {
        OpResult result = buffer_get(w->in, w, &value);
        if (result == OP_ABORTED)
            w->stats.aborted++;
        if (result != OP_OK)
            continue;

        sleep_ms(w->cfg->period_ms);
        result = buffer_put(w->out, w, value);
        if (result == OP_ABORTED) {
            w->stats.aborted++;
            w->stats.dropped++;
            log_event("BIRAKILDI", w->cfg->name, "%lld (kilitlenmeden kurtulma)", value);
        } else if (result == OP_STOPPED) {
            w->stats.in_hand++;
        }
    }
}

/*
 * İç içe aktarım: iki tamponun kilidi birlikte tutulur. Kurban seçilen iş
 * parçacığı kilidini geri verir; öğe kaynak tamponda kaldığı için kaybolmaz,
 * kısa bir süre sonra yeniden denenir.
 */
static void nested_relay_loop(Worker *w)
{
    long long value;
    while (!stop_requested()) {
        OpResult result = buffer_transfer(w->in, w->out, w, &value);
        if (result == OP_OK) {
            sleep_ms(w->cfg->period_ms);
        } else if (result == OP_ABORTED) {
            w->stats.aborted++;
            worker_backoff(w);
        }
    }
}

void *consumer_main(void *arg)
{
    Worker *w = arg;
    if (w->out == NULL)
        consume_loop(w);
    else if (w->config->mode == MODE_NORMAL)
        relay_loop(w);
    else
        nested_relay_loop(w);
    monitor_finished(w->id);
    return NULL;
}
