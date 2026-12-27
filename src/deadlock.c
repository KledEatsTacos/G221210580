/*
 * deadlock.c - Kilitlenme tespiti ve kurtarma.
 *
 * Yöntem iki aşamalıdır:
 *
 * 1) Graf indirgeme: "ilerleyebilir" iş parçacıkları işaretlenir.
 *    - Çalışan iş parçacığı ilerleyebilir.
 *    - Kilit bekleyen, kilidin sahibi ilerleyebiliyorsa ilerleyebilir.
 *    - Yer bekleyen, o tamponu tüketenlerden EN AZ BİRİ ilerleyebiliyorsa;
 *      veri bekleyen, o tampona üretenlerden EN AZ BİRİ ilerleyebiliyorsa
 *      ilerleyebilir.
 *    İşaretlenemeyenler kendi başına asla uyanamaz. Bu aşama, bağlantı
 *    yapısında döngü olmasını (ör. A->B->A) tek başına kilitlenme saymaz.
 *
 * 2) Döngü arama: işaretlenemeyen iş parçacıkları üzerinde derinlik öncelikli
 *    arama (DFS) yapılarak döngüsel bekleme zinciri bulunur ve gösterilir.
 */
#include "deadlock.h"
#include "common/logger.h"
#include "common/utils.h"
#include "monitor.h"

#include <pthread.h>
#include <stdio.h>
#include <string.h>

#define LONG_BLOCK_S 1.0        /* bu süreden uzun bekleme "bloke" sayılır */
#define CONTENTION_WAITERS 2    /* çekişme için en az bekleyen sayısı */
#define CONTENTION_LOG_S 1.0    /* aynı kaynak için çekişme iletisi aralığı */
#define LOUD_DEADLOCKS 3        /* terminalde ayrıntılı gösterilecek kilitlenme sayısı */
#define TEXT_LEN 2048

typedef void (*LogFn)(const char *, const char *, const char *, ...);

/* DFS düğüm renkleri. */
typedef enum { WHITE, GRAY, BLACK } Color;

static const Config *g_cfg;
static pthread_t g_tid;
static DetectorStats g_stats;
static double g_start;

/* Yalnızca dedektör iş parçacığının kullandığı çalışma alanı. */
static Snapshot g_snap;
static bool g_can_progress[MAX_THREADS];
static Color g_color[MAX_THREADS];
static int g_parent[MAX_THREADS];
static unsigned long g_reported_wait[MAX_THREADS]; /* bildirilen son uzun bekleme */
static double g_last_contention_log[MAX_BUFFERS];

/* waiter, target'ın ilerlemesini bekliyor mu? (bekleme grafiğinin kenarları) */
static bool waits_for(int waiter, int target)
{
    const ThreadInfo *t = &g_snap.threads[waiter];
    if (waiter == target || g_snap.threads[target].state == THREAD_FINISHED)
        return false;
    switch (t->state) {
    case THREAD_WAIT_LOCK:
        return g_snap.resources[t->resource].owner == target;
    case THREAD_WAIT_SPACE:
        return g_cfg->threads[target].input == t->resource;
    case THREAD_WAIT_DATA:
        return g_cfg->threads[target].output == t->resource;
    default:
        return false;
    }
}

/* Beklenen koşul zaten sağlanmış mı? (iş parçacığı uyanmak üzere) */
static bool condition_met(int thread)
{
    const ThreadInfo *t = &g_snap.threads[thread];
    if (t->abort)
        return true; /* iptal istendi, birazdan bekleme sona erecek */
    switch (t->state) {
    case THREAD_WAIT_LOCK:
        return g_snap.resources[t->resource].owner < 0;
    case THREAD_WAIT_SPACE:
        return g_snap.resources[t->resource].count < g_cfg->buffers[t->resource].capacity;
    case THREAD_WAIT_DATA:
        return g_snap.resources[t->resource].count > 0;
    default:
        return true; /* çalışıyor */
    }
}

/* 1. aşama: graf indirgeme. Takılı kalan iş parçacığı sayısını döndürür. */
static int reduce_graph(void)
{
    const int n = g_cfg->thread_count;
    for (int i = 0; i < n; i++)
        g_can_progress[i] = condition_met(i);

    /* Yeni işaretleme yapılamayana kadar tekrarla (sabit nokta). */
    bool changed = true;
    while (changed) {
        changed = false;
        for (int i = 0; i < n; i++) {
            for (int j = 0; j < n && !g_can_progress[i]; j++) {
                if (g_can_progress[j] && waits_for(i, j)) {
                    g_can_progress[i] = true;
                    changed = true;
                }
            }
        }
    }

    int stuck = 0;
    for (int i = 0; i < n; i++)
        stuck += !g_can_progress[i];
    return stuck;
}

