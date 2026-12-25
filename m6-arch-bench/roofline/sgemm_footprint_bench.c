/* Separates candidate causes of the multi-thread cblas_sgemm collapse seen at N=1024:
   working-set capacity, power-of-two lda aliasing, or BLAS internals. See PLAN.md section 8. */
#include "bench_common.h"

#include <Accelerate/Accelerate.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#define PAGE_BYTES 16384
#define MAX_T 6
#define MAX_CELLS 160
#define MAX_ROUNDS 16
#define PAD_FLOATS 32 /* 128 B: one cache line */

typedef enum { LAYOUT_PRIVATE = 0, LAYOUT_SHARED_AB, LAYOUT_PADDED, LAYOUT_COUNT } layout_t;
static const char *const k_layout_names[LAYOUT_COUNT] = {"private", "shared_ab", "padded"};

typedef struct {
    int N, T, K;
    layout_t layout;
    double gflops[MAX_ROUNDS];
} cell_t;

typedef struct {
    int N, lda, K;
    const float *A, *B;
    float *C;
    _Atomic int *ready;
    _Atomic int *go;
} worker_t;

static void *worker_fn(void *arg) {
    worker_t *w = (worker_t *)arg;
    bench_set_current_thread_qos(QOS_CLASS_USER_INTERACTIVE, NULL);
    /* Thread-local on macOS vecLib: must be set inside the worker */
    BLASSetThreading(BLAS_THREADING_SINGLE_THREADED);
    cblas_sgemm(CblasRowMajor, CblasNoTrans, CblasNoTrans, w->N, w->N, w->N,
                1.0f, w->A, w->lda, w->B, w->lda, 0.0f, w->C, w->lda);
    atomic_fetch_add_explicit(w->ready, 1, memory_order_release);
    while (atomic_load_explicit(w->go, memory_order_acquire) == 0) {
        /* spin wait */
    }
    for (int k = 0; k < w->K; ++k) {
        cblas_sgemm(CblasRowMajor, CblasNoTrans, CblasNoTrans, w->N, w->N, w->N,
                    1.0f, w->A, w->lda, w->B, w->lda, 0.0f, w->C, w->lda);
    }
    bench_do_not_optimize_f32(w->C[(size_t)(w->N / 2) * (size_t)w->lda]);
    return NULL;
}

/* Returns aggregate GFLOP/s, or a negative value on thread creation failure */
static double run_cell(const cell_t *c, float *const A[], float *const B[], float *const C[]) {
    pthread_t tids[MAX_T];
    worker_t args[MAX_T];
    _Atomic int ready = 0, go = 0;
    for (int t = 0; t < c->T; ++t) {
        int src = (c->layout == LAYOUT_SHARED_AB) ? 0 : t;
        args[t] = (worker_t){
            .N = c->N,
            .lda = c->N + (c->layout == LAYOUT_PADDED ? PAD_FLOATS : 0),
            .K = c->K,
            .A = A[src], .B = B[src], .C = C[t],
            .ready = &ready, .go = &go,
        };
        if (pthread_create(&tids[t], NULL, worker_fn, &args[t]) != 0) {
            atomic_store_explicit(&go, 1, memory_order_release);
            for (int j = 0; j < t; ++j) pthread_join(tids[j], NULL);
            return -1.0;
        }
    }
    while (atomic_load_explicit(&ready, memory_order_acquire) < c->T) {}
    uint64_t t0 = bench_now_ns();
    atomic_store_explicit(&go, 1, memory_order_release);
    for (int t = 0; t < c->T; ++t) pthread_join(tids[t], NULL);
    uint64_t t1 = bench_now_ns();
    double flops = 2.0 * (double)c->N * (double)c->N * (double)c->N * (double)c->K * (double)c->T;
    return flops / (double)((t1 > t0) ? (t1 - t0) : 1);
}

