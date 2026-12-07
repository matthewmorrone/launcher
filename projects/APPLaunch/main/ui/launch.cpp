/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include "launcher_media_osd.h"
#include "launch.h"

#include "app_registry.h"
#include "builtin_app_registry.hpp"
#include "desktop_app_loader.hpp"
#include "esc_hold_hint_controller.h"
#include "ui.h"
#include "generated/page_app.h"
#include "ui_launch_page.h"
#include "ui_screensaver.h"
#include "ui_loading.h"
#include "cp0_lvgl_app.h"
#include "sample_log.h"
#include "launcher_platform.hpp"
#include "launcher_toast.h"
#include "launcher_folder_editor.hpp"
#include "model/folder_edit_model.hpp"
#include <filesystem>

#include <algorithm>
#include <cstdio>
#include <exception>
#include <fstream>
#include <map>
#include <set>
#include <functional>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

namespace {
constexpr size_t kHomeCarouselSlotCount = 5;
constexpr int kHomeCarouselCenterSlot = 2;
}

// ============================================================
// Launch
// ============================================================
void Launch::bind_ui()
{
    if (bound_) {
        refresh_home_carousel();
        return;
    }
    bound_ = true;

    launcher_app_registry_set_changed_callback(app_registry_changed_cb, this);
    rebuild_builtin_apps();
    applications_load();
    rebuild_folder_view();
    write_apps_dump();
    reload_home_icons();

    app_directory_watcher_.start([this] { applications_reload(); });
    layout_timer_ = lv_timer_create(layout_timer_cb, 1000, this);
    command_timer_ = lv_timer_create(command_timer_cb, 200, this);
    esc_ui_watchdog_.start();
    esc_hold_hint_controller().set_force_home_callback(esc_force_home_cb, this);
}

void Launch::launch_app()
{
    launch_app(app_at_index(current_app));
}

std::string Launch::shortcut_app(unsigned slot)
{
    std::string name;
    cp0_signal_config_api({"GetStr", "app_shortcut_" + std::to_string(slot), ""},
        [&](int result, std::string value) {
            if (result == 0) name = std::move(value);
        });
    return name;
}

bool Launch::set_shortcut_app(unsigned slot, const std::string &app_name)
{
    bool saved = false;
    cp0_signal_config_api({"SetManyAndSave", "app_shortcut_" + std::to_string(slot), app_name},
        [&](int result, std::string) { saved = result == 0; });
    return saved;
}

std::vector<std::string> Launch::shortcut_app_names() const
{
    std::vector<std::string> names;
    for (const auto &item : app_list) names.push_back(item.Name);
    std::sort(names.begin(), names.end());
    names.erase(std::unique(names.begin(), names.end()), names.end());
    return names;
}

void Launch::launch_shortcut(unsigned slot)
{
    const auto name = shortcut_app(slot);
    if (name.empty()) return;
    const auto found = std::find_if(app_list.begin(), app_list.end(),
        [&](const app &item) { return item.Name == name; });
    if (found != app_list.end()) launch_app(&*found);
}

void Launch::launch_named_app(const std::string &name)
{
    const auto found = std::find_if(app_list.begin(), app_list.end(),
        [&](const app &item) { return item.Name == name; });
    if (found != app_list.end()) launch_app(&*found);
}

void Launch::launch_app(const app *selected)
{
    if (!selected) return;

    try {
        selected->launch(this);
    } catch (const std::exception &error) {
        SLOGE("Failed to launch app %s: %s", selected->Name.c_str(), error.what());
        abort_page_launch();
    } catch (...) {
        SLOGE("Failed to launch app %s: unknown exception", selected->Name.c_str());
        abort_page_launch();
    }
}

void Launch::lv_go_back_home(void *arg) noexcept
{
    auto *self = static_cast<Launch *>(arg);
    if (!self || !self->page_lifecycle_.complete_home()) return;
    try {
        esc_hold_hint_controller().set_return_home_enabled(false);
        ui_screensaver_set_esc_sleep_enabled(1);
        SLOGI("[HOME] lv_go_back_home executing (page=%p)", self->app_Page.get());
        lv_timer_enable(true);
        if (auto page = self->launch_page_.lock()) page->show_home_screen();
        lv_refr_now(nullptr);
        self->app_Page.reset();
        self->esc_ui_watchdog_.disarm();
        SLOGI("[HOME] lv_go_back_home done, on launcher home");
    } catch (...) {
        self->app_Page.reset();
        self->esc_ui_watchdog_.disarm();
    }
}

