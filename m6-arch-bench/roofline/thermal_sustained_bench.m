#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <MetalPerformanceShaders/MetalPerformanceShaders.h>

#include <arm_neon.h>
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <unistd.h>

#include "bench_common.h"

#define CPU_THREADS 12
#define CPU_CHUNK_ITERS 250000ULL
#define CPU_CHUNK_FLOPS ((double)CPU_CHUNK_ITERS * 96.0) /* 24 MFLOP per chunk */

/* < 1 so v = v*m + a converges (to about 1..4) instead of overflowing to +Inf after ~7.4e8 iterations */
static volatile float g_fp_mult = 0.9999f;
static volatile float g_fp_add = 0.00000024f;

static double read_swap_used_mb(void) {
    struct xsw_usage xsw;
    size_t len = sizeof(xsw);
    if (sysctlbyname("vm.swapusage", &xsw, &len, NULL, 0) == 0 && len == sizeof(xsw)) {
        return (double)xsw.xsu_used / (1024.0 * 1024.0);
    }
    return NAN;
}

/* ---------------- CPU 12T register-resident NEON FMA burner ---------------- */

typedef struct {
    _Atomic int *running;
    _Atomic int *stop;
    _Atomic uint64_t *chunks_done;
    _Atomic int *error_flag;
} cpu_burn_ctx_t;

static void *cpu_burn_worker_fn(void *arg) {
    cpu_burn_ctx_t *ctx = (cpu_burn_ctx_t *)arg;
    bench_set_current_thread_qos(QOS_CLASS_USER_INTERACTIVE, NULL);
    float32x4_t m = vdupq_n_f32(g_fp_mult);
    float32x4_t a0 = vdupq_n_f32(g_fp_add + 0.0001f);
    float32x4_t a1 = vdupq_n_f32(g_fp_add + 0.0002f);
    float32x4_t a2 = vdupq_n_f32(g_fp_add + 0.0003f);
    float32x4_t a3 = vdupq_n_f32(g_fp_add + 0.0004f);

    float32x4_t v0 = vdupq_n_f32(1.01f), v1 = vdupq_n_f32(1.02f), v2 = vdupq_n_f32(1.03f), v3 = vdupq_n_f32(1.04f);
    float32x4_t v4 = vdupq_n_f32(1.05f), v5 = vdupq_n_f32(1.06f), v6 = vdupq_n_f32(1.07f), v7 = vdupq_n_f32(1.08f);
    float32x4_t v8 = vdupq_n_f32(1.09f), v9 = vdupq_n_f32(1.10f), v10 = vdupq_n_f32(1.11f), v11 = vdupq_n_f32(1.12f);

    atomic_fetch_add_explicit(ctx->running, 1, memory_order_release);
    while (atomic_load_explicit(ctx->stop, memory_order_acquire) == 0) {
        for (uint64_t i = 0; i < CPU_CHUNK_ITERS; ++i) {
            v0 = vfmaq_f32(a0, v0, m); v1 = vfmaq_f32(a1, v1, m); v2 = vfmaq_f32(a2, v2, m); v3 = vfmaq_f32(a3, v3, m);
            v4 = vfmaq_f32(a0, v4, m); v5 = vfmaq_f32(a1, v5, m); v6 = vfmaq_f32(a2, v6, m); v7 = vfmaq_f32(a3, v7, m);
            v8 = vfmaq_f32(a0, v8, m); v9 = vfmaq_f32(a1, v9, m); v10 = vfmaq_f32(a2, v10, m); v11 = vfmaq_f32(a3, v11, m);
        }
        atomic_fetch_add_explicit(ctx->chunks_done, 1, memory_order_relaxed);
    }
    float32x4_t s = vaddq_f32(vaddq_f32(vaddq_f32(v0, v1), vaddq_f32(v2, v3)),
                              vaddq_f32(vaddq_f32(v4, v5), vaddq_f32(v6, v7)));
    s = vaddq_f32(s, vaddq_f32(vaddq_f32(v8, v9), vaddq_f32(v10, v11)));
    if (!isfinite(vaddvq_f32(s))) atomic_store_explicit(ctx->error_flag, 1, memory_order_release);
    return NULL;
}

