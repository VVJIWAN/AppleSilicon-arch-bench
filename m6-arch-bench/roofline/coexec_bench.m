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
#include <unistd.h>

#include "bench_common.h"

#define CACHELINE_BYTES 128

static volatile float g_fp_mult = 1.00000012f;
static volatile float g_fp_add = 0.00000024f;
static volatile float g_scalar_s = 1.000123f;

static NSString *const kCoexecMSL = @
    "#include <metal_stdlib>\n"
    "using namespace metal;\n"
    "kernel void stream_triad_f4(device float4* dst [[buffer(0)]],\n"
    "                            device const float4* b [[buffer(1)]],\n"
    "                            device const float4* c [[buffer(2)]],\n"
    "                            constant float& scalar [[buffer(3)]],\n"
    "                            constant uint& count [[buffer(4)]],\n"
    "                            uint gid [[thread_position_in_grid]]) {\n"
    "    if (gid < count) {\n"
    "        dst[gid] = fma(float4(scalar), c[gid], b[gid]);\n"
    "    }\n"
    "}\n";

/* ---------------- Deterministic pointer chase ring ---------------- */

typedef struct __attribute__((aligned(CACHELINE_BYTES))) {
    uint32_t next;
    uint8_t pad[CACHELINE_BYTES - sizeof(uint32_t)];
} chase_slot_t;

