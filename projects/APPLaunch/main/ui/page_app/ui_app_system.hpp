/*
 * SPDX-License-Identifier: MIT
 */
#pragma once
#include "../launcher_ui_app_page.hpp"
#include "../model/system_monitor_model.hpp"

#include <array>
#include <string>

// ============================================================
//  System monitor  UISystemPage     (content area 320 x 150)
//
//  Five pages, LEFT / RIGHT (or Z / C) to switch, ESC to leave:
//    1 CPU      overall use, load 1/5/15, temperature, clock, power, uptime
//    2 Cores    one line graph per core, last 60 s
//    3 Memory   RAM, swap and SD card with bars, top 3 processes by RAM
//    4 Procs    top processes by CPU and by RAM
//    5 Network  Wi-Fi, IP address and battery
//  Refreshes once a second from /proc and /sys only while this page is open.
// ============================================================
class UISystemPage : public AppPage
{
public:
    UISystemPage();
    ~UISystemPage() override;

private:
    enum Page { kCpu = 0, kGraphs, kMemory, kProcesses, kNetwork, kPages };
    static constexpr int kRows = 7;
    static constexpr int kMemoryProcs = 3;
    static constexpr int kProcRows = 5;

    struct Row {
        lv_obj_t *label = nullptr;
        lv_obj_t *bar = nullptr;
        lv_obj_t *value = nullptr;
    };
    struct ProcColumn {
        std::array<lv_obj_t *, kProcRows> name{};
        std::array<lv_obj_t *, kProcRows> value{};
    };

    system_monitor::Sampler sampler_;
    system_monitor::Snapshot snapshot_;
    system_monitor::Processes processes_;
    lv_obj_t *background_ = nullptr;
    lv_obj_t *title_ = nullptr;
    lv_obj_t *pager_ = nullptr;
    std::array<lv_obj_t *, kPages> panels_{};
    std::array<std::array<Row, kRows>, kPages> rows_{};
    std::array<ProcColumn, 2> proc_{};
    std::array<lv_obj_t *, system_monitor::kMaxCores> graph_label_{};
    std::array<lv_obj_t *, system_monitor::kMaxCores> chart_{};
    std::array<lv_chart_series_t *, system_monitor::kMaxCores> series_{};
    int graph_cores_ = 0;
    lv_timer_t *timer_ = nullptr;
    int page_ = 0;
    int tick_ = 0;

    void build();
    lv_obj_t *make_panel(int y);
    Row make_row(lv_obj_t *panel, int index, const char *label, bool with_bar);
    void set_row(int page, int index, const std::string &value, int bar_percent = -1,
                 int level = 0);
    void show_page(int page);
    void refresh();
    void refresh_cpu();
    void refresh_graphs();
    void build_graphs(int cores);
    void refresh_memory();
    void refresh_processes();
    void refresh_network();
    void stop_timer();
    static void timer_cb(lv_timer_t *timer);
    static void key_cb(lv_event_t *event);
    void on_event(lv_event_t *event);
};
