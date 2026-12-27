/*
 * logger.c - Olay günlüğünün gerçekleştirimi.
 *
 * Bütün yazmalar tek bir mutex ile korunur; böylece satırlar birbirine
 * karışmaz ve zaman damgaları dosyada artan sırada olur. Bu mutex "yaprak"
 * kilittir: tutulurken başka hiçbir kilit alınmaz, dolayısıyla kendisi bir
 * kilitlenmeye yol açamaz.
 */
#include "logger.h"
#include "utils.h"

#include <errno.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* Disk erişimini azaltmak için büyük bir stdio tamponu kullanılır. */
#define LOG_BUFFER_BYTES (1 << 20)

static pthread_mutex_t g_log_mutex = PTHREAD_MUTEX_INITIALIZER;
static FILE *g_file = NULL;
static bool g_verbose = false;
static double g_start = 0.0;

void log_open(const char *path, bool verbose)
{
    g_verbose = verbose;
    g_start = now_sec();
    if (path == NULL)
        return;
    g_file = fopen(path, "w");
    if (g_file == NULL)
        die("gunluk dosyasi acilamadi: %s (%s)", path, strerror(errno));
    setvbuf(g_file, NULL, _IOFBF, LOG_BUFFER_BYTES);
}

/* Tek bir çıkış akımına biçimlendirilmiş olay satırı yazar. */
static void write_line(FILE *out, double t, const char *event, const char *who,
                       const char *fmt, va_list args)
{
    fprintf(out, "[%10.6f] %-10s %-4s ", t, event, who);
    vfprintf(out, fmt, args);
    fputc('\n', out);
}

/* log_event ve log_important için ortak gövde. */
static void log_common(bool to_terminal, const char *event, const char *who,
                       const char *fmt, va_list args)
{
    pthread_mutex_lock(&g_log_mutex);
    double t = now_sec() - g_start;
    if (g_file != NULL) {
        va_list copy;
        va_copy(copy, args);
        write_line(g_file, t, event, who, fmt, copy);
        va_end(copy);
    }
    if (to_terminal)
        write_line(stdout, t, event, who, fmt, args);
    pthread_mutex_unlock(&g_log_mutex);
}

void log_event(const char *event, const char *who, const char *fmt, ...)
{
    if (g_file == NULL && !g_verbose)
        return;
    va_list args;
    va_start(args, fmt);
    log_common(g_verbose, event, who, fmt, args);
    va_end(args);
}

void log_important(const char *event, const char *who, const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    log_common(true, event, who, fmt, args);
    va_end(args);
}

void log_plain(const char *fmt, ...)
{
    va_list args;
    pthread_mutex_lock(&g_log_mutex);
    if (g_file != NULL) {
        va_start(args, fmt);
        vfprintf(g_file, fmt, args);
        va_end(args);
    }
    va_start(args, fmt);
    vprintf(fmt, args);
    va_end(args);
    pthread_mutex_unlock(&g_log_mutex);
}

void log_close(void)
{
    pthread_mutex_lock(&g_log_mutex);
    if (g_file != NULL) {
        if (fclose(g_file) != 0)
            fprintf(stderr, "UYARI: gunluk dosyasi kapatilirken hata: %s\n", strerror(errno));
        g_file = NULL;
    }
    fflush(stdout);
    pthread_mutex_unlock(&g_log_mutex);
}