void Launch::go_back_home()
{
    if (!page_lifecycle_.request_home()) return;
    esc_hold_hint_controller().set_return_home_enabled(false);
    SLOGI("[HOME] go_back_home() requested, scheduling async call (page=%p)", app_Page.get());
    if (lv_async_call(lv_go_back_home, this) != LV_RESULT_OK) {
        page_lifecycle_.cancel_home_request();
        esc_hold_hint_controller().set_return_home_enabled(true);
    }
}

bool Launch::begin_page_launch()
{
    if (!page_lifecycle_.begin_app()) return false;
    esc_hold_hint_controller().set_return_home_enabled(true);
    ui_screensaver_set_esc_sleep_enabled(0);
    esc_ui_watchdog_.arm();
    return true;
}

void Launch::abort_page_launch() noexcept
{
    try {
        esc_ui_watchdog_.disarm();
    } catch (...) {
        SLOGW("[HOME] failed to disarm launch watchdog during rollback");
    }
    if (!page_lifecycle_.abort_app()) return;

    try {
        esc_hold_hint_controller().set_return_home_enabled(false);
        ui_screensaver_set_esc_sleep_enabled(1);
        if (auto page = launch_page_.lock()) page->show_home_screen();
        app_Page.reset();
    } catch (...) {
        app_Page.reset();
    }

    try {
        ui_loading::hide();
        lv_refr_now(nullptr);
    } catch (...) {
    }
}

void Launch::launch_Exec_in_terminal(const std::string &exec, bool sysplause,
                                     TerminalHelpFactory help_factory)
{
    if (!begin_page_launch()) return;
    SLOGI("Launching terminal app: %s", exec.c_str());
    ui_loading::show("Loading...");
    lv_refr_now(nullptr);
    auto p = std::make_shared<UISTPage>(help_factory);
    if (!p->screen())
        throw std::runtime_error("terminal page creation failed");
    app_Page = p;
    p->navigate_home = std::bind(&Launch::go_back_home, this);
    p->terminal_sysplause = sysplause;
    ui_loading::hide();
    cp0_lvgl_start_app_page(*p);
    p->exec(exec);
}

void Launch::launch_Exec(const std::string &exec, bool keep_root)
{
    SLOGI("Launching external app: %s (keep_root=%d)", exec.c_str(), keep_root);
    ui_loading::show("Loading...");
    lv_disp_t *disp = lv_disp_get_default();
    lv_indev_t *indev = lv_indev_get_next(nullptr);
    ui_screensaver_set_foreground(0);
    LVGL_RUN_FLAGE = 0;
    if (indev) lv_indev_set_group(indev, nullptr);
    lv_refr_now(disp);
    // External apps own the framebuffer exclusively. Keep process supervision
    // active in the backend, but stop every Launcher timer/flush until the
    // child exits; drawing an LVGL toast here would overwrite the child UI.
    lv_timer_enable(false);
    int result = -1;
    try {
        cp0_signal_process_api(
            {"ExecBlocking", exec, keep_root ? "1" : "0"},
            [&](int code, std::string) { result = code; });
    } catch (...) {
        result = -1;
    }
    SLOGI("External app exited with code %d", result);

    lv_timer_enable(true);
    if (indev) lv_indev_set_group(indev, UILaunchPage::home_input_group());
    if (auto page = launch_page_.lock()) page->show_home_screen();
    ui_loading::hide();
    lv_obj_invalidate(lv_screen_active());
    lv_refr_now(disp);
    LVGL_RUN_FLAGE = 1;
    ui_screensaver_set_foreground(1);
}

void Launch::select_next_app()
{
    int next = normalized_app_index(current_app + 1);
    if (next >= 0) current_app = next;
}

void Launch::select_previous_app()
{
    int previous = normalized_app_index(current_app - 1);
    if (previous >= 0) current_app = previous;
}

std::size_t Launch::app_count() const
{
    return visible_apps_.size();
}

std::size_t Launch::current_app_index() const
{
    const int normalized = normalized_app_index(current_app);
    return normalized < 0 ? 0 : static_cast<std::size_t>(normalized);
}

