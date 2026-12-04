/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#include "standby_power.hpp"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <utility>

#if defined(__linux__)
#include <dirent.h>
#include <fcntl.h>
#include <linux/rfkill.h>
#include <unistd.h>
#endif

namespace {

std::string trim(std::string s)
{
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r' || s.back() == ' ')) s.pop_back();
    return s;
}

#if defined(__linux__)
int real_wifi_blocked()
{
    DIR *dir = opendir("/sys/class/rfkill");
    if (!dir) return -1;
    int result = -1;
    while (dirent *entry = readdir(dir)) {
        if (entry->d_name[0] == '.') continue;
        const std::string base = std::string("/sys/class/rfkill/") + entry->d_name;
        std::ifstream type(base + "/type");
        std::string t;
        if (!(type >> t) || t != "wlan") continue;
        std::ifstream soft(base + "/soft");
        int s = -1;
        if (soft >> s) result = s ? 1 : 0;
        break;
    }
    closedir(dir);
    return result;
}

bool real_set_wifi_blocked(bool block)
{
    const int fd = open("/dev/rfkill", O_WRONLY | O_CLOEXEC);
    if (fd < 0) return false;
    struct rfkill_event ev = {};
    ev.type = RFKILL_TYPE_WLAN;
    ev.op = RFKILL_OP_CHANGE_ALL;
    ev.soft = block ? 1 : 0;
    const bool ok = write(fd, &ev, RFKILL_EVENT_SIZE_V1) == RFKILL_EVENT_SIZE_V1;
    close(fd);
    return ok;
}
#else
int real_wifi_blocked() { return -1; }
bool real_set_wifi_blocked(bool) { return false; }
#endif

} // namespace

StandbyPower::StandbyPower() : StandbyPower(Io{}) {}

StandbyPower::StandbyPower(Io io) : io_(std::move(io))
{
    if (!io_.wifi_blocked) io_.wifi_blocked = real_wifi_blocked;
    if (!io_.set_wifi_blocked) io_.set_wifi_blocked = real_set_wifi_blocked;
}

std::string StandbyPower::state_path() const
{
    if (!io_.state_file.empty()) return io_.state_file;
    const char *runtime = std::getenv("XDG_RUNTIME_DIR");
    return std::string(runtime && *runtime ? runtime : "/tmp") + "/applaunch-standby";
}

std::string StandbyPower::read_rail(const std::string &name) const
{
    std::ifstream in(io_.leds_root + "/" + name + "/brightness");
    std::string value;
    if (!std::getline(in, value)) return {};
    return trim(value);
}

bool StandbyPower::write_rail(const std::string &name, const std::string &value) const
{
    std::ofstream out(io_.leds_root + "/" + name + "/brightness");
    if (!out) return false;
    out << value << '\n';
    return static_cast<bool>(out.flush());
}

bool StandbyPower::save(const Saved &saved) const
{
    std::ofstream out(state_path(), std::ios::trunc);
    if (!out) return false;
    for (const auto &rail : saved.rails) out << "rail " << rail.first << ' ' << rail.second << '\n';
    out << "wifi " << (saved.wifi_was_on ? 1 : 0) << '\n';
    return static_cast<bool>(out.flush());
}

bool StandbyPower::load(Saved &saved) const
{
    std::ifstream in(state_path());
    if (!in) return false;
    std::string line;
    while (std::getline(in, line)) {
        std::istringstream words(line);
        std::string kind, a, b;
        words >> kind >> a;
        if (kind == "rail" && (words >> b)) saved.rails.emplace_back(a, b);
        else if (kind == "wifi") saved.wifi_was_on = a == "1";
    }
    return true;
}

bool StandbyPower::enter() noexcept
{
    if (active_) return false;
    try {
        Saved saved;
        for (const auto &rail : io_.rails) {
            const std::string value = read_rail(rail);
            if (!value.empty()) saved.rails.emplace_back(rail, value);
        }
        saved.wifi_was_on = io_.wifi_blocked() == 0;
        // Record first: if this process dies asleep, the next one restores.
        (void)save(saved);
        for (const auto &rail : saved.rails)
            if (rail.second != "0") (void)write_rail(rail.first, "0");
        if (saved.wifi_was_on && !io_.set_wifi_blocked(true)) saved.wifi_was_on = false;
        saved_ = std::move(saved);
        active_ = true;
        return true;
    } catch (...) {
        return false;
    }
}

void StandbyPower::restore(const Saved &saved) noexcept
{
    try {
        for (const auto &rail : saved.rails)
            if (rail.second != "0") (void)write_rail(rail.first, rail.second);
        if (saved.wifi_was_on) (void)io_.set_wifi_blocked(false);
        std::remove(state_path().c_str());
    } catch (...) {
    }
}

void StandbyPower::leave() noexcept
{
    if (!active_) return;
    active_ = false;
    restore(saved_);
    saved_ = Saved{};
}

void StandbyPower::recover() noexcept
{
    if (active_) return;
    try {
        Saved saved;
        if (load(saved)) restore(saved);
    } catch (...) {
    }
}
