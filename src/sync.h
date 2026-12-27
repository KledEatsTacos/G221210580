/*
 * sync.h - İzlenen kilitler.
 *
 * pthread mutex ve koşul değişkenlerinin üzerine ince bir katmandır. Her
 * alma/bırakma/bekleme işlemi hem günlüğe hem izleme tablosuna (monitor.h)
 * yazılır; kilitlenme dedektörü bu tabloyu kullanır.
 */
#ifndef SYNC_H
#define SYNC_H

#include "monitor.h"
#include "worker.h"

/*
 * b tamponunun kilidini alır; meşgulse bekler.
 * OP_OK dışındaki dönüşlerde kilit ALINMAMIŞTIR.
 */
OpResult sync_lock(Worker *w, Buffer *b);

/* Kilidi bırakır. */
void sync_unlock(Worker *w, Buffer *b);

/*
 * Kilit tutulurken çağrılır. Tamponda yer (THREAD_WAIT_SPACE) veya veri
 * (THREAD_WAIT_DATA) oluşana kadar kilidi bırakıp bekler. Hangi sonuçla
 * dönerse dönsün kilit yeniden ALINMIŞTIR.
 */
OpResult sync_wait(Worker *w, Buffer *b, ThreadState kind);

#endif
