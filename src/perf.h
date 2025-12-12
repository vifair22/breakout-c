#pragma once

#include <stdint.h>

typedef struct PerfSample {
    float fps;
    float frame_ms;
    float cpu_percent;
    float mem_mb;
} PerfSample;

typedef struct PerfContext {
#if defined(_WIN32)
    unsigned long long last_proc_time_100ns;
#else
    unsigned long long last_proc_time_100ns;
#endif
    uint64_t last_wall_ms;
    int cpu_count;
} PerfContext;

void perf_init(PerfContext *ctx, int cpu_count);
void perf_sample_cpu_mem(PerfContext *ctx, PerfSample *out_sample);
