#pragma once
#include "launcher_layout.hpp"
#include <algorithm>
#include <cerrno>
#include <cstring>
#include <cstdio>
#include <filesystem>
#include <sstream>
#include <unistd.h>

namespace folder_edit {
inline std::string rename(launcher_layout::Layout &layout, const std::string &old, std::string name)
{
    const auto first = name.find_first_not_of(" ");
    if (first == std::string::npos) return "Enter a folder name";
    name = name.substr(first, name.find_last_not_of(" ") - first + 1);
    if (name.size() > 48 || name.find_first_of("\t\r\n") != std::string::npos)
        return "Name must be 1-48 characters";
    if (name != old && layout.folder(name)) return "That folder already exists";
    for (auto &entry : layout.folders) if (entry.first == old) entry.first = name;
    for (auto &entry : layout.home) if (entry.folder && entry.name == old) entry.name = name;
    for (auto &entry : layout.icons) if (entry.first == old) entry.first = name;
    return {};
}
// past_apps: skip over loose home apps, for the layout where only folders have
// a visible order.
inline bool move(launcher_layout::Layout &layout, const std::string &name, int direction,
                 bool past_apps = false)
{
    for (std::size_t i = 0; i < layout.home.size(); ++i) {
        if (!layout.home[i].folder || layout.home[i].name != name) continue;
        if ((direction < 0 && i == 0) || (direction > 0 && i + 1 == layout.home.size())) return false;
        std::size_t target = direction < 0 ? i - 1 : i + 1;
        while (past_apps && !layout.home[target].folder) {
            if ((direction < 0 && target == 0) || (direction > 0 && target + 1 == layout.home.size()))
                return false;
            target = direction < 0 ? target - 1 : target + 1;
        }
        std::swap(layout.home[i], layout.home[target]);
        return true;
    }
    return false;
}
// Writes a whole arrangement into the layout: the home items as shown now, the
// apps of each folder, and the apps in no folder, each in order. Names the
// layout knows but that are not shown (hidden or uninstalled) keep their folder.
inline void arrange(launcher_layout::Layout &layout, std::vector<launcher_layout::HomeItem> home,
                    const std::vector<std::pair<std::string, std::vector<std::string>>> &folders,
                    const std::vector<std::string> &loose)
{
    std::set<std::string> shown(loose.begin(), loose.end());
    for (const auto &folder : folders) shown.insert(folder.second.begin(), folder.second.end());
    const auto is_shown = [&shown](const std::string &name) { return shown.count(name) > 0; };
    for (auto &entry : layout.folders)
        entry.second.erase(std::remove_if(entry.second.begin(), entry.second.end(), is_shown),
                           entry.second.end());
    for (const auto &folder : folders) {
        auto &names = layout.folder_mut(folder.first);
        names.insert(names.begin(), folder.second.begin(), folder.second.end());
    }

    // The carousel mixes apps and folders, so every folder keeps its place there.
    const auto find_app = [&home](const std::string &name) {
        return std::find_if(home.begin(), home.end(),
                            [&name](const auto &item) { return !item.folder && item.name == name; });
    };
    home.erase(std::remove_if(home.begin(), home.end(), [&loose](const auto &item) {
        return !item.folder && std::find(loose.begin(), loose.end(), item.name) == loose.end();
    }), home.end());
    for (std::size_t i = 0; i < loose.size(); ++i) {
        if (find_app(loose[i]) != home.end()) continue;
        auto place = i ? std::next(find_app(loose[i - 1])) : home.begin();
        home.insert(place, {false, loose[i]});
    }
    std::size_t next = 0;
    for (auto &item : home)
        if (!item.folder) item.name = loose[next++];
    for (const auto &item : layout.home) {
        if (!item.folder && is_shown(item.name)) continue;
        const bool present = std::any_of(home.begin(), home.end(), [&item](const auto &other) {
            return other.folder == item.folder && other.name == item.name;
        });
        if (!present) home.push_back(item);
    }
    layout.home = std::move(home);
}
inline std::string save(const launcher_layout::Layout &layout)
{
    std::ostringstream out;
    out << "# Launcher folder editor\n";
    for (const auto &entry : layout.folders) {
        out << "folder\t" << entry.first << '\n';
        for (const auto &name : entry.second) out << "in\t" << entry.first << '\t' << name << '\n';
    }
    for (const auto &entry : layout.icons)
        if (!entry.second.empty()) out << "icon\t" << entry.first << '\t' << entry.second << '\n';
    for (const auto &entry : layout.app_icons)
        if (!entry.second.empty()) out << "appicon\t" << entry.first << '\t' << entry.second << '\n';
    for (const auto &entry : layout.home)
        out << "home\t" << (entry.folder ? "folder" : "app") << '\t' << entry.name << '\n';
    for (const auto &name : layout.hidden) out << "hide\t" << name << '\n';
    std::error_code error;
    std::filesystem::create_directories(launcher_layout::config_dir(), error);
    if (error) return "Cannot create layout directory";
    std::string tmp = launcher_layout::layout_path() + ".edit-XXXXXX";
    const int fd = mkstemp(tmp.data());
    if (fd < 0) return "Cannot save layout";
    const std::string text = out.str();
    std::size_t offset = 0;
    bool ok = true;
    while (offset < text.size()) {
        const auto count = ::write(fd, text.data() + offset, text.size() - offset);
        if (count < 0 && errno == EINTR) continue;
        if (count <= 0) { ok = false; break; }
        offset += static_cast<std::size_t>(count);
    }
    if (::fsync(fd) != 0) ok = false;
    if (::close(fd) != 0) ok = false;
    if (ok && ::rename(tmp.c_str(), launcher_layout::layout_path().c_str()) == 0) return {};
    ::unlink(tmp.c_str());
    return "Could not save; layout unchanged";
}
}