const app *Launch::carousel_slot_app(size_t slot) const
{
    if (slot >= kHomeCarouselSlotCount)
        return nullptr;
    return app_at_index(current_app + static_cast<int>(slot) - kHomeCarouselCenterSlot);
}

void Launch::applications_load()
{
    launcher_append_desktop_apps(app_list);
    launcher_sort_app_display_order(app_list);
}

void Launch::refresh_home_carousel()
{
    int normalized = normalized_app_index(current_app);
    if (normalized < 0) return;
    current_app = normalized;
    if (auto page = launch_page_.lock()) page->refresh_carousel();
}

void Launch::reload_home_icons()
{
    const int normalized = normalized_app_index(current_app);
    if (normalized >= 0) current_app = normalized;

    std::vector<std::string> icon_paths;
    icon_paths.reserve(visible_apps_.size());
    for (const app *item : visible_apps_)
        icon_paths.push_back(item->Icon);
    if (auto page = launch_page_.lock()) page->reload_home_icons(icon_paths);
}

void Launch::applications_reload()
{
    const app *selected = app_at_index(current_app);
    const std::string selected_name = selected ? selected->Name : "";
    rebuild_builtin_apps();
    applications_load();
    rebuild_folder_view();
    write_apps_dump();
    for (std::size_t i = 0; i < visible_apps_.size(); ++i)
        if (visible_apps_[i]->Name == selected_name) current_app = static_cast<int>(i);
    reload_home_icons();
}

const char *Launch::folder_title() const
{
    return folder_.empty() ? "Apps" : folder_.c_str();
}

void Launch::rebuild_folder_view()
{
    using launcher_folders::Folder;
    const launcher_layout::Layout layout = launcher_layout::load();
    layout_stamp_ = launcher_layout::stamp();
    for (auto &item : app_list) {
        if (item.BaseIcon.empty()) item.BaseIcon = item.Icon;
        const std::string custom = layout.app_icon(item.Name);
        if (custom.empty() || launcher_layout::protected_app(item.Name)) {
            item.Icon = item.BaseIcon;
        } else if (custom.rfind("A:", 0) == 0) {
            item.Icon = custom;
        } else {
            const std::string resolved = launcher_platform::path(custom);
            item.Icon = resolved.empty() ? item.BaseIcon : resolved;
        }
    }
    if (folder_entries_.empty()) {
        folder_entries_.emplace_back("Home", "share/images/folder_parent_100.png", "", false);
        folder_entries_.back().launch = [](Launch *owner) { owner->leave_folder(); };
    }
    auto folder_icon = [&layout](const std::string &title) -> std::string {
        const std::string custom = layout.icon(title);
        if (custom.empty()) return "share/images/folder_100.png";
        if (custom.rfind("A:", 0) == 0) return "folder+" + custom;
        const std::string resolved = launcher_platform::path(custom);
        return resolved.empty() ? "share/images/folder_100.png" : "folder+" + resolved;
    };
    auto folder_entry = [this, &folder_icon](const std::string &title) -> const app * {
        const std::string icon = folder_icon(title);
        for (auto it = std::next(folder_entries_.begin()); it != folder_entries_.end(); ++it)
            if (it->Name == title) {
                it->Icon = icon;
                return &*it;
            }
        folder_entries_.emplace_back(title, icon, "", false);
        folder_entries_.back().launch = [title](Launch *owner) { owner->open_folder(title); };
        return &folder_entries_.back();
    };

    std::map<std::string, std::string> explicit_folder;
    for (const auto &entry : layout.folders)
        for (const auto &name : entry.second) explicit_folder.emplace(name, entry.first);
    std::set<std::string> explicit_root;
    for (const auto &item : layout.home)
        if (!item.folder) explicit_root.insert(item.name);

    std::vector<std::pair<const app *, std::string>> placed;
    for (const auto &item : app_list) {
        if (layout.hidden.count(item.Name) && !launcher_layout::protected_app(item.Name)) continue;
        std::string title;
        const auto found = explicit_folder.find(item.Name);
        if (found != explicit_folder.end()) {
            title = found->second;
        } else if (!explicit_root.count(item.Name)) {
            const Folder def = launcher_folders::classify(item.Name);
            if (def != Folder::Root) title = launcher_folders::title(def);
        }
        placed.emplace_back(&item, std::move(title));
    }

    visible_apps_.clear();
    if (folder_.empty()) {
        std::set<std::string> used;
        auto populated = [&](const std::string &title) {
            return std::any_of(placed.begin(), placed.end(),
                               [&](const auto &entry) { return entry.second == title; });
        };
        auto add_app = [&](const app *item) {
            if (used.insert("a:" + item->Name).second) visible_apps_.push_back(item);
        };
        auto add_folder = [&](const std::string &title) {
            if (!title.empty() && populated(title) && used.insert("f:" + title).second)
                visible_apps_.push_back(folder_entry(title));
        };
        for (const auto &item : layout.home) {
            if (item.folder) {
                add_folder(item.name);
                continue;
            }
            for (const auto &entry : placed)
                if (entry.second.empty() && entry.first->Name == item.name) {
                    add_app(entry.first);
                    break;
                }
        }
        for (const auto &entry : placed)
            if (entry.second.empty()) add_app(entry.first);
        for (const auto &definition : launcher_folders::definitions) add_folder(definition.title);
        for (const auto &entry : layout.folders) add_folder(entry.first);
        for (const auto &entry : placed) add_folder(entry.second);
    } else {
        visible_apps_.push_back(&folder_entries_.front());
        std::set<const app *> used;
        if (const auto *names = layout.folder(folder_))
            for (const auto &name : *names)
                for (const auto &entry : placed)
                    if (entry.second == folder_ && entry.first->Name == name) {
                        if (used.insert(entry.first).second) visible_apps_.push_back(entry.first);
                        break;
                    }
        for (const auto &entry : placed)
            if (entry.second == folder_ && used.insert(entry.first).second) visible_apps_.push_back(entry.first);
        if (visible_apps_.size() == 1) {
            folder_.clear();
            current_app = root_selection_;
            rebuild_folder_view();
        }
    }
}