/*
 * 2. aşama: DFS. Gri (yolu üzerinde olduğumuz) bir düğüme rastlanırsa döngü
 * vardır. Döngü bulunursa son düğümü döndürür ve *head'e ilk düğümü yazar;
 * zincir g_parent üzerinden geriye doğru okunur. Bulunamazsa -1 döner.
 */
static int find_cycle_from(int node, int *head)
{
    g_color[node] = GRAY;
    for (int next = 0; next < g_cfg->thread_count; next++) {
        if (g_can_progress[next] || !waits_for(node, next))
            continue;
        if (g_color[next] == GRAY) {
            *head = next;
            return node;
        }
        if (g_color[next] == WHITE) {
            g_parent[next] = node;
            int tail = find_cycle_from(next, head);
            if (tail >= 0)
                return tail;
        }
    }
    g_color[node] = BLACK;
    return -1;
}

/* Döngüyü cycle dizisine bekleme sırasıyla yazar, uzunluğunu döndürür. */
static int extract_cycle(int head, int tail, int *cycle)
{
    int length = 1;
    for (int node = tail; node != head; node = g_parent[node])
        length++;
    int node = tail;
    for (int i = length - 1; i >= 0; i--) {
        cycle[i] = node;
        node = g_parent[node];
    }
    return length;
}

/* Beklenen şeyin okunabilir adı, ör. "R_A kilidi". */
static void describe_wait(int thread, char *out, size_t size)
{
    const ThreadInfo *t = &g_snap.threads[thread];
    const char *name = g_cfg->buffers[t->resource].name;
    if (t->state == THREAD_WAIT_LOCK)
        snprintf(out, size, "R_%s kilidi", name);
    else
        snprintf(out, size, "%s tamponunda %s", name,
                 t->state == THREAD_WAIT_SPACE ? "yer" : "veri");
}

/* Metnin sonuna güvenli ekleme yapar (taşarsa keser). */
static void append(char *text, const char *part)
{
    size_t used = strlen(text);
    snprintf(text + used, TEXT_LEN - used, "%s", part);
}

/*
 * Kurban seçimi: döngüde en az kurban seçilmiş iş parçacığı; eşitlikte en
 * son beklemeye başlayan. Böylece hep aynı iş parçacığı cezalandırılmaz.
 */
static int choose_victim(const int *cycle, int length)
{
    int best = cycle[0];
    for (int i = 1; i < length; i++) {
        const ThreadInfo *a = &g_snap.threads[cycle[i]];
        const ThreadInfo *b = &g_snap.threads[best];
        if (a->victim_count < b->victim_count ||
            (a->victim_count == b->victim_count && a->since > b->since))
            best = cycle[i];
    }
    return best;
}

/* Bulunan kilitlenmeyi gösterir ve kurbanın beklemesini iptal eder. */
static void handle_deadlock(const int *cycle, int length, int stuck)
{
    /* Döngü, içindeki son bekleme başladığında kapanmıştır. */
    double formed = 0.0;
    for (int i = 0; i < length; i++)
        if (g_snap.threads[cycle[i]].since > formed)
            formed = g_snap.threads[cycle[i]].since;
    double latency = g_snap.taken_at - formed;

    if (g_stats.deadlocks++ == 0)
        g_stats.first_deadlock = g_snap.taken_at - g_start;
    g_stats.latency_total += latency;
    if (latency > g_stats.latency_max)
        g_stats.latency_max = latency;

    /* İlk birkaçı terminalde de gösterilir, hepsi günlüğe yazılır. */
    LogFn log = g_stats.deadlocks <= LOUD_DEADLOCKS ? log_important : log_event;
    char text[TEXT_LEN] = "";
    char wait[64];

    log("KILITLENME", "DED", "#%ld tespit edildi: %d iş parçacıklı döngüsel bekleme "
        "(oluşumundan %.1f ms sonra)", g_stats.deadlocks, length, latency * 1000.0);

    for (int i = 0; i < length; i++) {
        describe_wait(cycle[i], wait, sizeof wait);
        append(text, g_cfg->threads[cycle[i]].name);
        append(text, " --[");
        append(text, wait);
        append(text, "]--> ");
    }
    append(text, g_cfg->threads[cycle[0]].name);
    log("KILITLENME", "DED", "  Döngü  : %s", text);

    text[0] = '\0';
    for (int i = 0; i < g_cfg->thread_count; i++) {
        if (g_can_progress[i])
            continue;
        append(text, " ");
        append(text, g_cfg->threads[i].name);
    }
    log("KILITLENME", "DED", "  Bloke  : %d iş parçacığı ilerleyemiyor:%s", stuck, text);

    int victim = choose_victim(cycle, length);
    bool requested = monitor_request_abort(victim, g_snap.threads[victim].wait_id);
    log("KURTARMA", "DED", "  Kurban : %s %s", g_cfg->threads[victim].name,
        requested ? "(beklemesi iptal edildi, tuttuğu kaynağı bırakacak)"
                  : "(bekleme kendiliğinden sona erdi)");
    if (g_stats.deadlocks == LOUD_DEADLOCKS)
        log_important("BILGI", "DED", "Sonraki kilitlenmeler yalnızca günlük dosyasına yazılacak");
}

