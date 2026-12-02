#pragma once

#include <cstdlib>
#include <fstream>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <sys/stat.h>

namespace launcher_layout {

struct HomeItem {
    bool folder;
    std::string name;
};

struct Layout {
    std::vector<HomeItem> home;
    std::vector<std::pair<std::string, std::vector<std::string>>> folders;
    std::set<std::string> hidden;
    std::vector<std::pair<std::string, std::string>> icons;
    std::vector<std::pair<std::string, std::string>> app_icons;

    std::string app_icon(const std::string &name) const
    {
        for (const auto &entry : app_icons)
            if (entry.first == name) return entry.second;
        return {};
    }

    void set_app_icon(const std::string &name, const std::string &ref)
    {
        for (auto it = app_icons.begin(); it != app_icons.end(); ++it)
            if (it->first == name) { app_icons.erase(it); break; }
        if (!ref.empty()) app_icons.emplace_back(name, ref);
    }

    std::string icon(const std::string &title) const
    {
        for (const auto &entry : icons)
            if (entry.first == title) return entry.second;
        return {};
    }

    const std::vector<std::string> *folder(const std::string &title) const
    {
        for (const auto &entry : folders)
            if (entry.first == title) return &entry.second;
        return nullptr;
    }

    std::vector<std::string> &folder_mut(const std::string &title)
    {
        for (auto &entry : folders)
            if (entry.first == title) return entry.second;
        folders.emplace_back(title, std::vector<std::string>{});
        return folders.back().second;
    }
};

inline std::string config_dir()
{
    const char *home = std::getenv("HOME");
    return std::string(home && *home ? home : "/home/pi") + "/.config/cardputerzero";
}

inline std::string layout_path() { return config_dir() + "/layout.tsv"; }

inline std::string apps_dump_path() { return config_dir() + "/launcher-apps.tsv"; }

inline std::string command_path() { return config_dir() + "/launcher-cmd"; }

inline std::vector<std::string> split_tabs(const std::string &line)
{
    std::vector<std::string> parts;
    std::size_t start = 0;
    while (true) {
        const std::size_t tab = line.find('\t', start);
        parts.push_back(line.substr(start, tab == std::string::npos ? std::string::npos : tab - start));
        if (tab == std::string::npos) break;
        start = tab + 1;
    }
    return parts;
}

inline Layout load()
{
    Layout layout;
    std::ifstream in(layout_path());
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line[0] == '#') continue;
        const auto parts = split_tabs(line);
        if (parts.size() == 3 && parts[0] == "home" && !parts[2].empty())
            layout.home.push_back({parts[1] == "folder", parts[2]});
        else if (parts.size() == 3 && parts[0] == "in" && !parts[1].empty() && !parts[2].empty())
            layout.folder_mut(parts[1]).push_back(parts[2]);
        else if (parts.size() == 2 && parts[0] == "folder" && !parts[1].empty())
            layout.folder_mut(parts[1]);
        else if (parts.size() == 3 && parts[0] == "icon" && !parts[1].empty() && !parts[2].empty())
            layout.icons.emplace_back(parts[1], parts[2]);
        else if (parts.size() == 3 && parts[0] == "appicon" && !parts[1].empty() && !parts[2].empty())
            layout.app_icons.emplace_back(parts[1], parts[2]);
        else if (parts.size() == 2 && parts[0] == "hide" && !parts[1].empty())
            layout.hidden.insert(parts[1]);
    }
    return layout;
}

inline std::string stamp()
{
    struct stat st {};
    if (stat(layout_path().c_str(), &st) != 0) return "none";
    return std::to_string(static_cast<long long>(st.st_mtime)) + ":" +
           std::to_string(static_cast<long long>(st.st_size));
}

inline bool protected_app(const std::string &name)
{
    return name == "Settings" || name == "Store";
}

} // namespace launcher_layout
