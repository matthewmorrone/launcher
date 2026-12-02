#pragma once

#include <array>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "settings_tree_types.hpp"
#define LVGL_COMPONENTS_ROLLER1_ONLY
#include "lvgl_components.hpp"
#undef LVGL_COMPONENTS_ROLLER1_ONLY

class LvSettingShortcutsPage3 : public DComponens::LvglComponensBase {
public:
    LvSettingShortcutsPage3(lv_obj_t *parent, const NodeIter &node,
                            std::function<void()> back_callback);
    ~LvSettingShortcutsPage3() override;
    void AnimateNextIn(std::function<void()> done) override;
    void AnimateNextOut(std::function<void()> done) override;
    void LoadNextPage() override;
    void LeaveNextPage() override;
    void create_ui(lv_obj_t *parent) override;

private:
    void handle_keyboard(lv_event_t *event);
    void render();
    NodeIter node_;
    struct ShortcutRow {
        lv_obj_t *background = nullptr;
        lv_obj_t *action = nullptr;
        lv_obj_t *binding = nullptr;
    };
    std::array<ShortcutRow, 8> rows_{};
    lv_obj_t *title_ = nullptr;
    lv_obj_t *help_ = nullptr;
    lv_obj_t *keyboard_root_ = nullptr;
    lv_event_dsc_t *keyboard_event_dsc_ = nullptr;
    unsigned selected_ = 0;
    unsigned app_index_ = 0;
    bool picking_app_ = false;
    bool save_failed_ = false;
    std::array<std::string, 10> assignments_;
    std::vector<std::string> app_names_;
    static void keyboard_event_cb(lv_event_t *event);
};

std::unique_ptr<DComponens::LvglComponensBase> settings_shortcuts_page_factory(
    lv_obj_t *parent, const NodeIter &node, std::function<void()> on_back);
