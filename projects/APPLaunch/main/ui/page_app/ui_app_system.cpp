/*
 * SPDX-License-Identifier: MIT
 */

#define APP_PAGE_IMPLEMENTATION_UNIT
#include "ui_app_system.hpp"

#include "cp0_lvgl_app.h"
#include "input_keys.h"

#include <algorithm>
#include <arpa/inet.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ifaddrs.h>
#include <net/if.h>

namespace {

constexpr uint32_t kBackground = 0x0D1117;
constexpr uint32_t kLabelColor = 0x8B98A8;
constexpr uint32_t kValueColor = 0xFFFFFF;
constexpr uint32_t kTitleColor = 0xCCAA00;
constexpr uint32_t kTrackColor = 0x30363D;
constexpr uint32_t kOk = 0x33CC33;
constexpr uint32_t kWarn = 0xFFCC33;
constexpr uint32_t kHot = 0xFF5050;
constexpr int kRowHeight = 16;
constexpr int kBodyTop = 20;
constexpr int kLabelWidth = 104;     // plain-language row labels
constexpr int kBarX = 110;
constexpr int kBarWidth = 56;
constexpr int kBarValueX = 172;     // value text beside a bar
constexpr int kPlainValueX = 110;   // value text on rows without a bar
constexpr int kOverviewRows = 3;    // first row index below the verdict lines

const char *const kPageNames[] = {"System status", "CPU", "Memory", "Programs & device"};

uint32_t level_color(int level) { return level >= 2 ? kHot : (level == 1 ? kWarn : kOk); }

int level_for(double value, double warn, double hot)
{
    return value >= hot ? 2 : (value >= warn ? 1 : 0);
}

int percent_of(long part, long whole)
{
    if (whole <= 0) return 0;
    const long percent = part * 100 / whole;
    return static_cast<int>(percent < 0 ? 0 : (percent > 100 ? 100 : percent));
}

lv_obj_t *make_label(lv_obj_t *parent, const char *text, uint32_t color, const lv_font_t *font)
{
    lv_obj_t *label = lv_label_create(parent);
    if (!label) return nullptr;
    lv_obj_set_style_text_color(label, lv_color_hex(color), 0);
    lv_obj_set_style_text_font(label, font, 0);
    lv_label_set_long_mode(label, LV_LABEL_LONG_CLIP);
    lv_label_set_text(label, text);
    return label;
}

void set_text(lv_obj_t *label, const char *text)
{
    if (label && std::strcmp(lv_label_get_text(label), text) != 0) lv_label_set_text(label, text);
}

std::string first_ipv4()
{
    std::string result;
    struct ifaddrs *list = nullptr;
    if (getifaddrs(&list) != 0) return result;
    for (auto *entry = list; entry; entry = entry->ifa_next) {
        if (!entry->ifa_addr || entry->ifa_addr->sa_family != AF_INET ||
            (entry->ifa_flags & IFF_LOOPBACK) || !(entry->ifa_flags & IFF_UP)) continue;
        char ip[INET_ADDRSTRLEN]{};
        inet_ntop(AF_INET, &reinterpret_cast<sockaddr_in *>(entry->ifa_addr)->sin_addr,
                  ip, sizeof(ip));
        result = ip;
        if (std::string(entry->ifa_name) == "wlan0") break;   // prefer Wi-Fi
    }
    freeifaddrs(list);
    return result;
}

} // namespace

UISystemPage::UISystemPage() : AppPage()
{
    set_page_title("SYSTEM");
    sampler_.sample();                     // prime the CPU counters
    snapshot_ = sampler_.sample();
    build();
    if (root_screen_ && background_) {
        lv_obj_add_event_cb(root_screen_, key_cb, LV_EVENT_ALL, this);
        show_page(kOverview);
        timer_ = lv_timer_create(timer_cb, 1000, this);
    }
}

UISystemPage::~UISystemPage()
{
    stop_timer();
    if (root_screen_) lv_obj_remove_event_cb_with_user_data(root_screen_, key_cb, this);
}

void UISystemPage::stop_timer()
{
    if (timer_) lv_timer_delete(timer_);
    timer_ = nullptr;
}

