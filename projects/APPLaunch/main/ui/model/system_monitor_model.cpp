/*
 * SPDX-License-Identifier: MIT
 */
#include "system_monitor_model.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <dirent.h>
#include <sys/statvfs.h>
#include <unistd.h>

namespace system_monitor {
namespace {

bool read_small_file(const char *path, std::string &out)
{
    FILE *file = std::fopen(path, "r");
    if (!file) return false;
    char buffer[512];
    const std::size_t count = std::fread(buffer, 1, sizeof(buffer) - 1, file);
    std::fclose(file);
    out.assign(buffer, count);
    return count > 0;
}

long read_long_file(const char *path, long fallback)
{
    std::string text;
    if (!read_small_file(path, text)) return fallback;
    return std::strtol(text.c_str(), nullptr, 10);
}

int64_t monotonic_ms()
{
    timespec now{};
    clock_gettime(CLOCK_MONOTONIC, &now);
    return static_cast<int64_t>(now.tv_sec) * 1000 + now.tv_nsec / 1000000;
}

} // namespace

bool parse_loadavg(const std::string &text, double &l1, double &l5, double &l15)
{
    return std::sscanf(text.c_str(), "%lf %lf %lf", &l1, &l5, &l15) == 3;
}

// "cpu  user nice system idle iowait irq softirq steal ..." or "cpuN ...".
bool parse_cpu_line(const std::string &line, uint64_t &idle, uint64_t &total)
{
    const char *cursor = line.c_str();
    if (std::strncmp(cursor, "cpu", 3) != 0) return false;
    while (*cursor && *cursor != ' ') ++cursor;
    unsigned long long field[8] = {};
    int count = 0;
    for (; count < 8; ++count) {
        char *end = nullptr;
        field[count] = std::strtoull(cursor, &end, 10);
        if (end == cursor) break;
        cursor = end;
    }
    if (count < 4) return false;
    idle = field[3] + field[4];   // idle + iowait
    total = 0;
    for (int index = 0; index < count; ++index) total += field[index];
    return true;
}

// /proc/<pid>/stat: "pid (comm) S ppid ... utime(14) stime(15) ... rss(24)".
// comm may contain spaces and parentheses, so parse from the last ')'.
bool parse_proc_stat_line(const std::string &text, std::string &name, uint64_t &ticks,
                          long &rss_pages)
{
    const std::size_t open = text.find('(');
    const std::size_t close = text.rfind(')');
    if (open == std::string::npos || close == std::string::npos || close < open) return false;
    name = text.substr(open + 1, close - open - 1);
    const char *cursor = text.c_str() + close + 1;
    char state = 0;
    long ignored_long = 0;
    int ignored_int = 0;
    unsigned long utime = 0, stime = 0;
    long rss = 0;
    // fields 3..24
    const int parsed = std::sscanf(
        cursor,
        " %c %d %d %d %d %d %*u %*u %*u %*u %*u %lu %lu %*d %*d %*d %*d %*d %*d %*u %*u %ld",
        &state, &ignored_int, &ignored_int, &ignored_int, &ignored_int, &ignored_int,
        &utime, &stime, &rss);
    (void)ignored_long;
    if (parsed < 9) return false;
    ticks = utime + stime;
    rss_pages = rss;
    return true;
}

std::string format_uptime(long seconds)
{
    char text[32];
    const long days = seconds / 86400, hours = (seconds / 3600) % 24, minutes = (seconds / 60) % 60;
    if (days > 0) std::snprintf(text, sizeof(text), "%ld d %ld h %ld min", days, hours, minutes);
    else if (hours > 0) std::snprintf(text, sizeof(text), "%ld h %ld min", hours, minutes);
    else std::snprintf(text, sizeof(text), "%ld min", minutes);
    return text;
}

std::string format_size_mb(long megabytes)
{
    char text[24];
    if (megabytes >= 1000) std::snprintf(text, sizeof(text), "%.1f GB", megabytes / 1024.0);
    else std::snprintf(text, sizeof(text), "%ld MB", megabytes);
    return text;
}

Sampler::Sampler()
{
    for (auto &core : history_) core.fill(kNoSample);
    // The firmware hwmon device reports under-voltage; its index can move.
    const char *base = "/sys/devices/platform/soc/soc:firmware/raspberrypi-hwmon/hwmon";
    if (DIR *dir = opendir(base)) {
        while (dirent *entry = readdir(dir)) {
            if (std::strncmp(entry->d_name, "hwmon", 5) != 0) continue;
            undervoltage_path_ = std::string(base) + "/" + entry->d_name + "/in0_lcrit_alarm";
            break;
        }
        closedir(dir);
    }
}

Snapshot Sampler::sample()
{
    Snapshot snap;
    std::string text;

    if (read_small_file("/proc/loadavg", text))
        parse_loadavg(text, snap.load1, snap.load5, snap.load15);

    // /proc/stat: first line is the total, then cpu0..cpuN.
    if (FILE *file = std::fopen("/proc/stat", "r")) {
        char line[256];
        int slot = 0;   // 0 = total, 1.. = cores
        while (slot <= kMaxCores && std::fgets(line, sizeof(line), file)) {
            if (std::strncmp(line, "cpu", 3) != 0) break;
            uint64_t idle = 0, total = 0;
            if (!parse_cpu_line(line, idle, total)) break;
            CpuPrev &prev = cpu_prev_[slot];
            int percent = 0;
            if (prev.have && total > prev.total) {
                const uint64_t busy = (total - prev.total) - (idle - prev.idle);
                percent = static_cast<int>(busy * 100 / (total - prev.total));
            }
            prev = {idle, total, true};
            if (slot == 0) snap.cpu_percent = percent;
            else { snap.core_percent[slot - 1] = percent; snap.cores = slot; }
            ++slot;
        }
        std::fclose(file);
    }
    if (snap.cores == 0) snap.cores = static_cast<int>(sysconf(_SC_NPROCESSORS_ONLN));
    for (int core = 0; core < snap.cores && core < kMaxCores; ++core) {
        auto &line = history_[core];
        std::memmove(line.data(), line.data() + 1, (kHistory - 1) * sizeof(int32_t));
        line[kHistory - 1] = snap.core_percent[core];
    }

    if (FILE *file = std::fopen("/proc/meminfo", "r")) {
        char line[96];
        long total = 0, available = 0, cached = 0, buffers = 0, swap_total = 0, swap_free = 0;
        int seen = 0;
        while (seen < 6 && std::fgets(line, sizeof(line), file)) {
            long value = 0;
            if (std::sscanf(line, "MemTotal: %ld", &value) == 1) { total = value; ++seen; }
            else if (std::sscanf(line, "MemAvailable: %ld", &value) == 1) { available = value; ++seen; }
            else if (std::sscanf(line, "Buffers: %ld", &value) == 1) { buffers = value; ++seen; }
            else if (std::sscanf(line, "Cached: %ld", &value) == 1) { cached = value; ++seen; }
            else if (std::sscanf(line, "SwapTotal: %ld", &value) == 1) { swap_total = value; ++seen; }
            else if (std::sscanf(line, "SwapFree: %ld", &value) == 1) { swap_free = value; ++seen; }
        }
        std::fclose(file);
        snap.mem_total_mb = total / 1024;
        snap.mem_available_mb = available / 1024;
        snap.mem_used_mb = (total - available) / 1024;
        snap.mem_cached_mb = (cached + buffers) / 1024;
        snap.swap_total_mb = swap_total / 1024;
        snap.swap_used_mb = (swap_total - swap_free) / 1024;
        snap.valid = total > 0;
    }

    struct statvfs fs{};
    if (statvfs("/", &fs) == 0) {
        const double block = static_cast<double>(fs.f_frsize) / (1024.0 * 1024.0);
        snap.disk_total_mb = static_cast<long>(fs.f_blocks * block);
        snap.disk_used_mb = static_cast<long>((fs.f_blocks - fs.f_bfree) * block);
    }

    if (read_small_file("/proc/uptime", text)) snap.uptime_s = std::strtol(text.c_str(), nullptr, 10);

    const long temp_milli = read_long_file("/sys/class/thermal/thermal_zone0/temp", -1000000);
    if (temp_milli > -1000000) snap.temp_c10 = static_cast<int>(temp_milli / 100);
    const long freq_khz = read_long_file(
        "/sys/devices/system/cpu/cpu0/cpufreq/scaling_cur_freq", -1);
    if (freq_khz > 0) snap.freq_mhz = static_cast<int>(freq_khz / 1000);
    const long max_khz = read_long_file(
        "/sys/devices/system/cpu/cpu0/cpufreq/cpuinfo_max_freq", -1);
    if (max_khz > 0) snap.max_freq_mhz = static_cast<int>(max_khz / 1000);
    if (!undervoltage_path_.empty()) {
        const long alarm = read_long_file(undervoltage_path_.c_str(), -1);
        if (alarm >= 0) snap.undervoltage = alarm > 0 ? 1 : 0;
    }
    return snap;
}

Processes Sampler::sample_processes(std::size_t top_n)
{
    Processes result;
    DIR *dir = opendir("/proc");
    if (!dir) return result;
    const int64_t now = monotonic_ms();
    const double seconds = proc_prev_ms_ > 0 ? (now - proc_prev_ms_) / 1000.0 : 0.0;
    const long ticks_per_second = sysconf(_SC_CLK_TCK);
    const long page_kb = sysconf(_SC_PAGESIZE) / 1024;
    std::unordered_map<int, uint64_t> current;
    std::vector<ProcessInfo> all;
    while (dirent *entry = readdir(dir)) {
        const char first = entry->d_name[0];
        if (first < '1' || first > '9') continue;
        const int pid = std::atoi(entry->d_name);
        char path[48];
        std::snprintf(path, sizeof(path), "/proc/%d/stat", pid);
        std::string text, name;
        if (!read_small_file(path, text)) continue;
        uint64_t ticks = 0;
        long rss_pages = 0;
        if (!parse_proc_stat_line(text, name, ticks, rss_pages)) continue;
        current[pid] = ticks;
        ProcessInfo info;
        info.name = name;
        info.rss_mb = rss_pages * page_kb / 1024;
        const auto previous = proc_prev_ticks_.find(pid);
        if (previous != proc_prev_ticks_.end() && seconds > 0.2 && ticks >= previous->second)
            info.cpu_percent = static_cast<int>(
                (ticks - previous->second) * 100.0 / (ticks_per_second * seconds) + 0.5);
        all.push_back(std::move(info));
    }
    closedir(dir);
    proc_prev_ticks_.swap(current);
    proc_prev_ms_ = now;

    const std::size_t count = std::min(top_n, all.size());
    result.by_cpu = all;
    std::partial_sort(result.by_cpu.begin(), result.by_cpu.begin() + count, result.by_cpu.end(),
                      [](const ProcessInfo &a, const ProcessInfo &b) { return a.cpu_percent > b.cpu_percent; });
    result.by_cpu.resize(count);
    result.by_ram = std::move(all);
    std::partial_sort(result.by_ram.begin(), result.by_ram.begin() + count, result.by_ram.end(),
                      [](const ProcessInfo &a, const ProcessInfo &b) { return a.rss_mb > b.rss_mb; });
    result.by_ram.resize(count);
    return result;
}

} // namespace system_monitor