static uint64_t next_rand(uint64_t *s) {
    uint64_t z = (*s += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

int main(int argc, char **argv) {
    bench_cli_opts_t opts;
    if (!bench_parse_common_args(argc, argv, &opts)) return 1;
    if (bench_ensure_dir(opts.out_dir) != 0) {
        fprintf(stderr, "Failed to create output dir: %s\n", opts.out_dir);
        return 1;
    }

    /* Smoke deliberately avoids the region under study, so it cannot preview the result */
    static const int full_N[] = {512, 640, 768, 896, 1008, 1024, 1040, 1152, 1280};
    static const int confirm_N[] = {512, 1152, 1216, 1280, 1408}; /* PLAN 8.5 */
    static const int smoke_N[] = {256, 512};
    static const int threads[] = {1, 2, 3, 4, 6};
    const bool confirm = (strcmp(opts.suite, "confirm") == 0);
    if (!confirm && strcmp(opts.suite, "all") != 0) {
        fprintf(stderr, "[sgemm_footprint] unknown suite: %s (use all or confirm)\n", opts.suite);
        return 1;
    }
    const int *Ns = smoke_N;
    size_t n_N = sizeof(smoke_N) / sizeof(smoke_N[0]);
    int rounds = 2;
    if (opts.is_full && confirm) {
        Ns = confirm_N;
        n_N = sizeof(confirm_N) / sizeof(confirm_N[0]);
        rounds = 15;
    } else if (opts.is_full) {
        Ns = full_N;
        n_N = sizeof(full_N) / sizeof(full_N[0]);
        rounds = 9;
    }

    bench_meta_t meta;
    bench_meta_collect_start(&meta, "sgemm_footprint", opts.mode_name);
    uint64_t t_start = bench_now_ns();

    const size_t max_dim = 1408 + PAD_FLOATS;
    const size_t max_elems = max_dim * max_dim;
    float *A[MAX_T] = {0}, *B[MAX_T] = {0}, *C[MAX_T] = {0};
    for (int t = 0; t < MAX_T; ++t) {
        if (posix_memalign((void **)&A[t], PAGE_BYTES, max_elems * sizeof(float)) != 0 ||
            posix_memalign((void **)&B[t], PAGE_BYTES, max_elems * sizeof(float)) != 0 ||
            posix_memalign((void **)&C[t], PAGE_BYTES, max_elems * sizeof(float)) != 0) {
            fprintf(stderr, "[sgemm_footprint] allocation failed\n");
            return 1;
        }
        for (size_t i = 0; i < max_elems; ++i) {
            A[t][i] = 0.001f * (float)((i + (size_t)t) % 17 + 1);
            B[t][i] = 0.001f * (float)((i + (size_t)t) % 13 + 1);
            C[t][i] = 0.0f;
        }
    }

    static cell_t cells[MAX_CELLS];
    size_t n_cells = 0;
    for (size_t ni = 0; ni < n_N; ++ni) {
        double scale = 1024.0 / (double)Ns[ni];
        int K = (int)(4.0 * scale * scale * scale + 0.5);
        if (K < 1) K = 1;
        for (int l = 0; l < LAYOUT_COUNT; ++l) {
            for (size_t ti = 0; ti < sizeof(threads) / sizeof(threads[0]); ++ti) {
                cells[n_cells++] = (cell_t){.N = Ns[ni], .T = threads[ti], .K = K, .layout = (layout_t)l};
            }
        }
    }

    /* Each round visits every cell in a fresh order; the start time seeds it so runs differ */
    uint64_t seed = t_start;
    size_t order[MAX_CELLS];
    for (size_t i = 0; i < n_cells; ++i) order[i] = i;
    printf("[sgemm_footprint] mode=%s tag=%s cells=%zu rounds=%d\n", opts.mode_name, opts.tag, n_cells, rounds);
    for (int r = 0; r < rounds; ++r) {
        for (size_t i = n_cells - 1; i > 0; --i) {
            size_t j = (size_t)(next_rand(&seed) % (i + 1));
            size_t tmp = order[i]; order[i] = order[j]; order[j] = tmp;
        }
        for (size_t i = 0; i < n_cells; ++i) {
            double gf = run_cell(&cells[order[i]], A, B, C);
            if (gf < 0.0) {
                fprintf(stderr, "[sgemm_footprint] thread creation failed\n");
                return 1;
            }
            cells[order[i]].gflops[r] = gf;
        }
    }
    bench_meta_collect_end(&meta);

    char path[1024], meta_path[1024], swap_s[32], swap_e[32];
    snprintf(path, sizeof(path), "%s/sgemm_footprint_%s.csv", opts.out_dir, opts.tag);
    snprintf(meta_path, sizeof(meta_path), "%s/sgemm_footprint_%s_meta.json", opts.out_dir, opts.tag);
    bench_format_swap_csv(&meta.swap_start, swap_s, sizeof(swap_s));
    bench_format_swap_csv(&meta.swap_end, swap_e, sizeof(swap_e));
    FILE *csv = fopen(path, "w");
    if (!csv) {
        fprintf(stderr, "[sgemm_footprint] cannot open %s\n", path);
        return 1;
    }
    fprintf(csv, "run_id,timestamp,mode,layout,n,threads,gemm_calls,data_bytes,rounds,"
                 "gflops_median,gflops_iqr,gflops_min,gflops_max,"
                 "git_commit,git_dirty,ac_power,low_power_mode,swap_used_start_mb,swap_used_end_mb\n");
    for (size_t i = 0; i < n_cells; ++i) {
        const cell_t *c = &cells[i];
        bench_stats_t st = bench_compute_stats(c->gflops, (size_t)rounds);
        size_t lda = (size_t)c->N + (c->layout == LAYOUT_PADDED ? PAD_FLOATS : 0);
        size_t mats = (c->layout == LAYOUT_SHARED_AB) ? (size_t)(2 + c->T) : (size_t)(3 * c->T);
        fprintf(csv, "%s,%s,%s,%s,%d,%d,%d,%zu,%d,%.3f,%.3f,%.3f,%.3f,%s,%s,%s,%s,%s,%s\n",
                meta.run_id, meta.timestamp, meta.mode, k_layout_names[c->layout], c->N, c->T, c->K,
                mats * (size_t)c->N * lda * sizeof(float), rounds,
                st.median, st.iqr, st.min, st.max,
                meta.git_commit, meta.git_dirty, meta.ac_power, meta.low_power_mode, swap_s, swap_e);
    }
    fclose(csv);
    if (bench_meta_write_json(&meta, meta_path) != 0) {
        fprintf(stderr, "[sgemm_footprint] cannot write %s\n", meta_path);
        return 1;
    }
    for (int t = 0; t < MAX_T; ++t) { free(A[t]); free(B[t]); free(C[t]); }
    printf("[sgemm_footprint] wrote %zu rows to %s (total %.2fs)\n",
           n_cells, path, (double)(bench_now_ns() - t_start) / 1e9);
    return 0;
}
