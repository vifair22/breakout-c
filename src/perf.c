#include "perf.h"
#include <SDL.h>

#if defined(_WIN32)
#include <windows.h>
#include <psapi.h>
#endif

#if defined(_WIN32)
static unsigned long long filetime_to_ull(const FILETIME *ft) {
    return (((unsigned long long)ft->dwHighDateTime) << 32) | ft->dwLowDateTime;
}
#endif

void perf_init(PerfContext *ctx, int cpu_count) {
    ctx->last_proc_time_100ns = 0;
    ctx->last_wall_ms = SDL_GetTicks64();
    ctx->cpu_count = cpu_count;
}

void perf_sample_cpu_mem(PerfContext *ctx, PerfSample *out_sample) {
#if defined(_WIN32)
    FILETIME create_time, exit_time, kernel_time, user_time;
    if (!GetProcessTimes(GetCurrentProcess(), &create_time, &exit_time, &kernel_time, &user_time)) {
        out_sample->cpu_percent = -1.0f;
    } else {
        unsigned long long proc_time = filetime_to_ull(&kernel_time) + filetime_to_ull(&user_time);
        uint64_t now_ms = SDL_GetTicks64();
        uint64_t wall_delta = now_ms - ctx->last_wall_ms;
        if (wall_delta > 0 && ctx->last_proc_time_100ns != 0) {
            unsigned long long proc_delta_100ns = proc_time - ctx->last_proc_time_100ns;
            double proc_ms = (double)proc_delta_100ns / 10000.0;
            double cpu_pct = (proc_ms / (double)wall_delta) * 100.0;
            if (ctx->cpu_count > 0) {
                cpu_pct /= (double)ctx->cpu_count; // normalize across cores
            }
            if (cpu_pct < 0.0) cpu_pct = 0.0;
            if (cpu_pct > 100.0) cpu_pct = 100.0;
            out_sample->cpu_percent = (float)cpu_pct;
        } else {
            out_sample->cpu_percent = -1.0f;
        }
        ctx->last_proc_time_100ns = proc_time;
        ctx->last_wall_ms = now_ms;
    }

    PROCESS_MEMORY_COUNTERS pmc;
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) {
        out_sample->mem_mb = (float)((double)pmc.WorkingSetSize / (1024.0 * 1024.0));
    } else {
        out_sample->mem_mb = -1.0f;
    }
#else
    (void)ctx;
    out_sample->cpu_percent = -1.0f;
    out_sample->mem_mb = -1.0f;
#endif
}
