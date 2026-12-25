#include "bench_common.h"

#include <errno.h>
#include <mach/mach_time.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/sysctl.h>
#include <sys/types.h>
#include <time.h>

volatile uint64_t g_bench_sink_u64 = 0;
volatile double g_bench_sink_f64 = 0.0;

static mach_timebase_info_data_t g_tb_info = {0, 0};

static void ensure_timebase(void) {
    if (g_tb_info.denom == 0) {
        mach_timebase_info(&g_tb_info);
    }
}

void bench_get_timebase(uint32_t *numer, uint32_t *denom) {
    ensure_timebase();
    if (numer) *numer = g_tb_info.numer;
    if (denom) *denom = g_tb_info.denom;
}

uint64_t bench_now_ns(void) {
    ensure_timebase();
    uint64_t ticks = mach_absolute_time();
    __uint128_t ns = ((__uint128_t)ticks * (__uint128_t)g_tb_info.numer) /
                     (__uint128_t)g_tb_info.denom;
    return (uint64_t)ns;
}

const bench_qos_entry_t BENCH_QOS_ALL[5] = {
    {"USER_INTERACTIVE", QOS_CLASS_USER_INTERACTIVE},
    {"USER_INITIATED",   QOS_CLASS_USER_INITIATED},
    {"DEFAULT",          QOS_CLASS_DEFAULT},
    {"UTILITY",          QOS_CLASS_UTILITY},
    {"BACKGROUND",       QOS_CLASS_BACKGROUND},
};

const char *bench_qos_name(qos_class_t qos) {
    for (size_t i = 0; i < 5; ++i) {
        if (BENCH_QOS_ALL[i].qos_class == qos) return BENCH_QOS_ALL[i].name;
    }
    return "UNKNOWN";
}

int bench_set_current_thread_qos(qos_class_t qos, qos_class_t *actual_out) {
    int rc = pthread_set_qos_class_self_np(qos, 0);
    if (actual_out) {
        qos_class_t actual = QOS_CLASS_UNSPECIFIED;
        int rel_prio = 0;
        if (pthread_get_qos_class_np(pthread_self(), &actual, &rel_prio) == 0) {
            *actual_out = actual;
        } else {
            *actual_out = QOS_CLASS_UNSPECIFIED;
        }
    }
    return rc;
}

static int cmp_double(const void *a, const void *b) {
    double da = *(const double *)a;
    double db = *(const double *)b;
    if (da < db) return -1;
    if (da > db) return 1;
    return 0;
}

static double percentile_sorted(const double *sorted, size_t n, double p) {
    if (n == 0) return NAN;
    if (n == 1) return sorted[0];
    double idx = p * (double)(n - 1);
    size_t lo = (size_t)floor(idx);
    size_t hi = (size_t)ceil(idx);
    double frac = idx - (double)lo;
    return sorted[lo] * (1.0 - frac) + sorted[hi] * frac;
}

bench_stats_t bench_compute_stats(const double *samples, size_t n) {
    bench_stats_t st;
    memset(&st, 0, sizeof(st));
    st.n = n;
    if (n == 0 || !samples) {
        st.median = st.iqr = st.q1 = st.q3 = st.min = st.max = st.mean = NAN;
        return st;
    }
    double *copy = (double *)malloc(n * sizeof(double));
    if (!copy) {
        st.median = st.iqr = st.q1 = st.q3 = st.min = st.max = st.mean = NAN;
        return st;
    }
    double sum = 0.0;
    for (size_t i = 0; i < n; ++i) {
        copy[i] = samples[i];
        sum += samples[i];
    }
    qsort(copy, n, sizeof(double), cmp_double);
    st.min = copy[0];
    st.max = copy[n - 1];
    st.mean = sum / (double)n;
    st.q1 = percentile_sorted(copy, n, 0.25);
    st.median = percentile_sorted(copy, n, 0.50);
    st.q3 = percentile_sorted(copy, n, 0.75);
    st.iqr = st.q3 - st.q1;
    free(copy);
    return st;
}

