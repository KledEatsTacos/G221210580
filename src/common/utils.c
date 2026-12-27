/*
 * utils.c - Ortak yardımcı fonksiyonların gerçekleştirimi.
 */
#include "utils.h"

#include <errno.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Uzun uykular bu uzunlukta dilimlere bölünür; böylece durdurma isteği
 * en geç bu süre kadar sonra fark edilir. */
#define SLEEP_SLICE_MS 50

#define NSEC_PER_SEC 1000000000L

/* Birden çok iş parçacığı okuyup yazdığı için atomik olmalıdır. */
static atomic_bool g_stop = false;

double now_sec(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

/* ts zamanına ms milisaniye ekler. */
static void add_ms(struct timespec *ts, long ms)
{
    ts->tv_sec += ms / 1000;
    ts->tv_nsec += (ms % 1000) * 1000000L;
    if (ts->tv_nsec >= NSEC_PER_SEC) {
        ts->tv_sec++;
        ts->tv_nsec -= NSEC_PER_SEC;
    }
}

struct timespec deadline_after_ms(clockid_t clock, long ms)
{
    struct timespec ts;
    clock_gettime(clock, &ts);
    add_ms(&ts, ms);
    return ts;
}

bool sleep_ms(long ms)
{
    struct timespec target;
    clock_gettime(CLOCK_MONOTONIC, &target);

    /* Mutlak hedef zaman kullanıldığından dilimler arasında sapma birikmez. */
    while (ms > 0 && !stop_requested()) {
        long slice = ms < SLEEP_SLICE_MS ? ms : SLEEP_SLICE_MS;
        add_ms(&target, slice);
        while (clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &target, NULL) == EINTR)
            ;
        ms -= slice;
    }
    return !stop_requested();
}

void request_stop(void)
{
    atomic_store(&g_stop, true);
}

bool stop_requested(void)
{
    return atomic_load(&g_stop);
}

void die(const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    fprintf(stderr, "HATA: ");
    vfprintf(stderr, fmt, args);
    fprintf(stderr, "\n");
    va_end(args);
    exit(EXIT_FAILURE);
}

void check_rc(int rc, const char *what)
{
    if (rc != 0)
        die("%s basarisiz: %s", what, strerror(rc));
}

void *xcalloc(size_t n, size_t size)
{
    void *p = calloc(n, size);
    if (p == NULL)
        die("bellek ayrilamadi (%zu x %zu bayt)", n, size);
    return p;
}
