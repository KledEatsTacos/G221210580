/*
 * report.h - Çalışma sonu performans özeti ve doğruluk denetimi.
 */
#ifndef REPORT_H
#define REPORT_H

#include "buffer.h"
#include "deadlock.h"
#include "worker.h"

#include <stdbool.h>

/* Raporun ihtiyaç duyduğu bütün sonuçlar (iş parçacıkları bittikten sonra). */
typedef struct {
    const Config *cfg;
    const Worker *workers;
    const Buffer *buffers;
    const DetectorStats *detector;
    double elapsed;   /* gerçek çalışma süresi (sn) */
    double cpu_time;  /* kullanılan işlemci zamanı (sn) */
} RunResult;

/* Özeti yazar. Doğruluk denetimleri başarılıysa true döner. */
bool report_print(const RunResult *r);

/* Sonuçları tek satır olarak CSV dosyasına ekler (dosya yoksa başlıkla oluşturur). */
void report_append_csv(const RunResult *r, const char *path, const char *label);

#endif
