/*
 * config.c - Yapılandırma dosyasının okunması ve doğrulanması.
 *
 * Satırlar herhangi bir sırada olabilir: örneğin "P1>A" satırı "A[22]"
 * satırından önce gelebilir. Bunun için dosya okunurken yalnızca adlar
 * saklanır; tampon adları bütün dosya okunduktan sonra indislere çevrilir.
 */
#include "config.h"
#include "common/logger.h"
#include "common/utils.h"

#include <ctype.h>
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_LINE 512
#define MIN_THREADS 3
#define MAX_CAPACITY 1000000
#define MAX_DURATION_S 86400
#define MAX_PERIOD_MS 3600000
#define DEFAULT_DETECT_MS 100

/* Bir iş parçacığının dosyadan okunan ham (henüz çözümlenmemiş) bilgileri. */
typedef struct {
    char name[NAME_LEN];
    char input[NAME_LEN];   /* boş dizge: girdi yok */
    char output[NAME_LEN];  /* boş dizge: çıktı yok */
    int route_line;         /* bağlantının tanımlandığı satır (0: tanımsız) */
    int period_line;        /* sürenin tanımlandığı satır (0: tanımsız) */
    long period_ms;
} RawThread;

/* Ayrıştırma boyunca taşınan durum. */
typedef struct {
    const char *path;
    int line;
    RawThread raw[MAX_THREADS];
    int raw_count;
    Config *cfg;
} Parser;

/* Açıklamayı ve bütün boşluk karakterlerini (CR dahil) satırdan siler. */
static void strip_line(char *s)
{
    char *comment = strstr(s, "//");
    if (comment != NULL)
        *comment = '\0';
    char *dst = s;
    for (char *src = s; *src != '\0'; src++)
        if (!isspace((unsigned char)*src))
            *dst++ = *src;
    *dst = '\0';
}

/* Adı denetleyerek kopyalar: harfle başlamalı, harf/rakamdan oluşmalı. */
static void copy_name(const Parser *p, char *dst, const char *src)
{
    size_t len = strlen(src);
    if (len == 0 || len >= NAME_LEN)
        die("%s:%d: gecersiz ad '%s'", p->path, p->line, src);
    for (size_t i = 0; i < len; i++)
        if (!isalnum((unsigned char)src[i]) || (i == 0 && !isalpha((unsigned char)src[i])))
            die("%s:%d: gecersiz ad '%s'", p->path, p->line, src);
    memcpy(dst, src, len + 1);
}

/* Tüm dizgeyi [min, max] aralığında bir tamsayıya çevirir. */
static long parse_number(const Parser *p, const char *s, long min, long max)
{
    char *end;
    errno = 0;
    long value = strtol(s, &end, 10);
    if (*s == '\0' || *end != '\0' || errno != 0 || value < min || value > max)
        die("%s:%d: '%s' yerine %ld-%ld arasinda bir tamsayi bekleniyordu",
            p->path, p->line, s, min, max);
    return value;
}

/* Kimlik "P<sayı>" veya "C<sayı>" biçiminde mi? */
static bool is_thread_name(const char *s)
{
    if ((s[0] != 'P' && s[0] != 'C') || s[1] == '\0')
        return false;
    for (s++; *s != '\0'; s++)
        if (!isdigit((unsigned char)*s))
            return false;
    return true;
}

/* Adı verilen iş parçacığını bulur, yoksa listeye ekler. */
static RawThread *get_thread(Parser *p, const char *name)
{
    for (int i = 0; i < p->raw_count; i++)
        if (strcmp(p->raw[i].name, name) == 0)
            return &p->raw[i];
    if (p->raw_count == MAX_THREADS)
        die("%s:%d: en fazla %d is parcacigi tanimlanabilir", p->path, p->line, MAX_THREADS);
    RawThread *t = &p->raw[p->raw_count++];
    copy_name(p, t->name, name);
    return t;
}

static int find_buffer(const Config *cfg, const char *name)
{
    for (int i = 0; i < cfg->buffer_count; i++)
        if (strcmp(cfg->buffers[i].name, name) == 0)
            return i;
    return NO_BUFFER;
}

