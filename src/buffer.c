/*
 * buffer.c - Sınırlı tamponun gerçekleştirimi.
 */
#include "buffer.h"
#include "common/logger.h"
#include "common/utils.h"
#include "sync.h"

#include <stdlib.h>
#include <string.h>

void buffer_init(Buffer *b, const BufferConfig *cfg, int index)
{
    memset(b, 0, sizeof *b);
    memcpy(b->name, cfg->name, NAME_LEN);
    b->index = index;
    b->capacity = cfg->capacity;
    b->items = xcalloc((size_t)cfg->capacity, sizeof *b->items);

    check_rc(pthread_mutex_init(&b->mutex, NULL), "pthread_mutex_init");
    /* Süreli koşul beklemeleri sistem saati değişikliklerinden etkilenmesin
     * diye monotonik saat kullanılır. */
    pthread_condattr_t attr;
    check_rc(pthread_condattr_init(&attr), "pthread_condattr_init");
    check_rc(pthread_condattr_setclock(&attr, CLOCK_MONOTONIC), "pthread_condattr_setclock");
    check_rc(pthread_cond_init(&b->not_full, &attr), "pthread_cond_init");
    check_rc(pthread_cond_init(&b->not_empty, &attr), "pthread_cond_init");
    pthread_condattr_destroy(&attr);
}

void buffer_destroy(Buffer *b)
{
    pthread_mutex_destroy(&b->mutex);
    pthread_cond_destroy(&b->not_full);
    pthread_cond_destroy(&b->not_empty);
    free(b->items);
    b->items = NULL;
}

bool buffer_is_full(const Buffer *b)
{
    return b->count == b->capacity;
}

bool buffer_is_empty(const Buffer *b)
{
    return b->count == 0;
}

/* --- Kritik bölge içi işlemler: çağıran b->mutex'i tutuyor olmalıdır. --- */

static void insert_item(Buffer *b, long long value)
{
    int tail = (b->head + b->count) % b->capacity;
    b->items[tail].value = value;
    b->items[tail].enqueued_at = now_sec();
    b->count++;
    b->pushes++;
    b->pushed_sum += value;
    if (b->count > b->max_count)
        b->max_count = b->count;
}

static long long remove_item(Buffer *b)
{
    Item item = b->items[b->head];
    b->head = (b->head + 1) % b->capacity;
    b->count--;
    b->pops++;
    b->popped_sum += item.value;
    b->residence_total += now_sec() - item.enqueued_at;
    return item.value;
}

static void log_put(const Worker *w, const Buffer *b, long long value)
{
    log_event("URETIM", w->cfg->name, "%s <- %lld (%d/%d)", b->name, value, b->count, b->capacity);
}

static void log_get(const Worker *w, const Buffer *b, long long value)
{
    log_event("TUKETIM", w->cfg->name, "%s -> %lld (%d/%d)", b->name, value, b->count, b->capacity);
}

/* --- Dışarıya açık işlemler --- */

OpResult buffer_put(Buffer *b, Worker *w, long long value)
{
    OpResult result = sync_lock(w, b);
    if (result != OP_OK)
        return result;

    if (buffer_is_full(b))
        result = sync_wait(w, b, THREAD_WAIT_SPACE);
    if (result == OP_OK) {
        insert_item(b, value);
        w->stats.produced++;
        log_put(w, b, value);
        pthread_cond_signal(&b->not_empty);
    }
    sync_unlock(w, b);
    return result;
}

OpResult buffer_get(Buffer *b, Worker *w, long long *value)
{
    OpResult result = sync_lock(w, b);
    if (result != OP_OK)
        return result;

    if (buffer_is_empty(b))
        result = sync_wait(w, b, THREAD_WAIT_DATA);
    if (result == OP_OK) {
        *value = remove_item(b);
        w->stats.consumed++;
        log_get(w, b, *value);
        pthread_cond_signal(&b->not_full);
    }
    sync_unlock(w, b);
    return result;
}

OpResult buffer_transfer(Buffer *src, Buffer *dst, Worker *w, long long *value)
{
    /* Sabit sırada küçük indisli tampon hep önce kilitlenir; böylece
     * döngüsel bekleme oluşamaz. İç içe kipte ise sıra aktarım yönüne
     * bağlıdır: A->B ve B->A aktarıcıları zıt sıra kullanır. */
    Buffer *first = src, *second = dst;
    if (w->config->mode == MODE_ORDERED && dst->index < src->index) {
        first = dst;
        second = src;
    }

    while (true) {
        OpResult result = sync_lock(w, first);
        if (result != OP_OK)
            return result;
        /* Tut-ve-bekle penceresini genişletir (deneyde kilitlenmeyi tetikler). */
        sleep_ms(w->config->hold_ms);
        result = sync_lock(w, second);
        if (result != OP_OK) {
            /* Kurban seçildi veya süre doldu: tutulan kilit geri verilir. */
            sync_unlock(w, first);
            return result;
        }

        bool no_data = buffer_is_empty(src);
        bool no_space = buffer_is_full(dst);
        if (!no_data && !no_space) {
            *value = remove_item(src);
            log_get(w, src, *value);
            insert_item(dst, *value);
            log_put(w, dst, *value);
            w->stats.consumed++;
            w->stats.produced++;
            pthread_cond_signal(&src->not_full);
            pthread_cond_signal(&dst->not_empty);
        }
        sync_unlock(w, second);
        sync_unlock(w, first);
        if (!no_data && !no_space)
            return OP_OK;

        /* Aktarım şu an olanaksız (veri veya yer yok). Kilit tutarken koşul
         * beklemek yerine iki kilit de bırakılır, aralık kadar uyunur ve
         * yeniden denenir. Geçen süre bekleme olarak sayılır. */
        double start = now_sec();
        bool running = sleep_ms(w->cfg->period_ms);
        wait_stats_add(no_data ? &w->stats.data_wait : &w->stats.space_wait, now_sec() - start);
        if (!running)
            return OP_STOPPED;
    }
}

bool buffer_is_consistent(const Buffer *b)
{
    long long remaining_sum = 0;
    for (int i = 0; i < b->count; i++)
        remaining_sum += b->items[(b->head + i) % b->capacity].value;
    return b->pushes - b->pops == b->count &&
           b->pushed_sum - b->popped_sum == remaining_sum &&
           b->max_count <= b->capacity;
}
