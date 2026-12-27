/*
 * report.c - Performans ölçütlerinin hesaplanması ve yazdırılması.
 */
#include "report.h"
#include "common/logger.h"
#include "common/utils.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

#define MS(seconds) ((seconds) * 1000.0)

/* Bütün iş parçacıklarının toplamlarından elde edilen ölçütler. */
typedef struct {
    long generated;     /* üreticilerin tampona eklediği yeni öğe */
    long finished;      /* sistemi terk eden (son tüketiciye ulaşan) öğe */
    long operations;    /* ekleme + çıkarma işlemi */
    long consumed;      /* toplam çıkarma işlemi */
    long relay_lost;    /* aktarıcıların bıraktığı veya elinde kalan öğe */
    long dropped;
    long locks;
    WaitStats lock, space, data;
} Totals;

static void merge(WaitStats *into, const WaitStats *from)
{
    into->count += from->count;
    into->total += from->total;
    if (from->max > into->max)
        into->max = from->max;
}

static Totals compute_totals(const RunResult *r)
{
    Totals t = { 0 };
    for (int i = 0; i < r->cfg->thread_count; i++) {
        const Worker *w = &r->workers[i];
        const WorkerStats *s = &w->stats;
        t.operations += s->produced + s->consumed;
        t.consumed += s->consumed;
        t.dropped += s->dropped;
        t.locks += s->lock_acquired;
        merge(&t.lock, &s->lock_wait);
        merge(&t.space, &s->space_wait);
        merge(&t.data, &s->data_wait);
        if (w->cfg->role == ROLE_PRODUCER)
            t.generated += s->produced;
        else if (w->out == NULL)
            t.finished += s->consumed;
        else
            t.relay_lost += s->dropped + s->in_hand;
    }
    return t;
}

static double blocked_time(const WorkerStats *s)
{
    return s->lock_wait.total + s->space_wait.total + s->data_wait.total;
}

static double ratio(double a, double b)
{
    return b > 0.0 ? a / b : 0.0;
}

static void print_threads(const RunResult *r)
{
    log_plain("--- İş parçacıkları ---\n");
    log_plain("%-5s %9s %9s %10s %10s %10s %9s %7s\n", "Kim", "Uretilen", "Tuketilen",
              "Kilit(ms)", "Yer(ms)", "Veri(ms)", "Bloke(%)", "Kurban");
    for (int i = 0; i < r->cfg->thread_count; i++) {
        const Worker *w = &r->workers[i];
        const WorkerStats *s = &w->stats;
        log_plain("%-5s %9ld %9ld %10.1f %10.1f %10.1f %9.1f %7ld\n", w->cfg->name,
                  s->produced, s->consumed, MS(s->lock_wait.total), MS(s->space_wait.total),
                  MS(s->data_wait.total), 100.0 * ratio(blocked_time(s), r->elapsed), s->aborted);
    }
}

static void print_buffers(const RunResult *r)
{
    log_plain("\n--- Tamponlar ---\n");
    log_plain("%-5s %5s %9s %9s %6s %9s %9s %12s %9s\n", "Ad", "Boyut", "Eklenen", "Cikarilan",
              "Kalan", "OrtDolu", "EnCokDolu", "OgeBekl(ms)", "EnCokBekl");
    for (int i = 0; i < r->cfg->buffer_count; i++) {
        const Buffer *b = &r->buffers[i];
        log_plain("%-5s %5d %9ld %9ld %6d %9.2f %9d %12.3f %9d\n", b->name, b->capacity,
                  b->pushes, b->pops, b->count,
                  ratio(r->detector->fill_total[i], (double)r->detector->checks), b->max_count,
                  MS(ratio(b->residence_total, (double)b->pops)), r->detector->max_waiters[i]);
    }
}

/* Karşılıklı dışlama bozulsaydı sayaçlar ve toplamlar tutmazdı. */
static bool print_consistency(const RunResult *r, const Totals *t)
{
    bool ok = true;
    long remaining = 0;
    log_plain("\n--- Senkronizasyon doğruluğu ---\n");
    for (int i = 0; i < r->cfg->buffer_count; i++) {
        const Buffer *b = &r->buffers[i];
        bool good = buffer_is_consistent(b);
        ok = ok && good;
        remaining += b->count;
        log_plain("%s: eklenen - çıkarılan = kalan (adet ve toplam): %s\n",
                  b->name, good ? "DOGRU" : "HATALI");
    }
    bool balanced = t->generated == t->finished + remaining + t->relay_lost;
    log_plain("Öğe korunumu: %ld üretilen = %ld tüketilen + %ld tamponda + %ld elde/bırakılan: %s\n",
              t->generated, t->finished, remaining, t->relay_lost, balanced ? "DOGRU" : "HATALI");
    return ok && balanced;
}

