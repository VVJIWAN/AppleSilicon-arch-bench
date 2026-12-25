#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#import <MetalPerformanceShaders/MetalPerformanceShaders.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bench_common.h"

static NSString *const kStreamMSL = @
    "#include <metal_stdlib>\n"
    "using namespace metal;\n"
    "kernel void stream_copy_f4(device float4* dst [[buffer(0)]],\n"
    "                           device const float4* src [[buffer(1)]],\n"
    "                           constant uint& count [[buffer(2)]],\n"
    "                           uint gid [[thread_position_in_grid]]) {\n"
    "    if (gid < count) {\n"
    "        dst[gid] = src[gid];\n"
    "    }\n"
    "}\n"
    "kernel void stream_triad_f4(device float4* dst [[buffer(0)]],\n"
    "                            device const float4* b [[buffer(1)]],\n"
    "                            device const float4* c [[buffer(2)]],\n"
    "                            constant float& scalar [[buffer(3)]],\n"
    "                            constant uint& count [[buffer(4)]],\n"
    "                            uint gid [[thread_position_in_grid]]) {\n"
    "    if (gid < count) {\n"
    "        dst[gid] = fma(float4(scalar), c[gid], b[gid]);\n"
    "    }\n"
    "}\n"
    "kernel void gpu_fp32_fma_peak(device float4* out [[buffer(0)]],\n"
    "                              constant uint& iters [[buffer(1)]],\n"
    "                              constant float& mult [[buffer(2)]],\n"
    "                              uint tg_id [[threadgroup_position_in_grid]],\n"
    "                              uint tid [[thread_index_in_threadgroup]]) {\n"
    "    float4 m = float4(mult);\n"
    "    float4 a0 = float4(0.0001f + float(tid & 7) * 1e-6f);\n"
    "    float4 a1 = float4(0.0002f); float4 a2 = float4(0.0003f); float4 a3 = float4(0.0004f);\n"
    "    float4 v0 = float4(1.01f), v1 = float4(1.02f), v2 = float4(1.03f), v3 = float4(1.04f);\n"
    "    float4 v4 = float4(1.05f), v5 = float4(1.06f), v6 = float4(1.07f), v7 = float4(1.08f);\n"
    "    for (uint i = 0; i < iters; ++i) {\n"
    "        v0 = fma(v0, m, a0); v1 = fma(v1, m, a1); v2 = fma(v2, m, a2); v3 = fma(v3, m, a3);\n"
    "        v4 = fma(v4, m, a0); v5 = fma(v5, m, a1); v6 = fma(v6, m, a2); v7 = fma(v7, m, a3);\n"
    "    }\n"
    "    float4 sum = ((v0 + v1) + (v2 + v3)) + ((v4 + v5) + (v6 + v7));\n"
    "    if (tid == 0) { out[tg_id] = sum; }\n"
    "}\n"
    "kernel void gpu_fp16_fma_peak(device half4* out [[buffer(0)]],\n"
    "                              constant uint& iters [[buffer(1)]],\n"
    "                              constant half& mult [[buffer(2)]],\n"
    "                              uint tg_id [[threadgroup_position_in_grid]],\n"
    "                              uint tid [[thread_index_in_threadgroup]]) {\n"
    "    half4 m = half4(mult);\n"
    "    half4 a0 = half4(half(0.001h) + half(tid & 7) * half(0.0001h));\n"
    "    half4 a1 = half4(0.002h); half4 a2 = half4(0.003h); half4 a3 = half4(0.004h);\n"
    "    half4 v0 = half4(1.01h), v1 = half4(1.02h), v2 = half4(1.03h), v3 = half4(1.04h);\n"
    "    half4 v4 = half4(1.05h), v5 = half4(1.06h), v6 = half4(1.07h), v7 = half4(1.08h);\n"
    "    for (uint i = 0; i < iters; ++i) {\n"
    "        v0 = fma(v0, m, a0); v1 = fma(v1, m, a1); v2 = fma(v2, m, a2); v3 = fma(v3, m, a3);\n"
    "        v4 = fma(v4, m, a0); v5 = fma(v5, m, a1); v6 = fma(v6, m, a2); v7 = fma(v7, m, a3);\n"
    "    }\n"
    "    half4 sum = ((v0 + v1) + (v2 + v3)) + ((v4 + v5) + (v6 + v7));\n"
    "    if (tid == 0) { out[tg_id] = sum; }\n"
    "}\n";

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
} gpu_roof_row_t;

