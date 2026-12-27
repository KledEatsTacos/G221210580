/*
 * sync.c - İzlenen kilitlerin gerçekleştirimi.
 *
 * Neden süreli beklemeler (timedlock/timedwait)?
 * Kilitlenen bir iş parçacığı pthread_mutex_lock içinde sonsuza dek kalır ve
 * dışarıdan uyandırılamaz. Bekleme kısa dilimlere bölündüğünde iş parçacığı
 * düzenli olarak "süre doldu mu?" ve "kurban seçildim mi?" sorularını
 * denetleyebilir. Kilit dilim dolmadan boşalırsa iş parçacığı hemen uyanır;
 * yani dilim uzunluğu normal çalışmaya gecikme eklemez.
 */
#include "sync.h"
#include "common/logger.h"
#include "common/utils.h"

#include <errno.h>

#define LOCK_SLICE_MS 20
#define COND_SLICE_MS 50

OpResult sync_lock(Worker *w, Buffer *b)
{
    const char *who = w->cfg->name;
    int rc = pthread_mutex_trylock(&b->mutex);

    if (rc == EBUSY) {
        /* Kilit başkasında: bekleme isteğini tabloya yaz, sonra bekle. */
        double start = now_sec();
        OpResult result = OP_OK;
        monitor_wait_lock(w->id, b->index);
        log_event("BEKLEME", who, "R_%s kilidini bekliyor (kilit meşgul)", b->name);

        while (true) {
            struct timespec until = deadline_after_ms(CLOCK_REALTIME, LOCK_SLICE_MS);
            rc = pthread_mutex_timedlock(&b->mutex, &until);
            if (rc != ETIMEDOUT)
                break;
            if (stop_requested())
                result = OP_STOPPED;
            else if (monitor_abort_requested(w->id))
                result = OP_ABORTED;
            if (result != OP_OK)
                break;
        }
        wait_stats_add(&w->stats.lock_wait, now_sec() - start);

        if (result != OP_OK) {
            monitor_cancel_wait(w->id);
            log_event("VAZGECME", who, "R_%s kilidini beklemekten vazgeçti (%s)", b->name,
                      result == OP_ABORTED ? "kurban seçildi" : "süre doldu");
            return result;
        }
    }
    check_rc(rc, "pthread_mutex_lock");

    monitor_acquired(w->id, b->index);
    w->stats.lock_acquired++;
    log_event("KILIT-AL", who, "R_%s kilidini aldı", b->name);
    return OP_OK;
}

void sync_unlock(Worker *w, Buffer *b)
{
    /* Kayıt ve günlük, kilit gerçekten bırakılmadan ÖNCE güncellenir; aksi
     * hâlde yeni sahibin kaydının üzerine yazılabilirdi. */
    log_event("KILIT-BRK", w->cfg->name, "R_%s kilidini bıraktı", b->name);
    monitor_released(w->id, b->index, b->count);
    check_rc(pthread_mutex_unlock(&b->mutex), "pthread_mutex_unlock");
}

OpResult sync_wait(Worker *w, Buffer *b, ThreadState kind)
{
    const bool for_space = kind == THREAD_WAIT_SPACE;
    const char *who = w->cfg->name;
    pthread_cond_t *cond = for_space ? &b->not_full : &b->not_empty;

    log_event("BEKLEME", who, for_space ? "%s dolu (%d/%d), yer açılmasını bekliyor"
                                        : "%s boş (%d/%d), veri gelmesini bekliyor",
              b->name, b->count, b->capacity);
    log_event("KILIT-BRK", who, "R_%s kilidini bıraktı (koşul beklemesi)", b->name);
    monitor_wait_buffer(w->id, b->index, kind, b->count);

    double start = now_sec();
    OpResult result = OP_OK;
    /* Koşul döngüde denetlenir: sahte uyanmalara ve başka bir iş
     * parçacığının öğeyi/yeri önce kapmasına karşı koruma sağlar. */
    while (for_space ? buffer_is_full(b) : buffer_is_empty(b)) {
        if (stop_requested())
            result = OP_STOPPED;
        else if (monitor_abort_requested(w->id))
            result = OP_ABORTED;
        if (result != OP_OK)
            break;
        struct timespec until = deadline_after_ms(CLOCK_MONOTONIC, COND_SLICE_MS);
        int rc = pthread_cond_timedwait(cond, &b->mutex, &until);
        if (rc != ETIMEDOUT)
            check_rc(rc, "pthread_cond_timedwait");
    }

    monitor_acquired(w->id, b->index);
    wait_stats_add(for_space ? &w->stats.space_wait : &w->stats.data_wait, now_sec() - start);
    w->stats.lock_acquired++;
    log_event("KILIT-AL", who, "R_%s kilidini aldı (uyandı)", b->name);
    return result;
}