/* ---------------- GPU double-buffered MPS FP32 GEMM burner ---------------- */

typedef struct {
    id<MTLCommandQueue> queue;
    MPSMatrixMultiplication *mm;
    MPSMatrix *matA, *matB, *matC;
    _Atomic int *running;
    _Atomic int *stop;
    _Atomic uint64_t *dispatches_done;
    _Atomic int *error_flag;
    float *out_ptr;
    size_t out_check_idx;
    _Atomic uint64_t *busy_ns; /* union of [GPUStartTime, GPUEndTime] over completed buffers */
    double last_end;
} gpu_burn_ctx_t;

/* Buffers complete in submission order on one queue, so tracking the last end is enough */
static void add_gpu_busy(gpu_burn_ctx_t *ctx, id<MTLCommandBuffer> cb) {
    double start = MAX(cb.GPUStartTime, ctx->last_end), end = cb.GPUEndTime;
    if (end > start) atomic_fetch_add_explicit(ctx->busy_ns, (uint64_t)((end - start) * 1e9), memory_order_relaxed);
    ctx->last_end = MAX(ctx->last_end, end);
}

static void *gpu_burn_worker_fn(void *arg) {
    gpu_burn_ctx_t *ctx = (gpu_burn_ctx_t *)arg;
    @autoreleasepool {
        bench_set_current_thread_qos(QOS_CLASS_USER_INTERACTIVE, NULL);
        id<MTLCommandBuffer> inflight[2] = {nil, nil};
        int slot = 0;
        bool signaled = false;

        while (atomic_load_explicit(ctx->stop, memory_order_acquire) == 0) {
            if (inflight[slot] != nil) {
                [inflight[slot] waitUntilCompleted];
                if (inflight[slot].status != MTLCommandBufferStatusCompleted ||
                    !isfinite(ctx->out_ptr[ctx->out_check_idx])) {
                    atomic_store_explicit(ctx->error_flag, 1, memory_order_release);
                    break;
                }
                add_gpu_busy(ctx, inflight[slot]);
                atomic_fetch_add_explicit(ctx->dispatches_done, 1, memory_order_relaxed);
                inflight[slot] = nil;
            }
            id<MTLCommandBuffer> cb = [ctx->queue commandBuffer];
            [ctx->mm encodeToCommandBuffer:cb leftMatrix:ctx->matA rightMatrix:ctx->matB resultMatrix:ctx->matC];
            [cb commit];
            inflight[slot] = cb;
            slot ^= 1;
            if (!signaled) {
                atomic_store_explicit(ctx->running, 1, memory_order_release);
                signaled = true;
            }
        }
        for (int i = 0; i < 2; ++i) {
            if (inflight[i] != nil) {
                [inflight[i] waitUntilCompleted];
                if (inflight[i].status == MTLCommandBufferStatusCompleted) {
                    atomic_fetch_add_explicit(ctx->dispatches_done, 1, memory_order_relaxed);
                }
            }
        }
    }
    return NULL;
}

/* ---------------- Output row buffer ---------------- */

typedef struct {
    char phase[32];
    int sec_index;
    double elapsed_sec;
    double cpu_gflops; /* NAN when inactive */
    double gpu_gflops; /* NAN when inactive */
    double swap_used_mb;
    double epoch_sec;     /* wall clock, for alignment with powermetrics */
    double gpu_busy_frac; /* NAN when inactive */
} therm_row_t;

#define MAX_THERM_ROWS 1024
static therm_row_t g_rows[MAX_THERM_ROWS];
static size_t g_num_rows = 0;

static void push_row(const char *phase, int sec_idx, double elapsed_sec,
                     double cpu_gf, double gpu_gf, double swap_mb,
                     double epoch_sec, double gpu_busy) {
    if (g_num_rows >= MAX_THERM_ROWS) return;
    therm_row_t *r = &g_rows[g_num_rows++];
    snprintf(r->phase, sizeof(r->phase), "%s", phase);
    r->sec_index = sec_idx;
    r->elapsed_sec = elapsed_sec;
    r->cpu_gflops = cpu_gf;
    r->gpu_gflops = gpu_gf;
    r->swap_used_mb = swap_mb;
    r->epoch_sec = epoch_sec;
    r->gpu_busy_frac = gpu_busy;
}

