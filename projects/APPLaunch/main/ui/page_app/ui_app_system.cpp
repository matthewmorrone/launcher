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

const char *const kPageNames[] = {"Processor", "CPU cores, last 60 seconds", "Memory",
                                  "Busiest programs", "Network & battery"};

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
        show_page(kCpu);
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
            lv_obj_set_size(row.label, 190, 15);
            lv_obj_set_pos(row.label, 14, y);
        }
        if (row.value) {
            lv_obj_set_size(row.value, 100, 15);
            lv_obj_set_pos(row.value, 214, y);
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

    auto fill = [this](int page, std::initializer_list<std::pair<const char *, RowKind>> rows) {
        int index = 0;
        for (const auto &entry : rows)
            rows_[page][index] = make_row(panels_[page], index, entry.first, entry.second), ++index;
    };
    fill(kCpu, {{"Processor use", RowKind::Bar},
                {"Load, 1 min", RowKind::Plain},
                {"Load, 5 min", RowKind::Plain},
                {"Load, 15 min", RowKind::Plain},
                {"Temperature", RowKind::Plain},
                {"Clock speed", RowKind::Plain},
                {"Power supply", RowKind::Plain},
                {"Running for", RowKind::Plain}});
    fill(kMemory, {{"RAM in use", RowKind::Bar},
                   {"RAM available", RowKind::Plain},
                   {"Swap in use", RowKind::Bar},
                   {"SD card used", RowKind::Bar},
                   {"Biggest RAM users", RowKind::Heading},
                   {"", RowKind::Item}, {"", RowKind::Item}, {"", RowKind::Item}});
    fill(kNetwork, {{"Wi-Fi network", RowKind::Plain},
                    {"Signal strength", RowKind::Plain},
                    {"IP address", RowKind::Plain},
                    {"Battery charge", RowKind::Bar},
                    {"Battery state", RowKind::Plain},
                    {"Battery voltage", RowKind::Plain},
                    {"Battery current", RowKind::Plain},
                    {"Battery temp", RowKind::Plain}});
    // Busiest programs: two columns, each a heading over five name/amount rows.
    static const char *const column_title[] = {"Top by CPU use", "Top by RAM use"};
    for (int column = 0; column < 2; ++column) {
        const int x = column * 160;
        lv_obj_t *heading = make_label(panels_[kProcesses], column_title[column], kTitleColor,
                                       &lv_font_montserrat_12);
        if (heading) lv_obj_set_pos(heading, x + 6, 1);
        for (int i = 0; i < kProcRows; ++i) {
            const int y = (i + 1) * kRowHeight + 1;
            proc_[column].name[i] = make_label(panels_[kProcesses], "", kValueColor, &lv_font_montserrat_12);
            proc_[column].value[i] = make_label(panels_[kProcesses], "", kValueColor, &lv_font_montserrat_12);
            if (proc_[column].name[i]) {
                lv_obj_set_size(proc_[column].name[i], 90, 15);
                lv_obj_set_pos(proc_[column].name[i], x + 6, y);
            }
            if (proc_[column].value[i]) {
                lv_obj_set_size(proc_[column].value[i], 58, 15);
                lv_obj_set_pos(proc_[column].value[i], x + 96, y);
                lv_obj_set_style_text_align(proc_[column].value[i], LV_TEXT_ALIGN_RIGHT, 0);
            }
        }
    }
    lv_obj_t *note = make_label(panels_[kProcesses],
                                "CPU use is a share of one core: 100 % = one core fully busy.",
                                kLabelColor, &lv_font_montserrat_10);
    if (note) {
        lv_obj_set_size(note, 308, 12);
        lv_obj_set_pos(note, 6, 7 * kRowHeight + 3);
    }
    build_graphs(snapshot_.cores);
}

// One cell per core in a two-column grid: "Core N   37 %" over a line graph of
// the last kHistory seconds (0 to 100 %). Charts read the model's history array.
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
        graph_label_[core] = make_label(panels_[kGraphs], "", kLabelColor, &lv_font_montserrat_12);
        if (graph_label_[core]) {
            lv_obj_set_size(graph_label_[core], 150, 14);
            lv_obj_set_pos(graph_label_[core], x, y);
        }
        lv_obj_t *chart = lv_chart_create(panels_[kGraphs]);
        chart_[core] = chart;
        if (!chart) continue;
        lv_obj_set_size(chart, 152, cell_h - 18);
        lv_obj_set_pos(chart, x, y + 15);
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
    if (page_ == kProcesses || page_ == kMemory)
        processes_ = sampler_.sample_processes(kProcRows);   // baseline; real rates next scan
    refresh();
}

void UISystemPage::refresh()
{
    switch (page_) {
    case kCpu: refresh_cpu(); break;
    case kGraphs: refresh_graphs(); break;
    case kMemory: refresh_memory(); break;
    case kProcesses: refresh_processes(); break;
    default: refresh_network(); break;
    }
}

