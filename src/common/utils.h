/*
 * utils.h - Tüm modüllerin kullandığı ortak yardımcı fonksiyonlar.
 *
 * Zaman ölçümü, kesilebilir uyku, durdurma bayrağı ve hata yönetimi
 * burada toplanmıştır.
 */
#ifndef UTILS_H
#define UTILS_H

#include <stdbool.h>
#include <stddef.h>
#include <time.h>

/* Monotonik saate göre saniye cinsinden zaman (sistem saati değişse de bozulmaz). */
double now_sec(void);

/* Verilen saate göre "şu an + ms" mutlak zamanını hesaplar (timedwait/timedlock için). */
struct timespec deadline_after_ms(clockid_t clock, long ms);

/*
 * İş parçacığını ms milisaniye uyutur. sleep() yalnızca tam saniye kabul ettiği
 * için milisaniye duyarlıklı clock_nanosleep() kullanılır.
 * Uyku sırasında durdurma istenirse erken döner.
 * Dönüş: süre dolduysa true, durdurma istendiyse false.
 */
bool sleep_ms(long ms);

/* Programın sonlanmasını ister / istenip istenmediğini sorgular (atomik). */
void request_stop(void);
bool stop_requested(void);

/* Hata iletisini stderr'e yazar ve programı sonlandırır. */
void die(const char *fmt, ...) __attribute__((noreturn, format(printf, 1, 2)));

/* pthread_* dönüş kodunu denetler; sıfırdan farklıysa programı sonlandırır. */
void check_rc(int rc, const char *what);

/* Başarısızlıkta programı sonlandıran calloc. */
void *xcalloc(size_t n, size_t size);

#endif
