#include "bench_common.h"

#include <Accelerate/Accelerate.h>
#include <arm_neon.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <time.h>
#include <unistd.h>

#define CACHELINE_BYTES 128

static volatile float g_scalar_s = 1.000123f;
static volatile float g_fp_mult = 1.00000012f;
static volatile float g_fp_add = 0.00000024f;

typedef enum {
    STREAM_COPY = 0,
    STREAM_SCALE,
    STREAM_ADD,
    STREAM_TRIAD
} stream_op_t;

typedef struct {
    stream_op_t op;
    float *a;
    const float *b;
    const float *c;
    size_t start;
    size_t end;
    float scalar;
    _Atomic int *ready;
    _Atomic int *go;
    qos_class_t qos;
} stream_worker_t;

static void *stream_worker_fn(void *arg) {
    stream_worker_t *w = (stream_worker_t *)arg;
    bench_set_current_thread_qos(w->qos, NULL);
    atomic_fetch_add_explicit(w->ready, 1, memory_order_release);
    while (atomic_load_explicit(w->go, memory_order_acquire) == 0) {
        /* spin wait */
    }

    size_t i = w->start;
    const size_t end = w->end;
    float *a = w->a;
    const float *b = w->b;
    const float *c = w->c;
    const float s = w->scalar;
    const float32x4_t vs = vdupq_n_f32(s);

    switch (w->op) {
        case STREAM_COPY:
            for (; i + 16 <= end; i += 16) {
                vst1q_f32(a + i,      vld1q_f32(b + i));
                vst1q_f32(a + i + 4,  vld1q_f32(b + i + 4));
                vst1q_f32(a + i + 8,  vld1q_f32(b + i + 8));
                vst1q_f32(a + i + 12, vld1q_f32(b + i + 12));
            }
            for (; i < end; ++i) a[i] = b[i];
            break;
        case STREAM_SCALE:
            for (; i + 16 <= end; i += 16) {
                vst1q_f32(a + i,      vmulq_f32(vs, vld1q_f32(b + i)));
                vst1q_f32(a + i + 4,  vmulq_f32(vs, vld1q_f32(b + i + 4)));
                vst1q_f32(a + i + 8,  vmulq_f32(vs, vld1q_f32(b + i + 8)));
                vst1q_f32(a + i + 12, vmulq_f32(vs, vld1q_f32(b + i + 12)));
            }
            for (; i < end; ++i) a[i] = s * b[i];
            break;
        case STREAM_ADD:
            for (; i + 16 <= end; i += 16) {
                vst1q_f32(a + i,      vaddq_f32(vld1q_f32(b + i),      vld1q_f32(c + i)));
                vst1q_f32(a + i + 4,  vaddq_f32(vld1q_f32(b + i + 4),  vld1q_f32(c + i + 4)));
                vst1q_f32(a + i + 8,  vaddq_f32(vld1q_f32(b + i + 8),  vld1q_f32(c + i + 8)));
                vst1q_f32(a + i + 12, vaddq_f32(vld1q_f32(b + i + 12), vld1q_f32(c + i + 12)));
            }
            for (; i < end; ++i) a[i] = b[i] + c[i];
            break;
        case STREAM_TRIAD:
            for (; i + 16 <= end; i += 16) {
                vst1q_f32(a + i,      vfmaq_f32(vld1q_f32(b + i),      vs, vld1q_f32(c + i)));
                vst1q_f32(a + i + 4,  vfmaq_f32(vld1q_f32(b + i + 4),  vs, vld1q_f32(c + i + 4)));
                vst1q_f32(a + i + 8,  vfmaq_f32(vld1q_f32(b + i + 8),  vs, vld1q_f32(c + i + 8)));
                vst1q_f32(a + i + 12, vfmaq_f32(vld1q_f32(b + i + 12), vs, vld1q_f32(c + i + 12)));
            }
            for (; i < end; ++i) a[i] = b[i] + s * c[i];
            break;
    }
    return NULL;
}

typedef struct {
    qos_class_t qos;
    uint64_t iters;
    _Atomic int *ready;
    _Atomic int *go;
} neon_worker_t;