void UISystemPage::refresh_cpu()
{
    const auto &s = snapshot_;
    char text[64];
    std::snprintf(text, sizeof(text), "%d %%", s.cpu_percent);
    set_row(kCpu, 0, text, s.cpu_percent, level_for(s.cpu_percent, 70, 90));
    std::snprintf(text, sizeof(text), "%.2f  (%d cores: %d.0 = fully busy)", s.load1, s.cores, s.cores);
    set_row(kCpu, 1, text);
    std::snprintf(text, sizeof(text), "%.2f", s.load5);
    set_row(kCpu, 2, text);
    std::snprintf(text, sizeof(text), "%.2f", s.load15);
    set_row(kCpu, 3, text);
    if (s.temp_c10 > -1000) std::snprintf(text, sizeof(text), "%d.%d \xC2\xB0""C", s.temp_c10 / 10, s.temp_c10 % 10);
    else std::snprintf(text, sizeof(text), "not available");
    set_row(kCpu, 4, text);
    if (s.freq_mhz > 0) std::snprintf(text, sizeof(text), "%d MHz  (maximum %d MHz)", s.freq_mhz, s.max_freq_mhz);
    else std::snprintf(text, sizeof(text), "not available");
    set_row(kCpu, 5, text);
    set_row(kCpu, 6, s.undervoltage == 1 ? "Under-voltage detected"
                  : (s.undervoltage == 0 ? "OK, no under-voltage" : "not available"));
    set_row(kCpu, 7, system_monitor::format_uptime(s.uptime_s));
}

void UISystemPage::refresh_graphs()
{
    char text[24];
    for (int core = 0; core < graph_cores_; ++core) {
        std::snprintf(text, sizeof(text), "Core %d   %d %%", core, snapshot_.core_percent[core]);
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
    const int disk = percent_of(s.disk_used_mb, s.disk_total_mb);
    std::snprintf(text, sizeof(text), "%s of %s (%d %%)",
                  system_monitor::format_size_mb(s.disk_used_mb).c_str(),
                  system_monitor::format_size_mb(s.disk_total_mb).c_str(), disk);
    set_row(kMemory, 3, text, disk, level_for(disk, 85, 95));
    for (int i = 0; i < kMemoryProcs; ++i) {
        if (i < static_cast<int>(processes_.by_ram.size())) {
            const auto &info = processes_.by_ram[i];
            std::snprintf(text, sizeof(text), "%ld MB", info.rss_mb);
            set_item(kMemory, 5 + i, info.name.substr(0, 24), text);
        } else set_item(kMemory, 5 + i, "", "");
    }
}

void UISystemPage::refresh_processes()
{
    const std::vector<system_monitor::ProcessInfo> *lists[] = {&processes_.by_cpu, &processes_.by_ram};
    char text[16];
    for (int column = 0; column < 2; ++column) {
        for (int i = 0; i < kProcRows; ++i) {
            const bool have = i < static_cast<int>(lists[column]->size());
            const auto *info = have ? &(*lists[column])[i] : nullptr;
            set_text(proc_[column].name[i], info ? info->name.substr(0, 11).c_str() : "");
            if (info) {
                if (column == 0) std::snprintf(text, sizeof(text), "%d %%", info->cpu_percent);
                else std::snprintf(text, sizeof(text), "%ld MB", info->rss_mb);
            } else text[0] = 0;
            set_text(proc_[column].value[i], text);
        }
    }
}

void UISystemPage::refresh_network()
{
    cp0_wifi_status_t wifi{};
    if (cp0_wifi_status_read(&wifi) != 0) wifi = {};
    char text[64];
    set_row(kNetwork, 0, wifi.connected ? wifi.ssid : "not connected");
    if (wifi.connected && wifi.signal < 0) std::snprintf(text, sizeof(text), "%d dBm", wifi.signal);
    else if (wifi.connected) std::snprintf(text, sizeof(text), "%d %% (100 % = strongest)", wifi.signal);
    else std::snprintf(text, sizeof(text), "no signal");
    set_row(kNetwork, 1, text);
    const std::string ip = first_ipv4();
    set_row(kNetwork, 2, ip.empty() ? "none" : ip);
    const cp0_battery_info_t battery = cp0_battery_read();
    if (!battery.valid) {
        set_row(kNetwork, 3, "not available", 0, 0);
        for (int i = 4; i < 8; ++i) set_row(kNetwork, i, "not available");
        return;
    }
    const bool charging = (battery.flags & 1) != 0;
    std::snprintf(text, sizeof(text), "%d %%", battery.soc);
    set_row(kNetwork, 3, text, battery.soc, battery.soc < 10 ? 2 : (battery.soc < 25 ? 1 : 0));
    set_row(kNetwork, 4, charging ? "Charging" : "Running on battery");
    std::snprintf(text, sizeof(text), "%.2f V", battery.voltage_mv / 1000.0);
    set_row(kNetwork, 5, text);
    std::snprintf(text, sizeof(text), "%d mA  (%s)", std::abs(battery.current_ma),
                  battery.current_ma < 0 ? "draining the battery"
                                         : (charging ? "charging the battery" : "idle"));
    set_row(kNetwork, 6, text);
    std::snprintf(text, sizeof(text), "%d.%d \xC2\xB0""C", battery.temperature_c10 / 10,
                  std::abs(battery.temperature_c10 % 10));
    set_row(kNetwork, 7, text);
}

void UISystemPage::timer_cb(lv_timer_t *timer)
{
    auto *page = static_cast<UISystemPage *>(lv_timer_get_user_data(timer));
    if (!page) return;
    page->snapshot_ = page->sampler_.sample();
    ++page->tick_;
    if ((page->page_ == kProcesses || page->page_ == kMemory) && page->tick_ % 3 == 0)
        page->processes_ = page->sampler_.sample_processes(kProcRows);
    if (page->page_ == kNetwork && page->tick_ % 5 != 1) return;   // Wi-Fi status: every 5 s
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
    case LV_KEY_ESC:
        stop_timer();
        if (navigate_home) navigate_home();
        break;
    default: break;
    }
}