static void fmt_csv(double v, char *buf, size_t len) {
    if (isnan(v)) snprintf(buf, len, "N/A");
    else snprintf(buf, len, "%.3f", v);
}

static void fmt_json(double v, char *buf, size_t len) {
    if (isnan(v)) snprintf(buf, len, "null");
    else snprintf(buf, len, "%.3f", v);
}

static void run_phase(const char *phase_name, int duration_sec,
                      int cpu_threads, bool run_gpu,
                      id<MTLCommandQueue> queue, MPSMatrixMultiplication *mm,
                      MPSMatrix *matA, MPSMatrix *matB, MPSMatrix *matC,
                      float *out_ptr, size_t out_check_idx, double gpu_flops_per_dispatch,
                      uint64_t campaign_t0, int *err_out) {
    const bool run_cpu = cpu_threads > 0;
    pthread_t cpu_tids[CPU_THREADS];
    cpu_burn_ctx_t cpu_ctx;
    _Atomic int cpu_running = 0, cpu_stop = 0, cpu_err = 0;
    _Atomic uint64_t cpu_chunks = 0;

    pthread_t gpu_tid;
    gpu_burn_ctx_t gpu_ctx;
    _Atomic int gpu_running = 0, gpu_stop = 0, gpu_err = 0;
    _Atomic uint64_t gpu_disp = 0, gpu_busy_ns = 0;

    if (run_cpu) {
        cpu_ctx.running = &cpu_running;
        cpu_ctx.stop = &cpu_stop;
        cpu_ctx.chunks_done = &cpu_chunks;
        cpu_ctx.error_flag = &cpu_err;
        for (int t = 0; t < cpu_threads; ++t) {
            pthread_create(&cpu_tids[t], NULL, cpu_burn_worker_fn, &cpu_ctx);
        }
        while (atomic_load_explicit(&cpu_running, memory_order_acquire) < cpu_threads) {}
    }

    if (run_gpu) {
        gpu_ctx.queue = queue;
        gpu_ctx.mm = mm;
        gpu_ctx.matA = matA; gpu_ctx.matB = matB; gpu_ctx.matC = matC;
        gpu_ctx.running = &gpu_running;
        gpu_ctx.stop = &gpu_stop;
        gpu_ctx.dispatches_done = &gpu_disp;
        gpu_ctx.error_flag = &gpu_err;
        gpu_ctx.out_ptr = out_ptr;
        gpu_ctx.out_check_idx = out_check_idx;
        gpu_ctx.busy_ns = &gpu_busy_ns;
        gpu_ctx.last_end = 0.0;
        pthread_create(&gpu_tid, NULL, gpu_burn_worker_fn, &gpu_ctx);
        while (atomic_load_explicit(&gpu_running, memory_order_acquire) == 0) {}
    }

    /* Reset counters right before sampling window 1 */
    uint64_t prev_cpu = atomic_load_explicit(&cpu_chunks, memory_order_relaxed);
    uint64_t prev_gpu = atomic_load_explicit(&gpu_disp, memory_order_relaxed);
    uint64_t prev_busy = atomic_load_explicit(&gpu_busy_ns, memory_order_relaxed);
    uint64_t prev_t = bench_now_ns();

    printf("[thermal] phase=%s duration=%ds (cpu_threads=%d gpu=%d)\n",
           phase_name, duration_sec, cpu_threads, run_gpu ? 1 : 0);
    fflush(stdout);

    for (int s = 1; s <= duration_sec; ++s) {
        usleep(1000000);
        uint64_t now_t = bench_now_ns();
        double dt_ns = (double)((now_t > prev_t) ? (now_t - prev_t) : 1);
        double cpu_gf = NAN, gpu_gf = NAN, gpu_busy = NAN;

        if (run_cpu) {
            uint64_t cur_cpu = atomic_load_explicit(&cpu_chunks, memory_order_relaxed);
            uint64_t d_cpu = (cur_cpu >= prev_cpu) ? (cur_cpu - prev_cpu) : 0;
            prev_cpu = cur_cpu;
            cpu_gf = ((double)d_cpu * CPU_CHUNK_FLOPS) / dt_ns;
        }
        if (run_gpu) {
            uint64_t cur_gpu = atomic_load_explicit(&gpu_disp, memory_order_relaxed);
            uint64_t d_gpu = (cur_gpu >= prev_gpu) ? (cur_gpu - prev_gpu) : 0;
            prev_gpu = cur_gpu;
            gpu_gf = ((double)d_gpu * gpu_flops_per_dispatch) / dt_ns;
            uint64_t cur_busy = atomic_load_explicit(&gpu_busy_ns, memory_order_relaxed);
            gpu_busy = (double)(cur_busy - prev_busy) / dt_ns;
            prev_busy = cur_busy;
        }
        prev_t = now_t;
        double elapsed = (double)(now_t - campaign_t0) / 1e9;
        struct timeval tv;
        gettimeofday(&tv, NULL);
        push_row(phase_name, s, elapsed, cpu_gf, gpu_gf, read_swap_used_mb(),
                 (double)tv.tv_sec + (double)tv.tv_usec / 1e6, gpu_busy);
    }

    if (run_cpu) {
        atomic_store_explicit(&cpu_stop, 1, memory_order_release);
        for (int t = 0; t < cpu_threads; ++t) pthread_join(cpu_tids[t], NULL);
        if (err_out && atomic_load_explicit(&cpu_err, memory_order_acquire) != 0) *err_out = 1;
    }
    if (run_gpu) {
        atomic_store_explicit(&gpu_stop, 1, memory_order_release);
        pthread_join(gpu_tid, NULL);
        if (err_out && atomic_load_explicit(&gpu_err, memory_order_acquire) != 0) {
            *err_out = 1;
        }
    }
}