/* Takılı kalan iş parçacıkları arasındaki bütün ayrık döngüleri bulur. */
static void check_deadlock(void)
{
    int stuck = reduce_graph();
    if (stuck == 0)
        return;

    int cycle[MAX_THREADS];
    memset(g_color, 0, sizeof g_color);
    for (int i = 0; i < g_cfg->thread_count; i++) {
        if (g_can_progress[i] || g_color[i] != WHITE)
            continue;
        int head;
        int tail = find_cycle_from(i, &head);
        if (tail < 0)
            continue;
        int length = extract_cycle(head, tail, cycle);
        handle_deadlock(cycle, length, stuck);
        /* Yol üzerindeki gri düğümler incelenmiş sayılır. */
        for (int j = 0; j < g_cfg->thread_count; j++)
            if (g_color[j] == GRAY)
                g_color[j] = BLACK;
    }
}

/* Eşikten uzun süredir bekleyen iş parçacıklarını bir kez bildirir. */
static void check_long_blocks(void)
{
    char wait[64];
    for (int i = 0; i < g_cfg->thread_count; i++) {
        const ThreadInfo *t = &g_snap.threads[i];
        bool waiting = t->state != THREAD_RUNNING && t->state != THREAD_FINISHED;
        double blocked = g_snap.taken_at - t->since;
        if (!waiting || blocked < LONG_BLOCK_S || g_reported_wait[i] == t->wait_id)
            continue;
        g_reported_wait[i] = t->wait_id;
        g_stats.long_blocks++;
        describe_wait(i, wait, sizeof wait);
        log_event("BLOKE", g_cfg->threads[i].name, "%.2f sn'dir bekliyor: %s%s", blocked, wait,
                  g_can_progress[i] ? "" : " (ilerleyemez durumda)");
    }
}

/* Aynı kilidi bekleyenleri sayar; çekişme varsa kaydeder. */
static void check_contention(void)
{
    for (int r = 0; r < g_cfg->buffer_count; r++) {
        int waiters = 0;
        for (int i = 0; i < g_cfg->thread_count; i++)
            waiters += g_snap.threads[i].state == THREAD_WAIT_LOCK &&
                       g_snap.threads[i].resource == r;

        g_stats.fill_total[r] += g_snap.resources[r].count;
        if (waiters > g_stats.max_waiters[r])
            g_stats.max_waiters[r] = waiters;
        if (waiters < CONTENTION_WAITERS)
            continue;
        g_stats.contention[r]++;
        if (g_snap.taken_at - g_last_contention_log[r] >= CONTENTION_LOG_S) {
            int owner = g_snap.resources[r].owner;
            g_last_contention_log[r] = g_snap.taken_at;
            log_event("CEKISME", "DED", "R_%s kilidini %d iş parçacığı bekliyor (sahibi: %s)",
                      g_cfg->buffers[r].name, waiters,
                      owner < 0 ? "yok" : g_cfg->threads[owner].name);
        }
    }
}

static void *detector_main(void *arg)
{
    (void)arg;
    while (sleep_ms(g_cfg->detect_ms)) {
        monitor_snapshot(&g_snap);
        g_stats.checks++;
        check_deadlock();
        check_long_blocks();
        check_contention();
    }
    return NULL;
}

void detector_start(const Config *cfg)
{
    g_cfg = cfg;
    g_start = now_sec();
    check_rc(pthread_create(&g_tid, NULL, detector_main, NULL), "pthread_create (dedektor)");
}

const DetectorStats *detector_join(void)
{
    check_rc(pthread_join(g_tid, NULL), "pthread_join (dedektor)");
    return &g_stats;
}