lv_obj_t *UISystemPage::make_panel(int y)
{
    lv_obj_t *panel = lv_obj_create(background_);
    if (!panel) return nullptr;
    lv_obj_remove_style_all(panel);
    lv_obj_set_size(panel, 320, 150 - y);
    lv_obj_set_pos(panel, 0, y);
    lv_obj_clear_flag(panel, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE |
                                                         LV_OBJ_FLAG_CLICKABLE));
    return panel;
}

UISystemPage::Row UISystemPage::make_row(lv_obj_t *panel, int index, const char *label,
                                         RowKind kind)
{
    Row row;
    const int y = index * kRowHeight + 1;
    switch (kind) {
    case RowKind::Heading:
        row.label = make_label(panel, label, kTitleColor, &lv_font_montserrat_12);
        if (row.label) {
            lv_obj_set_size(row.label, 308, 15);
            lv_obj_set_pos(row.label, 6, y);
        }
        return row;
    case RowKind::Item:   // program name on the left, amount on the right
        row.label = make_label(panel, label, kValueColor, &lv_font_montserrat_12);
        row.value = make_label(panel, "", kValueColor, &lv_font_montserrat_12);
        if (row.label) {
            lv_obj_set_size(row.label, 150, 15);
            lv_obj_set_pos(row.label, 14, y);
        }
        if (row.value) {
            lv_obj_set_size(row.value, 148, 15);
            lv_obj_set_pos(row.value, 168, y);
            lv_obj_set_style_text_align(row.value, LV_TEXT_ALIGN_RIGHT, 0);
        }
        return row;
    default: break;
    }
    row.label = make_label(panel, label, kLabelColor, &lv_font_montserrat_12);
    if (row.label) {
        lv_obj_set_size(row.label, kLabelWidth, 15);
        lv_obj_set_pos(row.label, 6, y);
    }
    int value_x = kPlainValueX;
    if (kind == RowKind::Bar) {
        row.bar = lv_bar_create(panel);
        if (row.bar) {
            lv_obj_set_size(row.bar, kBarWidth, 7);
            lv_obj_set_pos(row.bar, kBarX, y + 4);
            lv_bar_set_range(row.bar, 0, 100);
            lv_obj_set_style_radius(row.bar, 3, LV_PART_MAIN);
            lv_obj_set_style_radius(row.bar, 3, LV_PART_INDICATOR);
            lv_obj_set_style_bg_color(row.bar, lv_color_hex(kTrackColor), LV_PART_MAIN);
            lv_obj_set_style_bg_opa(row.bar, LV_OPA_COVER, LV_PART_MAIN);
            lv_obj_set_style_bg_color(row.bar, lv_color_hex(kOk), LV_PART_INDICATOR);
            lv_obj_set_style_bg_opa(row.bar, LV_OPA_COVER, LV_PART_INDICATOR);
            lv_obj_set_style_anim_duration(row.bar, 0, 0);
        }
        value_x = kBarValueX;
    }
    row.value = make_label(panel, "", kValueColor, &lv_font_montserrat_12);
    if (row.value) {
        lv_obj_set_size(row.value, 320 - value_x - 4, 15);
        lv_obj_set_pos(row.value, value_x, y);
    }
    return row;
}

