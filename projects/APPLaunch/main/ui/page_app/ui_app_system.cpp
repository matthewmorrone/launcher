/*
 * SPDX-License-Identifier: MIT
 */

#define APP_PAGE_IMPLEMENTATION_UNIT
#include "ui_app_system.hpp"

#include "cp0_lvgl_app.h"
#include "input_keys.h"

#include <arpa/inet.h>
#include <cstdio>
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
constexpr int kRowHeight = 18;
constexpr int kBodyTop = 20;

const char *const kPageNames[] = {"CPU", "Memory", "Processes", "Network & power"};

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
    build();
    if (root_screen_ && background_) {
        lv_obj_add_event_cb(root_screen_, key_cb, LV_EVENT_ALL, this);
        sampler_.sample();                 // prime the CPU counters
        snapshot_ = sampler_.sample();
        show_page(0);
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
                                         bool with_bar)
{
    Row row;
    const int y = index * kRowHeight + 2;
    row.label = make_label(panel, label, kLabelColor, &lv_font_montserrat_12);
    if (row.label) {
        lv_obj_set_size(row.label, 58, 16);
        lv_obj_set_pos(row.label, 6, y);
    }
    int value_x = 66;
    if (with_bar) {
        row.bar = lv_bar_create(panel);
        if (row.bar) {
            lv_obj_set_size(row.bar, 100, 7);
            lv_obj_set_pos(row.bar, 66, y + 4);
            lv_bar_set_range(row.bar, 0, 100);
            lv_obj_set_style_radius(row.bar, 3, LV_PART_MAIN);
            lv_obj_set_style_radius(row.bar, 3, LV_PART_INDICATOR);
            lv_obj_set_style_bg_color(row.bar, lv_color_hex(kTrackColor), LV_PART_MAIN);
            lv_obj_set_style_bg_opa(row.bar, LV_OPA_COVER, LV_PART_MAIN);
            lv_obj_set_style_bg_color(row.bar, lv_color_hex(kOk), LV_PART_INDICATOR);
            lv_obj_set_style_bg_opa(row.bar, LV_OPA_COVER, LV_PART_INDICATOR);
            lv_obj_set_style_anim_duration(row.bar, 0, 0);
        }
        value_x = 172;
    }
    row.value = make_label(panel, "", kValueColor, &lv_font_montserrat_12);
    if (row.value) {
        lv_obj_set_size(row.value, 320 - value_x - 4, 16);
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
        lv_obj_set_size(title_, 200, 18);
        lv_obj_set_pos(title_, 6, 1);
    }
    pager_ = make_label(background_, "", kLabelColor, &lv_font_montserrat_12);
    if (pager_) {
        lv_obj_set_size(pager_, 90, 16);
        lv_obj_set_pos(pager_, 224, 2);
        lv_obj_set_style_text_align(pager_, LV_TEXT_ALIGN_RIGHT, 0);
    }
    for (int page = 0; page < kPages; ++page) {
        panels_[page] = make_panel(kBodyTop);
        if (!panels_[page]) return;
    }
    static const char *const cpu_labels[] = {"CPU", "Cores", "Load", "Temp", "Clock", "Power", "Uptime"};
    for (int i = 0; i < kRows; ++i) rows_[0][i] = make_row(panels_[0], i, cpu_labels[i], i == 0);
    static const char *const mem_labels[] = {"RAM", "Free", "Cache", "Swap", "SD card"};
    for (int i = 0; i < 5; ++i)
        rows_[1][i] = make_row(panels_[1], i, mem_labels[i], i == 0 || i == 3 || i == 4);
    static const char *const net_labels[] = {"Wi-Fi", "Signal", "IP", "Battery", "Charge", "Power", "Temp"};
    for (int i = 0; i < kRows; ++i) rows_[3][i] = make_row(panels_[3], i, net_labels[i], i == 4);
    // Processes: two columns of name + value.
    static const char *const column_title[] = {"By CPU", "By RAM"};
    for (int column = 0; column < 2; ++column) {
        const int x = column * 160;
        lv_obj_t *heading = make_label(panels_[2], column_title[column], kLabelColor,
                                       &lv_font_montserrat_12);
        if (heading) lv_obj_set_pos(heading, x + 6, 2);
        for (int i = 0; i < kProcRows; ++i) {
            const int y = (i + 1) * kRowHeight + 2;
            proc_[column].name[i] = make_label(panels_[2], "", kValueColor, &lv_font_montserrat_12);
            proc_[column].value[i] = make_label(panels_[2], "", kValueColor, &lv_font_montserrat_12);
            if (proc_[column].name[i]) {
                lv_obj_set_size(proc_[column].name[i], 92, 16);
                lv_obj_set_pos(proc_[column].name[i], x + 6, y);
            }
            if (proc_[column].value[i]) {
                lv_obj_set_size(proc_[column].value[i], 54, 16);
                lv_obj_set_pos(proc_[column].value[i], x + 98, y);
                lv_obj_set_style_text_align(proc_[column].value[i], LV_TEXT_ALIGN_RIGHT, 0);
            }
        }
    }
}

