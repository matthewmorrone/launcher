/*
 * SPDX-License-Identifier: MIT
 *
 * System monitor sampling. Everything is read from /proc and /sys with plain
 * file reads: no child processes, so sampling stays cheap on a loaded device.
 */
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace system_monitor {

constexpr int kMaxCores = 8;
constexpr int kHistory = 60;                  // seconds of per-core CPU history
constexpr int32_t kNoSample = INT32_MAX;      // equals LV_CHART_POINT_NONE

struct Snapshot {
    // CPU
    int cores = 0;
    int cpu_percent = 0;                      // all cores, 0..100
    std::array<int, kMaxCores> core_percent{};
    double load1 = 0, load5 = 0, load15 = 0;
    int temp_c10 = -1000;                     // tenths of a degree C; -1000 = unknown
    int freq_mhz = -1;
    int max_freq_mhz = -1;
    int undervoltage = -1;                    // 1 = alarm, 0 = fine, -1 = unknown
    // Memory
    long mem_total_mb = 0, mem_used_mb = 0, mem_available_mb = 0, mem_cached_mb = 0;
    long swap_total_mb = 0, swap_used_mb = 0;
    long disk_total_mb = 0, disk_used_mb = 0;
    long uptime_s = 0;
    bool valid = false;
};

struct ProcessInfo {
    std::string name;
    int cpu_percent = 0;   // share of one core, like top
    long rss_mb = 0;
};

struct Processes {
    std::vector<ProcessInfo> by_cpu;  // best first
    std::vector<ProcessInfo> by_ram;
};

// Pure parsers, exposed for tests.
bool parse_loadavg(const std::string &text, double &l1, double &l5, double &l15);
bool parse_cpu_line(const std::string &line, uint64_t &idle, uint64_t &total);
bool parse_proc_stat_line(const std::string &text, std::string &name, uint64_t &ticks,
                          long &rss_pages);
std::string format_uptime(long seconds);
std::string format_size_mb(long megabytes);   // "512 MB", "1.5 GB"

class Sampler {
public:
    Sampler();
    Snapshot sample();
    // Per-core CPU % for the last kHistory samples (one per sample() call),
    // oldest first; slots not yet filled hold kNoSample. The array is stable
    // storage, so a chart may point at it directly.
    int32_t *core_history(int core) { return history_[core].data(); }
    // Scans /proc/<pid>/stat once per call; call it a few seconds apart.
    Processes sample_processes(std::size_t top_n);

private:
    struct CpuPrev { uint64_t idle = 0, total = 0; bool have = false; };
    std::array<CpuPrev, kMaxCores + 1> cpu_prev_{};
    std::unordered_map<int, uint64_t> proc_prev_ticks_;
    int64_t proc_prev_ms_ = 0;
    std::array<std::array<int32_t, kHistory>, kMaxCores> history_;
    std::string undervoltage_path_;
};

} // namespace system_monitor