void UISystemPage::build()
{
    if (!ui_APP_Container) return;
    background_ = lv_obj_create(ui_APP_Container);
    if (!background_) return;
    lv_obj_remove_style_all(background_);
    lv_obj_set_size(background_, 320, 150);
    lv_obj_set_pos(background_, 0, 0);
    lv_obj_set_style_bg_color(background_, lv_color_hex(kBackground), 0);
    lv_obj_set_style_bg_opa(background_, LV_OPA_COVER, 0);
    lv_obj_clear_flag(background_, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE |
                                                               LV_OBJ_FLAG_CLICKABLE));

    title_ = make_label(background_, "", kTitleColor, &lv_font_montserrat_14);
    if (title_) {
        lv_obj_set_size(title_, 220, 18);
        lv_obj_set_pos(title_, 6, 1);
    }
    pager_ = make_label(background_, "", kLabelColor, &lv_font_montserrat_12);
    if (pager_) {
        lv_obj_set_size(pager_, 94, 16);
        lv_obj_set_pos(pager_, 222, 2);
        lv_obj_set_style_text_align(pager_, LV_TEXT_ALIGN_RIGHT, 0);
    }
    for (int page = 0; page < kPages; ++page) {
        panels_[page] = make_panel(kBodyTop);
        if (!panels_[page]) return;
    }

    auto fill = [this](int page, int first, std::initializer_list<std::pair<const char *, RowKind>> rows) {
        int index = first;
        for (const auto &entry : rows)
            rows_[page][index] = make_row(panels_[page], index, entry.first, entry.second), ++index;
    };
    // Overview: a verdict line, the reason, then the numbers that matter.
    verdict_ = make_label(panels_[kOverview], "", kOk, &lv_font_montserrat_14);
    if (verdict_) {
        lv_obj_set_size(verdict_, 308, 18);
        lv_obj_set_pos(verdict_, 6, 2);
    }
    culprit_ = make_label(panels_[kOverview], "", kValueColor, &lv_font_montserrat_12);
    if (culprit_) {
        lv_obj_set_size(culprit_, 308, 15);
        lv_obj_set_pos(culprit_, 6, 21);
    }
    fill(kOverview, kOverviewRows, {{"Processor use", RowKind::Bar},
                                    {"RAM in use", RowKind::Bar},
                                    {"Temperature", RowKind::Plain},
                                    {"Battery", RowKind::Bar}});
    fill(kMemory, 0, {{"RAM in use", RowKind::Bar},
                      {"RAM available", RowKind::Plain},
                      {"Swap in use", RowKind::Bar},
                      {"Biggest RAM users", RowKind::Heading},
                      {"", RowKind::Item}, {"", RowKind::Item}, {"", RowKind::Item}, {"", RowKind::Item}});
    fill(kPrograms, 0, {{"", RowKind::Heading},
                        {"", RowKind::Item}, {"", RowKind::Item}, {"", RowKind::Item}, {"", RowKind::Item},
                        {"Temp & clock", RowKind::Plain},
                        {"Wi-Fi", RowKind::Plain},
                        {"SD card, uptime", RowKind::Plain}});
    build_graphs(snapshot_.cores);
}

// One graph per core in a two-column grid, labelled "Core N   37 %" (N from 1,
// matching cpu0..cpu3) in its top-left corner over the line. Each shows the last
// kHistory seconds, 0 to 100 %; the charts read the model's history array.
void UISystemPage::build_graphs(int cores)
{
    static_assert(system_monitor::kNoSample == LV_CHART_POINT_NONE, "history marker");
    graph_cores_ = std::min(std::max(cores, 0), system_monitor::kMaxCores);
    if (!panels_[kGraphs] || graph_cores_ == 0) return;
    const int grid_rows = (graph_cores_ + 1) / 2;
    const int cell_h = (150 - kBodyTop - 2) / grid_rows;
    for (int core = 0; core < graph_cores_; ++core) {
        const int x = (core % 2) * 160 + 4;
        const int y = (core / 2) * cell_h + 1;
        lv_obj_t *chart = lv_chart_create(panels_[kGraphs]);
        chart_[core] = chart;
        if (!chart) continue;
        lv_obj_set_size(chart, 152, cell_h - 3);
        lv_obj_set_pos(chart, x, y);
        lv_chart_set_type(chart, LV_CHART_TYPE_LINE);
        lv_chart_set_point_count(chart, system_monitor::kHistory);
        lv_chart_set_range(chart, LV_CHART_AXIS_PRIMARY_Y, 0, 100);
        lv_chart_set_div_line_count(chart, 0, 0);
        lv_obj_set_style_bg_color(chart, lv_color_hex(kTrackColor), 0);
        lv_obj_set_style_bg_opa(chart, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(chart, 0, 0);
        lv_obj_set_style_radius(chart, 2, 0);
        lv_obj_set_style_pad_all(chart, 0, 0);
        lv_obj_set_style_size(chart, 0, 0, LV_PART_INDICATOR);   // no point markers
        lv_obj_set_style_line_width(chart, 2, LV_PART_ITEMS);
        lv_obj_clear_flag(chart, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE |
                                                             LV_OBJ_FLAG_CLICKABLE));
        // The label sits inside the graph's top-left corner, drawn over the line.
        graph_label_[core] = make_label(chart, "", 0xC9D1D9, &lv_font_montserrat_12);
        if (graph_label_[core]) lv_obj_set_pos(graph_label_[core], 3, 1);
        series_[core] = lv_chart_add_series(chart, lv_color_hex(kOk), LV_CHART_AXIS_PRIMARY_Y);
        if (series_[core])
            lv_chart_set_ext_y_array(chart, series_[core], sampler_.core_history(core));
    }
}