static void *neon_peak_worker_fn(void *arg) {
    neon_worker_t *w = (neon_worker_t *)arg;
    bench_set_current_thread_qos(w->qos, NULL);
    float32x4_t m = vdupq_n_f32(g_fp_mult);
    float32x4_t a0 = vdupq_n_f32(g_fp_add + 0.0001f);
    float32x4_t a1 = vdupq_n_f32(g_fp_add + 0.0002f);
    float32x4_t a2 = vdupq_n_f32(g_fp_add + 0.0003f);
    float32x4_t a3 = vdupq_n_f32(g_fp_add + 0.0004f);

    float32x4_t v0  = vdupq_n_f32(1.01f), v1  = vdupq_n_f32(1.02f);
    float32x4_t v2  = vdupq_n_f32(1.03f), v3  = vdupq_n_f32(1.04f);
    float32x4_t v4  = vdupq_n_f32(1.05f), v5  = vdupq_n_f32(1.06f);
    float32x4_t v6  = vdupq_n_f32(1.07f), v7  = vdupq_n_f32(1.08f);
    float32x4_t v8  = vdupq_n_f32(1.09f), v9  = vdupq_n_f32(1.10f);
    float32x4_t v10 = vdupq_n_f32(1.11f), v11 = vdupq_n_f32(1.12f);

    atomic_fetch_add_explicit(w->ready, 1, memory_order_release);
    while (atomic_load_explicit(w->go, memory_order_acquire) == 0) {
        /* spin wait */
    }
    for (uint64_t i = 0; i < w->iters; ++i) {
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
    float32x4_t s = vaddq_f32(vaddq_f32(vaddq_f32(v0, v1), vaddq_f32(v2, v3)),
                              vaddq_f32(vaddq_f32(v4, v5), vaddq_f32(v6, v7)));
    s = vaddq_f32(s, vaddq_f32(vaddq_f32(v8, v9), vaddq_f32(v10, v11)));
    bench_do_not_optimize_f32(vgetq_lane_f32(s, 0) + vgetq_lane_f32(s, 3));
    return NULL;
}

/* Throughput peak: 24 accumulating streams (enough in-flight FMAs to cover latency x pipes)
   and chunked dynamic work sharing, so fast cores are not left idle waiting for E-core stragglers. */
#define NEON_DYN_CHUNK_ITERS 20000ULL
#define NEON_DYN_FLOPS_PER_ITER 192.0 /* 24 vectors * 4 lanes * 2 FLOPs */

typedef struct {
    qos_class_t qos;
    _Atomic int *ready;
    _Atomic int *go;
    _Atomic int64_t *chunks_left;
} neon_dyn_worker_t;

static void *neon_dyn_worker_fn(void *arg) {
    neon_dyn_worker_t *w = (neon_dyn_worker_t *)arg;
    bench_set_current_thread_qos(w->qos, NULL);
    const float32x4_t m = vdupq_n_f32(g_fp_mult);
    const float32x4_t a = vdupq_n_f32(g_fp_add);
#define NEON24(X) X(0) X(1) X(2) X(3) X(4) X(5) X(6) X(7) X(8) X(9) X(10) X(11) \
                  X(12) X(13) X(14) X(15) X(16) X(17) X(18) X(19) X(20) X(21) X(22) X(23)
#define NEON_DECL(k) float32x4_t v##k = vdupq_n_f32(1.0f + 0.01f * (float)(k));
#define NEON_STEP(k) v##k = vfmaq_f32(v##k, m, a);
#define NEON_SUM(k) s = vaddq_f32(s, v##k);
    NEON24(NEON_DECL)
    atomic_fetch_add_explicit(w->ready, 1, memory_order_release);
    while (atomic_load_explicit(w->go, memory_order_acquire) == 0) {
        /* spin wait */
    }
    while (atomic_fetch_sub_explicit(w->chunks_left, 1, memory_order_relaxed) > 0) {
        for (uint64_t i = 0; i < NEON_DYN_CHUNK_ITERS; ++i) {
            NEON24(NEON_STEP)
        }
    }
    float32x4_t s = vdupq_n_f32(0.0f);
    NEON24(NEON_SUM)
    bench_do_not_optimize_f32(vgetq_lane_f32(s, 0) + vgetq_lane_f32(s, 3));
    return NULL;
}

typedef struct {
    char backend[24];
    char kernel[32];
    char qos[24];
    int threads;
    size_t problem_size;
    double bytes_per_iter;
    double flops_per_iter;
    double ai;
    bench_stats_t time_ms;
    bench_stats_t bw_gbps;
    bench_stats_t gflops;
    double eff_cpu_threads; /* NAN when not measured -> null in JSONL */
} roof_row_t;

#define MAX_ROOF_ROWS 256
static roof_row_t g_rows[MAX_ROOF_ROWS];
static size_t g_num_rows = 0;

static void push_roof_row_ex(const char *backend, const char *kernel, const char *qos,
                             int threads, size_t problem_size,
                             double bytes_per_iter, double flops_per_iter,
                             bench_stats_t time_ms, bench_stats_t bw_gbps, bench_stats_t gflops,
                             double eff_cpu_threads) {
    if (g_num_rows >= MAX_ROOF_ROWS) return;
    roof_row_t *r = &g_rows[g_num_rows++];
    snprintf(r->backend, sizeof(r->backend), "%s", backend);
    snprintf(r->kernel, sizeof(r->kernel), "%s", kernel);
    snprintf(r->qos, sizeof(r->qos), "%s", qos);
    r->threads = threads;
    r->problem_size = problem_size;
    r->bytes_per_iter = bytes_per_iter;
    r->flops_per_iter = flops_per_iter;
    r->ai = (bytes_per_iter > 0.0) ? (flops_per_iter / bytes_per_iter) : 0.0;
    r->time_ms = time_ms;
    r->bw_gbps = bw_gbps;
    r->gflops = gflops;
    r->eff_cpu_threads = eff_cpu_threads;
}

static void push_roof_row(const char *backend, const char *kernel, const char *qos,
                          int threads, size_t problem_size,
                          double bytes_per_iter, double flops_per_iter,
                          bench_stats_t time_ms, bench_stats_t bw_gbps, bench_stats_t gflops) {
    push_roof_row_ex(backend, kernel, qos, threads, problem_size,
                     bytes_per_iter, flops_per_iter, time_ms, bw_gbps, gflops, NAN);
}

static void write_outputs(const bench_meta_t *meta, const char *out_dir, const char *tag) {
    char csv_path[1024], jsonl_path[1024], meta_path[1024];
    snprintf(csv_path, sizeof(csv_path), "%s/roofline_cpu_%s.csv", out_dir, tag);
    snprintf(jsonl_path, sizeof(jsonl_path), "%s/roofline_cpu_%s.jsonl", out_dir, tag);
    snprintf(meta_path, sizeof(meta_path), "%s/roofline_cpu_%s_meta.json", out_dir, tag);

    FILE *csv = fopen(csv_path, "w");
    FILE *jsonl = fopen(jsonl_path, "w");
    if (!csv || !jsonl) {
        if (csv) fclose(csv);
        if (jsonl) fclose(jsonl);
        fprintf(stderr, "Failed to open output files in %s\n", out_dir);
        return;
    }

    char swap_s[32], swap_e[32];
    bench_format_swap_csv(&meta->swap_start, swap_s, sizeof(swap_s));
    bench_format_swap_csv(&meta->swap_end, swap_e, sizeof(swap_e));

    fprintf(csv,
            "run_id,timestamp,mode,backend,kernel,qos,threads,problem_size,"
            "bytes_per_iter,flops_per_iter,arithmetic_intensity,"
            "time_median_ms,time_iqr_ms,bandwidth_median_gbps,bandwidth_iqr_gbps,"
            "gflops_median,gflops_iqr,"
            "git_commit,git_dirty,ac_power,low_power_mode,"
            "swap_used_start_mb,swap_used_end_mb,freq_mhz,power_mw\n");

    for (size_t i = 0; i < g_num_rows; ++i) {
        const roof_row_t *r = &g_rows[i];
        fprintf(csv,
                "%s,%s,%s,%s,%s,%s,%d,%zu,%.0f,%.0f,%.6f,"
                "%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,"
                "%s,%s,%s,%s,%s,%s,N/A,N/A\n",
                meta->run_id, meta->timestamp, meta->mode,
                r->backend, r->kernel, r->qos, r->threads, r->problem_size,
                r->bytes_per_iter, r->flops_per_iter, r->ai,
                r->time_ms.median, r->time_ms.iqr,
                r->bw_gbps.median, r->bw_gbps.iqr,
                r->gflops.median, r->gflops.iqr,
                meta->git_commit, meta->git_dirty, meta->ac_power, meta->low_power_mode,
                swap_s, swap_e);

        fprintf(jsonl,
                "{\"run_id\":\"%s\",\"timestamp\":\"%s\",\"mode\":\"%s\","
                "\"backend\":\"%s\",\"kernel\":\"%s\",\"qos\":\"%s\",\"threads\":%d,"
                "\"problem_size\":%zu,\"bytes_per_iter\":%.0f,\"flops_per_iter\":%.0f,"
                "\"arithmetic_intensity\":%.6f,"
                "\"time_median_ms\":%.6f,\"time_iqr_ms\":%.6f,"
                "\"bandwidth_median_gbps\":%.6f,\"bandwidth_iqr_gbps\":%.6f,"
                "\"gflops_median\":%.6f,\"gflops_iqr\":%.6f,"
                "\"eff_cpu_threads\":",
                meta->run_id, meta->timestamp, meta->mode,
                r->backend, r->kernel, r->qos, r->threads,
                r->problem_size, r->bytes_per_iter, r->flops_per_iter, r->ai,
                r->time_ms.median, r->time_ms.iqr,
                r->bw_gbps.median, r->bw_gbps.iqr,
                r->gflops.median, r->gflops.iqr);
        if (isnan(r->eff_cpu_threads)) {
            fprintf(jsonl, "null,");
        } else {
            fprintf(jsonl, "%.4f,", r->eff_cpu_threads);
        }
        fprintf(jsonl,
                "\"git_commit\":%s%s%s,\"git_dirty\":%s,"
                "\"ac_power\":%s%s%s,\"low_power_mode\":%s,"
                "\"swap_used_start_mb\":%s,\"swap_used_end_mb\":%s,"
                "\"freq_mhz\":null,\"power_mw\":null}\n",
                strcmp(meta->git_commit, "N/A") == 0 ? "" : "\"",
                strcmp(meta->git_commit, "N/A") == 0 ? "null" : meta->git_commit,
                strcmp(meta->git_commit, "N/A") == 0 ? "" : "\"",
                (strcmp(meta->git_dirty, "true") == 0 || strcmp(meta->git_dirty, "false") == 0) ? meta->git_dirty : "null",
                strcmp(meta->ac_power, "N/A") == 0 ? "" : "\"",
                strcmp(meta->ac_power, "N/A") == 0 ? "null" : meta->ac_power,
                strcmp(meta->ac_power, "N/A") == 0 ? "" : "\"",
                (strcmp(meta->low_power_mode, "0") == 0 || strcmp(meta->low_power_mode, "1") == 0) ? meta->low_power_mode : "null",
                meta->swap_start.valid ? swap_s : "null",
                meta->swap_end.valid ? swap_e : "null");
    }

    fclose(csv);
    fclose(jsonl);
    bench_meta_write_json(meta, meta_path);
    printf("[roofline_cpu] wrote %zu rows to %s\n", g_num_rows, csv_path);
}

static double rusage_cpu_sec(void) {
    struct rusage ru;
    if (getrusage(RUSAGE_SELF, &ru) != 0) return 0.0;
    return (double)ru.ru_utime.tv_sec + (double)ru.ru_utime.tv_usec / 1e6 +
           (double)ru.ru_stime.tv_sec + (double)ru.ru_stime.tv_usec / 1e6;
}

/* CPU time of the calling thread only (excludes occupancy spinners in the same process) */
static double thread_cpu_sec(void) {
    return (double)clock_gettime_nsec_np(CLOCK_THREAD_CPUTIME_ID) / 1e9;
}

typedef struct {
    _Atomic int *running;
    _Atomic int *stop;
} acc_spinner_t;

static void *acc_spinner_fn(void *arg) {
    acc_spinner_t *s = (acc_spinner_t *)arg;
    bench_set_current_thread_qos(QOS_CLASS_USER_INTERACTIVE, NULL);
    float32x4_t m = vdupq_n_f32(g_fp_mult);
    float32x4_t a = vdupq_n_f32(g_fp_add);
    float32x4_t v0 = vdupq_n_f32(1.01f), v1 = vdupq_n_f32(1.02f);
    float32x4_t v2 = vdupq_n_f32(1.03f), v3 = vdupq_n_f32(1.04f);
    atomic_fetch_add_explicit(s->running, 1, memory_order_release);
    while (atomic_load_explicit(s->stop, memory_order_acquire) == 0) {
        for (int k = 0; k < 4096; ++k) {
            v0 = vfmaq_f32(a, v0, m); v1 = vfmaq_f32(a, v1, m);
            v2 = vfmaq_f32(a, v2, m); v3 = vfmaq_f32(a, v3, m);
        }
    }
    bench_do_not_optimize_f32(vgetq_lane_f32(vaddq_f32(v0, v1), 0) + vgetq_lane_f32(vaddq_f32(v2, v3), 0));
    return NULL;
}

typedef struct {
    qos_class_t qos;
    int N;
    int iters;
    int warmup;
    int reps;
    /* true: process-wide CPU time (also sees BLAS helper threads); only valid without spinners.
       false: calling-thread CPU time (cannot see helper threads). */
    bool process_cpu;
    float *A, *B, *C;
    _Atomic int *ready;
    _Atomic int *go;
    double ms_samples[32];
    double bw_samples[32];
    double gf_samples[32];
    double eff_samples[32];
} par_gemm_ctx_t;

static void *st_gemm_probe_fn(void *arg) {
    par_gemm_ctx_t *p = (par_gemm_ctx_t *)arg;
    bench_set_current_thread_qos(p->qos, NULL);
    /* BLASSetThreading is thread-local on macOS vecLib! Must be called inside worker. */
    BLASSetThreading(BLAS_THREADING_SINGLE_THREADED);
    int N = p->N;
    size_t count = (size_t)N * (size_t)N;
    double flops = 2.0 * (double)N * (double)N * (double)N;
    double bytes = 3.0 * (double)count * sizeof(float);
    for (int r = 0; r < p->warmup + p->reps; ++r) {
        double cpu0 = p->process_cpu ? rusage_cpu_sec() : thread_cpu_sec();
        uint64_t t0 = bench_now_ns();
        cblas_sgemm(CblasRowMajor, CblasNoTrans, CblasNoTrans,
                    N, N, N, 1.0f, p->A, N, p->B, N, 0.0f, p->C, N);
        uint64_t t1 = bench_now_ns();
        double cpu1 = p->process_cpu ? rusage_cpu_sec() : thread_cpu_sec();
        bench_do_not_optimize_f32(p->C[count / 2] + p->C[count - 1]);
        double dt_ns = (double)((t1 > t0) ? (t1 - t0) : 1);
        if (r >= p->warmup) {
            p->ms_samples[r - p->warmup] = dt_ns / 1e6;
            p->bw_samples[r - p->warmup] = bytes / dt_ns;
            p->gf_samples[r - p->warmup] = flops / dt_ns;
            p->eff_samples[r - p->warmup] = (cpu1 - cpu0) / (dt_ns / 1e9);
        }
    }
    return NULL;
}

static void *par_gemm_worker_fn(void *arg) {
    par_gemm_ctx_t *p = (par_gemm_ctx_t *)arg;
    bench_set_current_thread_qos(QOS_CLASS_USER_INTERACTIVE, NULL);
    /* BLASSetThreading is thread-local on macOS vecLib! Must be called inside worker. */
    BLASSetThreading(BLAS_THREADING_SINGLE_THREADED);
    int N = p->N;
    size_t count = (size_t)N * (size_t)N;
    atomic_fetch_add_explicit(p->ready, 1, memory_order_release);
    while (atomic_load_explicit(p->go, memory_order_acquire) == 0) {}
    for (int k = 0; k < p->iters; ++k) {
        cblas_sgemm(CblasRowMajor, CblasNoTrans, CblasNoTrans,
                    N, N, N, 1.0f, p->A, N, p->B, N, 0.0f, p->C, N);
    }
    bench_do_not_optimize_f32(p->C[count / 2]);
    return NULL;
}

static void run_accelerate_scaling(bool is_full, int warmup, int reps, int ncpu) {
    /* 1) BLAS_THREADING_MULTI_THREADED with getrusage effective thread measurement */
    BLASSetThreading(BLAS_THREADING_MULTI_THREADED);
    static const int smoke_mt[] = {512, 1024, 2048};
    static const int full_mt[]  = {512, 1024, 2048, 4096};
    const int *mt_sizes = is_full ? full_mt : smoke_mt;
    const size_t n_mt = is_full ? (sizeof(full_mt) / sizeof(full_mt[0]))
                                : (sizeof(smoke_mt) / sizeof(smoke_mt[0]));

    for (size_t gi = 0; gi < n_mt; ++gi) {
        int N = mt_sizes[gi];
        size_t count = (size_t)N * (size_t)N;
        size_t mat_bytes = count * sizeof(float);
        float *A = NULL, *B = NULL, *C = NULL;
        if (posix_memalign((void **)&A, CACHELINE_BYTES, mat_bytes) != 0 ||
            posix_memalign((void **)&B, CACHELINE_BYTES, mat_bytes) != 0 ||
            posix_memalign((void **)&C, CACHELINE_BYTES, mat_bytes) != 0) {
            continue;
        }
        for (size_t i = 0; i < count; ++i) {
            A[i] = 0.001f * (float)(i % 17 + 1);
            B[i] = 0.001f * (float)(i % 13 + 1);
            C[i] = 0.0f;
        }
        double flops = 2.0 * (double)N * (double)N * (double)N;
        double bytes = 3.0 * (double)mat_bytes;
        double ms_s[32], bw_s[32], gf_s[32], eff_s[32];
        for (int r = 0; r < warmup + reps; ++r) {
            double cpu0 = rusage_cpu_sec();
            uint64_t t0 = bench_now_ns();
            cblas_sgemm(CblasRowMajor, CblasNoTrans, CblasNoTrans,
                        N, N, N, 1.0f, A, N, B, N, 0.0f, C, N);
            uint64_t t1 = bench_now_ns();
            double cpu1 = rusage_cpu_sec();
            bench_do_not_optimize_f32(C[count / 2] + C[count - 1]);
            double dt_ns = (double)((t1 > t0) ? (t1 - t0) : 1);
            if (r >= warmup) {
                ms_s[r - warmup] = dt_ns / 1e6;
                bw_s[r - warmup] = bytes / dt_ns;
                gf_s[r - warmup] = flops / dt_ns;
                eff_s[r - warmup] = (cpu1 - cpu0) / (dt_ns / 1e9);
            }
        }
        bench_stats_t eff_st = bench_compute_stats(eff_s, (size_t)reps);
        push_roof_row_ex("cpu_accelerate", "accelerate_sgemm_mt", "ACCEL_MT", ncpu,
                         (size_t)N, bytes, flops,
                         bench_compute_stats(ms_s, (size_t)reps),
                         bench_compute_stats(bw_s, (size_t)reps),
                         bench_compute_stats(gf_s, (size_t)reps),
                         eff_st.median);
        free(A); free(B); free(C);
    }

    /* 2) Single-threaded cblas_sgemm isolated per tier via register-only spinners */
    BLASSetThreading(BLAS_THREADING_SINGLE_THREADED);
    static const struct {
        const char *label;
        int spinners;
        qos_class_t qos;
    } st_profiles[] = {
        {"ACCEL_ST_OCC0_UI",   0, QOS_CLASS_USER_INTERACTIVE},
        {"ACCEL_ST_OCC2_INIT", 2, QOS_CLASS_USER_INITIATED},
        {"ACCEL_ST_OCC2_BG",   2, QOS_CLASS_BACKGROUND},
        {"ACCEL_ST_OCC6_UTIL", 6, QOS_CLASS_UTILITY},
    };
    static const int st_sizes[] = {1024, 2048};

    for (size_t pi = 0; pi < sizeof(st_profiles) / sizeof(st_profiles[0]); ++pi) {
        pthread_t sp_tids[8];
        acc_spinner_t sp_args[8];
        _Atomic int running = 0, stop = 0;
        for (int k = 0; k < st_profiles[pi].spinners; ++k) {
            sp_args[k].running = &running;
            sp_args[k].stop = &stop;
            pthread_create(&sp_tids[k], NULL, acc_spinner_fn, &sp_args[k]);
        }
        while (atomic_load_explicit(&running, memory_order_acquire) < st_profiles[pi].spinners) {}
        if (st_profiles[pi].spinners > 0) usleep(5000);

        for (size_t si = 0; si < 2; ++si) {
            int N = st_sizes[si];
            size_t count = (size_t)N * (size_t)N;
            size_t mat_bytes = count * sizeof(float);
            float *A = NULL, *B = NULL, *C = NULL;
            if (posix_memalign((void **)&A, CACHELINE_BYTES, mat_bytes) != 0 ||
                posix_memalign((void **)&B, CACHELINE_BYTES, mat_bytes) != 0 ||
                posix_memalign((void **)&C, CACHELINE_BYTES, mat_bytes) != 0) {
                continue;
            }
            for (size_t i = 0; i < count; ++i) {
                A[i] = 0.001f * (float)(i % 17 + 1);
                B[i] = 0.001f * (float)(i % 13 + 1);
                C[i] = 0.0f;
            }
            par_gemm_ctx_t ctx;
            memset(&ctx, 0, sizeof(ctx));
            ctx.qos = st_profiles[pi].qos;
            ctx.N = N;
            ctx.process_cpu = (st_profiles[pi].spinners == 0);
            ctx.warmup = warmup;
            ctx.reps = reps;
            ctx.A = A; ctx.B = B; ctx.C = C;
            pthread_t tid;
            pthread_create(&tid, NULL, st_gemm_probe_fn, &ctx);
            pthread_join(tid, NULL);

            double flops = 2.0 * (double)N * (double)N * (double)N;
            double bytes = 3.0 * (double)mat_bytes;
            bench_stats_t eff_st = bench_compute_stats(ctx.eff_samples, (size_t)reps);
            push_roof_row_ex("cpu_accelerate", "accelerate_sgemm_st", st_profiles[pi].label, 1,
                             (size_t)N, bytes, flops,
                             bench_compute_stats(ctx.ms_samples, (size_t)reps),
                             bench_compute_stats(ctx.bw_samples, (size_t)reps),
                             bench_compute_stats(ctx.gf_samples, (size_t)reps),
                             eff_st.median);
            free(A); free(B); free(C);
        }

        atomic_store_explicit(&stop, 1, memory_order_release);
        for (int k = 0; k < st_profiles[pi].spinners; ++k) {
            pthread_join(sp_tids[k], NULL);
        }
    }

    /* 3) Parallel independent single-threaded cblas_sgemm across T threads.
       N=256/512 are footprint controls: they separate matrix-unit saturation (all N) from the
       N=1024-only decline caused by the 12 MB/thread working set. */
    static const int par_threads[] = {1, 2, 3, 4, 6, 8, 12};
    static const struct { int N, k_full, k_smoke; } par_cfgs[] = {
        {1024, 4, 1}, {512, 32, 8}, {256, 250, 60},
    };
    const size_t par_count = (size_t)1024 * (size_t)1024; /* largest N */
    const size_t par_bytes = par_count * sizeof(float);
    float *pA[12] = {0}, *pB[12] = {0}, *pC[12] = {0};
    for (int t = 0; t < 12; ++t) {
        if (posix_memalign((void **)&pA[t], CACHELINE_BYTES, par_bytes) == 0 &&
            posix_memalign((void **)&pB[t], CACHELINE_BYTES, par_bytes) == 0 &&
            posix_memalign((void **)&pC[t], CACHELINE_BYTES, par_bytes) == 0) {
            for (size_t i = 0; i < par_count; ++i) {
                pA[t][i] = 0.001f * (float)((i + (size_t)t) % 17 + 1);
                pB[t][i] = 0.001f * (float)((i + (size_t)t) % 13 + 1);
                pC[t][i] = 0.0f;
            }
        }
    }

    for (size_t ci = 0; ci < sizeof(par_cfgs) / sizeof(par_cfgs[0]); ++ci) {
    const int par_N = par_cfgs[ci].N;
    const int par_K = is_full ? par_cfgs[ci].k_full : par_cfgs[ci].k_smoke;
    for (size_t ti = 0; ti < sizeof(par_threads) / sizeof(par_threads[0]); ++ti) {
        int T = par_threads[ti];
        double total_flops = (double)T * (double)par_K * 2.0 * (double)par_N * (double)par_N * (double)par_N;
        double total_bytes = (double)T * (double)par_K * 3.0 * (double)((size_t)par_N * (size_t)par_N * sizeof(float));
        double ms_s[32], bw_s[32], gf_s[32], eff_s[32];
        int par_reps = is_full ? reps : 3;
        int par_warm = is_full ? warmup : 1;

        for (int r = 0; r < par_warm + par_reps; ++r) {
            pthread_t tids[12];
            par_gemm_ctx_t args[12];
            _Atomic int ready = 0, go = 0;
            for (int t = 0; t < T; ++t) {
                args[t].N = par_N;
                args[t].iters = par_K;
                args[t].A = pA[t]; args[t].B = pB[t]; args[t].C = pC[t];
                args[t].ready = &ready; args[t].go = &go;
                pthread_create(&tids[t], NULL, par_gemm_worker_fn, &args[t]);
            }
            while (atomic_load_explicit(&ready, memory_order_acquire) < T) {}
            double cpu0 = rusage_cpu_sec();
            uint64_t t0 = bench_now_ns();
            atomic_store_explicit(&go, 1, memory_order_release);
            for (int t = 0; t < T; ++t) pthread_join(tids[t], NULL);
            uint64_t t1 = bench_now_ns();
            double cpu1 = rusage_cpu_sec();
            double dt_ns = (double)((t1 > t0) ? (t1 - t0) : 1);
            if (r >= par_warm) {
                ms_s[r - par_warm] = dt_ns / 1e6;
                bw_s[r - par_warm] = total_bytes / dt_ns;
                gf_s[r - par_warm] = total_flops / dt_ns;
                eff_s[r - par_warm] = (cpu1 - cpu0) / (dt_ns / 1e9);
            }
        }
        bench_stats_t eff_st = bench_compute_stats(eff_s, (size_t)par_reps);
        push_roof_row_ex("cpu_accelerate", "accelerate_sgemm_parallel", "ACCEL_PAR_UI", T,
                         (size_t)par_N, total_bytes, total_flops,
                         bench_compute_stats(ms_s, (size_t)par_reps),
                         bench_compute_stats(bw_s, (size_t)par_reps),
                         bench_compute_stats(gf_s, (size_t)par_reps),
                         eff_st.median);
    }
    }
    for (int t = 0; t < 12; ++t) {
        free(pA[t]); free(pB[t]); free(pC[t]);
    }
    BLASSetThreading(BLAS_THREADING_MULTI_THREADED);
}

int main(int argc, char **argv) {
    bench_cli_opts_t opts;
    if (!bench_parse_common_args(argc, argv, &opts)) {
        return 1;
    }
    /* Must happen before any Accelerate BLAS call */
    if (opts.veclib_threads > 0) {
        char val[16];
        snprintf(val, sizeof(val), "%d", opts.veclib_threads);
        setenv("VECLIB_MAXIMUM_THREADS", val, 1);
    }
    if (bench_ensure_dir(opts.out_dir) != 0) {
        fprintf(stderr, "Failed to create output dir: %s\n", opts.out_dir);
        return 1;
    }

    bool run_base = (strcmp(opts.suite, "all") == 0 || strcmp(opts.suite, "base") == 0);
    bool run_accel_scale = (strcmp(opts.suite, "all") == 0 || strcmp(opts.suite, "accel_scale") == 0);

    bench_meta_t meta;
    bench_meta_collect_start(&meta, "roofline_cpu", opts.mode_name);

    const int warmup = opts.is_full ? 5 : 2;
    const int reps = opts.is_full ? 15 : 5;
    const size_t array_bytes = opts.is_full ? (128ULL * 1024 * 1024) : (32ULL * 1024 * 1024);
    const size_t n_elems = array_bytes / sizeof(float);

    uint64_t t_start = bench_now_ns();
    printf("[roofline_cpu] mode=%s suite=%s tag=%s array_bytes=%zuMB veclib_threads=%d\n",
           opts.mode_name, opts.suite, opts.tag, array_bytes / (1024 * 1024), opts.veclib_threads);

    if (run_base) {
        float *a = NULL, *b = NULL, *c = NULL;
        if (posix_memalign((void **)&a, CACHELINE_BYTES, array_bytes) != 0 ||
            posix_memalign((void **)&b, CACHELINE_BYTES, array_bytes) != 0 ||
            posix_memalign((void **)&c, CACHELINE_BYTES, array_bytes) != 0) {
            fprintf(stderr, "Allocation failed for STREAM arrays\n");
            return 1;
        }
        for (size_t i = 0; i < n_elems; ++i) {
            a[i] = 1.0f;
            b[i] = 2.0f + (float)(i & 7) * 0.1f;
            c[i] = 3.0f + (float)(i & 7) * 0.05f;
        }

        /* 1. STREAM-like bandwidth across thread counts */
        static const int thread_counts[] = {1, 2, 6, 12};
        static const struct {
            stream_op_t op;
            const char *name;
            double arrays_moved;
            double flops_per_elem;
        } stream_ops[] = {
            {STREAM_COPY,  "stream_copy",  2.0, 0.0},
            {STREAM_SCALE, "stream_scale", 2.0, 1.0},
            {STREAM_ADD,   "stream_add",   3.0, 1.0},
            {STREAM_TRIAD, "stream_triad", 3.0, 2.0},
        };

        for (size_t oi = 0; oi < sizeof(stream_ops) / sizeof(stream_ops[0]); ++oi) {
            double bytes = stream_ops[oi].arrays_moved * (double)n_elems * (double)sizeof(float);
            double flops = stream_ops[oi].flops_per_elem * (double)n_elems;
            for (size_t ti = 0; ti < sizeof(thread_counts) / sizeof(thread_counts[0]); ++ti) {
                int T = thread_counts[ti];
                double ms_s[32], bw_s[32], gf_s[32];

                for (int r = 0; r < warmup + reps; ++r) {
                    pthread_t tids[16];
                    stream_worker_t args[16];
                    _Atomic int ready = 0;
                    _Atomic int go = 0;
                    size_t chunk = n_elems / (size_t)T;
                    for (int t = 0; t < T; ++t) {
                        size_t s0 = (size_t)t * chunk;
                        size_t s1 = (t + 1 == T) ? n_elems : (s0 + chunk);
                        args[t].op = stream_ops[oi].op;
                        args[t].a = a;
                        args[t].b = b;
                        args[t].c = c;
                        args[t].start = s0;
                        args[t].end = s1;
                        args[t].scalar = g_scalar_s;
                        args[t].ready = &ready;
                        args[t].go = &go;
                        args[t].qos = QOS_CLASS_USER_INTERACTIVE;
                        pthread_create(&tids[t], NULL, stream_worker_fn, &args[t]);
                    }
                    while (atomic_load_explicit(&ready, memory_order_acquire) < T) {}
                    uint64_t t0 = bench_now_ns();
                    atomic_store_explicit(&go, 1, memory_order_release);
                    for (int t = 0; t < T; ++t) pthread_join(tids[t], NULL);
                    uint64_t t1 = bench_now_ns();
                    bench_do_not_optimize_f32(a[(size_t)r % n_elems]);

                    double dt_ns = (double)((t1 > t0) ? (t1 - t0) : 1);
                    if (r >= warmup) {
                        ms_s[r - warmup] = dt_ns / 1e6;
                        bw_s[r - warmup] = bytes / dt_ns;
                        gf_s[r - warmup] = flops / dt_ns;
                    }
                }
                push_roof_row("cpu_neon", stream_ops[oi].name, "USER_INTERACTIVE", T,
                              array_bytes, bytes, flops,
                              bench_compute_stats(ms_s, (size_t)reps),
                              bench_compute_stats(bw_s, (size_t)reps),
                              bench_compute_stats(gf_s, (size_t)reps));
            }
        }
        free(a);
        free(b);
        free(c);

        /* 2. Register-resident NEON FP32 FMA, 12 streams, FIXED work per thread. Completion is gated by
           the slowest core, so multi-thread rows are a lower bound, not a peak (see 2b). */
        const uint64_t neon_iters = opts.is_full ? 20000000ULL : 4000000ULL;
        for (size_t ti = 0; ti < sizeof(thread_counts) / sizeof(thread_counts[0]); ++ti) {
            int T = thread_counts[ti];
            double flops = (double)T * (double)neon_iters * 96.0;
            double bytes = (double)T * 128.0;
            double ms_s[32], bw_s[32], gf_s[32];

            for (int r = 0; r < warmup + reps; ++r) {
                pthread_t tids[16];
                neon_worker_t args[16];
                _Atomic int ready = 0;
                _Atomic int go = 0;
                for (int t = 0; t < T; ++t) {
                    args[t].qos = QOS_CLASS_USER_INTERACTIVE;
                    args[t].iters = neon_iters;
                    args[t].ready = &ready;
                    args[t].go = &go;
                    pthread_create(&tids[t], NULL, neon_peak_worker_fn, &args[t]);
                }
                while (atomic_load_explicit(&ready, memory_order_acquire) < T) {}
                uint64_t t0 = bench_now_ns();
                atomic_store_explicit(&go, 1, memory_order_release);
                for (int t = 0; t < T; ++t) pthread_join(tids[t], NULL);
                uint64_t t1 = bench_now_ns();

                double dt_ns = (double)((t1 > t0) ? (t1 - t0) : 1);
                if (r >= warmup) {
                    ms_s[r - warmup] = dt_ns / 1e6;
                    bw_s[r - warmup] = bytes / dt_ns;
                    gf_s[r - warmup] = flops / dt_ns;
                }
            }
            push_roof_row("cpu_neon", "neon_fp32_fma_peak", "USER_INTERACTIVE", T,
                          (size_t)neon_iters, bytes, flops,
                          bench_compute_stats(ms_s, (size_t)reps),
                          bench_compute_stats(bw_s, (size_t)reps),
                          bench_compute_stats(gf_s, (size_t)reps));
        }

        /* 2b. Dynamic-work 24-stream NEON FP32 FMA throughput peak */
        const int64_t dyn_chunks_per_thread = opts.is_full ? 500 : 100;
        for (size_t ti = 0; ti < sizeof(thread_counts) / sizeof(thread_counts[0]); ++ti) {
            int T = thread_counts[ti];
            const int64_t total_chunks = (int64_t)T * dyn_chunks_per_thread;
            double flops = (double)total_chunks * (double)NEON_DYN_CHUNK_ITERS * NEON_DYN_FLOPS_PER_ITER;
            double bytes = (double)T * 128.0;
            double ms_s[32], bw_s[32], gf_s[32];

            for (int r = 0; r < warmup + reps; ++r) {
                pthread_t tids[16];
                neon_dyn_worker_t args[16];
                _Atomic int ready = 0;
                _Atomic int go = 0;
                _Atomic int64_t chunks_left = total_chunks;
                for (int t = 0; t < T; ++t) {
                    args[t].qos = QOS_CLASS_USER_INTERACTIVE;
                    args[t].ready = &ready;
                    args[t].go = &go;
                    args[t].chunks_left = &chunks_left;
                    pthread_create(&tids[t], NULL, neon_dyn_worker_fn, &args[t]);
                }
                while (atomic_load_explicit(&ready, memory_order_acquire) < T) {}
                uint64_t t0 = bench_now_ns();
                atomic_store_explicit(&go, 1, memory_order_release);
                for (int t = 0; t < T; ++t) pthread_join(tids[t], NULL);
                uint64_t t1 = bench_now_ns();

                double dt_ns = (double)((t1 > t0) ? (t1 - t0) : 1);
                if (r >= warmup) {
                    ms_s[r - warmup] = dt_ns / 1e6;
                    bw_s[r - warmup] = bytes / dt_ns;
                    gf_s[r - warmup] = flops / dt_ns;
                }
            }
            push_roof_row("cpu_neon", "neon_fp32_fma_peak_dyn", "USER_INTERACTIVE", T,
                          (size_t)total_chunks, bytes, flops,
                          bench_compute_stats(ms_s, (size_t)reps),
                          bench_compute_stats(bw_s, (size_t)reps),
                          bench_compute_stats(gf_s, (size_t)reps));
        }

        /* 3. Accelerate cblas_sgemm (note: may dispatch AMX internally on Apple Silicon) */
        static const int smoke_sizes[] = {256, 512, 1024};
        static const int full_sizes[] = {256, 512, 1024, 2048, 4096};
        const int *gemm_sizes = opts.is_full ? full_sizes : smoke_sizes;
        const size_t n_gemm = opts.is_full ? (sizeof(full_sizes) / sizeof(full_sizes[0]))
                                           : (sizeof(smoke_sizes) / sizeof(smoke_sizes[0]));
        const char *accel_thr_label = (opts.veclib_threads > 0) ? "custom_veclib" : "DEFAULT_ACCEL";
        int accel_thr_num = (opts.veclib_threads > 0) ? opts.veclib_threads : meta.ncpu;

        for (size_t gi = 0; gi < n_gemm; ++gi) {
            int N = gemm_sizes[gi];
            size_t count = (size_t)N * (size_t)N;
            size_t mat_bytes = count * sizeof(float);
            float *A = NULL, *B = NULL, *C = NULL;
            if (posix_memalign((void **)&A, CACHELINE_BYTES, mat_bytes) != 0 ||
                posix_memalign((void **)&B, CACHELINE_BYTES, mat_bytes) != 0 ||
                posix_memalign((void **)&C, CACHELINE_BYTES, mat_bytes) != 0) {
                fprintf(stderr, "GEMM alloc failed for N=%d\n", N);
                continue;
            }
            for (size_t i = 0; i < count; ++i) {
                A[i] = 0.001f * (float)(i % 17 + 1);
                B[i] = 0.001f * (float)(i % 13 + 1);
                C[i] = 0.0f;
            }

            double flops = 2.0 * (double)N * (double)N * (double)N;
            double bytes = 3.0 * (double)mat_bytes;
            double ms_s[32], bw_s[32], gf_s[32];

            for (int r = 0; r < warmup + reps; ++r) {
                uint64_t t0 = bench_now_ns();
                cblas_sgemm(CblasRowMajor, CblasNoTrans, CblasNoTrans,
                            N, N, N, 1.0f, A, N, B, N, 0.0f, C, N);
                uint64_t t1 = bench_now_ns();
                bench_do_not_optimize_f32(C[count / 2] + C[count - 1]);
                double dt_ns = (double)((t1 > t0) ? (t1 - t0) : 1);
                if (r >= warmup) {
                    ms_s[r - warmup] = dt_ns / 1e6;
                    bw_s[r - warmup] = bytes / dt_ns;
                    gf_s[r - warmup] = flops / dt_ns;
                }
            }
            push_roof_row("cpu_accelerate", "accelerate_sgemm", accel_thr_label, accel_thr_num,
                          (size_t)N, bytes, flops,
                          bench_compute_stats(ms_s, (size_t)reps),
                          bench_compute_stats(bw_s, (size_t)reps),
                          bench_compute_stats(gf_s, (size_t)reps));
            free(A);
            free(B);
            free(C);
        }
    }

    if (run_accel_scale) {
        printf("[roofline_cpu] running accelerate_scaling suite...\n");
        run_accelerate_scaling(opts.is_full, warmup, reps, meta.ncpu);
    }

    bench_meta_collect_end(&meta);
    write_outputs(&meta, opts.out_dir, opts.tag);
    printf("[roofline_cpu] total %.2fs\n", (double)(bench_now_ns() - t_start) / 1e9);
    return 0;
}