void Launch::write_apps_dump() const
{
    const std::string path = launcher_layout::apps_dump_path();
    const std::string tmp = path + ".tmp";
    {
        std::ofstream out(tmp, std::ios::trunc);
        if (!out) return;
        for (const auto &item : app_list) {
            const launcher_folders::Folder def = launcher_folders::classify(item.Name);
            out << item.Name << '\t' << (item.BaseIcon.empty() ? item.Icon : item.BaseIcon) << '\t'
                << (def == launcher_folders::Folder::Root ? "" : launcher_folders::title(def)) << '\n';
        }
    }
    std::rename(tmp.c_str(), path.c_str());
}

void Launch::layout_timer_cb(lv_timer_t *timer)
{
    auto *self = static_cast<Launch *>(lv_timer_get_user_data(timer));
    if (!self) return;
    try {
        if (launcher_layout::stamp() != self->layout_stamp_) self->applications_reload();
    } catch (...) {
    }
}

void Launch::command_timer_cb(lv_timer_t *timer)
{
    auto *self = static_cast<Launch *>(lv_timer_get_user_data(timer));
    if (!self) return;
    try {
        const std::string path = launcher_layout::command_path();
        std::ifstream in(path);
        if (!in) return;
        std::string line;
        std::getline(in, line);
        in.close();
        std::remove(path.c_str());
        if (!line.empty() && line.back() == '\r') line.pop_back();
        self->run_command(line);
    } catch (...) {
    }
}

void Launch::run_command(const std::string &line)
{
    const auto space = line.find(' ');
    const std::string verb = line.substr(0, space);
    const std::string arg = space == std::string::npos ? std::string() : line.substr(space + 1);
    SLOGI("[CMD] %s", line.c_str());
    if (verb == "toast" || verb == "toastp") {
        if (arg.empty()) launcher_toast().hide();
        else if (verb == "toastp") launcher_toast().show_persistent(arg.c_str());
        else launcher_toast().show(arg.c_str());
        return;
    }
    // Commands for on-screen buttons that live outside the launcher.
    if (verb == "unlock") {
        ui_screensaver_unlock();
        return;
    }
    if (verb == "lock") {
        ui_screensaver_lock();
        return;
    }
    if (verb == "level") {  // "volume N" or "brightness N": show the level pop-up
        const bool volume = arg.rfind("volume ", 0) == 0;
        const int pct = std::atoi(arg.c_str() + arg.find(' ') + 1);
        launcher_media_osd().show_level(
            volume ? "Volume" : "Brightness",
            !volume ? LV_SYMBOL_TINT : pct == 0 ? LV_SYMBOL_MUTE : LV_SYMBOL_VOLUME_MAX, pct);
        return;
    }
    if (verb == "home" && page_lifecycle_.state() != LauncherPageState::HOME) {
        if (app_Page && LVGL_RUN_FLAGE != 0) go_back_home();
        return;
    }
    if (page_lifecycle_.state() != LauncherPageState::HOME) return;
    if (verb == "open") {
        for (const auto &item : app_list) {
            if (item.Name == arg) {
                launch_app(&item);
                return;
            }
        }
        for (const auto &entry : folder_entries_) {
            if (entry.Name == arg) {
                open_folder(arg);
                return;
            }
        }
    } else if (verb == "home") {
        leave_folder();
    }
}