#define MAX_GPU_ROWS 64
static gpu_roof_row_t g_rows[MAX_GPU_ROWS];
static size_t g_num_rows = 0;

static void push_gpu_row(const char *kernel, const char *timer_src,
                         size_t problem_size, double bytes, double flops,
                         bench_stats_t time_ms, bench_stats_t bw_gbps, bench_stats_t gflops) {
    if (g_num_rows >= MAX_GPU_ROWS) return;
    gpu_roof_row_t *r = &g_rows[g_num_rows++];
    snprintf(r->backend, sizeof(r->backend), "metal_gpu");
    snprintf(r->kernel, sizeof(r->kernel), "%s", kernel);
    snprintf(r->qos, sizeof(r->qos), "%s", timer_src);
    r->threads = 1;
    r->problem_size = problem_size;
    r->bytes_per_iter = bytes;
    r->flops_per_iter = flops;
    r->ai = (bytes > 0.0) ? (flops / bytes) : 0.0;
    r->time_ms = time_ms;
    r->bw_gbps = bw_gbps;
    r->gflops = gflops;
}

static void write_gpu_outputs(const bench_meta_t *meta, const char *out_dir,
                              const char *tag, const char *gpu_name) {
    char csv_path[1024], jsonl_path[1024], meta_path[1024];
    snprintf(csv_path, sizeof(csv_path), "%s/roofline_gpu_%s.csv", out_dir, tag);
    snprintf(jsonl_path, sizeof(jsonl_path), "%s/roofline_gpu_%s.jsonl", out_dir, tag);
    snprintf(meta_path, sizeof(meta_path), "%s/roofline_gpu_%s_meta.json", out_dir, tag);

    FILE *csv = fopen(csv_path, "w");
    FILE *jsonl = fopen(jsonl_path, "w");
    if (!csv || !jsonl) {
        if (csv) fclose(csv);
        if (jsonl) fclose(jsonl);
        fprintf(stderr, "Failed to open GPU output files in %s\n", out_dir);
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
        const gpu_roof_row_t *r = &g_rows[i];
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
                "\"gpu_device\":\"%s\","
                "\"backend\":\"%s\",\"kernel\":\"%s\",\"qos\":\"%s\",\"threads\":%d,"
                "\"problem_size\":%zu,\"bytes_per_iter\":%.0f,\"flops_per_iter\":%.0f,"
                "\"arithmetic_intensity\":%.6f,"
                "\"time_median_ms\":%.6f,\"time_iqr_ms\":%.6f,"
                "\"bandwidth_median_gbps\":%.6f,\"bandwidth_iqr_gbps\":%.6f,"
                "\"gflops_median\":%.6f,\"gflops_iqr\":%.6f,"
                "\"git_commit\":%s%s%s,\"git_dirty\":%s,"
                "\"ac_power\":%s%s%s,\"low_power_mode\":%s,"
                "\"swap_used_start_mb\":%s,\"swap_used_end_mb\":%s,"
                "\"freq_mhz\":null,\"power_mw\":null}\n",
                meta->run_id, meta->timestamp, meta->mode,
                gpu_name ? gpu_name : "N/A",
                r->backend, r->kernel, r->qos, r->threads,
                r->problem_size, r->bytes_per_iter, r->flops_per_iter, r->ai,
                r->time_ms.median, r->time_ms.iqr,
                r->bw_gbps.median, r->bw_gbps.iqr,
                r->gflops.median, r->gflops.iqr,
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
    printf("[roofline_gpu] wrote %zu rows to %s\n", g_num_rows, csv_path);
}

static double measure_cmd_elapsed_ns(id<MTLCommandBuffer> cmdBuf, uint64_t wall_ns, bool *used_gpu_ts) {
    if (cmdBuf.GPUEndTime > cmdBuf.GPUStartTime && cmdBuf.GPUStartTime > 0.0) {
        if (used_gpu_ts) *used_gpu_ts = true;
        return (cmdBuf.GPUEndTime - cmdBuf.GPUStartTime) * 1e9;
    }
    if (used_gpu_ts) *used_gpu_ts = false;
    return (double)((wall_ns > 0) ? wall_ns : 1);
}

int main(int argc, char **argv) {
    @autoreleasepool {
        bench_cli_opts_t opts;
        if (!bench_parse_common_args(argc, argv, &opts)) {
            return 1;
        }
        if (bench_ensure_dir(opts.out_dir) != 0) {
            fprintf(stderr, "Failed to create output dir: %s\n", opts.out_dir);
            return 1;
        }

        bench_meta_t meta;
        bench_meta_collect_start(&meta, "roofline_gpu", opts.mode_name);

        id<MTLDevice> device = MTLCreateSystemDefaultDevice();
        if (!device) {
            fprintf(stderr, "[roofline_gpu] ERROR: No Metal device available.\n");
            return 2;
        }
        const char *gpu_name = [[device name] UTF8String];
        id<MTLCommandQueue> queue = [device newCommandQueue];
        if (!queue) {
            fprintf(stderr, "[roofline_gpu] ERROR: Failed to create MTLCommandQueue.\n");
            return 2;
        }

        NSError *err = nil;
        id<MTLLibrary> lib = [device newLibraryWithSource:kStreamMSL options:nil error:&err];
        if (!lib) {
            fprintf(stderr, "[roofline_gpu] ERROR: Runtime MSL compile failed: %s\n",
                    err ? [[err localizedDescription] UTF8String] : "unknown");
            return 3;
        }

        id<MTLFunction> fnCopy = [lib newFunctionWithName:@"stream_copy_f4"];
        id<MTLFunction> fnTriad = [lib newFunctionWithName:@"stream_triad_f4"];
        id<MTLFunction> fnFp32 = [lib newFunctionWithName:@"gpu_fp32_fma_peak"];
        id<MTLFunction> fnFp16 = [lib newFunctionWithName:@"gpu_fp16_fma_peak"];
        id<MTLComputePipelineState> psoCopy = [device newComputePipelineStateWithFunction:fnCopy error:&err];
        id<MTLComputePipelineState> psoTriad = psoCopy ? [device newComputePipelineStateWithFunction:fnTriad error:&err] : nil;
        id<MTLComputePipelineState> psoFp32 = psoTriad ? [device newComputePipelineStateWithFunction:fnFp32 error:&err] : nil;
        id<MTLComputePipelineState> psoFp16 = psoFp32 ? [device newComputePipelineStateWithFunction:fnFp16 error:&err] : nil;
        if (!psoCopy || !psoTriad || !psoFp32 || !psoFp16) {
            fprintf(stderr, "[roofline_gpu] ERROR: Pipeline creation failed: %s\n",
                    err ? [[err localizedDescription] UTF8String] : "unknown");
            return 3;
        }

        const int warmup = opts.is_full ? 5 : 2;
        const int reps = opts.is_full ? 15 : 5;
        const size_t array_bytes = opts.is_full ? (128ULL * 1024 * 1024) : (32ULL * 1024 * 1024);
        const uint32_t count_f4 = (uint32_t)(array_bytes / (4 * sizeof(float)));
        const size_t n_floats = (size_t)count_f4 * 4;

        uint64_t t_start = bench_now_ns();
        printf("[roofline_gpu] device=%s mode=%s tag=%s array_bytes=%zuMB\n",
               gpu_name, opts.mode_name, opts.tag, array_bytes / (1024 * 1024));

        /* Unified Memory shared buffers */
        id<MTLBuffer> bufA = [device newBufferWithLength:array_bytes options:MTLResourceStorageModeShared];
        id<MTLBuffer> bufB = [device newBufferWithLength:array_bytes options:MTLResourceStorageModeShared];
        id<MTLBuffer> bufC = [device newBufferWithLength:array_bytes options:MTLResourceStorageModeShared];
        if (!bufA || !bufB || !bufC) {
            fprintf(stderr, "[roofline_gpu] ERROR: MTLBuffer allocation failed.\n");
            return 4;
        }

        float *pa = (float *)bufA.contents;
        float *pb = (float *)bufB.contents;
        float *pc = (float *)bufC.contents;
        for (size_t i = 0; i < n_floats; ++i) {
            pa[i] = 0.0f;
            pb[i] = 1.5f + (float)(i & 7) * 0.1f;
            pc[i] = 2.5f + (float)(i & 7) * 0.05f;
        }

        /* 1. GPU stream_copy_f4 */
        {
            double bytes = 2.0 * (double)array_bytes;
            double flops = 0.0;
            NSUInteger tg_width = MIN((NSUInteger)256, psoCopy.maxTotalThreadsPerThreadgroup);
            MTLSize grid = MTLSizeMake(count_f4, 1, 1);
            MTLSize tg = MTLSizeMake(tg_width, 1, 1);
            double ms_s[32], bw_s[32], gf_s[32];
            bool used_gpu_ts = false;

            for (int r = 0; r < warmup + reps; ++r) {
                id<MTLCommandBuffer> cb = [queue commandBuffer];
                id<MTLComputeCommandEncoder> enc = [cb computeCommandEncoder];
                uint32_t cnt = count_f4;
                [enc setComputePipelineState:psoCopy];
                [enc setBuffer:bufA offset:0 atIndex:0];
                [enc setBuffer:bufB offset:0 atIndex:1];
                [enc setBytes:&cnt length:sizeof(cnt) atIndex:2];
                [enc dispatchThreads:grid threadsPerThreadgroup:tg];
                [enc endEncoding];

                uint64_t t0 = bench_now_ns();
                [cb commit];
                [cb waitUntilCompleted];
                uint64_t t1 = bench_now_ns();

                if (cb.status != MTLCommandBufferStatusCompleted || !isfinite(pa[n_floats / 2])) {
                    fprintf(stderr, "[roofline_gpu] ERROR: gpu_stream_copy failed or non-finite output.\n");
                    return 5;
                }
                bench_do_not_optimize_f32(pa[n_floats / 2]);

                double dt_ns = measure_cmd_elapsed_ns(cb, t1 - t0, &used_gpu_ts);
                if (r >= warmup) {
                    ms_s[r - warmup] = dt_ns / 1e6;
                    bw_s[r - warmup] = bytes / dt_ns;
                    gf_s[r - warmup] = flops / dt_ns;
                }
            }
            push_gpu_row("gpu_stream_copy", used_gpu_ts ? "GPU_TS" : "WALL_TS",
                         array_bytes, bytes, flops,
                         bench_compute_stats(ms_s, (size_t)reps),
                         bench_compute_stats(bw_s, (size_t)reps),
                         bench_compute_stats(gf_s, (size_t)reps));
        }

        /* 2. GPU stream_triad_f4 */
        {
            double bytes = 3.0 * (double)array_bytes;
            double flops = 2.0 * (double)n_floats;
            NSUInteger tg_width = MIN((NSUInteger)256, psoTriad.maxTotalThreadsPerThreadgroup);
            MTLSize grid = MTLSizeMake(count_f4, 1, 1);
            MTLSize tg = MTLSizeMake(tg_width, 1, 1);
            double ms_s[32], bw_s[32], gf_s[32];
            bool used_gpu_ts = false;
            float scalar = 1.000123f;

            for (int r = 0; r < warmup + reps; ++r) {
                id<MTLCommandBuffer> cb = [queue commandBuffer];
                id<MTLComputeCommandEncoder> enc = [cb computeCommandEncoder];
                uint32_t cnt = count_f4;
                [enc setComputePipelineState:psoTriad];
                [enc setBuffer:bufA offset:0 atIndex:0];
                [enc setBuffer:bufB offset:0 atIndex:1];
                [enc setBuffer:bufC offset:0 atIndex:2];
                [enc setBytes:&scalar length:sizeof(scalar) atIndex:3];
                [enc setBytes:&cnt length:sizeof(cnt) atIndex:4];
                [enc dispatchThreads:grid threadsPerThreadgroup:tg];
                [enc endEncoding];

                uint64_t t0 = bench_now_ns();
                [cb commit];
                [cb waitUntilCompleted];
                uint64_t t1 = bench_now_ns();

                if (cb.status != MTLCommandBufferStatusCompleted || !isfinite(pa[n_floats - 1])) {
                    fprintf(stderr, "[roofline_gpu] ERROR: gpu_stream_triad failed or non-finite output.\n");
                    return 5;
                }
                bench_do_not_optimize_f32(pa[n_floats - 1]);

                double dt_ns = measure_cmd_elapsed_ns(cb, t1 - t0, &used_gpu_ts);
                if (r >= warmup) {
                    ms_s[r - warmup] = dt_ns / 1e6;
                    bw_s[r - warmup] = bytes / dt_ns;
                    gf_s[r - warmup] = flops / dt_ns;
                }
            }
            push_gpu_row("gpu_stream_triad", used_gpu_ts ? "GPU_TS" : "WALL_TS",
                         array_bytes, bytes, flops,
                         bench_compute_stats(ms_s, (size_t)reps),
                         bench_compute_stats(bw_s, (size_t)reps),
                         bench_compute_stats(gf_s, (size_t)reps));
        }

        bufA = nil;
        bufB = nil;
        bufC = nil;

        /* 3. MPSMatrixMultiplication FP32 GEMM */
        static const int smoke_sizes[] = {512, 1024, 2048};
        static const int full_sizes[] = {512, 1024, 2048, 4096};
        const int *gemm_sizes = opts.is_full ? full_sizes : smoke_sizes;
        const size_t n_gemm = opts.is_full ? (sizeof(full_sizes) / sizeof(full_sizes[0]))
                                           : (sizeof(smoke_sizes) / sizeof(smoke_sizes[0]));

        for (size_t gi = 0; gi < n_gemm; ++gi) {
            NSUInteger N = (NSUInteger)gemm_sizes[gi];
            size_t rowBytes = N * sizeof(float);
            size_t matBytes = N * rowBytes;

            id<MTLBuffer> mA = [device newBufferWithLength:matBytes options:MTLResourceStorageModeShared];
            id<MTLBuffer> mB = [device newBufferWithLength:matBytes options:MTLResourceStorageModeShared];
            id<MTLBuffer> mC = [device newBufferWithLength:matBytes options:MTLResourceStorageModeShared];
            if (!mA || !mB || !mC) {
                fprintf(stderr, "[roofline_gpu] ERROR: MPS buffer alloc failed for N=%lu\n", (unsigned long)N);
                continue;
            }
            float *fA = (float *)mA.contents;
            float *fB = (float *)mB.contents;
            float *fC = (float *)mC.contents;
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

            double flops = 2.0 * (double)N * (double)N * (double)N;
            double bytes = 3.0 * (double)matBytes;
            double ms_s[32], bw_s[32], gf_s[32];
            bool used_gpu_ts = false;

            for (int r = 0; r < warmup + reps; ++r) {
                id<MTLCommandBuffer> cb = [queue commandBuffer];
                [mm encodeToCommandBuffer:cb leftMatrix:matA rightMatrix:matB resultMatrix:matC];

                uint64_t t0 = bench_now_ns();
                [cb commit];
                [cb waitUntilCompleted];
                uint64_t t1 = bench_now_ns();

                if (cb.status != MTLCommandBufferStatusCompleted || !isfinite(fC[(N * N) / 2])) {
                    fprintf(stderr, "[roofline_gpu] ERROR: MPS GEMM N=%lu failed or non-finite.\n", (unsigned long)N);
                    return 5;
                }
                bench_do_not_optimize_f32(fC[(N * N) / 2] + fC[N * N - 1]);

                double dt_ns = measure_cmd_elapsed_ns(cb, t1 - t0, &used_gpu_ts);
                if (r >= warmup) {
                    ms_s[r - warmup] = dt_ns / 1e6;
                    bw_s[r - warmup] = bytes / dt_ns;
                    gf_s[r - warmup] = flops / dt_ns;
                }
            }
            push_gpu_row("mps_sgemm", used_gpu_ts ? "GPU_TS" : "WALL_TS",
                         (size_t)N, bytes, flops,
                         bench_compute_stats(ms_s, (size_t)reps),
                         bench_compute_stats(bw_s, (size_t)reps),
                         bench_compute_stats(gf_s, (size_t)reps));
        }

        /* 4. Custom MSL ALU-peak kernels: FP32 FMA and FP16 FMA */
        {
            const NSUInteger num_tgs = opts.is_full ? 1024 : 256;
            const NSUInteger tg_size = 256;
            const uint32_t iters = opts.is_full ? 4096 : 1024;
            const double grid_threads = (double)num_tgs * (double)tg_size;
            /* 8 float4/half4 * 4 lanes * 2 FLOPs per FMA = 64 FLOPs/iter/thread */
            const double flops = grid_threads * (double)iters * 64.0;
            const double out_bytes_f32 = (double)num_tgs * 16.0;
            const double out_bytes_f16 = (double)num_tgs * 8.0;

            id<MTLBuffer> outF32 = [device newBufferWithLength:(size_t)out_bytes_f32 options:MTLResourceStorageModeShared];
            id<MTLBuffer> outF16 = [device newBufferWithLength:(size_t)out_bytes_f16 options:MTLResourceStorageModeShared];
            MTLSize grid = MTLSizeMake(num_tgs * tg_size, 1, 1);
            MTLSize tg = MTLSizeMake(tg_size, 1, 1);

            /* FP32 FMA peak */
            {
                double ms_s[32], bw_s[32], gf_s[32];
                bool used_gpu_ts = false;
                uint32_t it = iters;
                float mult = 1.000001f;
                for (int r = 0; r < warmup + reps; ++r) {
                    id<MTLCommandBuffer> cb = [queue commandBuffer];
                    id<MTLComputeCommandEncoder> enc = [cb computeCommandEncoder];
                    [enc setComputePipelineState:psoFp32];
                    [enc setBuffer:outF32 offset:0 atIndex:0];
                    [enc setBytes:&it length:sizeof(it) atIndex:1];
                    [enc setBytes:&mult length:sizeof(mult) atIndex:2];
                    [enc dispatchThreads:grid threadsPerThreadgroup:tg];
                    [enc endEncoding];
                    uint64_t t0 = bench_now_ns();
                    [cb commit];
                    [cb waitUntilCompleted];
                    uint64_t t1 = bench_now_ns();
                    float *po = (float *)outF32.contents;
                    if (cb.status != MTLCommandBufferStatusCompleted || !isfinite(po[0])) {
                        fprintf(stderr, "[roofline_gpu] ERROR: gpu_fp32_fma_peak failed or non-finite.\n");
                        return 5;
                    }
                    bench_do_not_optimize_f32(po[0]);
                    double dt_ns = measure_cmd_elapsed_ns(cb, t1 - t0, &used_gpu_ts);
                    if (r >= warmup) {
                        ms_s[r - warmup] = dt_ns / 1e6;
                        bw_s[r - warmup] = out_bytes_f32 / dt_ns;
                        gf_s[r - warmup] = flops / dt_ns;
                    }
                }
                push_gpu_row("gpu_fp32_fma_peak", used_gpu_ts ? "GPU_TS" : "WALL_TS",
                             (size_t)iters, out_bytes_f32, flops,
                             bench_compute_stats(ms_s, (size_t)reps),
                             bench_compute_stats(bw_s, (size_t)reps),
                             bench_compute_stats(gf_s, (size_t)reps));
            }

            /* FP16 FMA peak */
            {
                double ms_s[32], bw_s[32], gf_s[32];
                bool used_gpu_ts = false;
                uint32_t it = iters;
                __fp16 mult16 = (__fp16)1.0005f;
                for (int r = 0; r < warmup + reps; ++r) {
                    id<MTLCommandBuffer> cb = [queue commandBuffer];
                    id<MTLComputeCommandEncoder> enc = [cb computeCommandEncoder];
                    [enc setComputePipelineState:psoFp16];
                    [enc setBuffer:outF16 offset:0 atIndex:0];
                    [enc setBytes:&it length:sizeof(it) atIndex:1];
                    [enc setBytes:&mult16 length:sizeof(mult16) atIndex:2];
                    [enc dispatchThreads:grid threadsPerThreadgroup:tg];
                    [enc endEncoding];
                    uint64_t t0 = bench_now_ns();
                    [cb commit];
                    [cb waitUntilCompleted];
                    uint64_t t1 = bench_now_ns();
                    __fp16 *po = (__fp16 *)outF16.contents;
                    float check_val = (float)po[0];
                    if (cb.status != MTLCommandBufferStatusCompleted || !isfinite(check_val)) {
                        fprintf(stderr, "[roofline_gpu] ERROR: gpu_fp16_fma_peak failed or non-finite.\n");
                        return 5;
                    }
                    bench_do_not_optimize_f32(check_val);
                    double dt_ns = measure_cmd_elapsed_ns(cb, t1 - t0, &used_gpu_ts);
                    if (r >= warmup) {
                        ms_s[r - warmup] = dt_ns / 1e6;
                        bw_s[r - warmup] = out_bytes_f16 / dt_ns;
                        gf_s[r - warmup] = flops / dt_ns;
                    }
                }
                push_gpu_row("gpu_fp16_fma_peak", used_gpu_ts ? "GPU_TS" : "WALL_TS",
                             (size_t)iters, out_bytes_f16, flops,
                             bench_compute_stats(ms_s, (size_t)reps),
                             bench_compute_stats(bw_s, (size_t)reps),
                             bench_compute_stats(gf_s, (size_t)reps));
            }
        }

        /* 5. MPSMatrixMultiplication FP16 GEMM (mps_hgemm) */
        for (size_t gi = 0; gi < n_gemm; ++gi) {
            NSUInteger N = (NSUInteger)gemm_sizes[gi];
            size_t rowBytes = N * sizeof(__fp16);
            size_t matBytes = N * rowBytes;

            id<MTLBuffer> mA = [device newBufferWithLength:matBytes options:MTLResourceStorageModeShared];
            id<MTLBuffer> mB = [device newBufferWithLength:matBytes options:MTLResourceStorageModeShared];
            id<MTLBuffer> mC = [device newBufferWithLength:matBytes options:MTLResourceStorageModeShared];
            if (!mA || !mB || !mC) {
                fprintf(stderr, "[roofline_gpu] ERROR: MPS FP16 alloc failed for N=%lu\n", (unsigned long)N);
                continue;
            }
            __fp16 *hA = (__fp16 *)mA.contents;
            __fp16 *hB = (__fp16 *)mB.contents;
            __fp16 *hC = (__fp16 *)mC.contents;
            for (size_t i = 0; i < N * N; ++i) {
                hA[i] = (__fp16)(0.005f * (float)(i % 11 + 1));
                hB[i] = (__fp16)(0.005f * (float)(i % 7 + 1));
                hC[i] = (__fp16)0.0f;
            }

            MPSMatrixDescriptor *desc = [MPSMatrixDescriptor matrixDescriptorWithRows:N
                                                                              columns:N
                                                                             rowBytes:rowBytes
                                                                             dataType:MPSDataTypeFloat16];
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
            double flops = 2.0 * (double)N * (double)N * (double)N;
            double bytes = 3.0 * (double)matBytes;
            double ms_s[32], bw_s[32], gf_s[32];
            bool used_gpu_ts = false;

            for (int r = 0; r < warmup + reps; ++r) {
                id<MTLCommandBuffer> cb = [queue commandBuffer];
                [mm encodeToCommandBuffer:cb leftMatrix:matA rightMatrix:matB resultMatrix:matC];
                uint64_t t0 = bench_now_ns();
                [cb commit];
                [cb waitUntilCompleted];
                uint64_t t1 = bench_now_ns();
                float chk = (float)hC[(N * N) / 2];
                if (cb.status != MTLCommandBufferStatusCompleted || !isfinite(chk)) {
                    fprintf(stderr, "[roofline_gpu] ERROR: MPS HGEMM N=%lu failed or non-finite.\n", (unsigned long)N);
                    return 5;
                }
                bench_do_not_optimize_f32(chk + (float)hC[N * N - 1]);
                double dt_ns = measure_cmd_elapsed_ns(cb, t1 - t0, &used_gpu_ts);
                if (r >= warmup) {
                    ms_s[r - warmup] = dt_ns / 1e6;
                    bw_s[r - warmup] = bytes / dt_ns;
                    gf_s[r - warmup] = flops / dt_ns;
                }
            }
            push_gpu_row("mps_hgemm", used_gpu_ts ? "GPU_TS" : "WALL_TS",
                         (size_t)N, bytes, flops,
                         bench_compute_stats(ms_s, (size_t)reps),
                         bench_compute_stats(bw_s, (size_t)reps),
                         bench_compute_stats(gf_s, (size_t)reps));
        }

        bench_meta_collect_end(&meta);
        write_gpu_outputs(&meta, opts.out_dir, opts.tag, gpu_name);
        printf("[roofline_gpu] total %.2fs\n", (double)(bench_now_ns() - t_start) / 1e9);
    }
    return 0;
}
