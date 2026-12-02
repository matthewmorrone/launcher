#include "settings_shortcuts_page.hpp"
#include "../launch.h"
#include "../ui_launch_page.h"
#include "input_keys.h"
#include "keyboard_input.h"
#include "settings_fonts.hpp"

#include <algorithm>
#include <utility>

namespace {
constexpr uint32_t WHITE = 0xF1F5F9, BLUE = 0x85CAFF, MUTED = 0xA9B8C8;
constexpr uint32_t BACKGROUND = 0x0C1420, STRIPE = 0x121E2C, SELECTED = 0x244660;

std::string chord(unsigned slot)
{
    return "Fn + " + std::to_string((slot + 1) % 10);
}
}

LvSettingShortcutsPage3::LvSettingShortcutsPage3(lv_obj_t *parent,const NodeIter &node,std::function<void()> back)
 : node_(node) { LeaveSelfPage=std::move(back); create_ui(parent); }
LvSettingShortcutsPage3::~LvSettingShortcutsPage3() {
 if(keyboard_root_&&keyboard_event_dsc_)lv_obj_remove_event_dsc(keyboard_root_,keyboard_event_dsc_);
 if (ComponensObj) { lv_obj_delete(ComponensObj); ComponensObj=nullptr; }
}
void LvSettingShortcutsPage3::AnimateNextIn(std::function<void()> done){if(done)done();}
void LvSettingShortcutsPage3::AnimateNextOut(std::function<void()> done){if(done)done();}
void LvSettingShortcutsPage3::LoadNextPage(){}
void LvSettingShortcutsPage3::LeaveNextPage()
{
    if (LeaveSelfPage) LeaveSelfPage();
}

