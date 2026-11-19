/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#define APP_PAGE_IMPLEMENTATION_UNIT
#include "ui_app_ip_panel.hpp"

#include "cp0_lvgl_app.h"
#include "input_keys.h"
#include "../model/ip_panel_shortcut_action.hpp"

#include <utility>
#include <ifaddrs.h>
#include <arpa/inet.h>
#include <net/if.h>
#include <fstream>
#include <sys/stat.h>
#include <ctime>

UIIpPanelPage::UIIpPanelPage() : AppPage()
{
    try {
        set_page_title("IP INFO");
        create_ui();
        if (root_screen_ && ip_panel_view_ready(background_, list_container_))
            event_handler_init();
    } catch (...) {
        refresh_enabled_ = false;
        try {
            refresh_timer_.stop();
        } catch (...) {
        }
        lv_obj_t *background = background_;
        detach_delete_callbacks();
        if (background) lv_obj_delete(background);
    }
}

UIIpPanelPage::~UIIpPanelPage()
{
    refresh_timer_.stop();
    detach_delete_callbacks();
    if (root_screen_)
        lv_obj_remove_event_cb_with_user_data(
            root_screen_, UIIpPanelPage::static_lvgl_handler, this);
}

bool UIIpPanelPage::fetch_iface_list()
{
    std::vector<IpInterfaceInfo> interfaces;
    struct ifaddrs *addresses = nullptr;
    if (getifaddrs(&addresses) != 0) return false;
    std::string ssid, band, ignored;
    struct stat info{};
    if (stat("/run/waveshare/network.txt", &info) == 0 && std::time(nullptr) - info.st_mtime < 15) {
        std::ifstream network("/run/waveshare/network.txt");
        std::getline(network, ignored); std::getline(network, ssid); std::getline(network, band);
    }
    for (auto *entry = addresses; entry; entry = entry->ifa_next) {
        if (!entry->ifa_addr || entry->ifa_addr->sa_family != AF_INET ||
            (entry->ifa_flags & IFF_LOOPBACK)) continue;
        char ip[INET_ADDRSTRLEN]{};
        inet_ntop(AF_INET, &reinterpret_cast<sockaddr_in *>(entry->ifa_addr)->sin_addr, ip, sizeof(ip));
        std::string name = entry->ifa_name;
        std::string details;
        if (name == "wlan0") details = ssid.empty() ? "Band unknown" : ssid + " / " + band;
        else if (name == "waveshare0") {
            std::ifstream link("/run/waveshare/link.status"); int online = 0, channel = 0, rssi = 0;
            link >> online >> channel >> rssi;
            details = std::string(online ? "Internet / " : "No internet / ") +
                      (channel > 14 ? "5 GHz" : channel ? "2.4 GHz" : "Connecting") + " / Ch " + std::to_string(channel);
        } else details = "Ethernet / IPv4";
        interfaces.push_back({name, ip, details, (entry->ifa_flags & IFF_UP) != 0});
    }
    freeifaddrs(addresses);
    return model_.apply_refresh(true, std::move(interfaces));
}

void UIIpPanelPage::static_timer_cb(lv_timer_t *timer) noexcept
{
    auto *page = static_cast<UIIpPanelPage *>(lv_timer_get_user_data(timer));
    if (!page) return;
    try {
        if (ip_panel_refresh_callback_allowed(
                page->refresh_timer_.current(timer), page->refresh_enabled_))
            page->on_timer_refresh();
    } catch (...) {
        page->refresh_enabled_ = false;
    }
}

void UIIpPanelPage::on_timer_refresh()
{
    if (fetch_iface_list()) build_list_rows();
}

void UIIpPanelPage::event_handler_init()
{
    if (!root_screen_) return;
    lv_obj_add_event_cb(root_screen_, UIIpPanelPage::static_lvgl_handler, LV_EVENT_ALL, this);
}

