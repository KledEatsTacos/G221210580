/*
 * deadlock.h - Kilitlenme tespit ve kurtarma modülü.
 *
 * Ayrı bir iş parçacığı düzenli aralıklarla izleme tablosunun kopyasını alır,
 * bekleme grafiğini (wait-for graph) kurar ve şunları tespit eder:
 *   - döngüsel bekleme (kilitlenme)
 *   - uzun süredir bloke olan iş parçacıkları
 *   - kaynak çekişmesi (aynı kilidi bekleyen birden çok iş parçacığı)
 * Kilitlenme bulunursa kullanıcıya gösterir ve döngüden bir kurban seçerek
 * sistemin çalışmaya devam etmesini sağlar.
 */
#ifndef DEADLOCK_H
#define DEADLOCK_H

#include "config.h"

typedef struct {
    long checks;                  /* yapılan denetim sayısı */
    long deadlocks;               /* tespit edilen kilitlenme sayısı */
    double first_deadlock;        /* ilk kilitlenmenin zamanı (başlangıçtan itibaren sn) */
    double latency_total;         /* döngünün oluşması ile tespiti arasındaki toplam süre */
    double latency_max;
    long long_blocks;             /* eşiği aşan bloke olma sayısı */
    long contention[MAX_BUFFERS]; /* çekişme görülen denetim sayısı */
    int max_waiters[MAX_BUFFERS]; /* aynı anda kilidi bekleyen en çok iş parçacığı */
    double fill_total[MAX_BUFFERS]; /* ortalama doluluk için örneklerin toplamı */
} DetectorStats;

/* Dedektör iş parçacığını başlatır. cfg program boyunca geçerli kalmalıdır. */
void detector_start(const Config *cfg);

/* Durdurma istendikten sonra çağrılır; dedektörün bitmesini bekler. */
const DetectorStats *detector_join(void);

#endif