void UISystemPage::set_row(int page, int index, const std::string &value, int bar_percent,
                           int level)
{
    Row &row = rows_[page][index];
    if (row.value && value != lv_label_get_text(row.value)) lv_label_set_text(row.value, value.c_str());
    if (row.bar && bar_percent >= 0) {
        lv_bar_set_value(row.bar, bar_percent, LV_ANIM_OFF);
        lv_obj_set_style_bg_color(row.bar, lv_color_hex(level_color(level)), LV_PART_INDICATOR);
    }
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
    if (title_) lv_label_set_text(title_, kPageNames[page_]);
    std::snprintf(text, sizeof(text), LV_SYMBOL_LEFT " %d/%d " LV_SYMBOL_RIGHT, page_ + 1, kPages);
    if (pager_) lv_label_set_text(pager_, text);
    tick_ = 0;
    if (page_ == 2) {
        processes_ = sampler_.sample_processes(kProcRows);   // baseline; real rates next scan
    }
    refresh();
}

void UISystemPage::refresh()
{
    switch (page_) {
    case 0: refresh_cpu(); break;
    case 1: refresh_memory(); break;
    case 2: refresh_processes(); break;
    default: refresh_network(); break;
    }
}

void UISystemPage::refresh_cpu()
{
    const auto &s = snapshot_;
    char text[64];
    std::snprintf(text, sizeof(text), "%d%%", s.cpu_percent);
    set_row(0, 0, text, s.cpu_percent, level_for(s.cpu_percent, 70, 90));
    std::string cores;
    for (int i = 0; i < s.cores && i < system_monitor::kMaxCores; ++i) {
        std::snprintf(text, sizeof(text), "%s%d", i ? " | " : "", s.core_percent[i]);
        cores += text;
    }
    set_row(0, 1, cores + " %");
    std::snprintf(text, sizeof(text), "%.2f  %.2f  %.2f  (%d cores)", s.load1, s.load5,
                  s.load15, s.cores);
    set_row(0, 2, text);
    if (s.temp_c10 > -1000) std::snprintf(text, sizeof(text), "%d.%d \xC2\xB0""C", s.temp_c10 / 10, s.temp_c10 % 10);
    else std::snprintf(text, sizeof(text), "not available");
    set_row(0, 3, text);
    if (s.freq_mhz > 0) std::snprintf(text, sizeof(text), "%d MHz (max %d MHz)", s.freq_mhz, s.max_freq_mhz);
    else std::snprintf(text, sizeof(text), "not available");
    set_row(0, 4, text);
    set_row(0, 5, s.undervoltage == 1 ? "Under-voltage detected"
                  : (s.undervoltage == 0 ? "OK" : "not available"));
    set_row(0, 6, system_monitor::format_uptime(s.uptime_s));
}