static void trim_newline(char *s) {
    if (!s) return;
    size_t len = strlen(s);
    while (len > 0 && (s[len - 1] == '\n' || s[len - 1] == '\r' || s[len - 1] == ' ' || s[len - 1] == '\t')) {
        s[--len] = '\0';
    }
}

static bool sysctl_get_str(const char *key, char *buf, size_t len) {
    size_t sz = len;
    if (sysctlbyname(key, buf, &sz, NULL, 0) != 0) {
        snprintf(buf, len, "N/A");
        return false;
    }
    buf[len - 1] = '\0';
    trim_newline(buf);
    return true;
}

static bool sysctl_get_i32(const char *key, int *out) {
    int val = 0;
    size_t sz = sizeof(val);
    if (sysctlbyname(key, &val, &sz, NULL, 0) != 0) {
        return false;
    }
    *out = val;
    return true;
}

static bool sysctl_get_u64(const char *key, uint64_t *out) {
    uint64_t val = 0;
    size_t sz = sizeof(val);
    if (sysctlbyname(key, &val, &sz, NULL, 0) == 0 && sz == sizeof(val)) {
        *out = val;
        return true;
    }
    uint32_t val32 = 0;
    sz = sizeof(val32);
    if (sysctlbyname(key, &val32, &sz, NULL, 0) == 0 && sz == sizeof(val32)) {
        *out = (uint64_t)val32;
        return true;
    }
    return false;
}

static bench_swap_t read_swap_usage(void) {
    bench_swap_t s;
    memset(&s, 0, sizeof(s));
    struct xsw_usage xsw;
    size_t len = sizeof(xsw);
    if (sysctlbyname("vm.swapusage", &xsw, &len, NULL, 0) == 0 && len == sizeof(xsw)) {
        const double mib = 1024.0 * 1024.0;
        s.valid = true;
        s.total_mb = (double)xsw.xsu_total / mib;
        s.used_mb = (double)xsw.xsu_used / mib;
        s.avail_mb = (double)xsw.xsu_avail / mib;
    } else {
        s.valid = false;
    }
    return s;
}

static bool run_cmd_capture(const char *cmd, char *buf, size_t len) {
    FILE *fp = popen(cmd, "r");
    if (!fp) return false;
    size_t total = 0;
    while (total + 1 < len) {
        size_t n = fread(buf + total, 1, len - 1 - total, fp);
        if (n == 0) break;
        total += n;
    }
    buf[total] = '\0';
    int status = pclose(fp);
    return (status == 0);
}

static void collect_power_info(bench_meta_t *meta) {
    char buf[4096];
    snprintf(meta->ac_power, sizeof(meta->ac_power), "N/A");
    snprintf(meta->low_power_mode, sizeof(meta->low_power_mode), "N/A");

    if (run_cmd_capture("pmset -g batt 2>/dev/null", buf, sizeof(buf))) {
        if (strstr(buf, "AC Power") != NULL) {
            snprintf(meta->ac_power, sizeof(meta->ac_power), "AC Power");
        } else if (strstr(buf, "Battery Power") != NULL) {
            snprintf(meta->ac_power, sizeof(meta->ac_power), "Battery Power");
        }
    }

    if (run_cmd_capture("pmset -g 2>/dev/null", buf, sizeof(buf))) {
        char *p = strstr(buf, "lowpowermode");
        if (p) {
            p += strlen("lowpowermode");
            while (*p == ' ' || *p == '\t') p++;
            if (*p == '0' || *p == '1') {
                meta->low_power_mode[0] = *p;
                meta->low_power_mode[1] = '\0';
            }
        }
    }
}

static void collect_git_info(bench_meta_t *meta) {
    char buf[256];
    snprintf(meta->git_commit, sizeof(meta->git_commit), "N/A");
    snprintf(meta->git_dirty, sizeof(meta->git_dirty), "N/A");

    if (run_cmd_capture("git rev-parse --short HEAD 2>/dev/null", buf, sizeof(buf))) {
        trim_newline(buf);
        if (buf[0] != '\0') {
            snprintf(meta->git_commit, sizeof(meta->git_commit), "%s", buf);
            char status_buf[512];
            if (run_cmd_capture("git status --porcelain -uno 2>/dev/null", status_buf, sizeof(status_buf))) {
                trim_newline(status_buf);
                snprintf(meta->git_dirty, sizeof(meta->git_dirty), "%s",
                         (status_buf[0] != '\0') ? "true" : "false");
            }
        }
    }
}

