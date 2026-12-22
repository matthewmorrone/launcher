#pragma once

#include <array>
#include <charconv>
#include <string>

// "set KEY VALUE" on the launcher's command file: the web page's way to change
// a setting while the launcher runs. The launcher keeps its settings in memory,
// so editing config.json from outside would be overwritten. Only the settings
// and values the Settings app itself offers are accepted.
namespace remote_setting {

struct Setting {
    std::string key;
    int value = 0;
};

inline bool allowed(const std::string &key, int value)
{
    if (key == "dark_time" || key == "lock_time") {
        for (int seconds : std::array<int, 5>{0, 10, 30, 60, 300})
            if (value == seconds) return true;
        return false;
    }
    if (key == "brightness") return value >= 10 && value <= 100 && value % 10 == 0;
    if (key == "home_columns") return value == 0 || value == 1;
    return false;
}

inline bool parse(const std::string &text, Setting &out)
{
    const auto space = text.find(' ');
    if (space == std::string::npos) return false;
    const char *begin = text.data() + space + 1;
    const char *end = text.data() + text.size();
    int value = 0;
    const auto result = std::from_chars(begin, end, value);
    if (result.ec != std::errc{} || result.ptr != end) return false;
    const std::string key = text.substr(0, space);
    if (!allowed(key, value)) return false;
    out = {key, value};
    return true;
}

} // namespace remote_setting
