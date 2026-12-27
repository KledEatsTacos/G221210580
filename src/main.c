/*
 * main.c - Programın giriş noktası.
 *
 * Akış: yapılandırmayı oku -> tamponları kur -> dedektörü ve iş
 * parçacıklarını başlat -> t saniye bekle -> durdur -> özeti yaz.
 *
 * Kullanım: ./uretici_tuketici <yapılandırma> [-l günlük] [-c csv] [-v]
 */
#include "buffer.h"
#include "common/logger.h"
#include "common/utils.h"
#include "config.h"
#include "deadlock.h"
#include "monitor.h"
#include "report.h"
#include "worker.h"

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <unistd.h>

typedef struct {
    const char *config_path;
    const char *log_path;
    const char *csv_path;
    bool verbose;
} Options;

static void usage(const char *program)
{
    fprintf(stderr,
            "Kullanim: %s <yapilandirma.cfg> [-l gunluk.log] [-c sonuc.csv] [-v]\n"
            "  -l  gunluk dosyasi (varsayilan: calisma.log)\n"
            "  -c  sonuclari CSV dosyasina ekle\n"
            "  -v  butun olaylari terminale de yaz\n", program);
    exit(EXIT_FAILURE);
}

static Options parse_options(int argc, char **argv)
{
    Options o = { .log_path = "calisma.log" };
    int opt;
    while ((opt = getopt(argc, argv, "l:c:v")) != -1) {
        switch (opt) {
        case 'l': o.log_path = optarg; break;
        case 'c': o.csv_path = optarg; break;
        case 'v': o.verbose = true; break;
        default:  usage(argv[0]);
        }
    }
    if (optind != argc - 1)
        usage(argv[0]);
    o.config_path = argv[optind];
    return o;
}

/* Ctrl+C: program hemen kesilmez, düzgün kapanıp özetini yazar. */
static void on_interrupt(int sig)
{
    (void)sig;
    request_stop();
}

static void install_signal_handler(void)
{
    struct sigaction sa;
    memset(&sa, 0, sizeof sa);
    sa.sa_handler = on_interrupt;
    sigaction(SIGINT, &sa, NULL);
}

static Buffer *create_buffers(const Config *cfg)
{
    Buffer *buffers = xcalloc((size_t)cfg->buffer_count, sizeof *buffers);
    for (int i = 0; i < cfg->buffer_count; i++)
        buffer_init(&buffers[i], &cfg->buffers[i], i);
    return buffers;
}

static Worker *start_workers(const Config *cfg, Buffer *buffers)
{
    Worker *workers = xcalloc((size_t)cfg->thread_count, sizeof *workers);
    for (int i = 0; i < cfg->thread_count; i++) {
        Worker *w = &workers[i];
        const ThreadConfig *t = &cfg->threads[i];
        w->id = i;
        w->cfg = t;
        w->config = cfg;
        w->in = t->input == NO_BUFFER ? NULL : &buffers[t->input];
        w->out = t->output == NO_BUFFER ? NULL : &buffers[t->output];
        w->seed = (unsigned int)i + 1;
        check_rc(pthread_create(&w->tid, NULL,
                                t->role == ROLE_PRODUCER ? producer_main : consumer_main, w),
                 "pthread_create");
    }
    return workers;
}

/* Sürecin şimdiye kadar kullandığı işlemci zamanı (kullanıcı + çekirdek). */
static double cpu_seconds(void)
{
    struct rusage u;
    getrusage(RUSAGE_SELF, &u);
    return (double)(u.ru_utime.tv_sec + u.ru_stime.tv_sec) +
           (double)(u.ru_utime.tv_usec + u.ru_stime.tv_usec) / 1e6;
}

/* "configs/deney1.cfg" -> "deney1" (CSV satırının etiketi). */
static void make_label(const char *path, char *out, size_t size)
{
    const char *slash = strrchr(path, '/');
    snprintf(out, size, "%s", slash != NULL ? slash + 1 : path);
    char *dot = strrchr(out, '.');
    if (dot != NULL)
        *dot = '\0';
}

int main(int argc, char **argv)
{
    Options options = parse_options(argc, argv);

    static Config cfg; /* büyük olduğu için yığında tutulmaz */
    config_load(options.config_path, &cfg);
    log_open(options.log_path, options.verbose);
    config_print(&cfg);
    install_signal_handler();

    Buffer *buffers = create_buffers(&cfg);
    monitor_init();

    double start = now_sec();
    double cpu_start = cpu_seconds();
    detector_start(&cfg);
    Worker *workers = start_workers(&cfg, buffers);

    /* Ana iş parçacığı süre dolana (veya Ctrl+C'ye) kadar uyur. */
    sleep_ms(cfg.duration_s * 1000L);
    request_stop();

    for (int i = 0; i < cfg.thread_count; i++)
        check_rc(pthread_join(workers[i].tid, NULL), "pthread_join");
    const DetectorStats *detector = detector_join();

    RunResult result = {
        .cfg = &cfg, .workers = workers, .buffers = buffers, .detector = detector,
        .elapsed = now_sec() - start, .cpu_time = cpu_seconds() - cpu_start,
    };
    bool ok = report_print(&result);
    if (options.csv_path != NULL) {
        char label[128];
        make_label(options.config_path, label, sizeof label);
        report_append_csv(&result, options.csv_path, label);
    }

    for (int i = 0; i < cfg.buffer_count; i++)
        buffer_destroy(&buffers[i]);
    free(buffers);
    free(workers);
    log_close();
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