void LvSettingShortcutsPage3::create_ui(lv_obj_t *parent) {
 if(!parent)return;
 for (unsigned i = 0; i < assignments_.size(); ++i)
    assignments_[i] = Launch::shortcut_app(i);
 ComponensObj=lv_obj_create(parent); lv_obj_set_size(ComponensObj,320,150); lv_obj_set_pos(ComponensObj,0,0);
 lv_obj_set_style_bg_color(ComponensObj,lv_color_hex(BACKGROUND),LV_PART_MAIN); lv_obj_set_style_bg_opa(ComponensObj,LV_OPA_COVER,LV_PART_MAIN);
 lv_obj_set_style_border_width(ComponensObj,0,LV_PART_MAIN); lv_obj_set_style_pad_all(ComponensObj,0,LV_PART_MAIN);
 lv_obj_remove_flag(ComponensObj,LV_OBJ_FLAG_SCROLLABLE);
 keyboard_root_=lv_screen_active();
 if(keyboard_root_&&LV_EVENT_KEYBOARD!=0)keyboard_event_dsc_=lv_obj_add_event_cb(keyboard_root_,keyboard_event_cb,static_cast<lv_event_code_t>(LV_EVENT_KEYBOARD),this);
 title_=lv_label_create(ComponensObj); lv_obj_set_pos(title_,10,1); lv_obj_set_style_text_color(title_,lv_color_hex(BLUE),LV_PART_MAIN);
 lv_obj_set_style_text_font(title_,settings_fonts::sans(16),LV_PART_MAIN);
 for (unsigned i = 0; i < rows_.size(); ++i) {
    auto &row = rows_[i];
    row.background = lv_obj_create(ComponensObj);
    lv_obj_remove_style_all(row.background);
    lv_obj_remove_flag(row.background, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(row.background, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_size(row.background, 308, 14);
    lv_obj_set_pos(row.background, 6, 21 + static_cast<int>(i) * 14);
    lv_obj_set_style_radius(row.background, 3, LV_PART_MAIN);
    lv_obj_set_style_bg_opa(row.background, LV_OPA_COVER, LV_PART_MAIN);

    row.action = lv_label_create(row.background);
    lv_obj_set_width(row.action, 290);
    lv_label_set_long_mode(row.action, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(row.action, settings_fonts::sans(12), LV_PART_MAIN);
    lv_obj_set_style_text_color(row.action, lv_color_hex(WHITE), LV_PART_MAIN);
    lv_obj_align(row.action, LV_ALIGN_LEFT_MID, 6, 0);

    row.binding = lv_label_create(row.background);
    lv_obj_set_width(row.binding, 184);
    lv_label_set_long_mode(row.binding, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(row.binding, settings_fonts::sans(12), LV_PART_MAIN);
    lv_obj_set_style_text_align(row.binding, LV_TEXT_ALIGN_RIGHT, LV_PART_MAIN);
    lv_obj_align(row.binding, LV_ALIGN_RIGHT_MID, -6, 0);
 }
 help_=lv_label_create(ComponensObj);lv_obj_set_pos(help_,10,136);lv_obj_set_style_text_color(help_,lv_color_hex(MUTED),LV_PART_MAIN);lv_obj_set_style_text_font(help_,settings_fonts::sans(11),LV_PART_MAIN);
 render();
}
void LvSettingShortcutsPage3::render()
{
    const auto title = picking_app_ ? "Choose app for " + chord(selected_) : "App shortcuts";
    lv_label_set_text(title_, title.c_str());
    const unsigned cursor = picking_app_ ? app_index_ : selected_;
    const unsigned start = cursor < rows_.size() ? 0 : cursor - rows_.size() + 1;
    for (unsigned i = 0; i < rows_.size(); ++i) {
        const unsigned index = start + i;
        auto &row = rows_[i];
        if (picking_app_ && index >= app_names_.size()) {
            lv_obj_add_flag(row.background, LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_remove_flag(row.background, LV_OBJ_FLAG_HIDDEN);
        const bool selected = index == cursor;
        lv_obj_set_style_bg_color(row.background,
            lv_color_hex(selected ? SELECTED : (i % 2 ? STRIPE : BACKGROUND)), LV_PART_MAIN);
        lv_obj_set_style_text_color(row.binding, lv_color_hex(selected ? BLUE : MUTED), LV_PART_MAIN);
        if (picking_app_) {
            lv_label_set_text(row.action, index == 0 ? "Unassigned" : app_names_[index].c_str());
            lv_label_set_text(row.binding, "");
        } else {
            lv_label_set_text(row.action, chord(index).c_str());
            lv_label_set_text(row.binding, assignments_[index].empty() ? "Unassigned"
                                                                      : assignments_[index].c_str());
        }
    }
    lv_label_set_text(help_, save_failed_ ? "Could not save shortcut"
        : picking_app_ ? "Enter save  |  Esc cancel" : "Enter assign  |  Esc back");
}

void LvSettingShortcutsPage3::handle_keyboard(lv_event_t *event)
{
    const auto *item = static_cast<const key_item *>(lv_event_get_param(event));
    if (!item || item->key_state != KBD_KEY_PRESSED) return;
    const auto key = item->semantic_key ? item->semantic_key : item->key_code;
    auto &cursor = picking_app_ ? app_index_ : selected_;
    const unsigned count = picking_app_ ? app_names_.size() : assignments_.size();
    if (key == KEY_UP) {
        cursor = cursor == 0 ? count - 1 : cursor - 1;
    } else if (key == KEY_DOWN) {
        cursor = (cursor + 1) % count;
    } else if (key == KEY_ENTER || key == KEY_RIGHT) {
        if (picking_app_) {
            const auto &name = app_names_[app_index_];
            save_failed_ = !Launch::set_shortcut_app(selected_, name);
            if (!save_failed_) {
                assignments_[selected_] = name;
                picking_app_ = false;
            }
        } else {
            const auto *launcher = UILaunchPage::active_launcher();
            if (!launcher) return;
            app_names_ = launcher->shortcut_app_names();
            app_names_.insert(app_names_.begin(), "");
            auto saved = std::find(app_names_.begin(), app_names_.end(), assignments_[selected_]);
            app_index_ = saved == app_names_.end() ? 0 : saved - app_names_.begin();
            save_failed_ = false;
            picking_app_ = true;
        }
    } else if (key == KEY_ESC || key == KEY_LEFT || key == KEY_BACKSPACE) {
        if (!picking_app_) {
            lv_event_stop_processing(event);
            LeaveNextPage();
            return;
        }
        save_failed_ = false;
        picking_app_ = false;
    } else {
        return;
    }
    render();
    lv_event_stop_processing(event);
}
void LvSettingShortcutsPage3::keyboard_event_cb(lv_event_t *event){
 auto *self=static_cast<LvSettingShortcutsPage3*>(lv_event_get_user_data(event));
 if(self)self->handle_keyboard(event);
}
std::unique_ptr<DComponens::LvglComponensBase> settings_shortcuts_page_factory(lv_obj_t *parent,const NodeIter &node,std::function<void()> back){
 return std::make_unique<LvSettingShortcutsPage3>(parent,node,std::move(back));
}
