/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include "hal_lvgl_bsp.h"
#include "commount.h"
#include "bridge_wifi.hpp"
#include "cp0_lvgl_app.h"
#include "cp0_network_api_contract.hpp"
#include "cp0_integer_codec.hpp"
#include "cp0_sync_signal.hpp"
#include "lvgl/lvgl.h"
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <atomic>
#include <thread>
#include <string>
#include <cstdio>

#define def_hal_fun(arg, name) eventpp::CallbackList<arg> name;
#include "signal_register_plan.h"
#undef def_hal_fun

eventpp::EventQueue<CP0_C_EVENT_t, void(const std::list<std::string>)> cp0_task_queue;

extern "C" int cp0_wifi_status_read(cp0_wifi_status_t *status)
{
    if (!status)
        return -1;

    *status = {};
    int result = -1;
    cp0::signal::invoke_noexcept([&] { cp0_signal_wifi_api({"Status"}, [&](int code, std::string data) {
        if (code != 0 || !cp0::network::decode_status_payload(data, *status)) {
            result = code != 0 ? code : -1;
            return;
        }
        result = 0;
    }); });
    std::string bridge_ssid, bridge_ip;
    if (bridge_wifi::active(bridge_ssid, bridge_ip)) {status->connected=1;std::strncpy(status->ssid,bridge_ssid.c_str(),sizeof(status->ssid)-1);std::strncpy(status->ip,bridge_ip.c_str(),sizeof(status->ip)-1);result=0;}
    return result;
}

namespace {

int wifi_command(const std::list<std::string> &args)
{
    int result = -1;
    cp0::signal::invoke_noexcept([&] {
        cp0_signal_wifi_api(args, [&](int code, std::string) { result = code; });
    });
    return result;
}

} // namespace

extern "C" int cp0_wifi_scan(cp0_wifi_ap_t *entries, int max_entries)
{
    if (!entries || max_entries <= 0)
        return 0;
    std::fill_n(entries, static_cast<size_t>(max_entries), cp0_wifi_ap_t{});
    const int request_limit = std::min(max_entries, CP0_WIFI_AP_MAX);
    int count = CP0_WIFI_ERROR_SERVICE;
    cp0::signal::invoke_noexcept([&] { cp0_signal_wifi_api({"Scan", std::to_string(request_limit)}, [&](int code, std::string data) {
        if (code < 0) {
            count = code;
            return;
        }
        count = cp0::network::decode_scan_payload(data, entries, max_entries);
    }); });
    return bridge_wifi::merge(entries, count, request_limit);
}

extern "C" int cp0_wifi_connect(const char *ssid, const char *password)
{
    if (!ssid || !ssid[0])
        return -1;
    const bool with_password = password && password[0];
    if (bridge_wifi::available(ssid)) {
        const int result = bridge_wifi::connect(ssid, with_password ? password : "");
        if (result == 0) return 0;
        // Trying again on the built-in Wi-Fi would drop its connection to this
        // same network and delete the password that works.
        cp0_wifi_status_t status{};
        if (cp0_wifi_status_read(&status) == 0 && status.connected && status.ip[0] && !std::strcmp(status.ssid, ssid))
            return with_password ? result : 0;
    }
    const int result = with_password ? wifi_command({"Connect", ssid, password})
                                     : wifi_command({"Connect", ssid});
    // The C5 follows the built-in Wi-Fi within a few seconds. Until then the
    // status would still name the network the C5 is leaving.
    std::string active, ip;
    for (int i = 0; result == 0 && i < 50 && bridge_wifi::active(active, ip) && active != ssid; ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
    return result;
}

extern "C" int cp0_wifi_connect_hidden(const char *ssid, const char *password)
{
    if (!ssid || !ssid[0])
        return -1;
    return password && password[0] ? wifi_command({"ConnectHidden", ssid, password})
                                   : wifi_command({"ConnectHidden", ssid});
}

extern "C" int cp0_wifi_profile_forget(const char *ssid)
{
    return ssid && ssid[0] ? wifi_command({"ProfileForget", ssid}) : -1;
}

extern "C" int cp0_wifi_profile_exists(const char *ssid)
{
    return ssid && ssid[0] ? wifi_command({"ProfileExists", ssid}) : 0;
}

extern "C" int cp0_wifi_disconnect_active(void)
{
    return wifi_command({"ProfileDisconnectActive"});
}

extern "C" int cp0_wifi_radio_enabled(void)
{
    return wifi_command({"RadioEnabled"});
}

extern "C" int cp0_wifi_radio_set_enabled(int enabled)
{
    return wifi_command({"RadioSetEnabled", enabled ? "on" : "off"});
}
static std::atomic_bool queue_run_flage{true};
extern "C" void init_lvgl_event_cpp()
{
    // cp0_task_queue.appendListener(CP0_C_EVENT_END, [](const std::list<std::string> args)
    //                               { queue_run_flage = false; });
    // std::thread t([]()
    //               {
    //     while (queue_run_flage.load()) {
    //         cp0_task_queue.wait();
    //         cp0_task_queue.process();
    //     } });
    // t.detach();
}

static int config_get_int(const char *key, int default_val)
{
    int val = default_val;
    cp0::signal::invoke_noexcept([&] { cp0_signal_config_api({"GetInt", key ? std::string(key) : std::string(), std::to_string(default_val)},
                          [&](int code, std::string data) {
                              int parsed = 0;
                              if (code == 0 && cp0_integer_codec::parse_int(data, parsed))
                                  val = parsed;
                          }); });
    return val;
}

static void saved_volume_write(int val)
{
    cp0::signal::invoke_noexcept([&] {
        cp0_signal_audio_api({"VolumeWrite", std::to_string(val)}, nullptr);
    });
}

static void saved_gpio_write(const char *name)
{
    const int value = config_get_int(name, -1);
    if (value != 0 && value != 1)
        return;
    cp0::signal::invoke_noexcept([&] {
        cp0_signal_settings_api({"GpioSet", name, std::to_string(value)}, nullptr);
    });
}

extern "C" void init_lvgl_saved_settings()
{
    int saved_bright = config_get_int("brightness", -1);
    if (saved_bright > 0)
        cp0_backlight_write(saved_bright);

    int saved_vol = config_get_int("volume", -1);
    if (saved_vol >= 0)
        saved_volume_write(saved_vol);

    saved_gpio_write("extport_usb");
    saved_gpio_write("extport_5vout");
}
