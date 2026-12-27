/*
 * logger.h - İş parçacığı güvenli (thread-safe) olay günlüğü.
 *
 * Bütün olaylar günlük dosyasına yazılır. Terminale yalnızca önemli olaylar
 * (veya -v seçeneği verilmişse hepsi) basılır; çünkü yüksek yükte saniyede
 * binlerce kilit olayı oluşur.
 *
 * Satır biçimi:  [zaman] OLAY  KİM  açıklama
 */
#ifndef LOGGER_H
#define LOGGER_H

#include <stdbool.h>

/* Günlüğü açar. path NULL ise dosyaya yazılmaz. */
void log_open(const char *path, bool verbose);

/* Tek bir olayı günlüğe yazar (terminale yalnızca -v ile). */
void log_event(const char *event, const char *who, const char *fmt, ...)
    __attribute__((format(printf, 3, 4)));

/* Olayı hem günlüğe hem terminale yazar (kilitlenme gibi önemli olaylar). */
void log_important(const char *event, const char *who, const char *fmt, ...)
    __attribute__((format(printf, 3, 4)));

/* Zaman damgası olmadan hem günlüğe hem terminale düz metin yazar (özet raporu). */
void log_plain(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/* Tamponlanan satırları diske yazar ve dosyayı kapatır. */
void log_close(void);

#endif