static void write_outputs(const bench_meta_t *meta, const char *out_dir,
                          const char *tag, const char *gpu_name) {
    char csv_path[1024], jsonl_path[1024], meta_path[1024];
    snprintf(csv_path, sizeof(csv_path), "%s/thermal_%s.csv", out_dir, tag);
    snprintf(jsonl_path, sizeof(jsonl_path), "%s/thermal_%s.jsonl", out_dir, tag);
    snprintf(meta_path, sizeof(meta_path), "%s/thermal_%s_meta.json", out_dir, tag);

    FILE *csv = fopen(csv_path, "w");
    FILE *jsonl = fopen(jsonl_path, "w");
    if (!csv || !jsonl) {
        if (csv) fclose(csv);
        if (jsonl) fclose(jsonl);
        fprintf(stderr, "[thermal] Failed to open output files in %s\n", out_dir);
        return;
    }

    fprintf(csv,
            "run_id,timestamp,mode,phase,sec_index,elapsed_sec,"
            "cpu_gflops,gpu_gflops,swap_used_mb,"
            "git_commit,git_dirty,ac_power,low_power_mode,freq_mhz,power_mw,epoch_sec,gpu_busy_frac\n");

    for (size_t i = 0; i < g_num_rows; ++i) {
        const therm_row_t *r = &g_rows[i];
        char cgf[32], ggf[32], sw[32], bz[32];
        fmt_csv(r->cpu_gflops, cgf, sizeof(cgf));
        fmt_csv(r->gpu_gflops, ggf, sizeof(ggf));
        fmt_csv(r->swap_used_mb, sw, sizeof(sw));
        if (isnan(r->gpu_busy_frac)) snprintf(bz, sizeof(bz), "N/A");
        else snprintf(bz, sizeof(bz), "%.5f", r->gpu_busy_frac);
        fprintf(csv, "%s,%s,%s,%s,%d,%.3f,%s,%s,%s,%s,%s,%s,%s,N/A,N/A,%.3f,%s\n",
                meta->run_id, meta->timestamp, meta->mode,
                r->phase, r->sec_index, r->elapsed_sec,
                cgf, ggf, sw,
                meta->git_commit, meta->git_dirty, meta->ac_power, meta->low_power_mode,
                r->epoch_sec, bz);

        char cgj[32], ggj[32], swj[32];
        fmt_json(r->cpu_gflops, cgj, sizeof(cgj));
        fmt_json(r->gpu_gflops, ggj, sizeof(ggj));
        fmt_json(r->swap_used_mb, swj, sizeof(swj));
        fprintf(jsonl,
                "{\"run_id\":\"%s\",\"timestamp\":\"%s\",\"mode\":\"%s\","
                "\"gpu_device\":\"%s\",\"phase\":\"%s\",\"sec_index\":%d,"
                "\"elapsed_sec\":%.3f,\"cpu_gflops\":%s,\"gpu_gflops\":%s,"
                "\"swap_used_mb\":%s,"
                "\"git_commit\":%s%s%s,\"git_dirty\":%s,"
                "\"ac_power\":%s%s%s,\"low_power_mode\":%s,"
                "\"freq_mhz\":null,\"power_mw\":null,"
                "\"epoch_sec\":%.3f,\"gpu_busy_frac\":%s}\n",
                meta->run_id, meta->timestamp, meta->mode,
                gpu_name ? gpu_name : "N/A",
                r->phase, r->sec_index, r->elapsed_sec,
                cgj, ggj, swj,
                strcmp(meta->git_commit, "N/A") == 0 ? "" : "\"",
                strcmp(meta->git_commit, "N/A") == 0 ? "null" : meta->git_commit,
                strcmp(meta->git_commit, "N/A") == 0 ? "" : "\"",
                (strcmp(meta->git_dirty, "true") == 0 || strcmp(meta->git_dirty, "false") == 0) ? meta->git_dirty : "null",
                strcmp(meta->ac_power, "N/A") == 0 ? "" : "\"",
                strcmp(meta->ac_power, "N/A") == 0 ? "null" : meta->ac_power,
                strcmp(meta->ac_power, "N/A") == 0 ? "" : "\"",
                (strcmp(meta->low_power_mode, "0") == 0 || strcmp(meta->low_power_mode, "1") == 0) ? meta->low_power_mode : "null",
                r->epoch_sec, isnan(r->gpu_busy_frac) ? "null" : bz);
    }
    fclose(csv);
    fclose(jsonl);
    bench_meta_write_json(meta, meta_path);
    printf("[thermal] wrote %zu rows to %s\n", g_num_rows, csv_path);
}