static uint64_t splitmix64(uint64_t *state) {
    uint64_t z = (*state += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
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
    for (size_t i = 0; i < num_lines; ++i) perm[i] = (uint32_t)i;
    uint64_t seed = 0x20261225C0E7BEEFULL ^ (uint64_t)working_set_bytes;
    for (size_t i = num_lines - 1; i > 0; --i) {
        size_t j = (size_t)(splitmix64(&seed) % i);
        uint32_t tmp = perm[i];
        perm[i] = perm[j];
        perm[j] = tmp;
    }
    for (size_t i = 0; i < num_lines; ++i) slots[i].next = perm[i];
    free(perm);
    if (out_num_lines) *out_num_lines = num_lines;
    return slots;
}

static double run_pointer_chase(const chase_slot_t *slots, uint64_t hops, uint32_t start_idx) {
    uint32_t idx = start_idx;
    uint64_t outer = (hops / 16) ? (hops / 16) : 1;
    uint64_t t0 = bench_now_ns();
    for (uint64_t i = 0; i < outer; ++i) {
        idx = slots[idx].next; idx = slots[idx].next;
        idx = slots[idx].next; idx = slots[idx].next;
        idx = slots[idx].next; idx = slots[idx].next;
        idx = slots[idx].next; idx = slots[idx].next;
        idx = slots[idx].next; idx = slots[idx].next;
        idx = slots[idx].next; idx = slots[idx].next;
        idx = slots[idx].next; idx = slots[idx].next;
        idx = slots[idx].next; idx = slots[idx].next;
    }
    uint64_t t1 = bench_now_ns();
    bench_do_not_optimize_u64((uint64_t)idx);
    return (double)(t1 - t0) / (double)(outer * 16ULL);
}

static double run_dep_fp32_fma(uint64_t iters) {
    float v = 1.001f, mult = g_fp_mult, add = g_fp_add;
    uint64_t t0 = bench_now_ns();
    for (uint64_t i = 0; i < iters; ++i) {
        v = __builtin_fmaf(v, mult, add); v = __builtin_fmaf(v, mult, add);
        v = __builtin_fmaf(v, mult, add); v = __builtin_fmaf(v, mult, add);
        v = __builtin_fmaf(v, mult, add); v = __builtin_fmaf(v, mult, add);
        v = __builtin_fmaf(v, mult, add); v = __builtin_fmaf(v, mult, add);
    }
    uint64_t t1 = bench_now_ns();
    bench_do_not_optimize_f32(v);
    return (double)(t1 - t0) / ((double)iters * 8.0);
}

static double run_indep_fp32_fma(uint64_t iters) {
    float32x4_t m = vdupq_n_f32(g_fp_mult);
    float32x4_t a0 = vdupq_n_f32(g_fp_add + 0.0001f);
    float32x4_t a1 = vdupq_n_f32(g_fp_add + 0.0002f);
    float32x4_t a2 = vdupq_n_f32(g_fp_add + 0.0003f);
    float32x4_t a3 = vdupq_n_f32(g_fp_add + 0.0004f);
    float32x4_t v0 = vdupq_n_f32(1.01f), v1 = vdupq_n_f32(1.02f), v2 = vdupq_n_f32(1.03f), v3 = vdupq_n_f32(1.04f);
    float32x4_t v4 = vdupq_n_f32(1.05f), v5 = vdupq_n_f32(1.06f), v6 = vdupq_n_f32(1.07f), v7 = vdupq_n_f32(1.08f);
    float32x4_t v8 = vdupq_n_f32(1.09f), v9 = vdupq_n_f32(1.10f), v10 = vdupq_n_f32(1.11f), v11 = vdupq_n_f32(1.12f);
    uint64_t t0 = bench_now_ns();
    for (uint64_t i = 0; i < iters; ++i) {
        v0 = vfmaq_f32(a0, v0, m); v1 = vfmaq_f32(a1, v1, m); v2 = vfmaq_f32(a2, v2, m); v3 = vfmaq_f32(a3, v3, m);
        v4 = vfmaq_f32(a0, v4, m); v5 = vfmaq_f32(a1, v5, m); v6 = vfmaq_f32(a2, v6, m); v7 = vfmaq_f32(a3, v7, m);
        v8 = vfmaq_f32(a0, v8, m); v9 = vfmaq_f32(a1, v9, m); v10 = vfmaq_f32(a2, v10, m); v11 = vfmaq_f32(a3, v11, m);
    }
    uint64_t t1 = bench_now_ns();
    float32x4_t s = vaddq_f32(vaddq_f32(vaddq_f32(v0, v1), vaddq_f32(v2, v3)),
                              vaddq_f32(vaddq_f32(v4, v5), vaddq_f32(v6, v7)));
    s = vaddq_f32(s, vaddq_f32(vaddq_f32(v8, v9), vaddq_f32(v10, v11)));
    bench_do_not_optimize_f32(vgetq_lane_f32(s, 0) + vgetq_lane_f32(s, 3));
    uint64_t dt = (t1 > t0) ? (t1 - t0) : 1;
    return ((double)iters * 96.0) / (double)dt;
}

/* ---------------- CPU chunked streaming workers ---------------- */

typedef struct {
    int tid;
    int total_threads;
    qos_class_t qos;
    float *a;
    const float *b;
    const float *c;
    size_t total_elems;
    size_t chunk_elems;
    _Atomic int *ready;
    _Atomic int *recording;
    _Atomic int *stop;
    _Atomic uint64_t *bytes_in_window;
} cpu_stream_ctx_t;

static void *cpu_stream_loop_fn(void *arg) {
    cpu_stream_ctx_t *ctx = (cpu_stream_ctx_t *)arg;
    bench_set_current_thread_qos(ctx->qos, NULL);
    /* Strictly disjoint per-thread slice [t_start, t_end) aligned to 16 floats:
       eliminates inter-thread L2/SLC sharing during wrap-around streaming. */
    const size_t t_len = (ctx->total_elems / (size_t)ctx->total_threads) & ~(size_t)15ULL;
    const size_t t_start = (size_t)ctx->tid * t_len;
    const size_t t_end = t_start + t_len;
    const size_t chunk_elems = (ctx->chunk_elems <= t_len) ? ctx->chunk_elems : t_len;
    size_t cur_off = 0;
    const float32x4_t vs = vdupq_n_f32(g_scalar_s);

    atomic_fetch_add_explicit(ctx->ready, 1, memory_order_release);
    while (atomic_load_explicit(ctx->stop, memory_order_acquire) == 0) {
        size_t s0 = t_start + cur_off;
        size_t s1 = s0 + chunk_elems;
        if (s1 > t_end) s1 = t_end;
        const size_t actual_elems = s1 - s0;
        if (actual_elems == 0) {
            cur_off = 0;
            continue;
        }
        float *a = ctx->a;
        const float *b = ctx->b;
        const float *c = ctx->c;
        for (size_t i = s0; i + 16 <= s1; i += 16) {
            vst1q_f32(a + i,      vfmaq_f32(vld1q_f32(b + i),      vs, vld1q_f32(c + i)));
            vst1q_f32(a + i + 4,  vfmaq_f32(vld1q_f32(b + i + 4),  vs, vld1q_f32(c + i + 4)));
            vst1q_f32(a + i + 8,  vfmaq_f32(vld1q_f32(b + i + 8),  vs, vld1q_f32(c + i + 8)));
            vst1q_f32(a + i + 12, vfmaq_f32(vld1q_f32(b + i + 12), vs, vld1q_f32(c + i + 12)));
        }
        if (atomic_load_explicit(ctx->recording, memory_order_acquire) == 1) {
            uint64_t chunk_traffic = (uint64_t)actual_elems * sizeof(float) * 3ULL;
            atomic_fetch_add_explicit(ctx->bytes_in_window, chunk_traffic, memory_order_relaxed);
        }
        cur_off += actual_elems;
        if (cur_off >= t_len) cur_off = 0;
    }
    bench_do_not_optimize_f32(ctx->a[t_start]);
    return NULL;
}

/* ---------------- Buffered coexec result rows ---------------- */

typedef struct {
    char experiment[32];
    char cpu_workload[32];
    char cpu_qos[24];
    int cpu_threads;
    char gpu_workload[32];
    size_t problem_size;
    double cpu_med, cpu_iqr;
    char cpu_unit[24];
    double gpu_med, gpu_iqr;
    char gpu_unit[24];
    double combined_bw;
} coexec_row_t;

#define MAX_COEXEC_ROWS 128
static coexec_row_t g_rows[MAX_COEXEC_ROWS];
static size_t g_num_rows = 0;

static void push_coexec_row(const char *exp, const char *cw, const char *cq, int ct,
                            const char *gw, size_t ps,
                            double cmed, double ciqr, const char *cunit,
                            double gmed, double giqr, const char *gunit,
                            double comb_bw) {
    if (g_num_rows >= MAX_COEXEC_ROWS) return;
    coexec_row_t *r = &g_rows[g_num_rows++];
    snprintf(r->experiment, sizeof(r->experiment), "%s", exp);
    snprintf(r->cpu_workload, sizeof(r->cpu_workload), "%s", cw);
    snprintf(r->cpu_qos, sizeof(r->cpu_qos), "%s", cq);
    r->cpu_threads = ct;
    snprintf(r->gpu_workload, sizeof(r->gpu_workload), "%s", gw);
    r->problem_size = ps;
    r->cpu_med = cmed; r->cpu_iqr = ciqr;
    snprintf(r->cpu_unit, sizeof(r->cpu_unit), "%s", cunit ? cunit : "N/A");
    r->gpu_med = gmed; r->gpu_iqr = giqr;
    snprintf(r->gpu_unit, sizeof(r->gpu_unit), "%s", gunit ? gunit : "N/A");
    r->combined_bw = comb_bw;
}

static void fmt_dbl_csv(double v, char *buf, size_t len) {
    if (isnan(v)) snprintf(buf, len, "N/A");
    else snprintf(buf, len, "%.6f", v);
}

static void fmt_dbl_json(double v, char *buf, size_t len) {
    if (isnan(v)) snprintf(buf, len, "null");
    else snprintf(buf, len, "%.6f", v);
}

static void write_coexec_outputs(const bench_meta_t *meta, const char *out_dir,
                                 const char *tag, const char *gpu_name) {
    char csv_path[1024], jsonl_path[1024], meta_path[1024];
    snprintf(csv_path, sizeof(csv_path), "%s/coexec_%s.csv", out_dir, tag);
    snprintf(jsonl_path, sizeof(jsonl_path), "%s/coexec_%s.jsonl", out_dir, tag);
    snprintf(meta_path, sizeof(meta_path), "%s/coexec_%s_meta.json", out_dir, tag);

    FILE *csv = fopen(csv_path, "w");
    FILE *jsonl = fopen(jsonl_path, "w");
    if (!csv || !jsonl) {
        if (csv) fclose(csv);
        if (jsonl) fclose(jsonl);
        fprintf(stderr, "[coexec] Failed to open output files in %s\n", out_dir);
        return;
    }

    char swap_s[32], swap_e[32];
    bench_format_swap_csv(&meta->swap_start, swap_s, sizeof(swap_s));
    bench_format_swap_csv(&meta->swap_end, swap_e, sizeof(swap_e));

    fprintf(csv,
            "run_id,timestamp,mode,experiment,cpu_workload,cpu_qos,cpu_threads,"
            "gpu_workload,problem_size,cpu_median,cpu_iqr,cpu_unit,"
            "gpu_median,gpu_iqr,gpu_unit,combined_bw_gbps,"
            "git_commit,git_dirty,ac_power,low_power_mode,"
            "swap_used_start_mb,swap_used_end_mb,freq_mhz,power_mw\n");

    for (size_t i = 0; i < g_num_rows; ++i) {
        const coexec_row_t *r = &g_rows[i];
        char cm[32], ci[32], gm[32], gi[32], cb[32];
        fmt_dbl_csv(r->cpu_med, cm, sizeof(cm));
        fmt_dbl_csv(r->cpu_iqr, ci, sizeof(ci));
        fmt_dbl_csv(r->gpu_med, gm, sizeof(gm));
        fmt_dbl_csv(r->gpu_iqr, gi, sizeof(gi));
        fmt_dbl_csv(r->combined_bw, cb, sizeof(cb));

        fprintf(csv,
                "%s,%s,%s,%s,%s,%s,%d,%s,%zu,%s,%s,%s,%s,%s,%s,%s,"
                "%s,%s,%s,%s,%s,%s,N/A,N/A\n",
                meta->run_id, meta->timestamp, meta->mode,
                r->experiment, r->cpu_workload, r->cpu_qos, r->cpu_threads,
                r->gpu_workload, r->problem_size,
                cm, ci, r->cpu_unit, gm, gi, r->gpu_unit, cb,
                meta->git_commit, meta->git_dirty, meta->ac_power, meta->low_power_mode,
                swap_s, swap_e);

        char cmj[32], cij[32], gmj[32], gij[32], cbj[32];
        fmt_dbl_json(r->cpu_med, cmj, sizeof(cmj));
        fmt_dbl_json(r->cpu_iqr, cij, sizeof(cij));
        fmt_dbl_json(r->gpu_med, gmj, sizeof(gmj));
        fmt_dbl_json(r->gpu_iqr, gij, sizeof(gij));
        fmt_dbl_json(r->combined_bw, cbj, sizeof(cbj));

        fprintf(jsonl,
                "{\"run_id\":\"%s\",\"timestamp\":\"%s\",\"mode\":\"%s\","
                "\"gpu_device\":\"%s\",\"experiment\":\"%s\","
                "\"cpu_workload\":\"%s\",\"cpu_qos\":\"%s\",\"cpu_threads\":%d,"
                "\"gpu_workload\":\"%s\",\"problem_size\":%zu,"
                "\"cpu_median\":%s,\"cpu_iqr\":%s,\"cpu_unit\":%s%s%s,"
                "\"gpu_median\":%s,\"gpu_iqr\":%s,\"gpu_unit\":%s%s%s,"
                "\"combined_bw_gbps\":%s,"
                "\"git_commit\":%s%s%s,\"git_dirty\":%s,"
                "\"ac_power\":%s%s%s,\"low_power_mode\":%s,"
                "\"swap_used_start_mb\":%s,\"swap_used_end_mb\":%s,"
                "\"freq_mhz\":null,\"power_mw\":null}\n",
                meta->run_id, meta->timestamp, meta->mode,
                gpu_name ? gpu_name : "N/A",
                r->experiment, r->cpu_workload, r->cpu_qos, r->cpu_threads,
                r->gpu_workload, r->problem_size,
                cmj, cij,
                strcmp(r->cpu_unit, "N/A") == 0 ? "" : "\"",
                strcmp(r->cpu_unit, "N/A") == 0 ? "null" : r->cpu_unit,
                strcmp(r->cpu_unit, "N/A") == 0 ? "" : "\"",
                gmj, gij,
                strcmp(r->gpu_unit, "N/A") == 0 ? "" : "\"",
                strcmp(r->gpu_unit, "N/A") == 0 ? "null" : r->gpu_unit,
                strcmp(r->gpu_unit, "N/A") == 0 ? "" : "\"",
                cbj,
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
    printf("[coexec] wrote %zu rows to %s\n", g_num_rows, csv_path);
}

/* ---------------- GPU background feeder thread for Exp 2B ---------------- */

typedef struct {
    id<MTLCommandQueue> queue;
    id<MTLComputePipelineState> psoTriad;
    id<MTLBuffer> bufA, bufB, bufC;
    uint32_t count_f4;
    MPSMatrixMultiplication *mm;
    MPSMatrix *matA, *matB, *matC;
    int mode; /* 1 = stream_triad, 2 = mps_sgemm */
    _Atomic int *running;
    _Atomic int *stop;
} gpu_bg_ctx_t;

static void *gpu_bg_feeder_fn(void *arg) {
    gpu_bg_ctx_t *g = (gpu_bg_ctx_t *)arg;
    @autoreleasepool {
        bench_set_current_thread_qos(QOS_CLASS_USER_INTERACTIVE, NULL);
        float scalar = 1.000123f;
        NSUInteger tg_width = MIN((NSUInteger)256, g->psoTriad.maxTotalThreadsPerThreadgroup);
        MTLSize grid = MTLSizeMake(g->count_f4, 1, 1);
        MTLSize tg = MTLSizeMake(tg_width, 1, 1);

        id<MTLCommandBuffer> inflight[2] = {nil, nil};
        int slot = 0;
        bool signaled = false;

        while (atomic_load_explicit(g->stop, memory_order_acquire) == 0) {
            if (inflight[slot] != nil) {
                [inflight[slot] waitUntilCompleted];
                inflight[slot] = nil;
            }
            id<MTLCommandBuffer> cb = [g->queue commandBuffer];
            if (g->mode == 1) {
                id<MTLComputeCommandEncoder> enc = [cb computeCommandEncoder];
                uint32_t cnt = g->count_f4;
                [enc setComputePipelineState:g->psoTriad];
                [enc setBuffer:g->bufA offset:0 atIndex:0];
                [enc setBuffer:g->bufB offset:0 atIndex:1];
                [enc setBuffer:g->bufC offset:0 atIndex:2];
                [enc setBytes:&scalar length:sizeof(scalar) atIndex:3];
                [enc setBytes:&cnt length:sizeof(cnt) atIndex:4];
                [enc dispatchThreads:grid threadsPerThreadgroup:tg];
                [enc endEncoding];
            } else {
                [g->mm encodeToCommandBuffer:cb leftMatrix:g->matA rightMatrix:g->matB resultMatrix:g->matC];
            }
            [cb commit];
            inflight[slot] = cb;
            slot ^= 1;
            if (!signaled) {
                atomic_store_explicit(g->running, 1, memory_order_release);
                signaled = true;
            }
        }
        for (int i = 0; i < 2; ++i) {
            if (inflight[i] != nil) [inflight[i] waitUntilCompleted];
        }
    }
    return NULL;
}

static double submit_gpu_triad_batch(id<MTLCommandQueue> queue,
                                     id<MTLComputePipelineState> pso,
                                     id<MTLBuffer> bufA, id<MTLBuffer> bufB, id<MTLBuffer> bufC,
                                     uint32_t count_f4, int batch_n,
                                     uint64_t *out_wall_ns) {
    NSUInteger tg_width = MIN((NSUInteger)256, pso.maxTotalThreadsPerThreadgroup);
    MTLSize grid = MTLSizeMake(count_f4, 1, 1);
    MTLSize tg = MTLSizeMake(tg_width, 1, 1);
    float scalar = 1.000123f;
    id<MTLCommandBuffer> first_cb = nil, last_cb = nil;

    uint64_t t0 = bench_now_ns();
    for (int b = 0; b < batch_n; ++b) {
        id<MTLCommandBuffer> cb = [queue commandBuffer];
        id<MTLComputeCommandEncoder> enc = [cb computeCommandEncoder];
        uint32_t cnt = count_f4;
        [enc setComputePipelineState:pso];
        [enc setBuffer:bufA offset:0 atIndex:0];
        [enc setBuffer:bufB offset:0 atIndex:1];
        [enc setBuffer:bufC offset:0 atIndex:2];
        [enc setBytes:&scalar length:sizeof(scalar) atIndex:3];
        [enc setBytes:&cnt length:sizeof(cnt) atIndex:4];
        [enc dispatchThreads:grid threadsPerThreadgroup:tg];
        [enc endEncoding];
        [cb commit];
        if (b == 0) first_cb = cb;
        if (b + 1 == batch_n) last_cb = cb;
    }
    [last_cb waitUntilCompleted];
    uint64_t t1 = bench_now_ns();
    if (out_wall_ns) *out_wall_ns = (t1 > t0) ? (t1 - t0) : 1;
    if (first_cb.GPUStartTime > 0.0 && last_cb.GPUEndTime > first_cb.GPUStartTime) {
        return (last_cb.GPUEndTime - first_cb.GPUStartTime) * 1e9;
    }
    return (double)((t1 > t0) ? (t1 - t0) : 1);
}

int main(int argc, char **argv) {
    @autoreleasepool {
        bench_cli_opts_t opts;
        if (!bench_parse_common_args(argc, argv, &opts)) return 1;
        if (bench_ensure_dir(opts.out_dir) != 0) {
            fprintf(stderr, "[coexec] Failed to create output dir: %s\n", opts.out_dir);
            return 1;
        }

        bench_meta_t meta;
        bench_meta_collect_start(&meta, "coexec", opts.mode_name);

        id<MTLDevice> device = MTLCreateSystemDefaultDevice();
        id<MTLCommandQueue> queue = device ? [device newCommandQueue] : nil;
        NSError *err = nil;
        id<MTLLibrary> lib = device ? [device newLibraryWithSource:kCoexecMSL options:nil error:&err] : nil;
        id<MTLFunction> fnTriad = lib ? [lib newFunctionWithName:@"stream_triad_f4"] : nil;
        id<MTLComputePipelineState> psoTriad = fnTriad ? [device newComputePipelineStateWithFunction:fnTriad error:&err] : nil;
        if (!device || !queue || !psoTriad) {
            fprintf(stderr, "[coexec] Metal setup failed: %s\n",
                    err ? [[err localizedDescription] UTF8String] : "unknown");
            return 2;
        }

        const char *gpu_name = [[device name] UTF8String];
        const int warmup = opts.is_full ? 3 : 1;
        const int reps = opts.is_full ? 9 : 3;
        const size_t array_bytes = opts.is_full ? (256ULL * 1024 * 1024) : (32ULL * 1024 * 1024);
        const size_t n_elems = array_bytes / sizeof(float);
        const size_t chunk_bytes = 1ULL * 1024 * 1024;
        const size_t chunk_elems = chunk_bytes / sizeof(float);
        const uint32_t count_f4 = (uint32_t)(array_bytes / (4 * sizeof(float)));
        const int batch_n = opts.is_full ? 10 : 6;

        uint64_t t_start = bench_now_ns();
        printf("[coexec] device=%s mode=%s tag=%s array_bytes=%zuMB batch=%d warmup=%d reps=%d\n",
               gpu_name, opts.mode_name, opts.tag, array_bytes / (1024 * 1024), batch_n, warmup, reps);

        /* Allocate disjoint CPU arrays & GPU shared buffers */
        float *ca = NULL, *cb = NULL, *cc = NULL;
        if (posix_memalign((void **)&ca, CACHELINE_BYTES, array_bytes) != 0 ||
            posix_memalign((void **)&cb, CACHELINE_BYTES, array_bytes) != 0 ||
            posix_memalign((void **)&cc, CACHELINE_BYTES, array_bytes) != 0) {
            fprintf(stderr, "[coexec] CPU buffer alloc failed\n");
            return 3;
        }
        for (size_t i = 0; i < n_elems; ++i) {
            ca[i] = 0.0f;
            cb[i] = 1.5f + (float)(i & 7) * 0.1f;
            cc[i] = 2.5f + (float)(i & 7) * 0.05f;
        }

        id<MTLBuffer> gA = [device newBufferWithLength:array_bytes options:MTLResourceStorageModeShared];
        id<MTLBuffer> gB = [device newBufferWithLength:array_bytes options:MTLResourceStorageModeShared];
        id<MTLBuffer> gC = [device newBufferWithLength:array_bytes options:MTLResourceStorageModeShared];
        float *pga = (float *)gA.contents, *pgb = (float *)gB.contents, *pgc = (float *)gC.contents;
        for (size_t i = 0; i < n_elems; ++i) {
            pga[i] = 0.0f;
            pgb[i] = 1.2f + (float)(i & 7) * 0.1f;
            pgc[i] = 2.2f + (float)(i & 7) * 0.05f;
        }

        /* ================= Exp 2A: dual_stream_bw ================= */
        const double gpu_batch_bytes = (double)batch_n * 3.0 * (double)array_bytes;
        /* Solo GPU baseline */
        {
            double gw[32];
            for (int r = 0; r < warmup + reps; ++r) {
                uint64_t wall_ns = 0;
                (void)submit_gpu_triad_batch(queue, psoTriad, gA, gB, gC, count_f4, batch_n, &wall_ns);
                if (r >= warmup) gw[r - warmup] = gpu_batch_bytes / (double)wall_ns;
            }
            bench_stats_t gst = bench_compute_stats(gw, (size_t)reps);
            push_coexec_row("dual_stream_bw", "none", "N/A", 0, "gpu_stream_triad", array_bytes,
                            NAN, NAN, "N/A", gst.median, gst.iqr, "gbps", NAN);
        }

        static const struct {
            int threads;
            qos_class_t qos;
            const char *qname;
        } cpu_cfgs[] = {
            {1,  QOS_CLASS_USER_INTERACTIVE, "USER_INTERACTIVE"},
            {2,  QOS_CLASS_USER_INTERACTIVE, "USER_INTERACTIVE"},
            {6,  QOS_CLASS_USER_INTERACTIVE, "USER_INTERACTIVE"},
            {12, QOS_CLASS_USER_INTERACTIVE, "USER_INTERACTIVE"},
            {6,  QOS_CLASS_BACKGROUND,       "BACKGROUND"},
        };

        for (size_t ci = 0; ci < sizeof(cpu_cfgs) / sizeof(cpu_cfgs[0]); ++ci) {
            int T = cpu_cfgs[ci].threads;
            qos_class_t qos = cpu_cfgs[ci].qos;
            const char *qname = cpu_cfgs[ci].qname;

            /* Spawn CPU streaming workers */
            pthread_t tids[16];
            cpu_stream_ctx_t ctxs[16];
            _Atomic int ready = 0, recording = 0, stop = 0;
            _Atomic uint64_t bytes_win = 0;
            for (int t = 0; t < T; ++t) {
                ctxs[t].tid = t;
                ctxs[t].total_threads = T;
                ctxs[t].qos = qos;
                ctxs[t].a = ca; ctxs[t].b = cb; ctxs[t].c = cc;
                ctxs[t].total_elems = n_elems;
                ctxs[t].chunk_elems = chunk_elems;
                ctxs[t].ready = &ready;
                ctxs[t].recording = &recording;
                ctxs[t].stop = &stop;
                ctxs[t].bytes_in_window = &bytes_win;
                pthread_create(&tids[t], NULL, cpu_stream_loop_fn, &ctxs[t]);
            }
            while (atomic_load_explicit(&ready, memory_order_acquire) < T) {}
            usleep(3000);

            /* Solo CPU baseline (same window duration ~40ms in full, ~15ms in smoke) */
            {
                const useconds_t win_us = opts.is_full ? 40000 : 15000;
                double cw[32];
                for (int r = 0; r < warmup + reps; ++r) {
                    atomic_store_explicit(&bytes_win, 0, memory_order_relaxed);
                    atomic_store_explicit(&recording, 1, memory_order_release);
                    uint64_t t0 = bench_now_ns();
                    usleep(win_us);
                    atomic_store_explicit(&recording, 0, memory_order_release);
                    uint64_t t1 = bench_now_ns();
                    uint64_t cbw = atomic_load_explicit(&bytes_win, memory_order_relaxed);
                    if (r >= warmup) cw[r - warmup] = (double)cbw / (double)(t1 - t0);
                }
                bench_stats_t cst = bench_compute_stats(cw, (size_t)reps);
                push_coexec_row("dual_stream_bw", "cpu_stream_triad", qname, T, "none", array_bytes,
                                cst.median, cst.iqr, "gbps", NAN, NAN, "N/A", NAN);
            }

            /* Simultaneous CPU + GPU streaming in the exact same [t0, t1] window */
            {
                double cw[32], gw[32], comb[32];
                for (int r = 0; r < warmup + reps; ++r) {
                    atomic_store_explicit(&bytes_win, 0, memory_order_relaxed);
                    atomic_store_explicit(&recording, 1, memory_order_release);
                    uint64_t t0 = bench_now_ns();
                    uint64_t wall_ns = 0;
                    (void)submit_gpu_triad_batch(queue, psoTriad, gA, gB, gC, count_f4, batch_n, &wall_ns);
                    atomic_store_explicit(&recording, 0, memory_order_release);
                    uint64_t t1 = bench_now_ns();
                    uint64_t cbw = atomic_load_explicit(&bytes_win, memory_order_relaxed);
                    double dt = (double)((t1 > t0) ? (t1 - t0) : 1);
                    if (r >= warmup) {
                        double c_g = (double)cbw / dt;
                        double g_g = gpu_batch_bytes / dt;
                        cw[r - warmup] = c_g;
                        gw[r - warmup] = g_g;
                        comb[r - warmup] = c_g + g_g;
                    }
                }
                bench_stats_t cst = bench_compute_stats(cw, (size_t)reps);
                bench_stats_t gst = bench_compute_stats(gw, (size_t)reps);
                bench_stats_t combst = bench_compute_stats(comb, (size_t)reps);
                push_coexec_row("dual_stream_bw", "cpu_stream_triad", qname, T, "gpu_stream_triad", array_bytes,
                                cst.median, cst.iqr, "gbps", gst.median, gst.iqr, "gbps", combst.median);
            }

            atomic_store_explicit(&stop, 1, memory_order_release);
            for (int t = 0; t < T; ++t) pthread_join(tids[t], NULL);
        }
        printf("[coexec] Exp 2A dual_stream_bw done (%.2fs)\n", (double)(bench_now_ns() - t_start) / 1e9);

        /* ================= Exp 2B: gpu_bg_vs_cpu_fg ================= */
        const NSUInteger gemm_bg_N = opts.is_full ? 4096 : 2048;
        size_t gm_rowBytes = gemm_bg_N * sizeof(float);
        size_t gm_bytes = gemm_bg_N * gm_rowBytes;
        id<MTLBuffer> mA = [device newBufferWithLength:gm_bytes options:MTLResourceStorageModeShared];
        id<MTLBuffer> mB = [device newBufferWithLength:gm_bytes options:MTLResourceStorageModeShared];
        id<MTLBuffer> mC = [device newBufferWithLength:gm_bytes options:MTLResourceStorageModeShared];
        float *fa = (float *)mA.contents, *fb = (float *)mB.contents, *fc = (float *)mC.contents;
        for (size_t i = 0; i < gemm_bg_N * gemm_bg_N; ++i) {
            fa[i] = 0.001f * (float)(i % 17 + 1);
            fb[i] = 0.001f * (float)(i % 13 + 1);
            fc[i] = 0.0f;
        }
        MPSMatrixDescriptor *desc = [MPSMatrixDescriptor matrixDescriptorWithRows:gemm_bg_N
                                                                          columns:gemm_bg_N
                                                                         rowBytes:gm_rowBytes
                                                                         dataType:MPSDataTypeFloat32];
        MPSMatrix *matA = [[MPSMatrix alloc] initWithBuffer:mA descriptor:desc];
        MPSMatrix *matB = [[MPSMatrix alloc] initWithBuffer:mB descriptor:desc];
        MPSMatrix *matC = [[MPSMatrix alloc] initWithBuffer:mC descriptor:desc];
        MPSMatrixMultiplication *mmBg = [[MPSMatrixMultiplication alloc] initWithDevice:device
                                                                        transposeLeft:false
                                                                       transposeRight:false
                                                                           resultRows:gemm_bg_N
                                                                        resultColumns:gemm_bg_N
                                                                      interiorColumns:gemm_bg_N
                                                                                alpha:1.0
                                                                                 beta:0.0];

        size_t chase_ws[3] = {4 * 1024 * 1024, 16 * 1024 * 1024, 32 * 1024 * 1024};
        chase_slot_t *rings[3];
        size_t rlines[3];
        for (int k = 0; k < 3; ++k) {
            rings[k] = build_chase_ring(chase_ws[k], &rlines[k]);
            if (rings[k]) (void)run_pointer_chase(rings[k], rlines[k], 0);
        }

        static const struct { int mode; const char *name; } gpu_bgs[] = {
            {0, "none"},
            {1, "gpu_stream_triad"},
            {2, "mps_sgemm_fp32"},
        };
        bench_set_current_thread_qos(QOS_CLASS_USER_INTERACTIVE, NULL);

        for (size_t gi = 0; gi < 3; ++gi) {
            pthread_t gtid;
            _Atomic int g_run = 0, g_stop = 0;
            gpu_bg_ctx_t gctx = {
                .queue = queue, .psoTriad = psoTriad,
                .bufA = gA, .bufB = gB, .bufC = gC, .count_f4 = count_f4,
                .mm = mmBg, .matA = matA, .matB = matB, .matC = matC,
                .mode = gpu_bgs[gi].mode, .running = &g_run, .stop = &g_stop
            };
            if (gpu_bgs[gi].mode > 0) {
                pthread_create(&gtid, NULL, gpu_bg_feeder_fn, &gctx);
                while (atomic_load_explicit(&g_run, memory_order_acquire) == 0) {}
                usleep(5000);
            }

            double samples[32];
            uint64_t dep_it = opts.is_full ? 1500000ULL : 400000ULL;
            for (int r = 0; r < warmup + reps; ++r) {
                double v = run_dep_fp32_fma(dep_it);
                if (r >= warmup) samples[r - warmup] = v;
            }
            bench_stats_t st = bench_compute_stats(samples, (size_t)reps);
            push_coexec_row("gpu_bg_vs_cpu_fg", "dep_fp32_fma", "USER_INTERACTIVE", 1,
                            gpu_bgs[gi].name, (gpu_bgs[gi].mode == 2) ? gemm_bg_N : array_bytes,
                            st.median, st.iqr, "ns_per_op", NAN, NAN, "N/A", NAN);

            uint64_t ind_it = opts.is_full ? 4000000ULL : 1000000ULL;
            for (int r = 0; r < warmup + reps; ++r) {
                double v = run_indep_fp32_fma(ind_it);
                if (r >= warmup) samples[r - warmup] = v;
            }
            st = bench_compute_stats(samples, (size_t)reps);
            push_coexec_row("gpu_bg_vs_cpu_fg", "indep_fp32_fma", "USER_INTERACTIVE", 1,
                            gpu_bgs[gi].name, (gpu_bgs[gi].mode == 2) ? gemm_bg_N : array_bytes,
                            st.median, st.iqr, "gflops", NAN, NAN, "N/A", NAN);

            static const char *cnames[3] = {"chase_4mb", "chase_16mb", "chase_32mb"};
            uint64_t hops[3] = {
                opts.is_full ? 600000ULL : 150000ULL,
                opts.is_full ? 250000ULL : 60000ULL,
                opts.is_full ? 200000ULL : 50000ULL
            };
            for (int k = 0; k < 3; ++k) {
                if (!rings[k]) continue;
                for (int r = 0; r < warmup + reps; ++r) {
                    double v = run_pointer_chase(rings[k], hops[k], (uint32_t)((r * 17) % rlines[k]));
                    if (r >= warmup) samples[r - warmup] = v;
                }
                st = bench_compute_stats(samples, (size_t)reps);
                push_coexec_row("gpu_bg_vs_cpu_fg", cnames[k], "USER_INTERACTIVE", 1,
                                gpu_bgs[gi].name, chase_ws[k],
                                st.median, st.iqr, "ns_per_hop", NAN, NAN, "N/A", NAN);
            }

            if (gpu_bgs[gi].mode > 0) {
                atomic_store_explicit(&g_stop, 1, memory_order_release);
                pthread_join(gtid, NULL);
            }
        }
        for (int k = 0; k < 3; ++k) free(rings[k]);
        printf("[coexec] Exp 2B gpu_bg_vs_cpu_fg done (%.2fs)\n", (double)(bench_now_ns() - t_start) / 1e9);

        /* ================= Exp 2C: cpu_bg_vs_gpu_gemm ================= */
        static const struct {
            const char *name;
            int threads;
            qos_class_t qos;
            const char *qname;
        } cpu_bgs[] = {
            {"none",             0, QOS_CLASS_BACKGROUND,       "N/A"},
            {"cpu_stream_ui_2t", 2, QOS_CLASS_USER_INTERACTIVE, "USER_INTERACTIVE"},
            {"cpu_stream_ui_6t", 6, QOS_CLASS_USER_INTERACTIVE, "USER_INTERACTIVE"},
            {"cpu_stream_bg_6t", 6, QOS_CLASS_BACKGROUND,       "BACKGROUND"},
        };
        const NSUInteger g_sizes_full[2] = {2048, 4096};
        const NSUInteger g_sizes_smoke[2] = {1024, 2048};
        const NSUInteger *g_sizes = opts.is_full ? g_sizes_full : g_sizes_smoke;

        for (size_t bi = 0; bi < 4; ++bi) {
            int T = cpu_bgs[bi].threads;
            pthread_t tids[16];
            cpu_stream_ctx_t ctxs[16];
            _Atomic int ready = 0, recording = 0, stop = 0;
            _Atomic uint64_t bytes_win = 0;
            for (int t = 0; t < T; ++t) {
                ctxs[t].tid = t; ctxs[t].total_threads = T; ctxs[t].qos = cpu_bgs[bi].qos;
                ctxs[t].a = ca; ctxs[t].b = cb; ctxs[t].c = cc;
                ctxs[t].total_elems = n_elems; ctxs[t].chunk_elems = chunk_elems;
                ctxs[t].ready = &ready; ctxs[t].recording = &recording;
                ctxs[t].stop = &stop; ctxs[t].bytes_in_window = &bytes_win;
                pthread_create(&tids[t], NULL, cpu_stream_loop_fn, &ctxs[t]);
            }
            while (atomic_load_explicit(&ready, memory_order_acquire) < T) {}
            if (T > 0) usleep(3000);

            for (int si = 0; si < 2; ++si) {
                NSUInteger N = g_sizes[si];
                size_t rb = N * sizeof(float);
                size_t mb = N * rb;
                id<MTLBuffer> xA = [device newBufferWithLength:mb options:MTLResourceStorageModeShared];
                id<MTLBuffer> xB = [device newBufferWithLength:mb options:MTLResourceStorageModeShared];
                id<MTLBuffer> xC = [device newBufferWithLength:mb options:MTLResourceStorageModeShared];
                float *pxa = (float *)xA.contents, *pxb = (float *)xB.contents, *pxc = (float *)xC.contents;
                for (size_t i = 0; i < N * N; ++i) {
                    pxa[i] = 0.001f * (float)(i % 17 + 1);
                    pxb[i] = 0.001f * (float)(i % 13 + 1);
                    pxc[i] = 0.0f;
                }
                MPSMatrixDescriptor *xd = [MPSMatrixDescriptor matrixDescriptorWithRows:N columns:N rowBytes:rb dataType:MPSDataTypeFloat32];
                MPSMatrix *mxA = [[MPSMatrix alloc] initWithBuffer:xA descriptor:xd];
                MPSMatrix *mxB = [[MPSMatrix alloc] initWithBuffer:xB descriptor:xd];
                MPSMatrix *mxC = [[MPSMatrix alloc] initWithBuffer:xC descriptor:xd];
                MPSMatrixMultiplication *mmFg = [[MPSMatrixMultiplication alloc] initWithDevice:device
                                                                                transposeLeft:false
                                                                               transposeRight:false
                                                                                   resultRows:N
                                                                                resultColumns:N
                                                                              interiorColumns:N
                                                                                        alpha:1.0
                                                                                         beta:0.0];
                double flops = 2.0 * (double)N * (double)N * (double)N;
                double gf[32];
                for (int r = 0; r < warmup + reps; ++r) {
                    id<MTLCommandBuffer> cb_g = [queue commandBuffer];
                    [mmFg encodeToCommandBuffer:cb_g leftMatrix:mxA rightMatrix:mxB resultMatrix:mxC];
                    uint64_t t0 = bench_now_ns();
                    [cb_g commit];
                    [cb_g waitUntilCompleted];
                    uint64_t t1 = bench_now_ns();
                    double dt = (cb_g.GPUEndTime > cb_g.GPUStartTime && cb_g.GPUStartTime > 0.0)
                                    ? (cb_g.GPUEndTime - cb_g.GPUStartTime) * 1e9
                                    : (double)((t1 > t0) ? (t1 - t0) : 1);
                    if (!isfinite(pxc[(N * N) / 2])) {
                        fprintf(stderr, "[coexec] ERROR: non-finite MPS output\n");
                        return 5;
                    }
                    if (r >= warmup) gf[r - warmup] = flops / dt;
                }
                bench_stats_t gst = bench_compute_stats(gf, (size_t)reps);
                push_coexec_row("cpu_bg_vs_gpu_gemm", cpu_bgs[bi].name, cpu_bgs[bi].qname, T,
                                "mps_sgemm_fp32", (size_t)N,
                                NAN, NAN, "N/A", gst.median, gst.iqr, "gflops", NAN);
            }

            if (T > 0) {
                atomic_store_explicit(&stop, 1, memory_order_release);
                for (int t = 0; t < T; ++t) pthread_join(tids[t], NULL);
            }
        }
        printf("[coexec] Exp 2C cpu_bg_vs_gpu_gemm done (%.2fs)\n", (double)(bench_now_ns() - t_start) / 1e9);

        free(ca); free(cb); free(cc);
        bench_meta_collect_end(&meta);
        write_coexec_outputs(&meta, opts.out_dir, opts.tag, gpu_name);
        printf("[coexec] total %.2fs\n", (double)(bench_now_ns() - t_start) / 1e9);
    }
    return 0;
}