void bench_meta_collect_start(bench_meta_t *meta, const char *suite, const char *mode) {
    memset(meta, 0, sizeof(*meta));
    time_t now = time(NULL);
    struct tm tm_buf;
    gmtime_r(&now, &tm_buf);
    strftime(meta->timestamp, sizeof(meta->timestamp), "%Y-%m-%dT%H:%M:%SZ", &tm_buf);
    char ts_compact[32];
    strftime(ts_compact, sizeof(ts_compact), "%Y%m%dT%H%M%SZ", &tm_buf);
    snprintf(meta->run_id, sizeof(meta->run_id), "%s_%s_%s",
             suite ? suite : "bench",
             mode ? mode : "smoke",
             ts_compact);
    snprintf(meta->mode, sizeof(meta->mode), "%s", mode ? mode : "smoke");

    bench_get_timebase(&meta->tb_numer, &meta->tb_denom);

    sysctl_get_str("kern.osproductversion", meta->os_version, sizeof(meta->os_version));
    sysctl_get_str("machdep.cpu.brand_string", meta->cpu_brand, sizeof(meta->cpu_brand));
    if (!sysctl_get_i32("hw.cpufamily", &meta->cpufamily)) meta->cpufamily = -1;
    if (!sysctl_get_i32("hw.cpusubfamily", &meta->cpusubfamily)) meta->cpusubfamily = -1;
    if (!sysctl_get_i32("hw.ncpu", &meta->ncpu)) meta->ncpu = -1;
    if (!sysctl_get_i32("hw.nperflevels", &meta->nperflevels)) meta->nperflevels = 0;
    sysctl_get_u64("hw.memsize", &meta->memsize);
    sysctl_get_u64("hw.memsize_usable", &meta->memsize_usable);
    sysctl_get_u64("hw.cachelinesize", &meta->cachelinesize);
    sysctl_get_u64("hw.tbfrequency", &meta->tbfrequency);

    int levels = meta->nperflevels;
    if (levels > BENCH_MAX_PERFLEVELS) levels = BENCH_MAX_PERFLEVELS;
    for (int i = 0; i < levels; ++i) {
        bench_perflevel_t *pl = &meta->perflevels[i];
        char key[128];
        snprintf(key, sizeof(key), "hw.perflevel%d.name", i);
        sysctl_get_str(key, pl->name, sizeof(pl->name));
        snprintf(key, sizeof(key), "hw.perflevel%d.physicalcpu", i);
        if (!sysctl_get_i32(key, &pl->physicalcpu)) pl->physicalcpu = -1;
        snprintf(key, sizeof(key), "hw.perflevel%d.logicalcpu", i);
        if (!sysctl_get_i32(key, &pl->logicalcpu)) pl->logicalcpu = -1;
        snprintf(key, sizeof(key), "hw.perflevel%d.l1icachesize", i);
        sysctl_get_u64(key, &pl->l1icachesize);
        snprintf(key, sizeof(key), "hw.perflevel%d.l1dcachesize", i);
        sysctl_get_u64(key, &pl->l1dcachesize);
        snprintf(key, sizeof(key), "hw.perflevel%d.l2cachesize", i);
        sysctl_get_u64(key, &pl->l2cachesize);
        snprintf(key, sizeof(key), "hw.perflevel%d.cpusperl2", i);
        if (!sysctl_get_i32(key, &pl->cpusperl2)) pl->cpusperl2 = -1;
        snprintf(key, sizeof(key), "hw.perflevel%d.sharesl2", i);
        if (!sysctl_get_i32(key, &pl->sharesl2)) pl->sharesl2 = -1;
    }

    collect_git_info(meta);
    collect_power_info(meta);
    meta->swap_start = read_swap_usage();
}

