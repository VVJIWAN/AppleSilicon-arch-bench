CC := clang
CFLAGS := -O2 -Wall -Wextra -std=c11 -Icommon
OBJCFLAGS := -O2 -Wall -Wextra -fobjc-arc -Icommon
LDFLAGS_CPU := -lpthread -lm
LDFLAGS_ACCEL := -DACCELERATE_NEW_LAPACK -framework Accelerate -lpthread -lm
LDFLAGS_METAL := -framework Foundation -framework Metal -framework MetalPerformanceShaders -lm

BUILD_DIR := build
COMMON_SRC := common/bench_common.c
COMMON_HDR := common/bench_common.h

CPU_TIERS_BIN := $(BUILD_DIR)/cpu_tiers_bench
ROOFLINE_CPU_BIN := $(BUILD_DIR)/roofline_cpu_bench
ROOFLINE_GPU_BIN := $(BUILD_DIR)/roofline_gpu_bench
COEXEC_BIN := $(BUILD_DIR)/coexec_bench
THERMAL_BIN := $(BUILD_DIR)/thermal_sustained_bench
FOOTPRINT_BIN := $(BUILD_DIR)/sgemm_footprint_bench

.PHONY: all cpu_tiers roofline_cpu roofline_gpu coexec thermal footprint check_py

all: $(CPU_TIERS_BIN) $(ROOFLINE_CPU_BIN) $(ROOFLINE_GPU_BIN) $(COEXEC_BIN) $(THERMAL_BIN) $(FOOTPRINT_BIN)

cpu_tiers: $(CPU_TIERS_BIN)
roofline_cpu: $(ROOFLINE_CPU_BIN)
roofline_gpu: $(ROOFLINE_GPU_BIN)
coexec: $(COEXEC_BIN)
thermal: $(THERMAL_BIN)
footprint: $(FOOTPRINT_BIN)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(CPU_TIERS_BIN): cpu_tiers/cpu_tiers_bench.c $(COMMON_SRC) $(COMMON_HDR) | $(BUILD_DIR)
	$(CC) $(CFLAGS) $(COMMON_SRC) cpu_tiers/cpu_tiers_bench.c -o $@ $(LDFLAGS_CPU)

$(ROOFLINE_CPU_BIN): roofline/roofline_cpu_bench.c $(COMMON_SRC) $(COMMON_HDR) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DACCELERATE_NEW_LAPACK $(COMMON_SRC) roofline/roofline_cpu_bench.c -o $@ $(LDFLAGS_ACCEL)

$(ROOFLINE_GPU_BIN): roofline/roofline_gpu_bench.m $(COMMON_SRC) $(COMMON_HDR) | $(BUILD_DIR)
	$(CC) $(OBJCFLAGS) -c $(COMMON_SRC) -o $(BUILD_DIR)/bench_common.o
	$(CC) $(OBJCFLAGS) $(BUILD_DIR)/bench_common.o roofline/roofline_gpu_bench.m -o $@ $(LDFLAGS_METAL)

$(COEXEC_BIN): roofline/coexec_bench.m $(COMMON_SRC) $(COMMON_HDR) | $(BUILD_DIR)
	$(CC) $(OBJCFLAGS) -c $(COMMON_SRC) -o $(BUILD_DIR)/bench_common.o
	$(CC) $(OBJCFLAGS) $(BUILD_DIR)/bench_common.o roofline/coexec_bench.m -o $@ $(LDFLAGS_METAL) -lpthread

$(THERMAL_BIN): roofline/thermal_sustained_bench.m $(COMMON_SRC) $(COMMON_HDR) | $(BUILD_DIR)
	$(CC) $(OBJCFLAGS) -c $(COMMON_SRC) -o $(BUILD_DIR)/bench_common.o
	$(CC) $(OBJCFLAGS) $(BUILD_DIR)/bench_common.o roofline/thermal_sustained_bench.m -o $@ $(LDFLAGS_METAL) -lpthread

$(FOOTPRINT_BIN): roofline/sgemm_footprint_bench.c $(COMMON_SRC) $(COMMON_HDR) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -DACCELERATE_NEW_LAPACK $(COMMON_SRC) roofline/sgemm_footprint_bench.c -o $@ $(LDFLAGS_ACCEL)

check_py:
	python3 -m py_compile analysis/analyze_results.py analysis/analyze_reproducibility_and_thermal.py analysis/parse_powermetrics.py analysis/analyze_sgemm_footprint.py analysis/analyze_thermal_xover.py
	python3 analysis/parse_powermetrics.py --self-test
	python3 analysis/analyze_sgemm_footprint.py --self-test
	python3 analysis/analyze_thermal_xover.py --self-test
