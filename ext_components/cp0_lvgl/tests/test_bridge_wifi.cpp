/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include "bridge_wifi.hpp"

#include <cassert>
#include <sstream>
#include <string>
#include <vector>

namespace {

cp0_wifi_ap_t network(const char *name, int frequency, int signal, bool saved = false, bool in_use = false)
{
    cp0_wifi_ap_t ap{};
    std::strcpy(ap.ssid, name);
    std::strcpy(ap.security, "WPA2");
    ap.frequency_mhz = frequency;
    ap.signal = signal;
    ap.saved = saved;
    ap.in_use = in_use;
    return ap;
}

std::vector<cp0_wifi_ap_t> read(const std::string &text)
{
    std::istringstream file(text);
    return bridge_wifi::read_networks(file);
}

void test_reading()
{
    const std::string home = bridge_wifi::hex("home"), office = bridge_wifi::hex("office");
    const auto found = read("5660 -73 " + home + " 1 WPA2\n"
                            "5180 -80 " + office + " 0 WPA2 Enterprise\n"
                            "2412 -40 " + home + " 1 WPA2\n"
                            "junk\n"
                            "5180 -80 zz 0 WPA2\n");
    assert(found.size() == 2);
    assert(found[0].saved && std::string(found[0].security) == "WPA2" && found[0].signal == -73);
    assert(!found[1].saved && std::string(found[1].security) == "WPA2 Enterprise");
    // A C5 service from before these fields were added.
    const auto old = read("5660 -73 " + home);
    assert(old.size() == 1 && !old[0].saved && std::string(old[0].security) == "Unknown");
}

void test_one_row_per_name()
{
    std::vector<cp0_wifi_ap_t> rows(10);
    rows[0] = network("home", 2412, 54, true, true);
    rows[1] = network("cafe", 2437, 60);
    const std::vector<cp0_wifi_ap_t> found = {
        network("office", 5260, -72), network("home", 5660, -73, true), network("office", 5500, -70)};

    int count = bridge_wifi::merge_networks(rows.data(), 2, 10, found, "");
    assert(count == 3);
    assert(std::string(rows[0].ssid) == "home" && rows[0].in_use && rows[0].saved);
    assert(rows[0].frequency_mhz == 5660 && rows[0].other_frequency_mhz == 2412 && rows[0].signal == -73);
    assert(std::string(rows[1].ssid) == "cafe" && rows[1].other_frequency_mhz == 0 && rows[1].signal == 60);
    assert(std::string(rows[2].ssid) == "office" && rows[2].frequency_mhz == 5500 && rows[2].signal == -70);
    assert(rows[2].other_frequency_mhz == 0);

    // The C5 has the internet, on another network than the built-in Wi-Fi.
    count = bridge_wifi::merge_networks(rows.data(), count, 10, {}, "office");
    assert(count == 3);
    assert(std::string(rows[0].ssid) == "office" && rows[0].in_use);
    assert(!rows[1].in_use && !rows[2].in_use);
}

void test_strongest_first()
{
    std::vector<cp0_wifi_ap_t> rows(10);
    rows[0] = network("weak", 2412, 20);          // about -90 dBm
    rows[1] = network("strong", 2437, 90);        // about -55 dBm
    const int count = bridge_wifi::merge_networks(rows.data(), 2, 10, {network("five", 5180, -70)}, "");
    assert(count == 3);
    assert(std::string(rows[0].ssid) == "strong" && std::string(rows[1].ssid) == "five");
    assert(std::string(rows[2].ssid) == "weak");
}

void test_active_network_is_always_listed()
{
    std::vector<cp0_wifi_ap_t> rows(1);
    assert(bridge_wifi::merge_networks(rows.data(), 0, 1, {}, "home") == 1);
    assert(rows[0].in_use && rows[0].saved);
    // A full list is left alone.
    assert(bridge_wifi::merge_networks(rows.data(), 1, 1, {network("cafe", 5180, -50)}, "office") == 1);
    assert(std::string(rows[0].ssid) == "home" && !rows[0].in_use);
}

} // namespace

int main()
{
    test_reading();
    test_one_row_per_name();
    test_strongest_first();
    test_active_network_is_always_listed();
}