void UISystemPage::set_row(int page, int index, const std::string &value, int bar_percent,
                           int level)
{
    Row &row = rows_[page][index];
    set_text(row.value, value.c_str());
    if (row.bar && bar_percent >= 0) {
        lv_bar_set_value(row.bar, bar_percent, LV_ANIM_OFF);
        lv_obj_set_style_bg_color(row.bar, lv_color_hex(level_color(level)), LV_PART_INDICATOR);
    }
}

void UISystemPage::set_item(int page, int index, const std::string &name, const std::string &value)
{
    Row &row = rows_[page][index];
    set_text(row.label, name.c_str());
    set_text(row.value, value.c_str());
}

bool UISystemPage::wants_processes() const
{
    return page_ == kOverview || page_ == kMemory || page_ == kPrograms;
}

void UISystemPage::show_page(int page)
{
    page_ = (page % kPages + kPages) % kPages;
    for (int i = 0; i < kPages; ++i) {
        if (!panels_[i]) continue;
        if (i == page_) lv_obj_remove_flag(panels_[i], LV_OBJ_FLAG_HIDDEN);
        else lv_obj_add_flag(panels_[i], LV_OBJ_FLAG_HIDDEN);
    }
    char text[32];
    set_text(title_, kPageNames[page_]);
    std::snprintf(text, sizeof(text), LV_SYMBOL_LEFT " page %d of %d " LV_SYMBOL_RIGHT, page_ + 1, kPages);
    set_text(pager_, text);
    tick_ = 0;
    if (wants_processes()) processes_ = sampler_.sample_processes(kProcRows);   // baseline; real rates next scan
    if (page_ == kOverview || page_ == kPrograms) read_slow_sources();
    refresh();
}

void UISystemPage::refresh()
{
    switch (page_) {
    case kOverview: refresh_overview(); break;
    case kGraphs: refresh_graphs(); break;
    case kMemory: refresh_memory(); break;
    default: refresh_programs(); break;
    }
}

// Battery and Wi-Fi are read every few seconds, not every tick.
void UISystemPage::read_slow_sources()
{
    const cp0_battery_info_t battery = cp0_battery_read();
    battery_.valid = battery.valid;
    battery_.soc = battery.soc;
    battery_.charging = (battery.flags & 1) != 0;
    battery_.current_ma = battery.current_ma;

    cp0_wifi_status_t wifi{};
    if (cp0_wifi_status_read(&wifi) != 0) wifi = {};
    char text[64];
    if (!wifi.connected) std::snprintf(text, sizeof(text), "not connected");
    else if (wifi.signal < 0) std::snprintf(text, sizeof(text), "%.22s, %d dBm", wifi.ssid, wifi.signal);
    else std::snprintf(text, sizeof(text), "%.22s, signal %d %%", wifi.ssid, wifi.signal);
    wifi_text_ = text;
}