int main(int argc, char **argv) {
    @autoreleasepool {
        bench_cli_opts_t opts;
        if (!bench_parse_common_args(argc, argv, &opts)) return 1;
        if (bench_ensure_dir(opts.out_dir) != 0) {
            fprintf(stderr, "[thermal] Failed to create output dir: %s\n", opts.out_dir);
            return 1;
        }

        bench_meta_t meta;
        bench_meta_collect_start(&meta, "thermal", opts.mode_name);

        id<MTLDevice> device = MTLCreateSystemDefaultDevice();
        id<MTLCommandQueue> queue = device ? [device newCommandQueue] : nil;
        if (!device || !queue) {
            fprintf(stderr, "[thermal] ERROR: No Metal device available.\n");
            return 2;
        }
        const char *gpu_name = [[device name] UTF8String];

        /* "all" is the original fixed order. xover1..4 form a Williams design (PLAN 9): over the
           four runs every condition takes every position once and follows every other one once. */
        static const struct { const char *name; int cpu_threads; bool gpu; } conds[] = {
            {"cpu12_solo", 12, false}, {"gpu_solo", 0, true}, {"comb12", 12, true}, {"comb11", 11, true},
        };
        static const int xover_order[4][4] = {{0, 1, 3, 2}, {1, 2, 0, 3}, {2, 3, 1, 0}, {3, 0, 2, 1}};
        int xover = -1;
        if (strncmp(opts.suite, "xover", 5) == 0 && opts.suite[5] >= '1' && opts.suite[5] <= '4' && opts.suite[6] == '\0') {
            xover = opts.suite[5] - '1';
        } else if (strcmp(opts.suite, "all") != 0) {
            fprintf(stderr, "[thermal] unknown suite: %s (use all or xover1..xover4)\n", opts.suite);
            return 1;
        }

        const int phase_sec = opts.is_full ? 60 : 3;
        const unsigned int cooldown_sec = opts.is_full ? (xover >= 0 ? 20 : 5) : 1;
        const NSUInteger N = 2048;
        const size_t rowBytes = N * sizeof(float);
        const size_t matBytes = N * rowBytes;
        const double gpu_flops = 2.0 * (double)N * (double)N * (double)N;

        id<MTLBuffer> mA = [device newBufferWithLength:matBytes options:MTLResourceStorageModeShared];
        id<MTLBuffer> mB = [device newBufferWithLength:matBytes options:MTLResourceStorageModeShared];
        id<MTLBuffer> mC = [device newBufferWithLength:matBytes options:MTLResourceStorageModeShared];
        if (!mA || !mB || !mC) {
            fprintf(stderr, "[thermal] ERROR: MPS buffer allocation failed.\n");
            return 3;
        }
        float *fA = (float *)mA.contents, *fB = (float *)mB.contents, *fC = (float *)mC.contents;
        for (size_t i = 0; i < N * N; ++i) {
            fA[i] = 0.001f * (float)(i % 17 + 1);
            fB[i] = 0.001f * (float)(i % 13 + 1);
            fC[i] = 0.0f;
        }
        MPSMatrixDescriptor *desc = [MPSMatrixDescriptor matrixDescriptorWithRows:N
                                                                          columns:N
                                                                         rowBytes:rowBytes
                                                                         dataType:MPSDataTypeFloat32];
        MPSMatrix *matA = [[MPSMatrix alloc] initWithBuffer:mA descriptor:desc];
        MPSMatrix *matB = [[MPSMatrix alloc] initWithBuffer:mB descriptor:desc];
        MPSMatrix *matC = [[MPSMatrix alloc] initWithBuffer:mC descriptor:desc];
        MPSMatrixMultiplication *mm = [[MPSMatrixMultiplication alloc] initWithDevice:device
                                                                        transposeLeft:false
                                                                       transposeRight:false
                                                                           resultRows:N
                                                                        resultColumns:N
                                                                      interiorColumns:N
                                                                                alpha:1.0
                                                                                 beta:0.0];

        /* Warm up Metal shader cache once before timing */
        {
            id<MTLCommandBuffer> cb = [queue commandBuffer];
            [mm encodeToCommandBuffer:cb leftMatrix:matA rightMatrix:matB resultMatrix:matC];
            [cb commit];
            [cb waitUntilCompleted];
            if (cb.status != MTLCommandBufferStatusCompleted || !isfinite(fC[(N * N) / 2])) {
                fprintf(stderr, "[thermal] ERROR: MPS warmup failed or non-finite output.\n");
                return 4;
            }
        }

        uint64_t t0 = bench_now_ns();
        int run_err = 0;
        printf("[thermal] device=%s mode=%s tag=%s phase_sec=%d cooldown=%us\n",
               gpu_name, opts.mode_name, opts.tag, phase_sec, cooldown_sec);

        if (xover >= 0) {
            for (int i = 0; i < 4; ++i) {
                int c = xover_order[xover][i];
                if (i > 0) sleep(cooldown_sec);
                run_phase(conds[c].name, phase_sec, conds[c].cpu_threads, conds[c].gpu,
                          queue, mm, matA, matB, matC, fC, (N * N) / 2, gpu_flops, t0, &run_err);
            }
        } else {
            run_phase("cpu_12t_neon_solo", phase_sec, CPU_THREADS, false,
                      queue, mm, matA, matB, matC, fC, (N * N) / 2, gpu_flops, t0, &run_err);
            sleep(cooldown_sec);
            run_phase("gpu_mps_fp32_solo", phase_sec, 0, true,
                      queue, mm, matA, matB, matC, fC, (N * N) / 2, gpu_flops, t0, &run_err);
            sleep(cooldown_sec);
            run_phase("soc_combined_cpu12t_gpu", phase_sec, CPU_THREADS, true,
                      queue, mm, matA, matB, matC, fC, (N * N) / 2, gpu_flops, t0, &run_err);
        }

        if (run_err) {
            fprintf(stderr, "[thermal] ERROR: GPU command failure or non-finite CPU result detected during run.\n");
            return 5;
        }

        bench_meta_collect_end(&meta);
        write_outputs(&meta, opts.out_dir, opts.tag, gpu_name);
        printf("[thermal] total %.2fs\n", (double)(bench_now_ns() - t0) / 1e9);
    }
    return 0;
}
