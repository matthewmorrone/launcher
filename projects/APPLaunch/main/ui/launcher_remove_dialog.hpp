#pragma once

#include "lvgl/lvgl.h"
#include "keyboard_input.h"
#include "model/app_removal.hpp"

#include <array>
#include <functional>
#include <memory>
#include <string>

// Asks what to do with an app: hide it from the launcher or uninstall it.
class LauncherRemoveDialog
{
public:
    struct Actions {
        std::function<std::string()> hide; // returns what went wrong, or nothing
        std::function<void()> uninstalled;
    };

    LauncherRemoveDialog(std::string name, const std::string &icon, std::string file,
                         std::string launcher, Actions actions);
    ~LauncherRemoveDialog();
    LauncherRemoveDialog(const LauncherRemoveDialog &) = delete;
    LauncherRemoveDialog &operator=(const LauncherRemoveDialog &) = delete;

private:
    enum class Step { Checking, Menu, Confirm, Working, Failed };
    struct Shared; // what the background thread hands over

    lv_obj_t *add_label(int x, int y, int width, int height, const lv_font_t *font);
    void handle(const key_item &key);
    void choose();
    void start(std::function<void(Shared &)> work);
    void poll();
    void render();
    void close();
    static void key_cb(lv_event_t *event) noexcept;
    static void timer_cb(lv_timer_t *timer) noexcept;

    std::string name_, message_;
    Actions actions_;
    app_removal::Check check_;
    Step step_ = Step::Checking;
    int selected_ = 0;
    bool closing_ = false;
    bool key_down_ = false;
    std::shared_ptr<Shared> shared_;
    lv_timer_t *timer_ = nullptr;
    lv_obj_t *root_ = nullptr, *screen_ = nullptr, *heading_ = nullptr, *footer_ = nullptr;
    std::array<lv_obj_t *, 2> cards_{}, rows_{};
    lv_event_dsc_t *event_ = nullptr;
    decltype(cp0_keyboard_get_input_context()) previous_context_;
    int previous_intercept_ = 0;
};
