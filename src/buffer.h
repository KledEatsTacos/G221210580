/*
 * buffer.h - Paylaşılan sınırlı tampon (bounded buffer).
 *
 * Dairesel dizi (ring buffer) üzerinde FIFO sırayla çalışır. Her tamponun
 * kendi mutex'i ve iki koşul değişkeni vardır:
 *   not_full  : tampon doluyken üreticiler burada bekler
 *   not_empty : tampon boşken tüketiciler burada bekler
 */
#ifndef BUFFER_H
#define BUFFER_H

#include "config.h"

#include <pthread.h>
#include <stdbool.h>

struct Worker;

/* Bekleme içerebilen işlemlerin sonucu. */
typedef enum {
    OP_OK,       /* işlem tamamlandı */
    OP_STOPPED,  /* süre doldu, işlem yapılmadan çıkıldı */
    OP_ABORTED   /* dedektör bu iş parçacığını kurban seçti, bekleme iptal edildi */
} OpResult;

/* Tamponda taşınan öğe. */
typedef struct {
    long long value;    /* üretilen tamsayı (sistem genelinde benzersiz) */
    double enqueued_at; /* tampona girdiği an (bekleme süresi ölçümü için) */
} Item;

/* Bütün alanlar "mutex" ile korunur. */
typedef struct {
    char name[NAME_LEN];
    int index;
    int capacity;
    Item *items;
    int head;   /* sıradaki çıkarılacak öğe */
    int count;  /* dolu göz sayısı */

    pthread_mutex_t mutex;
    pthread_cond_t not_full;
    pthread_cond_t not_empty;

    /* Doğruluk denetimi ve performans için sayaçlar. */
    long pushes;
    long pops;
    long long pushed_sum;
    long long popped_sum;
    double residence_total; /* öğelerin tamponda geçirdiği toplam süre */
    int max_count;
} Buffer;

void buffer_init(Buffer *b, const BufferConfig *cfg, int index);
void buffer_destroy(Buffer *b);

/* Dolu/boş denetimleri. Çağıran, b->mutex'i tutuyor olmalıdır. */
bool buffer_is_full(const Buffer *b);
bool buffer_is_empty(const Buffer *b);

/* Öğe ekler; tampon doluysa yer açılana kadar bekler. */
OpResult buffer_put(Buffer *b, struct Worker *w, long long value);

/* Öğe çıkarır; tampon boşsa veri gelene kadar bekler. */
OpResult buffer_get(Buffer *b, struct Worker *w, long long *value);

/*
 * src'den bir öğeyi dst'ye tek adımda (iki kilidi birden tutarak) aktarır.
 * MODE_NESTED: önce src, sonra dst kilidi alınır (kilitlenmeye açık).
 * MODE_ORDERED: kilitler her zaman tampon indisine göre artan sırada alınır.
 * Kaynak boş veya hedef doluysa kilitler bırakılıp bir süre sonra yeniden denenir.
 */
OpResult buffer_transfer(Buffer *src, Buffer *dst, struct Worker *w, long long *value);

/*
 * Bütün iş parçacıkları bittikten sonra çağrılır: eklenen - çıkarılan öğe
 * sayısı ve toplamı tamponda kalanlarla aynı mı? Yarış durumu nedeniyle kayıp
 * veya çift öğe olsaydı bu denetim başarısız olurdu.
 */
bool buffer_is_consistent(const Buffer *b);

#endif
