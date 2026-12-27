/*
 * monitor.h - İzleme tablosu: "hangi iş parçacığı neyi tutuyor, neyi bekliyor?"
 *
 * İş parçacıkları kilit alırken, bırakırken ve beklerken bu tabloyu
 * günceller; kilitlenme dedektörü (deadlock.h) tablonun tutarlı bir
 * kopyasını (Snapshot) alıp inceler.
 *
 * Tablo tek bir mutex ile korunur. Bu mutex yaprak kilittir: tutulurken
 * başka kilit alınmaz, bu nedenle kendisi kilitlenmeye katılamaz.
 */
#ifndef MONITOR_H
#define MONITOR_H

#include "config.h"

#include <stdbool.h>

typedef enum {
    THREAD_RUNNING,    /* çalışıyor veya sleep ile uyuyor */
    THREAD_WAIT_LOCK,  /* bir tamponun kilidini bekliyor */
    THREAD_WAIT_SPACE, /* dolu tamponda yer bekliyor */
    THREAD_WAIT_DATA,  /* boş tamponda veri bekliyor */
    THREAD_FINISHED    /* sonlandı */
} ThreadState;

typedef struct {
    ThreadState state;
    int resource;          /* beklenen tamponun indisi (beklemiyorsa NO_BUFFER) */
    double since;          /* beklemenin başladığı an */
    unsigned long wait_id; /* her yeni beklemede artar; beklemeleri ayırt eder */
    bool abort;            /* dedektör beklemenin iptalini istedi */
    int victim_count;      /* kaç kez kurban seçildi */
} ThreadInfo;

typedef struct {
    int owner; /* kilidi tutan iş parçacığı (yoksa -1) */
    int count; /* tamponun son bilinen doluluğu */
} ResourceInfo;

/* Tablonun tek bir andaki tutarlı kopyası. */
typedef struct {
    double taken_at;
    ThreadInfo threads[MAX_THREADS];
    ResourceInfo resources[MAX_BUFFERS];
} Snapshot;

void monitor_init(void);

/* İş parçacıklarının çağırdığı durum bildirimleri. */
void monitor_wait_lock(int thread, int resource);
void monitor_acquired(int thread, int resource);
void monitor_released(int thread, int resource, int count);
void monitor_wait_buffer(int thread, int resource, ThreadState kind, int count);
void monitor_cancel_wait(int thread);
void monitor_finished(int thread);
bool monitor_abort_requested(int thread);

/* Dedektörün kullandığı işlemler. */
void monitor_snapshot(Snapshot *out);

/* İş parçacığı hâlâ aynı beklemedeyse (wait_id) iptalini ister. */
bool monitor_request_abort(int thread, unsigned long wait_id);

#endif
