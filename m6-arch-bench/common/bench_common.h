#ifndef BENCH_COMMON_H
#define BENCH_COMMON_H

#include <pthread.h>
#include <pthread/qos.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BENCH_MAX_PERFLEVELS 8

/* High-resolution monotonic timer via mach_absolute_time + mach_timebase_info */
uint64_t bench_now_ns(void);
void bench_get_timebase(uint32_t *numer, uint32_t *denom);

/* DCE prevention sinks & inline helpers */
extern volatile uint64_t g_bench_sink_u64;
extern volatile double g_bench_sink_f64;

static inline void bench_do_not_optimize_u64(uint64_t v) {
    __asm__ volatile("" : "+r"(v) : : "memory");
    g_bench_sink_u64 ^= v;
}

static inline void bench_do_not_optimize_f32(float v) {
    __asm__ volatile("" : "+w"(v) : : "memory");
    g_bench_sink_f64 += (double)v;
}

static inline void bench_do_not_optimize_ptr(const void *p) {
    __asm__ volatile("" : : "r"(p) : "memory");
}

/* QoS helpers */
typedef struct {
    const char *name;
    qos_class_t qos_class;
} bench_qos_entry_t;

extern const bench_qos_entry_t BENCH_QOS_ALL[5];
const char *bench_qos_name(qos_class_t qos);
int bench_set_current_thread_qos(qos_class_t qos, qos_class_t *actual_out);

/* Robust summary statistics */
typedef struct {
    double median;
    double iqr;
    double q1;
    double q3;
    double min;
    double max;
    double mean;
    size_t n;
} bench_stats_t;

bench_stats_t bench_compute_stats(const double *samples, size_t n);

/* System topology & hygiene metadata */
typedef struct {
    char name[64];
    int physicalcpu;
    int logicalcpu;
    uint64_t l1icachesize;
    uint64_t l1dcachesize;
    uint64_t l2cachesize;
    int cpusperl2;
    int sharesl2; /* -1 when sysctl key is absent -> serialize as "N/A" / null */
} bench_perflevel_t;

typedef struct {
    bool valid;
    double total_mb;
    double used_mb;
    double avail_mb;
} bench_swap_t;

typedef struct {
    char run_id[64];
    char timestamp[32];
    char mode[16];
    char os_version[64];
    char cpu_brand[128];
    int cpufamily;
    int cpusubfamily;
    int ncpu;
    int nperflevels;
    uint64_t memsize;
    uint64_t memsize_usable;
    uint64_t cachelinesize;
    uint64_t tbfrequency;
    uint32_t tb_numer;
    uint32_t tb_denom;
    bench_perflevel_t perflevels[BENCH_MAX_PERFLEVELS];

    char git_commit[64];   /* "N/A" when not a git repo */
    char git_dirty[16];    /* "true", "false", or "N/A" */
    char ac_power[32];     /* "AC Power", "Battery Power", or "N/A" */
    char low_power_mode[16]; /* "0", "1", or "N/A" */

    bench_swap_t swap_start;
    bench_swap_t swap_end;
} bench_meta_t;

void bench_meta_collect_start(bench_meta_t *meta, const char *suite, const char *mode);
void bench_meta_collect_end(bench_meta_t *meta);
int bench_meta_write_json(const bench_meta_t *meta, const char *path);

/* Path & formatting helpers */
int bench_ensure_dir(const char *dir);
void bench_format_swap_csv(const bench_swap_t *swap, char *buf, size_t len);
void bench_format_swap_json(const bench_swap_t *swap, char *buf, size_t len);

/* CLI mode defaults */
typedef struct {
    bool is_full;
    const char *mode_name;
    const char *out_dir;
    const char *tag;
    const char *suite; /* "all", "base", "ext", "accel_scale" */
    int veclib_threads; /* 0 = default */
} bench_cli_opts_t;

bool bench_parse_common_args(int argc, char **argv, bench_cli_opts_t *opts);

#ifdef __cplusplus
}
#endif

#endif /* BENCH_COMMON_H */
