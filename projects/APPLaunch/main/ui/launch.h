/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "lvgl/lvgl.h"
#include "cp0_lvgl_app.h"
#include "app_directory_watcher.h"
#include "ui_loading.h"
#include "esc_ui_watchdog.h"
#include "model/launcher_navigation_model.hpp"
#include "model/launcher_folder_model.hpp"
#include "model/launcher_layout.hpp"
#include "model/launcher_columns_model.hpp"
#include "model/new_apps.hpp"
#include "terminal_help_factory.hpp"

#include <cstddef>
#include <functional>
#include <list>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

class Launch;
class UILaunchPage;

template <class PageT>
struct page_t
{
    using type = PageT;
};

template <class PageT>
inline constexpr page_t<PageT> page_v{};

struct app
{
    std::string Name;
    std::string Icon;
    std::string BaseIcon;
    std::string Exec;
    std::string File; // its .desktop file, if it has one
    std::function<void(Launch *)> launch;

    app(std::string name, std::string icon, std::string exec, bool terminal);
    app(std::string name, std::string icon, std::string exec, bool terminal, bool sysplause);
    app(std::string name, std::string icon, std::string exec, bool terminal, bool sysplause, bool run_as_root);
    app(std::string name, std::string icon, std::string exec, bool terminal, bool sysplause,
        bool run_as_root, TerminalHelpFactory help_factory);

    template <class PageT>
    app(std::string name, std::string icon, page_t<PageT> tag);
    template <class PageT>
    app(std::string name, std::string icon, page_t<PageT> tag,
        TerminalHelpFactory help_factory);
};

class Launch
{
public:
    Launch();
    ~Launch();

    void bind_ui();
    void set_launch_page(std::shared_ptr<UILaunchPage> launch_page);
    void select_next_app();
    void select_previous_app();
    std::size_t app_count() const;
    std::size_t current_app_index() const;
    const app *carousel_slot_app(size_t slot) const;
    void launch_app();
    bool leave_folder();
    void edit_selected_folder();
    /* Folder columns: the alternative home layout (see home_layout_setting.hpp). */
    bool columns_mode() const { return columns_mode_; }
    const launcher_columns::Model &columns() const { return columns_; }
    void move_column(int direction);
    void move_row(int direction);
    void toggle_columns_mode();
    // Newly installed and not opened yet; for a folder, whether it holds such an app.
    bool shines(const app *item) const;
    void edit_current_column();
    // Moving an app by hand in the folder columns.
    bool carrying() const { return columns_.holding(); }
    void pick_up_app();
    void carry_app(bool to_column, int direction);
    void put_down_app();
    bool cancel_carry();
    void edit_selected_app(const app &target);
    // Offers to hide or uninstall the selected app.
    void remove_selected_app();
    const char *folder_title() const;
    void launch_shortcut(unsigned slot);
    /* Launch an app of the current list by its display name (e.g. "System"). */
    void launch_named_app(const std::string &name);
    static std::string shortcut_app(unsigned slot);
    static bool set_shortcut_app(unsigned slot, const std::string &app_name);
    std::vector<std::string> shortcut_app_names() const;

private:
    friend struct app;

    void launch_app(const app *selected);
    void go_back_home();
    bool begin_page_launch();
    void abort_page_launch() noexcept;
    void launch_Exec_in_terminal(const std::string &exec, bool sysplause = true,
                                 TerminalHelpFactory help_factory = nullptr);
    void launch_Exec(const std::string &exec, bool keep_root = false);
    void applications_load();
    void rebuild_folder_view();
    void open_folder(const std::string &folder);
    void edit_folder(const std::string &title);
    void rebuild_columns(const std::function<std::vector<const app *>(const std::string &)> &folder_apps);
    void apply_home_layout();
    void update_new_apps();
    void mark_opened(const app &item);
    const app *selected_app() const;
    void write_apps_dump() const;
    void write_features() const;
    void apply_remote_setting(const std::string &arg);
    static void layout_timer_cb(lv_timer_t *timer);
    static void command_timer_cb(lv_timer_t *timer);
    void run_command(const std::string &line);
    void refresh_home_carousel();
    void reload_home_icons();
    void applications_reload();
    void rebuild_builtin_apps();
    int normalized_app_index(int index) const;
    const app *app_at_index(int index) const;

    static void lv_go_back_home(void *arg) noexcept;
    static void esc_force_home_cb(void *user_data) noexcept;
    static void app_registry_changed_cb(void *user_data) noexcept;

    std::weak_ptr<UILaunchPage> launch_page_;
    int current_app = 2;
    AppDirectoryWatcher app_directory_watcher_;
    EscUiWatchdog esc_ui_watchdog_;
    LauncherPageLifecycleModel page_lifecycle_;
    int fixed_count = 0;
    bool bound_ = false;
    std::list<app> app_list;
    std::list<app> folder_entries_;
    std::vector<const app *> visible_apps_;
    std::string folder_;
    launcher_columns::Model columns_;
    bool columns_mode_ = false;
    NewApps new_apps_{launcher_layout::config_dir() + "/known-apps.txt"};
    std::map<std::string, std::vector<std::string>> folder_contents_;
    std::string layout_stamp_;
    lv_timer_t *layout_timer_ = nullptr;
    lv_timer_t *command_timer_ = nullptr;
    int root_selection_ = 2;
    std::shared_ptr<void> app_Page;
    std::shared_ptr<void> folder_editor_;
};

template <class PageT>
app::app(std::string name, std::string icon, page_t<PageT>)
    : Name(std::move(name)), Icon(std::move(icon))
{
    launch = [](Launch *owner) {
        if (!owner->begin_page_launch()) return;
        ui_loading::show("Loading...");
        lv_refr_now(nullptr);
        auto page = std::make_shared<PageT>();
        if (!page->screen())
            throw std::runtime_error("application page creation failed");
        owner->app_Page = page;
        page->navigate_home = std::bind(&Launch::go_back_home, owner);
        ui_loading::hide();
        cp0_lvgl_start_app_page(*page);
    };
}

template <class PageT>
app::app(std::string name, std::string icon, page_t<PageT>, TerminalHelpFactory help_factory)
    : Name(std::move(name)), Icon(std::move(icon))
{
    launch = [help_factory](Launch *owner) {
        if (!owner->begin_page_launch()) return;
        ui_loading::show("Loading...");
        lv_refr_now(nullptr);
        std::shared_ptr<PageT> page;
        if constexpr (std::is_constructible_v<PageT, TerminalHelpFactory>)
            page = std::make_shared<PageT>(help_factory);
        else
            page = std::make_shared<PageT>();
        if (!page->screen())
            throw std::runtime_error("application page creation failed");
        owner->app_Page = page;
        page->navigate_home = std::bind(&Launch::go_back_home, owner);
        ui_loading::hide();
        cp0_lvgl_start_app_page(*page);
    };
}
