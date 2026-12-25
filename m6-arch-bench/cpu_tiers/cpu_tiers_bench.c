#include "bench_common.h"

#include <arm_neon.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define CACHELINE_BYTES 128

typedef struct __attribute__((aligned(CACHELINE_BYTES))) {
    uint32_t next;
    uint8_t pad[CACHELINE_BYTES - sizeof(uint32_t)];
} chase_slot_t;

_Static_assert(sizeof(chase_slot_t) == CACHELINE_BYTES, "chase_slot_t must be 128 bytes");

/* Volatile runtime constants to prevent constant folding / LCG exponentiation */
static volatile float g_fp_mult = 1.00000012f;
static volatile float g_fp_add = 0.00000024f;
static volatile uint64_t g_int_add = 0x9e3779b97f4a7c15ULL;

/* Deterministic splitmix64 PRNG for Sattolo permutation */
static uint64_t splitmix64(uint64_t *state) {
    uint64_t z = (*state += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

static void init_chase_ring_inplace(chase_slot_t *slots, uint32_t *perm,
                                    size_t working_set_bytes, size_t *out_num_lines) {
    size_t num_lines = working_set_bytes / CACHELINE_BYTES;
    if (num_lines < 2) num_lines = 2;
    for (size_t i = 0; i < num_lines; ++i) {
        perm[i] = (uint32_t)i;
    }
    /* Sattolo's algorithm: produces a single Hamiltonian cycle of length num_lines */
    uint64_t seed = 0x20261225A6B4C2D1ULL ^ (uint64_t)working_set_bytes;
    for (size_t i = num_lines - 1; i > 0; --i) {
        size_t j = (size_t)(splitmix64(&seed) % i);
        uint32_t tmp = perm[i];
        perm[i] = perm[j];
        perm[j] = tmp;
    }
    for (size_t i = 0; i < num_lines; ++i) {
        slots[i].next = perm[i];
    }
    if (out_num_lines) *out_num_lines = num_lines;
}

static chase_slot_t *build_chase_ring(size_t working_set_bytes, size_t *out_num_lines) {
    size_t num_lines = working_set_bytes / CACHELINE_BYTES;
    if (num_lines < 2) num_lines = 2;
    void *raw = NULL;
    if (posix_memalign(&raw, CACHELINE_BYTES, num_lines * sizeof(chase_slot_t)) != 0 || !raw) {
        return NULL;
    }
    chase_slot_t *slots = (chase_slot_t *)raw;
    memset(slots, 0, num_lines * sizeof(chase_slot_t));

    uint32_t *perm = (uint32_t *)malloc(num_lines * sizeof(uint32_t));
    if (!perm) {
        free(slots);
        return NULL;
    }
    init_chase_ring_inplace(slots, perm, working_set_bytes, out_num_lines);
    free(perm);
    return slots;
}

/* ---------------- Core microbenchmark kernels ---------------- */

static double run_dep_fp32_fma(uint64_t iters) {
    float v = 1.001f;
    float mult = g_fp_mult;
    float add = g_fp_add;
    uint64_t t0 = bench_now_ns();
    for (uint64_t i = 0; i < iters; ++i) {
        v = __builtin_fmaf(v, mult, add);
        v = __builtin_fmaf(v, mult, add);
        v = __builtin_fmaf(v, mult, add);
        v = __builtin_fmaf(v, mult, add);
        v = __builtin_fmaf(v, mult, add);
        v = __builtin_fmaf(v, mult, add);
        v = __builtin_fmaf(v, mult, add);
        v = __builtin_fmaf(v, mult, add);
    }
    uint64_t t1 = bench_now_ns();
    bench_do_not_optimize_f32(v);
    double ops = (double)iters * 8.0;
    return (double)(t1 - t0) / ops; /* ns per FMA */
}

static double run_dep_int_shiftxor(uint64_t iters) {
    uint64_t x = 0x123456789abcdef1ULL;
    uint64_t add = g_int_add;
    uint64_t t0 = bench_now_ns();
    for (uint64_t i = 0; i < iters; ++i) {
        x ^= (x >> 31); x += add;
        x ^= (x >> 31); x += add;
        x ^= (x >> 31); x += add;
        x ^= (x >> 31); x += add;
        x ^= (x >> 31); x += add;
        x ^= (x >> 31); x += add;
        x ^= (x >> 31); x += add;
        x ^= (x >> 31); x += add;
    }
    uint64_t t1 = bench_now_ns();
    bench_do_not_optimize_u64(x);
    double ops = (double)iters * 8.0;
    return (double)(t1 - t0) / ops; /* ns per shift-xor-add step */
}

static double run_indep_fp32_fma(uint64_t iters, uint64_t *out_ns) {
    float mult_s = g_fp_mult;
    float add_s = g_fp_add;
    float32x4_t m = vdupq_n_f32(mult_s);
    float32x4_t a0 = vdupq_n_f32(add_s + 0.0001f);
    float32x4_t a1 = vdupq_n_f32(add_s + 0.0002f);
    float32x4_t a2 = vdupq_n_f32(add_s + 0.0003f);
    float32x4_t a3 = vdupq_n_f32(add_s + 0.0004f);

    float32x4_t v0  = vdupq_n_f32(1.01f);
    float32x4_t v1  = vdupq_n_f32(1.02f);
    float32x4_t v2  = vdupq_n_f32(1.03f);
    float32x4_t v3  = vdupq_n_f32(1.04f);
    float32x4_t v4  = vdupq_n_f32(1.05f);
    float32x4_t v5  = vdupq_n_f32(1.06f);
    float32x4_t v6  = vdupq_n_f32(1.07f);
    float32x4_t v7  = vdupq_n_f32(1.08f);
    float32x4_t v8  = vdupq_n_f32(1.09f);
    float32x4_t v9  = vdupq_n_f32(1.10f);
    float32x4_t v10 = vdupq_n_f32(1.11f);
    float32x4_t v11 = vdupq_n_f32(1.12f);

    uint64_t t0 = bench_now_ns();
    for (uint64_t i = 0; i < iters; ++i) {
        v0  = vfmaq_f32(a0, v0,  m);
        v1  = vfmaq_f32(a1, v1,  m);
        v2  = vfmaq_f32(a2, v2,  m);
        v3  = vfmaq_f32(a3, v3,  m);
        v4  = vfmaq_f32(a0, v4,  m);
        v5  = vfmaq_f32(a1, v5,  m);
        v6  = vfmaq_f32(a2, v6,  m);
        v7  = vfmaq_f32(a3, v7,  m);
        v8  = vfmaq_f32(a0, v8,  m);
        v9  = vfmaq_f32(a1, v9,  m);
        v10 = vfmaq_f32(a2, v10, m);
        v11 = vfmaq_f32(a3, v11, m);
    }
    uint64_t t1 = bench_now_ns();

    float32x4_t s = vaddq_f32(vaddq_f32(vaddq_f32(v0, v1), vaddq_f32(v2, v3)),
                              vaddq_f32(vaddq_f32(v4, v5), vaddq_f32(v6, v7)));
    s = vaddq_f32(s, vaddq_f32(vaddq_f32(v8, v9), vaddq_f32(v10, v11)));
    float red = vgetq_lane_f32(s, 0) + vgetq_lane_f32(s, 1) +
                vgetq_lane_f32(s, 2) + vgetq_lane_f32(s, 3);
    bench_do_not_optimize_f32(red);

    uint64_t dt = (t1 > t0) ? (t1 - t0) : 1;
    if (out_ns) *out_ns = dt;
    /* 12 vectors * 4 lanes * 2 FLOPs per FMA = 96 FLOPs per iteration */
    double flops = (double)iters * 96.0;
    return flops / (double)dt; /* FLOP/ns == GFLOP/s */
}

static double run_indep_int64_alu(uint64_t iters) {
    uint64_t add = g_int_add;
    uint64_t x0  = 1,  x1  = 2,  x2  = 3,  x3  = 4;
    uint64_t x4  = 5,  x5  = 6,  x6  = 7,  x7  = 8;
    uint64_t x8  = 9,  x9  = 10, x10 = 11, x11 = 12;

    uint64_t t0 = bench_now_ns();
    for (uint64_t i = 0; i < iters; ++i) {
        x0  ^= (x0  >> 31); x0  += add;
        x1  ^= (x1  >> 31); x1  += add;
        x2  ^= (x2  >> 31); x2  += add;
        x3  ^= (x3  >> 31); x3  += add;
        x4  ^= (x4  >> 31); x4  += add;
        x5  ^= (x5  >> 31); x5  += add;
        x6  ^= (x6  >> 31); x6  += add;
        x7  ^= (x7  >> 31); x7  += add;
        x8  ^= (x8  >> 31); x8  += add;
        x9  ^= (x9  >> 31); x9  += add;
        x10 ^= (x10 >> 31); x10 += add;
        x11 ^= (x11 >> 31); x11 += add;
    }
    uint64_t t1 = bench_now_ns();
    uint64_t red = x0 ^ x1 ^ x2 ^ x3 ^ x4 ^ x5 ^ x6 ^ x7 ^ x8 ^ x9 ^ x10 ^ x11;
    bench_do_not_optimize_u64(red);
    uint64_t dt = (t1 > t0) ? (t1 - t0) : 1;
    /* 12 independent shift-xor-add steps per iter -> Gstep/s */
    return ((double)iters * 12.0) / (double)dt;
}

static double run_pointer_chase(const chase_slot_t *slots, uint64_t hops, uint32_t start_idx) {
    uint32_t idx = start_idx;
    uint64_t outer = hops / 16;
    if (outer == 0) outer = 1;
    uint64_t t0 = bench_now_ns();
    for (uint64_t i = 0; i < outer; ++i) {
        idx = slots[idx].next;
        idx = slots[idx].next;
        idx = slots[idx].next;
        idx = slots[idx].next;
        idx = slots[idx].next;
        idx = slots[idx].next;
        idx = slots[idx].next;
        idx = slots[idx].next;
        idx = slots[idx].next;
        idx = slots[idx].next;
        idx = slots[idx].next;
        idx = slots[idx].next;
        idx = slots[idx].next;
        idx = slots[idx].next;
        idx = slots[idx].next;
        idx = slots[idx].next;
    }
    uint64_t t1 = bench_now_ns();
    bench_do_not_optimize_u64((uint64_t)idx);
    return (double)(t1 - t0) / (double)(outer * 16ULL); /* ns per hop */
}

/* ---------------- Output logger ---------------- */

typedef struct {
    FILE *csv;
    FILE *jsonl;
    const bench_meta_t *meta;
    char swap_start_csv[32];
    char swap_end_csv[32];
} tier_logger_t;

static void logger_write_header(FILE *csv) {
    fprintf(csv,
            "run_id,timestamp,mode,experiment,kernel,qos_req,qos_actual,threads,"
            "working_set_bytes,bg_profile,unit,median,iqr,min,max,aux_metric,aux_unit,"
            "git_commit,git_dirty,ac_power,low_power_mode,swap_used_start_mb,swap_used_end_mb,"
            "freq_mhz,power_mw\n");
}

static void logger_record(const tier_logger_t *log,
                          const char *experiment,
                          const char *kernel,
                          const char *qos_req,
                          const char *qos_actual,
                          int threads,
                          size_t working_set_bytes,
                          const char *bg_profile,
                          const char *unit,
                          const bench_stats_t *st,
                          double aux_metric,
                          const char *aux_unit) {
    const bench_meta_t *m = log->meta;
    char aux_csv[32];
    if (isnan(aux_metric)) {
        snprintf(aux_csv, sizeof(aux_csv), "N/A");
    } else {
        snprintf(aux_csv, sizeof(aux_csv), "%.6f", aux_metric);
    }

    fprintf(log->csv,
            "%s,%s,%s,%s,%s,%s,%s,%d,%zu,%s,%s,%.6f,%.6f,%.6f,%.6f,%s,%s,%s,%s,%s,%s,%s,%s,N/A,N/A\n",
            m->run_id, m->timestamp, m->mode,
            experiment, kernel, qos_req, qos_actual, threads,
            working_set_bytes, bg_profile, unit,
            st->median, st->iqr, st->min, st->max,
            aux_csv, aux_unit ? aux_unit : "N/A",
            m->git_commit, m->git_dirty, m->ac_power, m->low_power_mode,
            log->swap_start_csv, log->swap_end_csv);

    fprintf(log->jsonl,
            "{\"run_id\":\"%s\",\"timestamp\":\"%s\",\"mode\":\"%s\","
            "\"experiment\":\"%s\",\"kernel\":\"%s\",\"qos_req\":\"%s\",\"qos_actual\":\"%s\","
            "\"threads\":%d,\"working_set_bytes\":%zu,\"bg_profile\":\"%s\",\"unit\":\"%s\","
            "\"median\":%.6f,\"iqr\":%.6f,\"min\":%.6f,\"max\":%.6f,",
            m->run_id, m->timestamp, m->mode,
            experiment, kernel, qos_req, qos_actual,
            threads, working_set_bytes, bg_profile, unit,
            st->median, st->iqr, st->min, st->max);
    if (isnan(aux_metric)) {
        fprintf(log->jsonl, "\"aux_metric\":null,");
    } else {
        fprintf(log->jsonl, "\"aux_metric\":%.6f,", aux_metric);
    }
    fprintf(log->jsonl, "\"aux_unit\":%s%s%s,",
            (aux_unit && strcmp(aux_unit, "N/A") != 0) ? "\"" : "",
            (aux_unit && strcmp(aux_unit, "N/A") != 0) ? aux_unit : "null",
            (aux_unit && strcmp(aux_unit, "N/A") != 0) ? "\"" : "");
    fprintf(log->jsonl,
            "\"git_commit\":%s%s%s,\"git_dirty\":%s,\"ac_power\":%s%s%s,\"low_power_mode\":%s,"
            "\"swap_used_start_mb\":%s,\"swap_used_end_mb\":%s,\"freq_mhz\":null,\"power_mw\":null}\n",
            strcmp(m->git_commit, "N/A") == 0 ? "" : "\"",
            strcmp(m->git_commit, "N/A") == 0 ? "null" : m->git_commit,
            strcmp(m->git_commit, "N/A") == 0 ? "" : "\"",
            (strcmp(m->git_dirty, "true") == 0 || strcmp(m->git_dirty, "false") == 0) ? m->git_dirty : "null",
            strcmp(m->ac_power, "N/A") == 0 ? "" : "\"",
            strcmp(m->ac_power, "N/A") == 0 ? "null" : m->ac_power,
            strcmp(m->ac_power, "N/A") == 0 ? "" : "\"",
            (strcmp(m->low_power_mode, "0") == 0 || strcmp(m->low_power_mode, "1") == 0) ? m->low_power_mode : "null",
            m->swap_start.valid ? log->swap_start_csv : "null",
            m->swap_end.valid ? log->swap_end_csv : "null");
}

/* Buffered rows so swap_end is populated before writing final CSV/JSONL */
#define MAX_ROWS 2048
typedef struct {
    char experiment[32];
    char kernel[32];
    char qos_req[24];
    char qos_actual[24];
    int threads;
    size_t working_set_bytes;
    char bg_profile[24];
    char unit[24];
    bench_stats_t stats;
    double aux_metric;
    char aux_unit[24];
} result_row_t;

static result_row_t g_rows[MAX_ROWS];
static size_t g_num_rows = 0;

static void push_row(const char *experiment, const char *kernel,
                     const char *qos_req, const char *qos_actual,
                     int threads, size_t ws, const char *bg,
                     const char *unit, bench_stats_t st,
                     double aux, const char *aux_unit) {
    if (g_num_rows >= MAX_ROWS) return;
    result_row_t *r = &g_rows[g_num_rows++];
    snprintf(r->experiment, sizeof(r->experiment), "%s", experiment);
    snprintf(r->kernel, sizeof(r->kernel), "%s", kernel);
    snprintf(r->qos_req, sizeof(r->qos_req), "%s", qos_req);
    snprintf(r->qos_actual, sizeof(r->qos_actual), "%s", qos_actual);
    r->threads = threads;
    r->working_set_bytes = ws;
    snprintf(r->bg_profile, sizeof(r->bg_profile), "%s", bg);
    snprintf(r->unit, sizeof(r->unit), "%s", unit);
    r->stats = st;
    r->aux_metric = aux;
    snprintf(r->aux_unit, sizeof(r->aux_unit), "%s", aux_unit ? aux_unit : "N/A");
}

/* ---------------- Experiment 1A/1B/1C: Single-thread worker ---------------- */

typedef struct {
    qos_class_t qos;
    bool is_full;
    int warmup;
    int reps;
    const char *experiment;
    const char *bg_profile;
    qos_class_t actual_qos;
} single_ctx_t;

static void *single_thread_worker(void *arg) {
    single_ctx_t *ctx = (single_ctx_t *)arg;
    bench_set_current_thread_qos(ctx->qos, &ctx->actual_qos);
    const char *exp_name = ctx->experiment ? ctx->experiment : "";
    const char *bg_name = ctx->bg_profile ? ctx->bg_profile : "bg_none";
    const bool is_occ = (exp_name[0] != '\0');
    const char *qreq = bench_qos_name(ctx->qos);
    const char *qact = bench_qos_name(ctx->actual_qos);

    const int warmup = ctx->warmup;
    const int reps = ctx->reps;
    double samples[64];

    /* Exp 1A: dependent latency */
    uint64_t dep_fp_iters = ctx->is_full ? 2000000ULL : 400000ULL;
    for (int i = 0; i < warmup; ++i) (void)run_dep_fp32_fma(dep_fp_iters);
    for (int i = 0; i < reps; ++i) samples[i] = run_dep_fp32_fma(dep_fp_iters);
    push_row(is_occ ? exp_name : "single_dep_latency", "dep_fp32_fma", qreq, qact, 1, 0, bg_name,
             "ns_per_op", bench_compute_stats(samples, (size_t)reps), NAN, "N/A");

    uint64_t dep_int_iters = ctx->is_full ? 2000000ULL : 400000ULL;
    for (int i = 0; i < warmup; ++i) (void)run_dep_int_shiftxor(dep_int_iters);
    for (int i = 0; i < reps; ++i) samples[i] = run_dep_int_shiftxor(dep_int_iters);
    push_row(is_occ ? exp_name : "single_dep_latency", "dep_int_shiftxor", qreq, qact, 1, 0, bg_name,
             "ns_per_op", bench_compute_stats(samples, (size_t)reps), NAN, "N/A");

    /* Exp 1B: independent throughput */
    uint64_t indep_fp_iters = ctx->is_full ? 6000000ULL : 1200000ULL;
    for (int i = 0; i < warmup; ++i) (void)run_indep_fp32_fma(indep_fp_iters, NULL);
    for (int i = 0; i < reps; ++i) samples[i] = run_indep_fp32_fma(indep_fp_iters, NULL);
    push_row(is_occ ? exp_name : "single_indep_throughput", "indep_fp32_fma", qreq, qact, 1, 0, bg_name,
             "gflops", bench_compute_stats(samples, (size_t)reps), NAN, "N/A");

    uint64_t indep_int_iters = ctx->is_full ? 4000000ULL : 800000ULL;
    for (int i = 0; i < warmup; ++i) (void)run_indep_int64_alu(indep_int_iters);
    for (int i = 0; i < reps; ++i) samples[i] = run_indep_int64_alu(indep_int_iters);
    push_row(is_occ ? exp_name : "single_indep_throughput", "indep_int64_alu", qreq, qact, 1, 0, bg_name,
             "gsteps_per_s", bench_compute_stats(samples, (size_t)reps), NAN, "N/A");

    /* Exp 1C: cache pointer chasing sweep using ONE pre-allocated/pre-faulted 32MB buffer
       (avoids mmap/munmap syscalls that yield the thread to XNU and trigger cluster migration) */
    static const size_t sizes_bytes[] = {
        16*1024, 32*1024, 48*1024, 64*1024, 80*1024, 96*1024, 112*1024, 128*1024,
        160*1024, 192*1024, 256*1024, 512*1024, 1*1024*1024, 4*1024*1024,
        8*1024*1024, 12*1024*1024, 16*1024*1024, 20*1024*1024, 24*1024*1024, 32*1024*1024
    };
    const size_t n_sizes = sizeof(sizes_bytes) / sizeof(sizes_bytes[0]);
    const size_t max_ws = 32 * 1024 * 1024;
    const size_t max_lines = max_ws / CACHELINE_BYTES;
    chase_slot_t *ring_pool = NULL;
    uint32_t *perm_pool = (uint32_t *)malloc(max_lines * sizeof(uint32_t));
    if (posix_memalign((void **)&ring_pool, CACHELINE_BYTES, max_lines * sizeof(chase_slot_t)) == 0 &&
        ring_pool && perm_pool) {
        memset(ring_pool, 0, max_lines * sizeof(chase_slot_t));
        for (size_t s = 0; s < n_sizes; ++s) {
            size_t ws = sizes_bytes[s];
            size_t num_lines = 0;
            init_chase_ring_inplace(ring_pool, perm_pool, ws, &num_lines);

            uint64_t hops;
            if (ws <= 256 * 1024) {
                hops = ctx->is_full ? 4000000ULL : 1000000ULL;
            } else if (ws <= 4 * 1024 * 1024) {
                hops = ctx->is_full ? 1000000ULL : 250000ULL;
            } else {
                hops = ctx->is_full ? 400000ULL : 80000ULL;
            }
            (void)run_pointer_chase(ring_pool, (num_lines > hops) ? num_lines : hops, 0);
            for (int i = 0; i < warmup; ++i) {
                (void)run_pointer_chase(ring_pool, hops, (uint32_t)((i * 13) % num_lines));
            }
            for (int i = 0; i < reps; ++i) {
                samples[i] = run_pointer_chase(ring_pool, hops, (uint32_t)((i * 17) % num_lines));
            }
            push_row(is_occ ? exp_name : "cache_pointer_chase", "ptr_chase_128b", qreq, qact, 1, ws, bg_name,
                     "ns_per_hop", bench_compute_stats(samples, (size_t)reps), NAN, "N/A");
        }
    }
    free(ring_pool);
    free(perm_pool);

    return NULL;
}

/* ---------------- Experiment 1D: Multi-thread spillover sweep ---------------- */

typedef struct {
    qos_class_t qos;
    uint64_t iters_per_thread;
    _Atomic int *ready;
    _Atomic int *go;
    int total_threads;
    double elapsed_ms;
    double gflops;
    qos_class_t actual_qos;
} sweep_worker_t;

static void *sweep_worker_fn(void *arg) {
    sweep_worker_t *w = (sweep_worker_t *)arg;
    bench_set_current_thread_qos(w->qos, &w->actual_qos);
    atomic_fetch_add_explicit(w->ready, 1, memory_order_release);
    while (atomic_load_explicit(w->go, memory_order_acquire) == 0) {
        /* spin wait for synchronized start */
    }
    uint64_t dt_ns = 0;
    double gf = run_indep_fp32_fma(w->iters_per_thread, &dt_ns);
    w->elapsed_ms = (double)dt_ns / 1e6;
    w->gflops = gf;
    return NULL;
}

static void run_thread_sweep(bool is_full, int warmup, int reps) {
    static const qos_class_t sweep_qos[] = {
        QOS_CLASS_USER_INTERACTIVE,
        QOS_CLASS_DEFAULT,
        QOS_CLASS_UTILITY,
        QOS_CLASS_BACKGROUND
    };
    static const int thread_counts[] = {1, 2, 3, 4, 6, 8, 10, 12};
    const uint64_t iters = is_full ? 6000000ULL : 1200000ULL;

    for (size_t qi = 0; qi < sizeof(sweep_qos) / sizeof(sweep_qos[0]); ++qi) {
        qos_class_t qos = sweep_qos[qi];
        for (size_t ti = 0; ti < sizeof(thread_counts) / sizeof(thread_counts[0]); ++ti) {
            int T = thread_counts[ti];
            double total_gf_samples[64];
            double max_ms_samples[64];
            qos_class_t last_actual = QOS_CLASS_UNSPECIFIED;

            for (int r = 0; r < warmup + reps; ++r) {
                pthread_t threads[16];
                sweep_worker_t workers[16];
                _Atomic int ready = 0;
                _Atomic int go = 0;

                for (int t = 0; t < T; ++t) {
                    workers[t].qos = qos;
                    workers[t].iters_per_thread = iters;
                    workers[t].ready = &ready;
                    workers[t].go = &go;
                    workers[t].total_threads = T;
                    workers[t].elapsed_ms = 0.0;
                    workers[t].gflops = 0.0;
                    workers[t].actual_qos = QOS_CLASS_UNSPECIFIED;
                    pthread_create(&threads[t], NULL, sweep_worker_fn, &workers[t]);
                }
                while (atomic_load_explicit(&ready, memory_order_acquire) < T) {
                    /* wait */
                }
                uint64_t wall0 = bench_now_ns();
                atomic_store_explicit(&go, 1, memory_order_release);
                double max_ms = 0.0;
                for (int t = 0; t < T; ++t) {
                    pthread_join(threads[t], NULL);
                    if (workers[t].elapsed_ms > max_ms) max_ms = workers[t].elapsed_ms;
                    last_actual = workers[t].actual_qos;
                }
                uint64_t wall1 = bench_now_ns();
                double wall_ns = (double)((wall1 > wall0) ? (wall1 - wall0) : 1);
                double total_flops = (double)T * (double)iters * 96.0;
                double total_gf = total_flops / wall_ns;

                if (r >= warmup) {
                    total_gf_samples[r - warmup] = total_gf;
                    max_ms_samples[r - warmup] = max_ms;
                }
            }

            bench_stats_t st_gf = bench_compute_stats(total_gf_samples, (size_t)reps);
            bench_stats_t st_ms = bench_compute_stats(max_ms_samples, (size_t)reps);
            push_row("thread_sweep", "indep_fp32_fma", bench_qos_name(qos),
                     bench_qos_name(last_actual), T, 0, "bg_none",
                     "total_gflops", st_gf, st_ms.median, "max_thread_ms");
        }
    }
}

/* ---------------- Experiment 1E: Mixed-load / cross-tier interference ---------------- */

typedef struct {
    qos_class_t qos;
    bool is_stream;
    size_t stream_bytes;
    _Atomic int *running;
    _Atomic int *stop;
} bg_worker_t;

static void *bg_worker_fn(void *arg) {
    bg_worker_t *b = (bg_worker_t *)arg;
    bench_set_current_thread_qos(b->qos, NULL);
    float *buf = NULL;
    size_t n_floats = 0;
    if (b->is_stream) {
        n_floats = b->stream_bytes / sizeof(float);
        if (posix_memalign((void **)&buf, CACHELINE_BYTES, n_floats * sizeof(float)) == 0 && buf) {
            for (size_t i = 0; i < n_floats; ++i) buf[i] = 1.0f + (float)(i & 15) * 0.01f;
        } else {
            buf = NULL;
        }
    }
    atomic_fetch_add_explicit(b->running, 1, memory_order_release);

    float32x4_t acc = vdupq_n_f32(1.0f);
    float32x4_t m = vdupq_n_f32(g_fp_mult);
    float32x4_t a = vdupq_n_f32(g_fp_add);
    while (atomic_load_explicit(b->stop, memory_order_acquire) == 0) {
        if (b->is_stream && buf) {
            for (size_t i = 0; i + 4 <= n_floats; i += 4) {
                float32x4_t v = vld1q_f32(&buf[i]);
                v = vfmaq_f32(a, v, m);
                vst1q_f32(&buf[i], v);
            }
        } else {
            for (int k = 0; k < 2000; ++k) {
                acc = vfmaq_f32(a, acc, m);
                acc = vfmaq_f32(a, acc, m);
                acc = vfmaq_f32(a, acc, m);
                acc = vfmaq_f32(a, acc, m);
            }
        }
    }
    bench_do_not_optimize_f32(vgetq_lane_f32(acc, 0));
    if (buf) free(buf);
    return NULL;
}

typedef struct {
    int victim_kind; /* 0 = dep_fp32_fma, 1 = indep_fp32_fma, 2 = chase_16mb */
    uint64_t iters;
    const chase_slot_t *ring;
    size_t num_lines;
    _Atomic int *ready;
    _Atomic int *go;
    double value;
    qos_class_t actual_qos;
} fg_worker_t;

static void *fg_worker_fn(void *arg) {
    fg_worker_t *f = (fg_worker_t *)arg;
    bench_set_current_thread_qos(QOS_CLASS_USER_INTERACTIVE, &f->actual_qos);
    atomic_fetch_add_explicit(f->ready, 1, memory_order_release);
    while (atomic_load_explicit(f->go, memory_order_acquire) == 0) {
        /* spin wait */
    }
    if (f->victim_kind == 0) {
        f->value = run_dep_fp32_fma(f->iters);
    } else if (f->victim_kind == 1) {
        f->value = run_indep_fp32_fma(f->iters, NULL);
    } else {
        f->value = run_pointer_chase(f->ring, f->iters, 0);
    }
    return NULL;
}

typedef struct {
    const char *name;
    int bg_threads;
    qos_class_t bg_qos;
    bool bg_stream;
} bg_profile_t;

static void run_mixed_interference(bool is_full, int warmup, int reps) {
    static const bg_profile_t profiles[] = {
        {"bg_none",       0, QOS_CLASS_BACKGROUND,     false},
        {"bg_e6_compute", 6, QOS_CLASS_BACKGROUND,     false},
        {"bg_e6_stream",  6, QOS_CLASS_BACKGROUND,     true},
        {"bg_p4_compute", 4, QOS_CLASS_USER_INITIATED, false},
        {"bg_p4_stream",  4, QOS_CLASS_USER_INITIATED, true},
    };
    const size_t n_profiles = sizeof(profiles) / sizeof(profiles[0]);
    const size_t bg_stream_bytes = is_full ? (64 * 1024 * 1024) : (16 * 1024 * 1024);

    const size_t chase_ws = 16 * 1024 * 1024;
    size_t num_lines = 0;
    chase_slot_t *ring16m = build_chase_ring(chase_ws, &num_lines);
    if (!ring16m) return;
    /* Pre-fault ring pages */
    (void)run_pointer_chase(ring16m, num_lines, 0);

    for (size_t pi = 0; pi < n_profiles; ++pi) {
        const bg_profile_t *prof = &profiles[pi];
        pthread_t bg_tids[8];
        bg_worker_t bg_args[8];
        _Atomic int bg_running = 0;
        _Atomic int bg_stop = 0;

        for (int b = 0; b < prof->bg_threads; ++b) {
            bg_args[b].qos = prof->bg_qos;
            bg_args[b].is_stream = prof->bg_stream;
            bg_args[b].stream_bytes = bg_stream_bytes;
            bg_args[b].running = &bg_running;
            bg_args[b].stop = &bg_stop;
            pthread_create(&bg_tids[b], NULL, bg_worker_fn, &bg_args[b]);
        }
        while (atomic_load_explicit(&bg_running, memory_order_acquire) < prof->bg_threads) {
            /* wait until all background threads are active */
        }

        static const int fg_counts[] = {1, 2};
        for (size_t fi = 0; fi < sizeof(fg_counts) / sizeof(fg_counts[0]); ++fi) {
            int fg_n = fg_counts[fi];
            for (int vk = 0; vk < 3; ++vk) {
                const char *kname = (vk == 0) ? "dep_fp32_fma" :
                                    (vk == 1) ? "indep_fp32_fma" : "chase_16mb";
                const char *unit = (vk == 0) ? "ns_per_op" :
                                   (vk == 1) ? "gflops" : "ns_per_hop";
                size_t ws = (vk == 2) ? chase_ws : 0;
                uint64_t iters;
                if (vk == 0) iters = is_full ? 2000000ULL : 400000ULL;
                else if (vk == 1) iters = is_full ? 4000000ULL : 800000ULL;
                else iters = is_full ? 300000ULL : 80000ULL;

                double samples[64];
                qos_class_t last_actual = QOS_CLASS_UNSPECIFIED;
                for (int r = 0; r < warmup + reps; ++r) {
                    pthread_t fgt[4];
                    fg_worker_t fga[4];
                    _Atomic int ready = 0;
                    _Atomic int go = 0;
                    for (int t = 0; t < fg_n; ++t) {
                        fga[t].victim_kind = vk;
                        fga[t].iters = iters;
                        fga[t].ring = ring16m;
                        fga[t].num_lines = num_lines;
                        fga[t].ready = &ready;
                        fga[t].go = &go;
                        fga[t].value = 0.0;
                        fga[t].actual_qos = QOS_CLASS_UNSPECIFIED;
                        pthread_create(&fgt[t], NULL, fg_worker_fn, &fga[t]);
                    }
                    while (atomic_load_explicit(&ready, memory_order_acquire) < fg_n) {
                        /* wait */
                    }
                    atomic_store_explicit(&go, 1, memory_order_release);
                    double agg = 0.0;
                    for (int t = 0; t < fg_n; ++t) {
                        pthread_join(fgt[t], NULL);
                        last_actual = fga[t].actual_qos;
                        if (vk == 1) agg += fga[t].value;       /* aggregate GFLOP/s */
                        else if (fga[t].value > agg) agg = fga[t].value; /* worst-case latency */
                    }
                    if (r >= warmup) samples[r - warmup] = agg;
                }
                push_row("mixed_interference", kname, "USER_INTERACTIVE",
                         bench_qos_name(last_actual), fg_n, ws, prof->name,
                         unit, bench_compute_stats(samples, (size_t)reps), NAN, "N/A");
            }
        }

        atomic_store_explicit(&bg_stop, 1, memory_order_release);
        for (int b = 0; b < prof->bg_threads; ++b) {
            pthread_join(bg_tids[b], NULL);
        }
    }
    free(ring16m);
}

/* ---------------- Experiment 1F: Occupancy-forced tier probe ---------------- */

typedef struct {
    _Atomic int *running;
    _Atomic int *stop;
} occ_spinner_t;

static void *occ_spinner_fn(void *arg) {
    occ_spinner_t *s = (occ_spinner_t *)arg;
    bench_set_current_thread_qos(QOS_CLASS_USER_INTERACTIVE, NULL);
    float32x4_t m = vdupq_n_f32(g_fp_mult);
    float32x4_t a = vdupq_n_f32(g_fp_add);
    float32x4_t v0 = vdupq_n_f32(1.01f), v1 = vdupq_n_f32(1.02f);
    float32x4_t v2 = vdupq_n_f32(1.03f), v3 = vdupq_n_f32(1.04f);
    float32x4_t v4 = vdupq_n_f32(1.05f), v5 = vdupq_n_f32(1.06f);
    float32x4_t v6 = vdupq_n_f32(1.07f), v7 = vdupq_n_f32(1.08f);
    atomic_fetch_add_explicit(s->running, 1, memory_order_release);
    while (atomic_load_explicit(s->stop, memory_order_acquire) == 0) {
        for (int k = 0; k < 4096; ++k) {
            v0 = vfmaq_f32(a, v0, m); v1 = vfmaq_f32(a, v1, m);
            v2 = vfmaq_f32(a, v2, m); v3 = vfmaq_f32(a, v3, m);
            v4 = vfmaq_f32(a, v4, m); v5 = vfmaq_f32(a, v5, m);
            v6 = vfmaq_f32(a, v6, m); v7 = vfmaq_f32(a, v7, m);
        }
    }
    float32x4_t red = vaddq_f32(vaddq_f32(v0, v1), vaddq_f32(v2, v3));
    red = vaddq_f32(red, vaddq_f32(vaddq_f32(v4, v5), vaddq_f32(v6, v7)));
    bench_do_not_optimize_f32(vgetq_lane_f32(red, 0));
    return NULL;
}

static void run_occupancy_tier_probe(bool is_full, int warmup, int reps) {
    static const struct {
        const char *name;
        int spinners;
        qos_class_t probe_qos;
    } profiles[] = {
        {"occ0_ui",     0, QOS_CLASS_USER_INTERACTIVE},
        {"occ2ui_init", 2, QOS_CLASS_USER_INITIATED},
        {"occ2ui_def",  2, QOS_CLASS_DEFAULT},
        {"occ2ui_bg",   2, QOS_CLASS_BACKGROUND},
        {"occ6ui_util", 6, QOS_CLASS_UTILITY},
    };
    const size_t n_profiles = sizeof(profiles) / sizeof(profiles[0]);

    for (size_t i = 0; i < n_profiles; ++i) {
        pthread_t sp_tids[8];
        occ_spinner_t sp_args[8];
        _Atomic int running = 0;
        _Atomic int stop = 0;
        for (int k = 0; k < profiles[i].spinners; ++k) {
            sp_args[k].running = &running;
            sp_args[k].stop = &stop;
            pthread_create(&sp_tids[k], NULL, occ_spinner_fn, &sp_args[k]);
        }
        while (atomic_load_explicit(&running, memory_order_acquire) < profiles[i].spinners) {
            /* wait */
        }
        if (profiles[i].spinners > 0) {
            usleep(5000); /* allow scheduler to settle spinners onto S / S+P */
        }

        single_ctx_t ctx = {
            .qos = profiles[i].probe_qos,
            .is_full = is_full,
            .warmup = warmup,
            .reps = reps,
            .experiment = "occupancy_tier_probe",
            .bg_profile = profiles[i].name,
            .actual_qos = QOS_CLASS_UNSPECIFIED
        };
        pthread_t probe_tid;
        pthread_create(&probe_tid, NULL, single_thread_worker, &ctx);
        pthread_join(probe_tid, NULL);

        atomic_store_explicit(&stop, 1, memory_order_release);
        for (int k = 0; k < profiles[i].spinners; ++k) {
            pthread_join(sp_tids[k], NULL);
        }
    }
}

/* ---------------- Experiment 1G: Interference breakdown across working sets ---------------- */

static void run_interference_breakdown(bool is_full, int warmup, int reps) {
    static const bg_profile_t profiles[] = {
        {"bg_none",       0, QOS_CLASS_BACKGROUND,     false},
        {"bg_p4_compute", 4, QOS_CLASS_USER_INITIATED, false},
        {"bg_p4_stream",  4, QOS_CLASS_USER_INITIATED, true},
        {"bg_e6_stream",  6, QOS_CLASS_BACKGROUND,     true},
    };
    static const size_t sizes_bytes[] = {
        32*1024, 64*1024, 80*1024, 112*1024, 256*1024,
        4*1024*1024, 16*1024*1024, 32*1024*1024
    };
    const size_t n_profiles = sizeof(profiles) / sizeof(profiles[0]);
    const size_t n_sizes = sizeof(sizes_bytes) / sizeof(sizes_bytes[0]);
    const size_t bg_stream_bytes = is_full ? (64 * 1024 * 1024) : (16 * 1024 * 1024);

    chase_slot_t *rings[8] = {0};
    size_t lines[8] = {0};
    for (size_t s = 0; s < n_sizes; ++s) {
        rings[s] = build_chase_ring(sizes_bytes[s], &lines[s]);
        if (rings[s]) {
            (void)run_pointer_chase(rings[s], lines[s], 0);
        }
    }

    for (size_t pi = 0; pi < n_profiles; ++pi) {
        const bg_profile_t *prof = &profiles[pi];
        pthread_t bg_tids[8];
        bg_worker_t bg_args[8];
        _Atomic int bg_running = 0;
        _Atomic int bg_stop = 0;

        for (int b = 0; b < prof->bg_threads; ++b) {
            bg_args[b].qos = prof->bg_qos;
            bg_args[b].is_stream = prof->bg_stream;
            bg_args[b].stream_bytes = bg_stream_bytes;
            bg_args[b].running = &bg_running;
            bg_args[b].stop = &bg_stop;
            pthread_create(&bg_tids[b], NULL, bg_worker_fn, &bg_args[b]);
        }
        while (atomic_load_explicit(&bg_running, memory_order_acquire) < prof->bg_threads) {
            /* wait */
        }
        if (prof->bg_threads > 0) usleep(5000);

        for (size_t s = 0; s < n_sizes; ++s) {
            if (!rings[s]) continue;
            size_t ws = sizes_bytes[s];
            uint64_t hops;
            if (ws <= 256 * 1024) hops = is_full ? 2000000ULL : 500000ULL;
            else if (ws <= 4 * 1024 * 1024) hops = is_full ? 600000ULL : 150000ULL;
            else hops = is_full ? 250000ULL : 60000ULL;

            double samples[64];
            qos_class_t last_actual = QOS_CLASS_UNSPECIFIED;
            for (int r = 0; r < warmup + reps; ++r) {
                pthread_t fgt;
                _Atomic int ready = 0, go = 0;
                fg_worker_t fga = {
                    .victim_kind = 2,
                    .iters = hops,
                    .ring = rings[s],
                    .num_lines = lines[s],
                    .ready = &ready,
                    .go = &go,
                    .value = 0.0,
                    .actual_qos = QOS_CLASS_UNSPECIFIED
                };
                pthread_create(&fgt, NULL, fg_worker_fn, &fga);
                while (atomic_load_explicit(&ready, memory_order_acquire) < 1) {}
                atomic_store_explicit(&go, 1, memory_order_release);
                pthread_join(fgt, NULL);
                last_actual = fga.actual_qos;
                if (r >= warmup) samples[r - warmup] = fga.value;
            }
            push_row("interference_breakdown", "ptr_chase_128b", "USER_INTERACTIVE",
                     bench_qos_name(last_actual), 1, ws, prof->name,
                     "ns_per_hop", bench_compute_stats(samples, (size_t)reps), NAN, "N/A");
        }

        atomic_store_explicit(&bg_stop, 1, memory_order_release);
        for (int b = 0; b < prof->bg_threads; ++b) {
            pthread_join(bg_tids[b], NULL);
        }
    }

    for (size_t s = 0; s < n_sizes; ++s) {
        if (rings[s]) free(rings[s]);
    }
}

/* ---------------- Experiment 1H: Uninterrupted 6-thread parallel tier fingerprint ---------------- */

#define PAR_FINGERPRINT_N 6
#define PAR_FP_SIZES 15
static const size_t k_par_fp_sizes[PAR_FP_SIZES] = {
    32*1024, 48*1024, 64*1024, 80*1024, 96*1024, 112*1024, 128*1024, 160*1024,
    256*1024, 4*1024*1024, 8*1024*1024, 12*1024*1024, 16*1024*1024, 20*1024*1024, 24*1024*1024
};

typedef struct {
    _Atomic int count;
    _Atomic int generation;
} spin_barrier_t;

static void spin_barrier_wait(spin_barrier_t *b, int total) {
    int gen = atomic_load_explicit(&b->generation, memory_order_acquire);
    if (atomic_fetch_add_explicit(&b->count, 1, memory_order_acq_rel) == total - 1) {
        atomic_store_explicit(&b->count, 0, memory_order_relaxed);
        atomic_fetch_add_explicit(&b->generation, 1, memory_order_release);
    } else {
        while (atomic_load_explicit(&b->generation, memory_order_acquire) == gen) {
            /* pure user-space spin: no yield/syscall */
        }
    }
}

typedef struct {
    int tid;
    qos_class_t qos;
    qos_class_t actual_qos;
    bool is_full;
    int warmup;
    int reps;
    spin_barrier_t *bar;
    chase_slot_t *ring_pool;
    uint32_t *perm_pool;
    double indep_samples[32];
    double chase_samples[PAR_FP_SIZES][32];
} par_fp_worker_t;

static void *par_fp_worker_fn(void *arg) {
    par_fp_worker_t *w = (par_fp_worker_t *)arg;
    bench_set_current_thread_qos(w->qos, &w->actual_qos);
    /* Pre-fault entire 24MB buffer before synchronized session */
    const size_t max_lines = (24 * 1024 * 1024) / CACHELINE_BYTES;
    memset(w->ring_pool, 0, max_lines * sizeof(chase_slot_t));

    /* Pre-build rings in-place? No, build each size at barrier right before warmup/measure
       so all 6 threads stay strictly in user-space throughout the entire session. */
    spin_barrier_wait(w->bar, PAR_FINGERPRINT_N);

    uint64_t fp_iters = w->is_full ? 4000000ULL : 1000000ULL;
    for (int r = 0; r < w->warmup + w->reps; ++r) {
        double gf = run_indep_fp32_fma(fp_iters, NULL);
        if (r >= w->warmup) w->indep_samples[r - w->warmup] = gf;
    }

    for (size_t s = 0; s < PAR_FP_SIZES; ++s) {
        size_t ws = k_par_fp_sizes[s];
        size_t num_lines = 0;
        init_chase_ring_inplace(w->ring_pool, w->perm_pool, ws, &num_lines);
        spin_barrier_wait(w->bar, PAR_FINGERPRINT_N);

        uint64_t hops;
        if (ws <= 256 * 1024) hops = w->is_full ? 2500000ULL : 600000ULL;
        else if (ws <= 4 * 1024 * 1024) hops = w->is_full ? 600000ULL : 150000ULL;
        else hops = w->is_full ? 250000ULL : 60000ULL;

        (void)run_pointer_chase(w->ring_pool, (num_lines > hops) ? num_lines : hops, 0);
        for (int r = 0; r < w->warmup + w->reps; ++r) {
            double ns = run_pointer_chase(w->ring_pool, hops, (uint32_t)((r * 17) % num_lines));
            if (r >= w->warmup) w->chase_samples[s][r - w->warmup] = ns;
        }
        spin_barrier_wait(w->bar, PAR_FINGERPRINT_N);
    }
    return NULL;
}

static void run_parallel_tier_fingerprint(bool is_full, int warmup, int reps) {
    static const struct {
        const char *prefix;
        qos_class_t qos;
    } groups[] = {
        {"par6_ui", QOS_CLASS_USER_INTERACTIVE},
        {"par6_bg", QOS_CLASS_BACKGROUND},
    };
    const size_t max_lines = (24 * 1024 * 1024) / CACHELINE_BYTES;
    chase_slot_t *pools[PAR_FINGERPRINT_N] = {0};
    uint32_t *perms[PAR_FINGERPRINT_N] = {0};
    for (int t = 0; t < PAR_FINGERPRINT_N; ++t) {
        if (posix_memalign((void **)&pools[t], CACHELINE_BYTES, max_lines * sizeof(chase_slot_t)) != 0) {
            pools[t] = NULL;
        }
        perms[t] = (uint32_t *)malloc(max_lines * sizeof(uint32_t));
    }

    int p_warm = is_full ? 2 : 1;
    int p_reps = is_full ? 7 : 3;

    for (size_t gi = 0; gi < 2; ++gi) {
        spin_barrier_t bar = {0, 0};
        pthread_t tids[PAR_FINGERPRINT_N];
        par_fp_worker_t args[PAR_FINGERPRINT_N];
        for (int t = 0; t < PAR_FINGERPRINT_N; ++t) {
            memset(&args[t], 0, sizeof(args[t]));
            args[t].tid = t;
            args[t].qos = groups[gi].qos;
            args[t].is_full = is_full;
            args[t].warmup = p_warm;
            args[t].reps = p_reps;
            args[t].bar = &bar;
            args[t].ring_pool = pools[t];
            args[t].perm_pool = perms[t];
            pthread_create(&tids[t], NULL, par_fp_worker_fn, &args[t]);
        }
        for (int t = 0; t < PAR_FINGERPRINT_N; ++t) {
            pthread_join(tids[t], NULL);
        }
        (void)warmup; (void)reps;
        for (int t = 0; t < PAR_FINGERPRINT_N; ++t) {
            char label[32];
            snprintf(label, sizeof(label), "%s_t%d", groups[gi].prefix, t);
            const char *qreq = bench_qos_name(groups[gi].qos);
            const char *qact = bench_qos_name(args[t].actual_qos);
            push_row("parallel_tier_fingerprint", "indep_fp32_fma", qreq, qact,
                     PAR_FINGERPRINT_N, 0, label, "gflops",
                     bench_compute_stats(args[t].indep_samples, (size_t)p_reps), NAN, "N/A");
            for (size_t s = 0; s < PAR_FP_SIZES; ++s) {
                push_row("parallel_tier_fingerprint", "ptr_chase_128b", qreq, qact,
                         PAR_FINGERPRINT_N, k_par_fp_sizes[s], label, "ns_per_hop",
                         bench_compute_stats(args[t].chase_samples[s], (size_t)p_reps), NAN, "N/A");
            }
        }
    }

    for (int t = 0; t < PAR_FINGERPRINT_N; ++t) {
        free(pools[t]);
        free(perms[t]);
    }
}

int main(int argc, char **argv) {
    bench_cli_opts_t opts;
    if (!bench_parse_common_args(argc, argv, &opts)) {
        return 1;
    }
    if (bench_ensure_dir(opts.out_dir) != 0) {
        fprintf(stderr, "Failed to create output dir: %s\n", opts.out_dir);
        return 1;
    }

    bool run_base = (strcmp(opts.suite, "all") == 0 || strcmp(opts.suite, "base") == 0);
    bool run_ext  = (strcmp(opts.suite, "all") == 0 || strcmp(opts.suite, "ext") == 0);

    bench_meta_t meta;
    bench_meta_collect_start(&meta, "cpu_tiers", opts.mode_name);

    int warmup = opts.is_full ? 5 : 2;
    int reps   = opts.is_full ? 15 : 5;

    uint64_t t_start = bench_now_ns();
    printf("[cpu_tiers] mode=%s suite=%s tag=%s warmup=%d reps=%d ncpu=%d perflevels=%d\n",
           opts.mode_name, opts.suite, opts.tag, warmup, reps, meta.ncpu, meta.nperflevels);

    if (run_base) {
        /* Exp 1A, 1B, 1C across all 5 QoS classes */
        for (size_t i = 0; i < 5; ++i) {
            single_ctx_t ctx = {
                .qos = BENCH_QOS_ALL[i].qos_class,
                .is_full = opts.is_full,
                .warmup = warmup,
                .reps = reps,
                .experiment = "",
                .bg_profile = "bg_none",
                .actual_qos = QOS_CLASS_UNSPECIFIED
            };
            pthread_t tid;
            pthread_create(&tid, NULL, single_thread_worker, &ctx);
            pthread_join(tid, NULL);
        }
        printf("[cpu_tiers] single-thread QoS + cache sweep done (%.2fs)\n",
               (double)(bench_now_ns() - t_start) / 1e9);

        /* Exp 1D: thread-count sweep */
        run_thread_sweep(opts.is_full, warmup, reps);
        printf("[cpu_tiers] thread sweep done (%.2fs)\n",
               (double)(bench_now_ns() - t_start) / 1e9);

        /* Exp 1E: mixed-load interference */
        run_mixed_interference(opts.is_full, warmup, reps);
        printf("[cpu_tiers] mixed interference done (%.2fs)\n",
               (double)(bench_now_ns() - t_start) / 1e9);
    }

    if (run_ext) {
        /* Exp 1F: occupancy-forced tier probing */
        run_occupancy_tier_probe(opts.is_full, warmup, reps);
        printf("[cpu_tiers] occupancy tier probe done (%.2fs)\n",
               (double)(bench_now_ns() - t_start) / 1e9);

        /* Exp 1G: interference working-set breakdown */
        run_interference_breakdown(opts.is_full, warmup, reps);
        printf("[cpu_tiers] interference breakdown done (%.2fs)\n",
               (double)(bench_now_ns() - t_start) / 1e9);

        /* Exp 1H: uninterrupted 6-thread parallel S/P/E fingerprint */
        run_parallel_tier_fingerprint(opts.is_full, warmup, reps);
        printf("[cpu_tiers] parallel tier fingerprint done (%.2fs)\n",
               (double)(bench_now_ns() - t_start) / 1e9);
    }

    bench_meta_collect_end(&meta);

    char csv_path[1024], jsonl_path[1024], meta_path[1024];
    snprintf(csv_path, sizeof(csv_path), "%s/cpu_tiers_%s.csv", opts.out_dir, opts.tag);
    snprintf(jsonl_path, sizeof(jsonl_path), "%s/cpu_tiers_%s.jsonl", opts.out_dir, opts.tag);
    snprintf(meta_path, sizeof(meta_path), "%s/cpu_tiers_%s_meta.json", opts.out_dir, opts.tag);

    FILE *csv = fopen(csv_path, "w");
    FILE *jsonl = fopen(jsonl_path, "w");
    if (!csv || !jsonl) {
        fprintf(stderr, "Failed to open output files in %s\n", opts.out_dir);
        if (csv) fclose(csv);
        if (jsonl) fclose(jsonl);
        return 1;
    }

    tier_logger_t logger;
    logger.csv = csv;
    logger.jsonl = jsonl;
    logger.meta = &meta;
    bench_format_swap_csv(&meta.swap_start, logger.swap_start_csv, sizeof(logger.swap_start_csv));
    bench_format_swap_csv(&meta.swap_end, logger.swap_end_csv, sizeof(logger.swap_end_csv));

    logger_write_header(csv);
    for (size_t i = 0; i < g_num_rows; ++i) {
        const result_row_t *r = &g_rows[i];
        logger_record(&logger, r->experiment, r->kernel, r->qos_req, r->qos_actual,
                      r->threads, r->working_set_bytes, r->bg_profile,
                      r->unit, &r->stats, r->aux_metric, r->aux_unit);
    }
    fclose(csv);
    fclose(jsonl);
    bench_meta_write_json(&meta, meta_path);

    printf("[cpu_tiers] wrote %zu rows to %s (total %.2fs)\n",
           g_num_rows, csv_path, (double)(bench_now_ns() - t_start) / 1e9);
    return 0;
}
