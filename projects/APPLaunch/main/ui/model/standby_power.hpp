/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */
#pragma once

#include <functional>
#include <string>
#include <vector>

/* Deeper sleep for "hold ESC to sleep". The CM0 cannot suspend, so this cuts
 * what it can while the screen is dark: the switchable 5 V rails (Grove port,
 * expansion cap) and Wi-Fi. Everything is put back exactly as it was on
 * leave(). The previous state is also written to a file first, so a launcher
 * restart mid-sleep can put it back with recover(). */
class StandbyPower
{
public:
    struct Io {
        std::string leds_root = "/sys/class/leds";
        std::string state_file;   // empty: $XDG_RUNTIME_DIR or /tmp
        std::vector<std::string> rails = {"grove_5v_out", "ext_5v_out"};
        /* -1 unknown, 0 on, 1 soft-blocked */
        std::function<int()> wifi_blocked;
        std::function<bool(bool block)> set_wifi_blocked;
    };

    StandbyPower();
    explicit StandbyPower(Io io);

    bool active() const noexcept { return active_; }
    /* Returns false if already active. */
    bool enter() noexcept;
    void leave() noexcept;
    /* Undo a standby left behind by a previous launcher process. */
    void recover() noexcept;

private:
    struct Saved {
        std::vector<std::pair<std::string, std::string>> rails;
        bool wifi_was_on = false;
    };

    std::string state_path() const;
    std::string read_rail(const std::string &name) const;
    bool write_rail(const std::string &name, const std::string &value) const;
    void restore(const Saved &saved) noexcept;
    bool save(const Saved &saved) const;
    bool load(Saved &saved) const;

    Io io_;
    Saved saved_;
    bool active_ = false;
};