// Answers "is something wrong, and what?": the worst of memory, processor, heat
// and power picks the headline; the reason names the program responsible.
void UISystemPage::refresh_overview()
{
    const auto &s = snapshot_;
    char text[96];
    const int ram = percent_of(s.mem_used_mb, s.mem_total_mb);
    const int swap_level = level_for(static_cast<double>(s.swap_used_mb), 512, 1024);
    const int mem_level = std::max(level_for(ram, 75, 90), swap_level);
    const double busy = s.cores > 0 ? s.load1 / s.cores : 0.0;
    const int cpu_level = std::max(level_for(s.cpu_percent, 70, 90), level_for(busy, 0.5, 1.0));
    const int heat_level = s.temp_c10 > -1000 ? level_for(s.temp_c10 / 10.0, 70, 80) : 0;
    const int power_level = s.undervoltage == 1 ? 2 : 0;

    const int worst = std::max(std::max(mem_level, cpu_level), std::max(heat_level, power_level));
    int level = worst;
    std::string headline = "Everything looks fine";
    std::string detail = "Running for " + system_monitor::format_uptime(s.uptime_s);
    if (worst > 0 && mem_level == worst) {
        headline = swap_level > 0 ? "Swapping to the SD card"
                                  : (mem_level == 2 ? "Low on memory" : "Memory is filling up");
        detail = "RAM is nearly full";
        if (!processes_.by_ram.empty()) {
            const auto &top = processes_.by_ram[0];
            std::snprintf(text, sizeof(text), "Biggest user: %.18s, %ld MB", top.name.c_str(), top.rss_mb);
            detail = text;
        }
    } else if (worst > 0 && cpu_level == worst) {
        headline = cpu_level == 2 ? "Very busy" : "Busy";
        detail = "All processor cores are working";
        if (!processes_.by_cpu.empty() && processes_.by_cpu[0].cpu_percent > 0) {
            const auto &top = processes_.by_cpu[0];
            std::snprintf(text, sizeof(text), "%.18s is using %d %% of one core", top.name.c_str(),
                          top.cpu_percent);
            detail = text;
        }
    } else if (worst > 0 && heat_level == worst) {
        headline = heat_level == 2 ? "Running hot" : "Getting warm";
        std::snprintf(text, sizeof(text), "Processor temperature is %d.%d \xC2\xB0""C", s.temp_c10 / 10,
                      s.temp_c10 % 10);
        detail = text;
    } else if (worst > 0) {
        headline = "Low power supply";
        detail = "Under-voltage detected: check the charger or battery";
    }
    if (verdict_) lv_obj_set_style_text_color(verdict_, lv_color_hex(level_color(level)), 0);
    set_text(verdict_, headline.c_str());
    set_text(culprit_, detail.c_str());

    std::snprintf(text, sizeof(text), "%d %%  (load %.2f)", s.cpu_percent, s.load1);
    set_row(kOverview, kOverviewRows, text, s.cpu_percent, cpu_level);
    std::snprintf(text, sizeof(text), "%ld of %ld MB (%d %%)", s.mem_used_mb, s.mem_total_mb, ram);
    set_row(kOverview, kOverviewRows + 1, text, ram, mem_level);
    if (s.temp_c10 > -1000) std::snprintf(text, sizeof(text), "%d.%d \xC2\xB0""C", s.temp_c10 / 10, s.temp_c10 % 10);
    else std::snprintf(text, sizeof(text), "not available");
    set_row(kOverview, kOverviewRows + 2, text);
    if (battery_.valid) {
        std::snprintf(text, sizeof(text), "%d %%, %s", battery_.soc,
                      battery_.charging ? "charging" : "on battery");
        set_row(kOverview, kOverviewRows + 3, text, battery_.soc,
                battery_.soc < 10 ? 2 : (battery_.soc < 25 ? 1 : 0));
    } else {
        set_row(kOverview, kOverviewRows + 3, "not available", 0, 0);
    }
}

void UISystemPage::refresh_graphs()
{
    char text[40];
    if (snapshot_.freq_mhz > 0)
        std::snprintf(text, sizeof(text), "CPU  load %.2f, %d MHz", snapshot_.load1, snapshot_.freq_mhz);
    else
        std::snprintf(text, sizeof(text), "CPU  load %.2f", snapshot_.load1);
    set_text(title_, text);
    for (int core = 0; core < graph_cores_; ++core) {
        std::snprintf(text, sizeof(text), "Core %d   %d %%", core + 1, snapshot_.core_percent[core]);
        set_text(graph_label_[core], text);
        if (chart_[core]) lv_chart_refresh(chart_[core]);   // history array was shifted in place
    }
}

void UISystemPage::refresh_memory()
{
    const auto &s = snapshot_;
    char text[96];
    const int ram = percent_of(s.mem_used_mb, s.mem_total_mb);
    std::snprintf(text, sizeof(text), "%ld of %ld MB (%d %%)", s.mem_used_mb, s.mem_total_mb, ram);
    set_row(kMemory, 0, text, ram, level_for(ram, 75, 90));
    std::snprintf(text, sizeof(text), "%ld MB  (%ld MB cached files)",
                  s.mem_available_mb, s.mem_cached_mb);
    set_row(kMemory, 1, text);
    const int swap = percent_of(s.swap_used_mb, s.swap_total_mb);
    std::snprintf(text, sizeof(text), "%s of %s (%d %%)",
                  system_monitor::format_size_mb(s.swap_used_mb).c_str(),
                  system_monitor::format_size_mb(s.swap_total_mb).c_str(), swap);
    set_row(kMemory, 2, text, swap, level_for(static_cast<double>(s.swap_used_mb), 512, 1024));
    for (int i = 0; i < kMemoryProcs; ++i) {
        if (i < static_cast<int>(processes_.by_ram.size())) {
            const auto &info = processes_.by_ram[i];
            std::snprintf(text, sizeof(text), "%ld MB", info.rss_mb);
            set_item(kMemory, 4 + i, info.name.substr(0, 22), text);
        } else set_item(kMemory, 4 + i, "", "");
    }
}