void bench_meta_collect_end(bench_meta_t *meta) {
    meta->swap_end = read_swap_usage();
}

void bench_format_swap_csv(const bench_swap_t *swap, char *buf, size_t len) {
    if (swap && swap->valid) {
        snprintf(buf, len, "%.2f", swap->used_mb);
    } else {
        snprintf(buf, len, "N/A");
    }
}

void bench_format_swap_json(const bench_swap_t *swap, char *buf, size_t len) {
    if (swap && swap->valid) {
        snprintf(buf, len, "{\"total_mb\": %.2f, \"used_mb\": %.2f, \"avail_mb\": %.2f}",
                 swap->total_mb, swap->used_mb, swap->avail_mb);
    } else {
        snprintf(buf, len, "null");
    }
}

static void write_json_str_or_null(FILE *fp, const char *s) {
    if (!s || strcmp(s, "N/A") == 0) {
        fprintf(fp, "null");
    } else {
        fprintf(fp, "\"%s\"", s);
    }
}

int bench_meta_write_json(const bench_meta_t *meta, const char *path) {
    FILE *fp = fopen(path, "w");
    if (!fp) return -1;

    char swap_s[128], swap_e[128];
    bench_format_swap_json(&meta->swap_start, swap_s, sizeof(swap_s));
    bench_format_swap_json(&meta->swap_end, swap_e, sizeof(swap_e));

    fprintf(fp, "{\n");
    fprintf(fp, "  \"run_id\": \"%s\",\n", meta->run_id);
    fprintf(fp, "  \"timestamp\": \"%s\",\n", meta->timestamp);
    fprintf(fp, "  \"mode\": \"%s\",\n", meta->mode);
    fprintf(fp, "  \"os_version\": \"%s\",\n", meta->os_version);
    fprintf(fp, "  \"cpu_brand\": \"%s\",\n", meta->cpu_brand);
    fprintf(fp, "  \"hw_cpufamily\": %d,\n", meta->cpufamily);
    fprintf(fp, "  \"hw_cpusubfamily\": %d,\n", meta->cpusubfamily);
    fprintf(fp, "  \"hw_ncpu\": %d,\n", meta->ncpu);
    fprintf(fp, "  \"hw_nperflevels\": %d,\n", meta->nperflevels);
    fprintf(fp, "  \"hw_memsize\": %llu,\n", (unsigned long long)meta->memsize);
    fprintf(fp, "  \"hw_memsize_usable\": %llu,\n", (unsigned long long)meta->memsize_usable);
    fprintf(fp, "  \"hw_cachelinesize\": %llu,\n", (unsigned long long)meta->cachelinesize);
    fprintf(fp, "  \"hw_tbfrequency\": %llu,\n", (unsigned long long)meta->tbfrequency);
    fprintf(fp, "  \"timebase_numer\": %u,\n", meta->tb_numer);
    fprintf(fp, "  \"timebase_denom\": %u,\n", meta->tb_denom);
    fprintf(fp, "  \"git_commit\": ");
    write_json_str_or_null(fp, meta->git_commit);
    fprintf(fp, ",\n");
    fprintf(fp, "  \"git_dirty\": ");
    if (strcmp(meta->git_dirty, "true") == 0 || strcmp(meta->git_dirty, "false") == 0) {
        fprintf(fp, "%s", meta->git_dirty);
    } else {
        fprintf(fp, "null");
    }
    fprintf(fp, ",\n");
    fprintf(fp, "  \"ac_power\": ");
    write_json_str_or_null(fp, meta->ac_power);
    fprintf(fp, ",\n");
    fprintf(fp, "  \"low_power_mode\": ");
    if (strcmp(meta->low_power_mode, "0") == 0 || strcmp(meta->low_power_mode, "1") == 0) {
        fprintf(fp, "%s", meta->low_power_mode);
    } else {
        fprintf(fp, "null");
    }
    fprintf(fp, ",\n");
    fprintf(fp, "  \"swap_start\": %s,\n", swap_s);
    fprintf(fp, "  \"swap_end\": %s,\n", swap_e);
    fprintf(fp, "  \"freq_mhz\": null,\n");
    fprintf(fp, "  \"power_mw\": null,\n");
    fprintf(fp, "  \"powermetrics_note\": \"Not collected (sudo powermetrics disabled by default). Use analysis/parse_powermetrics.py optionally.\",\n");
    fprintf(fp, "  \"perflevels\": [\n");
    int levels = meta->nperflevels;
    if (levels > BENCH_MAX_PERFLEVELS) levels = BENCH_MAX_PERFLEVELS;
    for (int i = 0; i < levels; ++i) {
        const bench_perflevel_t *pl = &meta->perflevels[i];
        fprintf(fp, "    {\n");
        fprintf(fp, "      \"index\": %d,\n", i);
        fprintf(fp, "      \"name\": \"%s\",\n", pl->name);
        fprintf(fp, "      \"physicalcpu\": %d,\n", pl->physicalcpu);
        fprintf(fp, "      \"logicalcpu\": %d,\n", pl->logicalcpu);
        fprintf(fp, "      \"l1icachesize\": %llu,\n", (unsigned long long)pl->l1icachesize);
        fprintf(fp, "      \"l1dcachesize\": %llu,\n", (unsigned long long)pl->l1dcachesize);
        fprintf(fp, "      \"l2cachesize\": %llu,\n", (unsigned long long)pl->l2cachesize);
        fprintf(fp, "      \"cpusperl2\": %d,\n", pl->cpusperl2);
        if (pl->sharesl2 >= 0) {
            fprintf(fp, "      \"sharesl2\": %d\n", pl->sharesl2);
        } else {
            fprintf(fp, "      \"sharesl2\": null\n");
        }
        fprintf(fp, "    }%s\n", (i + 1 < levels) ? "," : "");
    }
    fprintf(fp, "  ]\n");
    fprintf(fp, "}\n");
    fclose(fp);
    return 0;
}

