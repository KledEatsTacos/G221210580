/*
 * config.h - Yapılandırma dosyası ayrıştırıcısı (configuration parser).
 *
 * Desteklenen satırlar ("//" sonrası açıklamadır, boşluklar önemsizdir):
 *
 *   A[22]        A tamponunun boyutu
 *   t:20         çalışma süresi (saniye)
 *   P1>A         P1 üreticisi A tamponuna yazar
 *   A>C1         C1 tüketicisi A tamponundan okur
 *   B>C3>A       C3, B'den okur ve A'ya yazar (aktarıcı tüketici)
 *   P1:2         P1'in aralığı / C1'in süresi (milisaniye)
 *
 * Deneyler için eklenen isteğe bağlı satırlar:
 *
 *   mode:normal  (varsayılan) iş parçacıkları aynı anda tek kilit tutar
 *   mode:nested  aktarıcılar kaynak ve hedef kilidini iç içe alır
 *                (zıt yönlü aktarıcılar kilitleri zıt sırada alır -> kilitlenme)
 *   mode:ordered iç içe kilitler herkes için aynı sırada alınır (önleme)
 *   hold:2       iç içe kipte ilk kilit alındıktan sonra bekleme (ms)
 *   detect:100   kilitlenme dedektörünün denetim aralığı (ms)
 */
#ifndef CONFIG_H
#define CONFIG_H

#define MAX_BUFFERS 26
#define MAX_THREADS 128
#define NAME_LEN 16
#define NO_BUFFER (-1)

typedef enum { ROLE_PRODUCER, ROLE_CONSUMER } Role;

/* Aktarıcı tüketicilerin kilitleme kipi. */
typedef enum { MODE_NORMAL, MODE_NESTED, MODE_ORDERED } LockMode;

typedef struct {
    char name[NAME_LEN];
    int capacity;
} BufferConfig;

typedef struct {
    char name[NAME_LEN];
    Role role;
    int input;       /* okunan tamponun indisi  (yoksa NO_BUFFER) */
    int output;      /* yazılan tamponun indisi (yoksa NO_BUFFER) */
    long period_ms;  /* üretim aralığı veya tüketim süresi */
} ThreadConfig;

typedef struct {
    BufferConfig buffers[MAX_BUFFERS];
    int buffer_count;
    ThreadConfig threads[MAX_THREADS];
    int thread_count;
    int duration_s;
    LockMode mode;
    long hold_ms;
    long detect_ms;
} Config;

/* Dosyayı okur ve doğrular. Hata varsa satır numarasıyla bildirip programı sonlandırır. */
void config_load(const char *path, Config *cfg);

/* Yapılandırmanın özetini terminale ve günlüğe yazar. */
void config_print(const Config *cfg);

/* Kilitleme kipinin yazdırılabilir adı. */
const char *lock_mode_name(LockMode mode);

#endif