void Launch::open_folder(const std::string &folder)
{
    root_selection_ = current_app;
    folder_ = folder;
    current_app = 1;
    rebuild_folder_view();
    reload_home_icons();
}

bool Launch::leave_folder()
{
    if (folder_.empty()) return false;
    folder_.clear();
    current_app = root_selection_;
    rebuild_folder_view();
    reload_home_icons();
    return true;
}

int Launch::normalized_app_index(int index) const
{
    int size = static_cast<int>(visible_apps_.size());
    if (size == 0)
        return -1;

    index %= size;
    return index < 0 ? index + size : index;
}

const app *Launch::app_at_index(int index) const
{
    int normalized = normalized_app_index(index);
    if (normalized < 0)
        return nullptr;

    return visible_apps_[static_cast<std::size_t>(normalized)];
}

void Launch::esc_force_home_cb(void *user_data) noexcept
{
    auto *self = static_cast<Launch *>(user_data);
    if (!self || !self->app_Page || LVGL_RUN_FLAGE == 0) return;
    try {
        SLOGW("[HOME] ESC held for 3000 ms, forcing built-in page home");
        self->go_back_home();
    } catch (...) {
    }
}


Launch::~Launch()
{
    folder_editor_.reset();
    launcher_app_registry_clear_changed_callback(app_registry_changed_cb, this);
    esc_hold_hint_controller().set_force_home_callback(nullptr, nullptr);
    esc_hold_hint_controller().set_return_home_enabled(false);
    esc_ui_watchdog_.shutdown();
    app_directory_watcher_.stop();
    if (layout_timer_) lv_timer_delete(layout_timer_);
    layout_timer_ = nullptr;
    if (command_timer_) lv_timer_delete(command_timer_);
    command_timer_ = nullptr;
    page_lifecycle_.stop();
    lv_async_call_cancel(lv_go_back_home, this);
}

