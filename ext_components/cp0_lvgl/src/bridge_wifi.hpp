#pragma once
#include "cp0_lvgl_app.h"
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#include <fstream>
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
inline std::vector<cp0_wifi_ap_t> networks() {
 std::ifstream file("/run/waveshare/scan.txt");int freq,rssi;std::string encoded;std::vector<cp0_wifi_ap_t> out;
 while(file>>freq>>rssi>>encoded){std::string name=unhex(encoded);if(name.empty()||name.size()>=CP0_WIFI_SSID_MAX||freq<4900)continue;
 cp0_wifi_ap_t ap{};std::strncpy(ap.ssid,name.c_str(),sizeof(ap.ssid)-1);ap.frequency_mhz=freq;ap.signal=rssi;std::strcpy(ap.security,"Unknown");out.push_back(ap);}
 return out;
}
inline int merge(cp0_wifi_ap_t *entries,int count,int capacity) {
 send("{\"command\":\"ui scan\"}");count=std::max(count,0);
 std::string selected,ip;bool external=active(selected,ip);
 if(external)for(int i=0;i<count;++i)entries[i].in_use=0;
 for(auto ap:networks()) {
  ap.in_use=external&&selected==ap.ssid;
  bool duplicate=false;for(int i=0;i<count;++i)if(std::string(entries[i].ssid)==ap.ssid&&entries[i].frequency_mhz>=4900){duplicate=true;break;}
  if(!duplicate&&count<capacity)entries[count++]=ap;
 }
 if(external && count<capacity && std::none_of(entries,entries+count,[](const cp0_wifi_ap_t &a){return a.in_use;})) {
  cp0_wifi_ap_t ap{};std::strncpy(ap.ssid,selected.c_str(),sizeof(ap.ssid)-1);ap.in_use=1;ap.saved=1;ap.frequency_mhz=5000;std::strcpy(ap.security,"Saved");entries[count++]=ap;
 }
 std::stable_sort(entries,entries+count,[](const cp0_wifi_ap_t &a,const cp0_wifi_ap_t &b){return a.in_use&&!b.in_use;});return count;
}
inline bool available(const std::string &ssid) {for(const auto &ap:networks())if(ssid==ap.ssid)return true;return false;}
inline int connect(const std::string &ssid,const std::string &password) {
 auto token=std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
 if(!send("{\"command\":\"ui connect\",\"ssid\":\""+hex(ssid)+"\",\"password\":\""+hex(password)+"\",\"token\":\""+token+"\"}"))return -1;
 for(int i=0;i<150;++i){std::ifstream f("/run/waveshare/connection.txt");std::string id;int result=0;if(f>>id>>result&&id==token){if(result==1)return 0;if(result<0)return -1;}std::this_thread::sleep_for(std::chrono::milliseconds(200));}return -1;
}
}