int bench_ensure_dir(const char *dir) {
    if (!dir || dir[0] == '\0') return -1;
    struct stat st;
    if (stat(dir, &st) == 0) {
        return S_ISDIR(st.st_mode) ? 0 : -1;
    }
    char tmp[1024];
    snprintf(tmp, sizeof(tmp), "%s", dir);
    for (char *p = tmp + 1; *p; ++p) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(tmp, 0755) != 0 && errno != EEXIST) return -1;
            *p = '/';
        }
    }
    if (mkdir(tmp, 0755) != 0 && errno != EEXIST) return -1;
    return 0;
}

bool bench_parse_common_args(int argc, char **argv, bench_cli_opts_t *opts) {
    opts->is_full = false;
    opts->mode_name = "smoke";
    opts->out_dir = "results";
    opts->tag = NULL;
    opts->suite = "all";
    opts->veclib_threads = 0;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--smoke") == 0) {
            opts->is_full = false;
            opts->mode_name = "smoke";
        } else if (strcmp(argv[i], "--full") == 0) {
            opts->is_full = true;
            opts->mode_name = "full";
        } else if (strcmp(argv[i], "--out-dir") == 0 && i + 1 < argc) {
            opts->out_dir = argv[++i];
        } else if (strcmp(argv[i], "--tag") == 0 && i + 1 < argc) {
            opts->tag = argv[++i];
        } else if (strcmp(argv[i], "--suite") == 0 && i + 1 < argc) {
            opts->suite = argv[++i];
        } else if (strcmp(argv[i], "--veclib-threads") == 0 && i + 1 < argc) {
            opts->veclib_threads = atoi(argv[++i]);
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            printf("Usage: %s [--smoke|--full] [--suite <all|base|ext|accel_scale>] [--out-dir <dir>] [--tag <name>] [--veclib-threads <n>]\n", argv[0]);
            return false;
        } else {
            fprintf(stderr, "Unknown argument: %s\n", argv[i]);
            return false;
        }
    }
    if (!opts->tag) {
        opts->tag = opts->mode_name;
    }
    return true;
}
