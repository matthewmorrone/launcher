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
//  Four pages, LEFT / RIGHT (or Z / C) to switch, ESC to leave. Every row is
//  "plain-language label  value with its unit":
//    1 System status      a verdict (fine / busy / low on memory / hot) naming
//                         the program responsible, then processor, RAM,
//                         temperature and battery
//    2 CPU                one graph per core, last 60 seconds; load and clock
//    3 Memory             RAM, swap, biggest RAM users
//    4 Programs & device  programs sorted by CPU or RAM (ENTER switches),
//                         temperature, clock, Wi-Fi, SD card, uptime
//  Refreshes once a second from /proc and /sys only while this page is open.
// ============================================================
class UISystemPage : public AppPage
{
public:
    UISystemPage();
    ~UISystemPage() override;

private:
    enum Page { kOverview = 0, kGraphs, kMemory, kPrograms, kPages };
    enum class RowKind { Plain, Bar, Heading, Item };

    static constexpr int kRows = 8;
    static constexpr int kMemoryProcs = 4;
    static constexpr int kProgRows = 4;
    static constexpr int kProcRows = 5;

    struct Row {
        lv_obj_t *label = nullptr;
        lv_obj_t *bar = nullptr;
        lv_obj_t *value = nullptr;
    };
    struct BatteryReading {
        bool valid = false;
        bool charging = false;
        int soc = 0;
        int current_ma = 0;
    };

    system_monitor::Sampler sampler_;
    system_monitor::Snapshot snapshot_;
    system_monitor::Processes processes_;
    lv_obj_t *background_ = nullptr;
    lv_obj_t *title_ = nullptr;
    lv_obj_t *pager_ = nullptr;
    std::array<lv_obj_t *, kPages> panels_{};
    std::array<std::array<Row, kRows>, kPages> rows_{};
    lv_obj_t *verdict_ = nullptr;
    lv_obj_t *culprit_ = nullptr;
    BatteryReading battery_;
    std::string wifi_text_;
    bool sort_by_ram_ = false;
    std::array<lv_obj_t *, system_monitor::kMaxCores> graph_label_{};
    std::array<lv_obj_t *, system_monitor::kMaxCores> chart_{};
    std::array<lv_chart_series_t *, system_monitor::kMaxCores> series_{};
    int graph_cores_ = 0;
    lv_timer_t *timer_ = nullptr;
    int page_ = 0;
    int tick_ = 0;

    void build();
    lv_obj_t *make_panel(int y);
    Row make_row(lv_obj_t *panel, int index, const char *label, RowKind kind);
    void set_row(int page, int index, const std::string &value, int bar_percent = -1,
                 int level = 0);
    void set_item(int page, int index, const std::string &name, const std::string &value);
    void show_page(int page);
    void refresh();
    bool wants_processes() const;
    void read_slow_sources();
    void refresh_overview();
    void refresh_graphs();
    void build_graphs(int cores);
    void refresh_memory();
    void refresh_programs();
    void stop_timer();
    static void timer_cb(lv_timer_t *timer);
    static void key_cb(lv_event_t *event);
    void on_event(lv_event_t *event);
};