// One list of programs, sorted by CPU or by RAM (ENTER switches), then the
// hardware facts that matter: temperature, clock, Wi-Fi, SD card, uptime.
void UISystemPage::refresh_programs()
{
    const auto &s = snapshot_;
    char text[96];
    set_text(rows_[kPrograms][0].label, sort_by_ram_ ? "Biggest programs by RAM   (ENTER: by CPU)"
                                                     : "Busiest programs by CPU   (ENTER: by RAM)");
    const auto &list = sort_by_ram_ ? processes_.by_ram : processes_.by_cpu;
    for (int i = 0; i < kProgRows; ++i) {
        if (i < static_cast<int>(list.size())) {
            const auto &info = list[i];
            std::snprintf(text, sizeof(text), "%d %% CPU, %ld MB", info.cpu_percent, info.rss_mb);
            set_item(kPrograms, 1 + i, info.name.substr(0, 20), text);
        } else set_item(kPrograms, 1 + i, "", "");
    }
    char temp[24] = "temp n/a";
    if (s.temp_c10 > -1000) std::snprintf(temp, sizeof(temp), "%d.%d \xC2\xB0""C", s.temp_c10 / 10, s.temp_c10 % 10);
    char clock[24] = "";
    if (s.freq_mhz > 0) std::snprintf(clock, sizeof(clock), ", %d MHz", s.freq_mhz);
    std::snprintf(text, sizeof(text), "%s%s%s", temp, clock,
                  s.undervoltage == 1 ? ", low power!" : "");
    set_row(kPrograms, 5, text);
    set_row(kPrograms, 6, wifi_text_);
    const int disk = percent_of(s.disk_used_mb, s.disk_total_mb);
    std::snprintf(text, sizeof(text), "%s of %s, up %s",
                  system_monitor::format_size_mb(s.disk_used_mb).c_str(),
                  system_monitor::format_size_mb(s.disk_total_mb).c_str(),
                  system_monitor::format_uptime(s.uptime_s).c_str());
    (void)disk;
    set_row(kPrograms, 7, text);
}

void UISystemPage::timer_cb(lv_timer_t *timer)
{
    auto *page = static_cast<UISystemPage *>(lv_timer_get_user_data(timer));
    if (!page) return;
    page->snapshot_ = page->sampler_.sample();
    ++page->tick_;
    const int every = page->page_ == kOverview ? 5 : 3;   // /proc scans are the costly part
    if (page->wants_processes() && page->tick_ % every == 0)
        page->processes_ = page->sampler_.sample_processes(kProcRows);
    if ((page->page_ == kOverview || page->page_ == kPrograms) && page->tick_ % 5 == 0)
        page->read_slow_sources();
    page->refresh();
}

void UISystemPage::key_cb(lv_event_t *event)
{
    auto *page = static_cast<UISystemPage *>(lv_event_get_user_data(event));
    if (page) page->on_event(event);
}

void UISystemPage::on_event(lv_event_t *event)
{
    const lv_event_code_t code = lv_event_get_code(event);
    if (code == LV_EVENT_DELETE && lv_event_get_target(event) == lv_event_get_current_target(event)) {
        stop_timer();
        background_ = nullptr;
        return;
    }
    if (code != LV_EVENT_KEY) return;
    uint32_t key = lv_event_get_key(event);
    if (key == KEY_Z) key = LV_KEY_LEFT;
    else if (key == KEY_C) key = LV_KEY_RIGHT;
    switch (key) {
    case LV_KEY_LEFT: show_page(page_ - 1); break;
    case LV_KEY_RIGHT: show_page(page_ + 1); break;
    case LV_KEY_ENTER:
        if (page_ == kPrograms) {
            sort_by_ram_ = !sort_by_ram_;
            refresh();
        }
        break;
    case LV_KEY_ESC:
        stop_timer();
        if (navigate_home) navigate_home();
        break;
    default: break;
    }
}