bool report_print(const RunResult *r)
{
    const Totals t = compute_totals(r);
    const DetectorStats *d = r->detector;
    const double blocked = t.lock.total + t.space.total + t.data.total;

    log_plain("\n=== SONUÇ (%.2f sn) ===\n", r->elapsed);
    print_threads(r);
    print_buffers(r);

    log_plain("\n--- Performans ---\n");
    log_plain("Verim (sistemi terk eden öğe)     : %.1f öğe/sn (%ld öğe)\n",
              ratio((double)t.finished, r->elapsed), t.finished);
    log_plain("Verim (bütün tüketim işlemleri)   : %.1f işlem/sn (%ld işlem)\n",
              ratio((double)t.consumed, r->elapsed), t.consumed);
    log_plain("İşlem başına ortalama bekleme     : %.3f ms\n",
              MS(ratio(blocked, (double)t.operations)));
    log_plain("  Kilit bekleme                   : %ld kez, ort %.3f ms, en çok %.1f ms\n",
              t.lock.count, MS(ratio(t.lock.total, (double)t.lock.count)), MS(t.lock.max));
    log_plain("  Tamponda yer bekleme            : %ld kez, ort %.3f ms, en çok %.1f ms\n",
              t.space.count, MS(ratio(t.space.total, (double)t.space.count)), MS(t.space.max));
    log_plain("  Tamponda veri bekleme           : %ld kez, ort %.3f ms, en çok %.1f ms\n",
              t.data.count, MS(ratio(t.data.total, (double)t.data.count)), MS(t.data.max));
    log_plain("İş parçacığı başına bloke süresi  : ort %.2f sn (%%%.1f)\n",
              blocked / r->cfg->thread_count,
              100.0 * ratio(blocked / r->cfg->thread_count, r->elapsed));
    log_plain("Kilit çekişme oranı               : %%%.2f (%ld / %ld kilit alma)\n",
              100.0 * ratio((double)t.lock.count, (double)t.locks), t.lock.count, t.locks);
    log_plain("CPU kullanımı (tek çekirdeğe göre): %%%.2f\n",
              100.0 * ratio(r->cpu_time, r->elapsed));

    log_plain("\n--- Kilitlenme ---\n");
    log_plain("Kilitlenme sayısı                 : %ld (%.1f / dakika)\n",
              d->deadlocks, 60.0 * ratio((double)d->deadlocks, r->elapsed));
    if (d->deadlocks > 0) {
        log_plain("İlk kilitlenme                    : %.3f sn\n", d->first_deadlock);
        log_plain("Tespit gecikmesi                  : ort %.1f ms, en çok %.1f ms\n",
                  MS(d->latency_total / (double)d->deadlocks), MS(d->latency_max));
        log_plain("Kurtarma için bırakılan öğe       : %ld\n", t.dropped);
    }
    log_plain("1 sn'den uzun bloke olma          : %ld kez\n", d->long_blocks);

    bool ok = print_consistency(r, &t);
    log_plain("Genel sonuç: %s\n", ok ? "BASARILI" : "BASARISIZ");
    return ok;
}

void report_append_csv(const RunResult *r, const char *path, const char *label)
{
    const Totals t = compute_totals(r);
    const DetectorStats *d = r->detector;
    const double blocked = t.lock.total + t.space.total + t.data.total;

    FILE *f = fopen(path, "a");
    if (f == NULL)
        die("CSV dosyasi acilamadi: %s (%s)", path, strerror(errno));
    fseek(f, 0, SEEK_END);
    if (ftell(f) == 0)
        fprintf(f, "deney,sure_sn,uretilen,biten,verim_oge_sn,islem_sn,ort_bekleme_ms,"
                   "kilit_ort_ms,kilit_max_ms,yer_ort_ms,veri_ort_ms,bloke_yuzde,cekisme_yuzde,"
                   "cpu_yuzde,kilitlenme,kilitlenme_dk,tespit_ort_ms,birakilan\n");
    fprintf(f, "%s,%.3f,%ld,%ld,%.2f,%.2f,%.4f,%.4f,%.3f,%.4f,%.4f,%.2f,%.3f,%.3f,%ld,%.2f,%.2f,%ld\n",
            label, r->elapsed, t.generated, t.finished,
            ratio((double)t.finished, r->elapsed), ratio((double)t.consumed, r->elapsed),
            MS(ratio(blocked, (double)t.operations)),
            MS(ratio(t.lock.total, (double)t.lock.count)), MS(t.lock.max),
            MS(ratio(t.space.total, (double)t.space.count)),
            MS(ratio(t.data.total, (double)t.data.count)),
            100.0 * ratio(blocked / r->cfg->thread_count, r->elapsed),
            100.0 * ratio((double)t.lock.count, (double)t.locks),
            100.0 * ratio(r->cpu_time, r->elapsed), d->deadlocks,
            60.0 * ratio((double)d->deadlocks, r->elapsed),
            MS(ratio(d->latency_total, (double)d->deadlocks)), t.dropped);
    fclose(f);
}