/* "A[22]" satırını işler; bracket '[' karakterini gösterir. */
static void parse_buffer(Parser *p, char *line, char *bracket)
{
    Config *cfg = p->cfg;
    size_t len = strlen(bracket);
    if (bracket[len - 1] != ']')
        die("%s:%d: ']' eksik", p->path, p->line);
    bracket[len - 1] = '\0';
    *bracket = '\0';

    if (is_thread_name(line))
        die("%s:%d: '%s' is parcacigi kimligidir, tampon adi olamaz", p->path, p->line, line);
    if (find_buffer(cfg, line) != NO_BUFFER)
        die("%s:%d: '%s' tamponu iki kez tanimlanmis", p->path, p->line, line);
    if (cfg->buffer_count == MAX_BUFFERS)
        die("%s:%d: en fazla %d tampon tanimlanabilir", p->path, p->line, MAX_BUFFERS);

    BufferConfig *b = &cfg->buffers[cfg->buffer_count++];
    copy_name(p, b->name, line);
    b->capacity = (int)parse_number(p, bracket + 1, 1, MAX_CAPACITY);
}

/* "P1>A", "A>C1" ve "B>C3>A" bağlantı satırlarını işler. */
static void parse_route(Parser *p, char *line)
{
    char *part[3] = { line, NULL, NULL };
    int parts = 1;
    for (char *c = line; *c != '\0'; c++) {
        if (*c != '>')
            continue;
        if (parts == 3)
            die("%s:%d: baglantida en fazla iki '>' olabilir", p->path, p->line);
        *c = '\0';
        part[parts++] = c + 1;
    }

    /* Üreticide kimlik başta, tüketicide ortada (ikinci sırada) yer alır. */
    bool producer = part[0][0] == 'P' && is_thread_name(part[0]);
    bool consumer = part[1][0] == 'C' && is_thread_name(part[1]);
    if (!(producer && parts == 2) && !consumer)
        die("%s:%d: gecersiz baglanti (P1>A, A>C1 veya B>C3>A bekleniyordu)", p->path, p->line);

    RawThread *t = get_thread(p, producer ? part[0] : part[1]);
    if (t->route_line != 0)
        die("%s:%d: '%s' baglantisi zaten %d. satirda tanimli",
            p->path, p->line, t->name, t->route_line);
    t->route_line = p->line;
    if (producer) {
        copy_name(p, t->output, part[1]);
    } else {
        copy_name(p, t->input, part[0]);
        if (parts == 3)
            copy_name(p, t->output, part[2]);
    }
}

/* "t:20", "P1:2", "mode:nested" gibi "anahtar:değer" satırlarını işler. */
static void parse_setting(Parser *p, char *line, char *colon)
{
    Config *cfg = p->cfg;
    const char *value = colon + 1;
    *colon = '\0';

    if (is_thread_name(line)) {
        RawThread *t = get_thread(p, line);
        if (t->period_line != 0)
            die("%s:%d: '%s' suresi zaten %d. satirda tanimli",
                p->path, p->line, t->name, t->period_line);
        t->period_line = p->line;
        t->period_ms = parse_number(p, value, 1, MAX_PERIOD_MS);
    } else if (strcmp(line, "t") == 0) {
        cfg->duration_s = (int)parse_number(p, value, 1, MAX_DURATION_S);
    } else if (strcmp(line, "hold") == 0) {
        cfg->hold_ms = parse_number(p, value, 0, MAX_PERIOD_MS);
    } else if (strcmp(line, "detect") == 0) {
        cfg->detect_ms = parse_number(p, value, 1, MAX_PERIOD_MS);
    } else if (strcmp(line, "mode") == 0) {
        if (strcmp(value, "normal") == 0)
            cfg->mode = MODE_NORMAL;
        else if (strcmp(value, "nested") == 0)
            cfg->mode = MODE_NESTED;
        else if (strcmp(value, "ordered") == 0)
            cfg->mode = MODE_ORDERED;
        else
            die("%s:%d: bilinmeyen kip '%s'", p->path, p->line, value);
    } else {
        die("%s:%d: bilinmeyen ayar '%s'", p->path, p->line, line);
    }
}

/* Tampon adını indise çevirir; tanımsızsa hata verir. */
static int resolve_buffer(const Parser *p, const RawThread *t, const char *name)
{
    if (name[0] == '\0')
        return NO_BUFFER;
    int index = find_buffer(p->cfg, name);
    if (index == NO_BUFFER)
        die("%s:%d: '%s' tamponu tanimlanmamis", p->path, t->route_line, name);
    return index;
}

