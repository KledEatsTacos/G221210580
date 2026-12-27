/*
 * monitor.c - İzleme tablosunun gerçekleştirimi.
 *
 * Tutarlılık kuralı: bir kilidin sahipliği tabloya kilit ALINDIKTAN SONRA
 * yazılır, BIRAKILMADAN ÖNCE silinir. Bu yüzden tabloda sahip olarak görünen
 * iş parçacığı kilidi gerçekten tutmaktadır. Geçiş anlarında tablo en fazla
 * "sahip yok" gösterir; bu da dedektörün yanlış alarm vermesini engeller.
 */
#include "monitor.h"
#include "common/utils.h"

#include <pthread.h>

static pthread_mutex_t g_mutex = PTHREAD_MUTEX_INITIALIZER;
static Snapshot g_table;

void monitor_init(void)
{
    pthread_mutex_lock(&g_mutex);
    for (int i = 0; i < MAX_THREADS; i++)
        g_table.threads[i] = (ThreadInfo){ .state = THREAD_RUNNING, .resource = NO_BUFFER };
    for (int i = 0; i < MAX_BUFFERS; i++)
        g_table.resources[i] = (ResourceInfo){ .owner = -1, .count = 0 };
    pthread_mutex_unlock(&g_mutex);
}

/* Yeni bir bekleme başlatır. g_mutex tutulurken çağrılır. */
static void begin_wait(ThreadInfo *t, ThreadState state, int resource)
{
    t->state = state;
    t->resource = resource;
    t->since = now_sec();
    t->wait_id++;
    t->abort = false;
}

/* İş parçacığını "çalışıyor" durumuna döndürür. g_mutex tutulurken çağrılır. */
static void end_wait(ThreadInfo *t)
{
    t->state = THREAD_RUNNING;
    t->resource = NO_BUFFER;
    t->abort = false;
}

void monitor_wait_lock(int thread, int resource)
{
    pthread_mutex_lock(&g_mutex);
    begin_wait(&g_table.threads[thread], THREAD_WAIT_LOCK, resource);
    pthread_mutex_unlock(&g_mutex);
}

void monitor_acquired(int thread, int resource)
{
    pthread_mutex_lock(&g_mutex);
    end_wait(&g_table.threads[thread]);
    g_table.resources[resource].owner = thread;
    pthread_mutex_unlock(&g_mutex);
}

void monitor_released(int thread, int resource, int count)
{
    (void)thread;
    pthread_mutex_lock(&g_mutex);
    g_table.resources[resource].owner = -1;
    g_table.resources[resource].count = count;
    pthread_mutex_unlock(&g_mutex);
}

void monitor_wait_buffer(int thread, int resource, ThreadState kind, int count)
{
    /* Kilidi bırakma ve beklemeye geçme tek adımda kaydedilir. */
    pthread_mutex_lock(&g_mutex);
    g_table.resources[resource].owner = -1;
    g_table.resources[resource].count = count;
    begin_wait(&g_table.threads[thread], kind, resource);
    pthread_mutex_unlock(&g_mutex);
}

void monitor_cancel_wait(int thread)
{
    pthread_mutex_lock(&g_mutex);
    end_wait(&g_table.threads[thread]);
    pthread_mutex_unlock(&g_mutex);
}

void monitor_finished(int thread)
{
    pthread_mutex_lock(&g_mutex);
    end_wait(&g_table.threads[thread]);
    g_table.threads[thread].state = THREAD_FINISHED;
    pthread_mutex_unlock(&g_mutex);
}

bool monitor_abort_requested(int thread)
{
    pthread_mutex_lock(&g_mutex);
    bool abort = g_table.threads[thread].abort;
    pthread_mutex_unlock(&g_mutex);
    return abort;
}

void monitor_snapshot(Snapshot *out)
{
    pthread_mutex_lock(&g_mutex);
    *out = g_table;
    pthread_mutex_unlock(&g_mutex);
    out->taken_at = now_sec();
}

bool monitor_request_abort(int thread, unsigned long wait_id)
{
    pthread_mutex_lock(&g_mutex);
    ThreadInfo *t = &g_table.threads[thread];
    bool valid = t->state != THREAD_RUNNING && t->state != THREAD_FINISHED &&
                 t->wait_id == wait_id;
    if (valid) {
        t->abort = true;
        t->victim_count++;
    }
    pthread_mutex_unlock(&g_mutex);
    return valid;
}