void UIIpPanelPage::static_lvgl_handler(lv_event_t *event) noexcept
{
    if (!event) return;
    auto *page = static_cast<UIIpPanelPage *>(lv_event_get_user_data(event));
    if (!page || !ip_panel_root_callback_allowed(
            lv_event_get_current_target(event), page->root_screen_)) return;
    try {
        page->event_handler(event);
    } catch (...) {
        page->refresh_enabled_ = false;
        page->refresh_timer_.stop();
    }
}

uint32_t UIIpPanelPage::fzxc_to_lv_arrow(uint32_t key)
{
    switch (key) {
    case KEY_F: return LV_KEY_UP;
    case KEY_X: return LV_KEY_DOWN;
    case KEY_Z: return LV_KEY_LEFT;
    case KEY_C: return LV_KEY_RIGHT;
    default: return key;
    }
}

void UIIpPanelPage::event_handler(lv_event_t *event)
{
    if (lv_event_get_code(event) == LV_EVENT_DELETE &&
        lv_event_get_target(event) == lv_event_get_current_target(event)) {
        refresh_timer_.stop();
        list_container_ = nullptr;
        help_container_ = nullptr;
        return;
    }

    const struct key_item *item = launcher_ui::events::keyboard_item(event);
    if (view_state_ == ViewState::MAIN && launcher_ui::events::is_key_pressed(event) &&
        ip_panel_shortcut_action(item) == IpPanelShortcutAction::SHOW_HELP) {
        show_help();
        return;
    }

    if (lv_event_get_code(event) == static_cast<lv_event_code_t>(LV_EVENT_KEYBOARD)) {
        // The matching LV_EVENT_KEY release below owns navigation and closes
        // the help view without also returning home from the page.
        return;
    }
    if (lv_event_get_code(event) != LV_EVENT_KEY) return;

    if (view_state_ == ViewState::HELP) {
        if (fzxc_to_lv_arrow(lv_event_get_key(event)) == LV_KEY_ESC)
            close_help();
        return;
    }

    switch (fzxc_to_lv_arrow(lv_event_get_key(event))) {
    case LV_KEY_UP:
        if (model_.select_previous()) build_list_rows();
        break;
    case LV_KEY_DOWN:
        if (model_.select_next()) build_list_rows();
        break;
    case LV_KEY_ESC:
        refresh_timer_.stop();
        if (navigate_home) navigate_home();
        break;
    default:
        break;
    }
}

void UIIpPanelPage::static_owned_obj_delete_cb(lv_event_t *event) noexcept
{
    UIIpPanelPage *self = nullptr;
    try {
        if (!event || !ip_panel_owned_delete_callback_allowed(
                lv_event_get_target(event), lv_event_get_current_target(event)))
            return;
        self = static_cast<UIIpPanelPage *>(lv_event_get_user_data(event));
        if (!self) return;
        lv_obj_t *deleted = static_cast<lv_obj_t *>(lv_event_get_target(event));
        if (deleted == self->background_) {
            self->background_ = nullptr;
            self->list_container_ = nullptr;
            self->help_container_ = nullptr;
            self->refresh_enabled_ = false;
            self->refresh_timer_.stop();
        } else if (deleted == self->list_container_) {
            self->list_container_ = nullptr;
            self->refresh_enabled_ = false;
            self->refresh_timer_.stop();
        } else if (deleted == self->help_container_) {
            self->help_container_ = nullptr;
        }
    } catch (...) {
        if (self) self->refresh_enabled_ = false;
    }
}

void UIIpPanelPage::detach_delete_callbacks()
{
    if (help_container_)
        lv_obj_remove_event_cb_with_user_data(
            help_container_, static_owned_obj_delete_cb, this);
    if (list_container_)
        lv_obj_remove_event_cb_with_user_data(
            list_container_, static_owned_obj_delete_cb, this);
    if (background_)
        lv_obj_remove_event_cb_with_user_data(
            background_, static_owned_obj_delete_cb, this);
    list_container_ = nullptr;
    help_container_ = nullptr;
    background_ = nullptr;
}
