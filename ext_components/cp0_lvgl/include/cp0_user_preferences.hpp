#pragma once
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <unistd.h>
#include <fcntl.h>

inline std::string cp0_preference_path(const char *name) {
 const char *home = std::getenv("HOME");
 return std::string(home ? home : "/home/pi") + "/.config/cardputerzero/" + name + "-off";
}
inline bool cp0_preference_enabled(const char *name) {
 return ::access(cp0_preference_path(name).c_str(), F_OK) != 0;
}
inline bool cp0_preference_set(const char *name, bool enabled) {
 const auto path = cp0_preference_path(name);
 std::error_code error;
 std::filesystem::create_directories(std::filesystem::path(path).parent_path(), error);
 if (error) return false;
 if (enabled) {
  if (::unlink(path.c_str()) != 0 && errno != ENOENT) return false;
 } else {
  int fd = ::open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (fd < 0) return false;
  bool ok = ::fsync(fd) == 0;
  ::close(fd);
  if (!ok) return false;
 }
 int dir = ::open(std::filesystem::path(path).parent_path().c_str(), O_RDONLY | O_DIRECTORY);
 if (dir < 0) return false;
 bool ok = ::fsync(dir) == 0; ::close(dir); return ok;
}
