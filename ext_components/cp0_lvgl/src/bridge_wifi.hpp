#pragma once
#include "cp0_lvgl_app.h"
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <sys/stat.h>
#include <ctime>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <thread>
#include <chrono>
#include <cstring>
#include <algorithm>

namespace bridge_wifi {
inline bool send(const std::string &message) {
 int fd=socket(AF_UNIX,SOCK_DGRAM,0); if(fd<0)return false;
 sockaddr_un addr{};addr.sun_family=AF_UNIX;std::strcpy(addr.sun_path,"/run/waveshare/control.sock");
 bool ok=sendto(fd,message.data(),message.size(),0,reinterpret_cast<sockaddr *>(&addr),sizeof(addr))==(ssize_t)message.size();close(fd);return ok;
}
inline std::string hex(const std::string &value) {
 std::string out; const char *digits="0123456789abcdef";
 for(unsigned char c:value){out+=digits[c>>4];out+=digits[c&15];}return out;
}
inline std::string unhex(const std::string &value) {
 std::string out;if(value.size()%2)return out;
 auto digit=[](char c){return c>='0'&&c<='9'?c-'0':c>='a'&&c<='f'?c-'a'+10:-1;};
 for(size_t i=0;i<value.size();i+=2){int a=digit(value[i]),b=digit(value[i+1]);if(a<0||b<0)return {};out+=char(a*16+b);}return out;
}
inline bool active(std::string &ssid,std::string &ip) {
 std::ifstream file("/run/waveshare/active.txt");return bool(std::getline(file,ssid)&&!ssid.empty()&&std::getline(file,ip));
}
// Each line is: frequency, dBm, name in hex, whether it is saved, security type.
inline std::vector<cp0_wifi_ap_t> read_networks(std::istream &file) {
 std::vector<cp0_wifi_ap_t> out;
 std::string line;
 while (std::getline(file, line)) {
  std::istringstream fields(line);
  int frequency = 0, rssi = 0, saved = 0;
  std::string encoded, security;
  if (!(fields >> frequency >> rssi >> encoded) || frequency < 4900) continue;
  if (!(fields >> saved >> std::ws) || !std::getline(fields, security)) security = "Unknown";
  const std::string name = unhex(encoded);
  if (name.empty() || name.size() >= CP0_WIFI_SSID_MAX) continue;
  cp0_wifi_ap_t ap{};
  std::strncpy(ap.ssid, name.c_str(), sizeof(ap.ssid) - 1);
  std::strncpy(ap.security, security.c_str(), sizeof(ap.security) - 1);
  ap.frequency_mhz = frequency;
  ap.signal = rssi;
  ap.saved = saved;
  out.push_back(ap);
 }
 return out;
}
inline std::vector<cp0_wifi_ap_t> networks() {
 // The C5 service rewrites this every half second while it runs. An older file
 // lists networks from a C5 that is no longer plugged in.
 struct stat info{};
 if (stat("/run/waveshare/scan.txt", &info) != 0 || std::time(nullptr) - info.st_mtime > 10) return {};
 std::ifstream file("/run/waveshare/scan.txt");
 return read_networks(file);
}
// nmcli reports signal as a percentage, the C5 in dBm. NetworkManager derives the
// percentage as 2 * (dBm + 100), so this puts both on the dBm scale for sorting.
inline int signal_dbm(const cp0_wifi_ap_t &ap) { return ap.signal < 0 ? ap.signal : ap.signal / 2 - 100; }
// Adds what the C5 hears to what the built-in Wi-Fi hears, with one entry per name.
// `active` is the network the C5 has the internet on, empty if none.
inline int merge_networks(cp0_wifi_ap_t *entries, int count, int capacity,
                          const std::vector<cp0_wifi_ap_t> &found, const std::string &active) {
 const auto by_name = [&](const char *name) {
  return std::find_if(entries, entries + count, [&](const cp0_wifi_ap_t &entry) { return !std::strcmp(entry.ssid, name); });
 };
 if (!active.empty())
  for (int i = 0; i < count; ++i) entries[i].in_use = 0;
 for (const auto &ap : found) {
  auto *entry = by_name(ap.ssid);
  if (entry == entries + count) {
   if (count < capacity) entries[count++] = ap;
  } else if (entry->frequency_mhz < 4900) {
   // Picking this network uses the C5, so show how well the C5 hears it.
   entry->other_frequency_mhz = entry->frequency_mhz;
   entry->frequency_mhz = ap.frequency_mhz;
   entry->signal = ap.signal;
   entry->saved = entry->saved || ap.saved;
  } else if (ap.signal > entry->signal) {
   // Another access point or channel of the same network.
   entry->signal = ap.signal;
   entry->frequency_mhz = ap.frequency_mhz;
  }
 }
 if (!active.empty()) {
  auto *entry = by_name(active.c_str());
  if (entry == entries + count && count < capacity) {
   cp0_wifi_ap_t ap{};
   std::strncpy(ap.ssid, active.c_str(), sizeof(ap.ssid) - 1);
   ap.saved = 1;
   ap.frequency_mhz = 5000;
   std::strcpy(ap.security, "Saved");
   entries[count++] = ap;
  }
  if (entry != entries + count) entry->in_use = 1;
 }
 // The network in use first, then the strongest.
 std::stable_sort(entries, entries + count, [](const cp0_wifi_ap_t &a, const cp0_wifi_ap_t &b) {
  if (bool(a.in_use) != bool(b.in_use)) return bool(a.in_use);
  return signal_dbm(a) > signal_dbm(b);
 });
 return count;
}
inline int merge(cp0_wifi_ap_t *entries, int count, int capacity) {
 send("{\"command\":\"ui scan\"}");
 std::string selected, ip;
 if (!active(selected, ip)) selected.clear();
 return merge_networks(entries, std::max(count, 0), capacity, networks(), selected);
}
inline bool available(const std::string &ssid) {for(const auto &ap:networks())if(ssid==ap.ssid)return true;return false;}
inline int connect(const std::string &ssid,const std::string &password) {
 auto token=std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
 if(!send("{\"command\":\"ui connect\",\"ssid\":\""+hex(ssid)+"\",\"password\":\""+hex(password)+"\",\"token\":\""+token+"\"}"))return -1;
 for(int i=0;i<150;++i){std::ifstream f("/run/waveshare/connection.txt");std::string id;int result=0;if(f>>id>>result&&id==token){if(result==1)return 0;if(result<0)return result;}std::this_thread::sleep_for(std::chrono::milliseconds(200));}return -1;
}
}