void Launch::edit_selected_folder()
{
    const app *selected = app_at_index(current_app);
    std::string title;
    bool is_folder_target = false;
    if (selected) {
        for (auto it = std::next(folder_entries_.begin()); it != folder_entries_.end(); ++it)
            if (&*it == selected) { title = it->Name; is_folder_target = true; break; }
        if (!is_folder_target && !folder_entries_.empty() && selected == &folder_entries_.front() && !folder_.empty()) {
            title = folder_;
            is_folder_target = true;
        }
    }
    if (!is_folder_target && selected) {
        edit_selected_app(*selected);
        return;
    }
    if (title.empty()) title = folder_;
    if (title.empty()) return;
    std::vector<std::pair<std::string, std::string>> icons{{"Default folder", ""}};
    std::set<std::string> seen;
    for (const auto &entry : app_list) {
        const std::string &ref = entry.BaseIcon.empty() ? entry.Icon : entry.BaseIcon;
        lv_image_header_t info{};
        if (seen.insert(ref).second && lv_image_decoder_get_info(ref.c_str(), &info) == LV_RESULT_OK)
            icons.emplace_back(entry.Name, ref);
    }
    std::error_code error;
    const std::string icon_dir = launcher_platform::path("share/images/folder-icons");
    for (std::filesystem::directory_iterator it(icon_dir, error), end; !error && it != end; it.increment(error)) {
        if (it->path().extension() != ".png") continue;
        const std::string ref = "A:/share/images/folder-icons/" + it->path().filename().string();
        icons.emplace_back("Saved " + it->path().stem().string().substr(0, 8), ref);
    }
    auto folder = std::make_shared<std::string>(title);
    folder_editor_ = std::make_shared<LauncherFolderEditor>(title, std::move(icons),
        [this, folder](int action, const std::string &value) -> std::string {
            auto layout = launcher_layout::load();
            std::set<std::string> placed = layout.hidden;
            for (const auto &entry : layout.home) if (!entry.folder) placed.insert(entry.name);
            for (const auto &entry : layout.folders) placed.insert(entry.second.begin(), entry.second.end());
            for (const auto &entry : app_list) {
                if (!placed.insert(entry.Name).second) continue;
                const auto category = launcher_folders::classify(entry.Name);
                if (category == launcher_folders::Folder::Root) layout.home.push_back({false, entry.Name});
                else layout.folder_mut(launcher_folders::title(category)).push_back(entry.Name);
            }
            auto add_home = [&layout](const std::string &name, bool is_folder) {
                for (const auto &entry : layout.home) if (entry.folder == is_folder && entry.name == name) return;
                layout.home.push_back({is_folder, name});
            };
            if (folder_.empty()) {
                std::vector<launcher_layout::HomeItem> home;
                for (const auto *entry : visible_apps_) {
                    bool is_folder = false;
                    for (const auto &candidate : folder_entries_) if (&candidate == entry) { is_folder = true; break; }
                    home.push_back({is_folder, entry->Name});
                }
                layout.home = std::move(home);
            }
            for (const auto &entry : layout.folders) if (!entry.second.empty()) add_home(entry.first, true);
            std::string renamed = *folder;
            if (action == 0) {
                auto message = folder_edit::rename(layout, *folder, value);
                if (!message.empty()) return message;
                renamed = value;
                const auto first = renamed.find_first_not_of(' ');
                renamed = renamed.substr(first, renamed.find_last_not_of(' ') - first + 1);
            } else if (action == 1) {
                bool found = false;
                for (auto &entry : layout.icons) if (entry.first == *folder) { entry.second = value; found = true; }
                if (!found) layout.icons.emplace_back(*folder, value);
            } else if (!folder_edit::move(layout, *folder, action == 2 ? -1 : 1)) {
                return action == 2 ? "Already first in the list" : "Already last in the list";
            }
            const auto message = folder_edit::save(layout);
            if (!message.empty()) return message;
            if (folder_ == *folder) folder_ = renamed;
            *folder = renamed;
            applications_reload();
            return {};
        }, false, launcher_layout::load().icon(title));
}

void Launch::edit_selected_app(const app &target)
{
    if (launcher_layout::protected_app(target.Name)) return;
    std::vector<std::pair<std::string, std::string>> icons{{"Default icon", ""}};
    std::set<std::string> seen;
    for (const auto &entry : app_list) {
        const std::string &ref = entry.BaseIcon.empty() ? entry.Icon : entry.BaseIcon;
        lv_image_header_t info{};
        if (seen.insert(ref).second && lv_image_decoder_get_info(ref.c_str(), &info) == LV_RESULT_OK)
            icons.emplace_back(entry.Name, ref);
    }
    std::error_code error;
    const std::string icon_dir = launcher_platform::path("share/images/folder-icons");
    for (std::filesystem::directory_iterator it(icon_dir, error), end; !error && it != end; it.increment(error)) {
        if (it->path().extension() != ".png") continue;
        const std::string ref = "A:/share/images/folder-icons/" + it->path().filename().string();
        icons.emplace_back("Saved " + it->path().stem().string().substr(0, 8), ref);
    }
    const std::string name = target.Name;
    folder_editor_ = std::make_shared<LauncherFolderEditor>(name, std::move(icons),
        [this, name](int action, const std::string &value) -> std::string {
            if (action != 1) return "Apps keep their name";
            auto layout = launcher_layout::load();
            layout.set_app_icon(name, value);
            const auto message = folder_edit::save(layout);
            if (!message.empty()) return message;
            applications_reload();
            return {};
        }, true, launcher_layout::load().app_icon(name));
}

Launch::Launch() = default;

void Launch::set_launch_page(std::shared_ptr<UILaunchPage> launch_page)
{
    launch_page_ = std::move(launch_page);
}

void Launch::rebuild_builtin_apps()
{
    app_list.clear();

    launcher_append_enabled_builtin_apps(app_list);

    fixed_count = app_list.size();
}

void Launch::app_registry_changed_cb(void *user_data) noexcept
{
    auto *self = static_cast<Launch *>(user_data);
    if (!self) return;
    try {
        self->applications_reload();
    } catch (...) {
    }
}
