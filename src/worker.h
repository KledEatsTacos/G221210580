/*
 * worker.h - Üretici ve tüketici iş parçacıklarının ortak tanımı.
 */
#ifndef WORKER_H
#define WORKER_H

#include "buffer.h"
#include "config.h"

#include <pthread.h>

/* Bir bekleme türünün istatistiği. */
typedef struct {
    long count;    /* kaç kez beklendi */
    double total;  /* toplam bekleme (sn) */
    double max;    /* en uzun bekleme (sn) */
} WaitStats;

/*
 * İş parçacığına özel sayaçlar. Yalnızca sahibi yazar; ana iş parçacığı
 * pthread_join sonrasında okur. Bu nedenle ayrıca kilit gerekmez.
 */
typedef struct {
    long produced;       /* tampona eklenen öğe */
    long consumed;       /* tampondan çıkarılan öğe */
    long dropped;        /* kilitlenmeden kurtulmak için bırakılan öğe */
    long in_hand;        /* süre dolduğunda elde kalan öğe */
    long lock_acquired;  /* alınan kilit sayısı */
    long aborted;        /* kaç kez kurban seçildi */
    WaitStats lock_wait;  /* kilit bekleme */
    WaitStats space_wait; /* dolu tamponda yer bekleme */
    WaitStats data_wait;  /* boş tamponda veri bekleme */
} WorkerStats;

typedef struct Worker {
    int id;                   /* 0..n-1, izleme tablosundaki sıra */
    const ThreadConfig *cfg;
    const Config *config;
    Buffer *in;               /* üreticide NULL */
    Buffer *out;              /* yalnızca tüketen iş parçacığında NULL */
    unsigned int seed;        /* geri çekilme süresi için rand_r tohumu */
    pthread_t tid;
    WorkerStats stats;
} Worker;

/* İş parçacığı giriş fonksiyonları (argüman: Worker *). */
void *producer_main(void *arg);
void *consumer_main(void *arg);

/* Kurban seçilen iş parçacığı yeniden denemeden önce rastgele kısa süre bekler. */
void worker_backoff(Worker *w);

/* Bekleme istatistiğine bir ölçüm ekler. */
void wait_stats_add(WaitStats *s, double seconds);

#endif