void UISystemPage::refresh_memory()
{
    const auto &s = snapshot_;
    char text[64];
    const int ram = percent_of(s.mem_used_mb, s.mem_total_mb);
    std::snprintf(text, sizeof(text), "%ld / %ld MB", s.mem_used_mb, s.mem_total_mb);
    set_row(1, 0, text, ram, level_for(ram, 75, 90));
    std::snprintf(text, sizeof(text), "%ld MB available", s.mem_available_mb);
    set_row(1, 1, text);
    std::snprintf(text, sizeof(text), "%ld MB", s.mem_cached_mb);
    set_row(1, 2, text);
    const int swap = percent_of(s.swap_used_mb, s.swap_total_mb);
    std::snprintf(text, sizeof(text), "%s / %s", system_monitor::format_size_mb(s.swap_used_mb).c_str(),
                  system_monitor::format_size_mb(s.swap_total_mb).c_str());
    set_row(1, 3, text, swap, level_for(static_cast<double>(s.swap_used_mb), 512, 1024));
    const int disk = percent_of(s.disk_used_mb, s.disk_total_mb);
    std::snprintf(text, sizeof(text), "%s / %s", system_monitor::format_size_mb(s.disk_used_mb).c_str(),
                  system_monitor::format_size_mb(s.disk_total_mb).c_str());
    set_row(1, 4, text, disk, level_for(disk, 85, 95));
}

void UISystemPage::refresh_processes()
{
    const std::vector<system_monitor::ProcessInfo> *lists[] = {&processes_.by_cpu, &processes_.by_ram};
    char text[16];
    for (int column = 0; column < 2; ++column) {
        for (int i = 0; i < kProcRows; ++i) {
            const bool have = i < static_cast<int>(lists[column]->size());
            const auto *info = have ? &(*lists[column])[i] : nullptr;
            if (proc_[column].name[i])
                lv_label_set_text(proc_[column].name[i],
                                  info ? info->name.substr(0, 10).c_str() : "");
            if (info) {
                if (column == 0) std::snprintf(text, sizeof(text), "%d%%", info->cpu_percent);
                else std::snprintf(text, sizeof(text), "%ld MB", info->rss_mb);
            } else text[0] = 0;
            if (proc_[column].value[i]) lv_label_set_text(proc_[column].value[i], text);
        }
    }
}

void UISystemPage::refresh_network()
{
    cp0_wifi_status_t wifi{};
    if (cp0_wifi_status_read(&wifi) != 0) wifi = {};
    char text[64];
    set_row(3, 0, wifi.connected ? wifi.ssid : "not connected");
    if (wifi.connected && wifi.signal < 0) std::snprintf(text, sizeof(text), "%d dBm", wifi.signal);
    else if (wifi.connected) std::snprintf(text, sizeof(text), "%d %%", wifi.signal);
    else std::snprintf(text, sizeof(text), "-");
    set_row(3, 1, text);
    const std::string ip = first_ipv4();
    set_row(3, 2, ip.empty() ? "-" : ip);
    const cp0_battery_info_t battery = cp0_battery_read();
    if (!battery.valid) {
        set_row(3, 3, "not available");
        set_row(3, 4, "-", 0, 0);
        set_row(3, 5, "-");
        set_row(3, 6, "-");
        return;
    }
    const bool charging = (battery.flags & 1) != 0;
    set_row(3, 3, charging ? "Charging" : "Discharging");
    std::snprintf(text, sizeof(text), "%d%%", battery.soc);
    set_row(3, 4, text, battery.soc, battery.soc < 10 ? 2 : (battery.soc < 25 ? 1 : 0));
    std::snprintf(text, sizeof(text), "%.2f V  %d mA", battery.voltage_mv / 1000.0, battery.current_ma);
    set_row(3, 5, text);
    std::snprintf(text, sizeof(text), "%d.%d \xC2\xB0""C", battery.temperature_c10 / 10,
                  std::abs(battery.temperature_c10 % 10));
    set_row(3, 6, text);
}

void UISystemPage::timer_cb(lv_timer_t *timer)
{
    auto *page = static_cast<UISystemPage *>(lv_timer_get_user_data(timer));
    if (!page) return;
    page->snapshot_ = page->sampler_.sample();
    ++page->tick_;
    if (page->page_ == 2 && page->tick_ % 3 == 0)
        page->processes_ = page->sampler_.sample_processes(kProcRows);
    if (page->page_ == 3 && page->tick_ % 5 != 1) return;   // Wi-Fi status: every 5 s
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
