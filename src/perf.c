#include "perf.h"
#include <SDL.h>

#if defined(_WIN32)
#include <windows.h>
#include <psapi.h>
#elif defined(__APPLE__)
#include <mach/mach.h>
#include <sys/resource.h>
#include <sys/time.h>
#elif defined(__linux__)
#include <sys/resource.h>
#include <sys/time.h>
#include <unistd.h>
#include <stdio.h>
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
#elif defined(__APPLE__)
    struct rusage usage;
    if (getrusage(RUSAGE_SELF, &usage) == 0) {
        unsigned long long user_us = ((unsigned long long)usage.ru_utime.tv_sec * 1000000ULL) +
                                     (unsigned long long)usage.ru_utime.tv_usec;
        unsigned long long sys_us = ((unsigned long long)usage.ru_stime.tv_sec * 1000000ULL) +
                                    (unsigned long long)usage.ru_stime.tv_usec;
        unsigned long long proc_us = user_us + sys_us;
        uint64_t now_ms = SDL_GetTicks64();
        uint64_t wall_delta = now_ms - ctx->last_wall_ms;
        if (wall_delta > 0 && ctx->last_proc_time_100ns != 0) {
            unsigned long long proc_delta_us = proc_us - ctx->last_proc_time_100ns;
            double proc_ms = (double)proc_delta_us / 1000.0;
            double cpu_pct = (proc_ms / (double)wall_delta) * 100.0;
            if (ctx->cpu_count > 0) {
                cpu_pct /= (double)ctx->cpu_count;
            }
            if (cpu_pct < 0.0) cpu_pct = 0.0;
            if (cpu_pct > 100.0) cpu_pct = 100.0;
            out_sample->cpu_percent = (float)cpu_pct;
        } else {
            out_sample->cpu_percent = -1.0f;
        }
        ctx->last_proc_time_100ns = proc_us;
        ctx->last_wall_ms = now_ms;
    } else {
        out_sample->cpu_percent = -1.0f;
    }

    mach_task_basic_info_data_t task_info_data;
    mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
    if (task_info(mach_task_self(), MACH_TASK_BASIC_INFO, (task_info_t)&task_info_data, &count) == KERN_SUCCESS) {
        out_sample->mem_mb = (float)((double)task_info_data.resident_size / (1024.0 * 1024.0));
    } else {
        out_sample->mem_mb = -1.0f;
    }
#elif defined(__linux__)
    struct rusage usage;
    if (getrusage(RUSAGE_SELF, &usage) == 0) {
        unsigned long long user_us = ((unsigned long long)usage.ru_utime.tv_sec * 1000000ULL) +
                                     (unsigned long long)usage.ru_utime.tv_usec;
        unsigned long long sys_us = ((unsigned long long)usage.ru_stime.tv_sec * 1000000ULL) +
                                    (unsigned long long)usage.ru_stime.tv_usec;
        unsigned long long proc_us = user_us + sys_us;
        uint64_t now_ms = SDL_GetTicks64();
        uint64_t wall_delta = now_ms - ctx->last_wall_ms;
        if (wall_delta > 0 && ctx->last_proc_time_100ns != 0) {
            unsigned long long proc_delta_us = proc_us - ctx->last_proc_time_100ns;
            double proc_ms = (double)proc_delta_us / 1000.0;
            double cpu_pct = (proc_ms / (double)wall_delta) * 100.0;
            if (ctx->cpu_count > 0) {
                cpu_pct /= (double)ctx->cpu_count;
            }
            if (cpu_pct < 0.0) cpu_pct = 0.0;
            if (cpu_pct > 100.0) cpu_pct = 100.0;
            out_sample->cpu_percent = (float)cpu_pct;
        } else {
            out_sample->cpu_percent = -1.0f;
        }
        ctx->last_proc_time_100ns = proc_us;
        ctx->last_wall_ms = now_ms;
    } else {
        out_sample->cpu_percent = -1.0f;
    }

    unsigned long rss_pages = 0;
    unsigned long ignore_pages = 0;
    long page_size = sysconf(_SC_PAGESIZE); // bytes
    FILE *f = fopen("/proc/self/statm", "r");
    if (f) {
        if (fscanf(f, "%lu %lu", &ignore_pages, &rss_pages) == 2 && page_size > 0) {
            double rss_bytes = (double)rss_pages * (double)page_size;
            out_sample->mem_mb = (float)(rss_bytes / (1024.0 * 1024.0));
        } else {
            out_sample->mem_mb = -1.0f;
        }
        fclose(f);
    } else {
        out_sample->mem_mb = -1.0f;
    }
#else
    (void)ctx;
    out_sample->cpu_percent = -1.0f;
    out_sample->mem_mb = -1.0f;
#endif
}