/* Dosya bittikten sonra adları çözer ve bütünlük denetimlerini yapar. */
static void resolve_and_validate(Parser *p)
{
    Config *cfg = p->cfg;
    for (int i = 0; i < p->raw_count; i++) {
        const RawThread *raw = &p->raw[i];
        if (raw->route_line == 0)
            die("%s:%d: '%s' icin baglanti tanimlanmamis", p->path, raw->period_line, raw->name);
        if (raw->period_line == 0)
            die("%s:%d: '%s' icin sure tanimlanmamis", p->path, raw->route_line, raw->name);

        ThreadConfig *t = &cfg->threads[cfg->thread_count++];
        memcpy(t->name, raw->name, NAME_LEN);
        t->role = raw->name[0] == 'P' ? ROLE_PRODUCER : ROLE_CONSUMER;
        t->input = resolve_buffer(p, raw, raw->input);
        t->output = resolve_buffer(p, raw, raw->output);
        t->period_ms = raw->period_ms;

        /* İç içe kipte aynı mutex iki kez alınırdı (kendi kendine kilitlenme). */
        if (t->input != NO_BUFFER && t->input == t->output)
            die("%s:%d: '%s' ayni tampondan okuyup ayni tampona yazamaz",
                p->path, raw->route_line, raw->name);
    }

    if (cfg->duration_s == 0)
        die("%s: calisma suresi (t:<saniye>) tanimlanmamis", p->path);
    if (cfg->buffer_count == 0)
        die("%s: hic tampon tanimlanmamis", p->path);
    if (cfg->thread_count < MIN_THREADS)
        die("%s: en az %d is parcacigi gereklidir (%d tanimli)",
            p->path, MIN_THREADS, cfg->thread_count);
}

void config_load(const char *path, Config *cfg)
{
    memset(cfg, 0, sizeof *cfg);
    cfg->mode = MODE_NORMAL;
    cfg->detect_ms = DEFAULT_DETECT_MS;

    FILE *f = fopen(path, "r");
    if (f == NULL)
        die("yapilandirma dosyasi acilamadi: %s (%s)", path, strerror(errno));

    Parser *p = xcalloc(1, sizeof *p);
    p->path = path;
    p->cfg = cfg;

    char line[MAX_LINE];
    while (fgets(line, sizeof line, f) != NULL) {
        p->line++;
        if (strchr(line, '\n') == NULL && !feof(f))
            die("%s:%d: satir cok uzun", path, p->line);
        /* Bazı Windows editörlerinin eklediği UTF-8 BOM işaretini atla. */
        char *text = line;
        if (p->line == 1 && strncmp(text, "\xEF\xBB\xBF", 3) == 0)
            text += 3;
        strip_line(text);
        if (*text == '\0')
            continue;

        char *bracket = strchr(text, '[');
        char *colon = strchr(text, ':');
        if (bracket != NULL)
            parse_buffer(p, text, bracket);
        else if (strchr(text, '>') != NULL)
            parse_route(p, text);
        else if (colon != NULL)
            parse_setting(p, text, colon);
        else
            die("%s:%d: anlasilamayan satir '%s'", path, p->line, text);
    }
    if (ferror(f))
        die("%s okunurken hata olustu", path);
    fclose(f);

    resolve_and_validate(p);
    free(p);
}

const char *lock_mode_name(LockMode mode)
{
    switch (mode) {
    case MODE_NESTED:  return "nested (iç içe, zıt sıra)";
    case MODE_ORDERED: return "ordered (iç içe, sabit sıra)";
    default:           return "normal (tek kilit)";
    }
}

void config_print(const Config *cfg)
{
    log_plain("=== YAPILANDIRMA ===\n");
    log_plain("Süre: %d sn | Kip: %s | Dedektör aralığı: %ld ms\n",
              cfg->duration_s, lock_mode_name(cfg->mode), cfg->detect_ms);
    log_plain("Tamponlar:");
    for (int i = 0; i < cfg->buffer_count; i++)
        log_plain(" %s[%d]", cfg->buffers[i].name, cfg->buffers[i].capacity);
    log_plain("\nİş parçacıkları:\n");
    for (int i = 0; i < cfg->thread_count; i++) {
        const ThreadConfig *t = &cfg->threads[i];
        const char *in = t->input == NO_BUFFER ? "" : cfg->buffers[t->input].name;
        const char *out = t->output == NO_BUFFER ? "" : cfg->buffers[t->output].name;
        log_plain("  %s%s%s%s%s (%ld ms)\n", in, *in ? ">" : "", t->name,
                  *out ? ">" : "", out, t->period_ms);
    }
    log_plain("\n");
}
