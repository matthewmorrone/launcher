#pragma once
#include "lvgl/lvgl.h"
#include "keyboard_input.h"
#include "input_keys.h"
#include "ui_global_hint.h"
#include <algorithm>
#include <array>
#include <functional>
#include <string>
#include <utility>
#include <vector>

class LauncherFolderEditor {
public:
    using Update = std::function<std::string(int, const std::string &)>;
    LauncherFolderEditor(std::string title, std::vector<std::pair<std::string, std::string>> icons, Update update,
                         bool icon_only = false, const std::string &current_icon = {})
        : title_(std::move(title)), icons_(std::move(icons)), update_(std::move(update)), icon_only_(icon_only)
    {
        for (unsigned i = 0; i < icons_.size(); ++i)
            if (!current_icon.empty() && icons_[i].second == current_icon) { icon_ = i; break; }
        if (icon_only_) mode_ = 2;
        previous_context_ = cp0_keyboard_get_input_context();
        previous_intercept_ = cp0_keyboard_get_lvgl_keypad_intercept();
        cp0_keyboard_set_input_context(KBD_INPUT_CONTEXT_TEXT);
        cp0_keyboard_set_lvgl_keypad_intercept(1);
        ui_global_hint::set_shortcut_capture_active(true);
        root_ = lv_obj_create(lv_layer_top());
        lv_obj_set_size(root_, 320, 170);
        lv_obj_set_pos(root_, 0, 0);
        lv_obj_set_style_bg_color(root_, lv_color_hex(0x10141b), 0);
        lv_obj_set_style_bg_opa(root_, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(root_, 0, 0);
        lv_obj_set_style_pad_all(root_, 0, 0);
        lv_obj_remove_flag(root_, LV_OBJ_FLAG_SCROLLABLE);
        heading_ = label(10, 4, 300, 20, &lv_font_montserrat_16);
        for (unsigned i = 0; i < cards_.size(); ++i) {
            auto *card = lv_obj_create(root_);
            lv_obj_set_size(card, 186, 46);
            lv_obj_set_pos(card, 124, 38 + i * 56);
            lv_obj_set_style_radius(card, 10, 0);
            lv_obj_set_style_bg_color(card, lv_color_hex(0x1b2230), 0);
            lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
            lv_obj_set_style_border_width(card, 2, 0);
            lv_obj_set_style_border_color(card, lv_color_hex(0x1b2230), 0);
            lv_obj_set_style_pad_all(card, 0, 0);
            lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);
            auto *text = lv_label_create(card);
            lv_obj_set_style_text_font(text, &lv_font_montserrat_16, 0);
            lv_obj_align(text, LV_ALIGN_LEFT_MID, 14, 0);
            cards_[i] = card; rows_[i] = text;
        }
        input_ = lv_textarea_create(root_);
        lv_obj_set_pos(input_, 10, 60);
        lv_obj_set_size(input_, 300, 38);
        lv_textarea_set_one_line(input_, true);
        lv_textarea_set_max_length(input_, 48);
        lv_obj_set_style_text_font(input_, &lv_font_montserrat_14, 0);
        preview_ = lv_image_create(root_);
        lv_obj_set_pos(preview_, 10, 38);
        lv_image_set_scale(preview_, 256);
        for (unsigned i = 0; i < cells_.size(); ++i) {
            auto *cell = lv_obj_create(root_);
            lv_obj_set_size(cell, kCellW, kCellH);
            lv_obj_set_pos(cell, 6 + (i % kCols) * kCellW, 28 + (i / kCols) * kCellH);
            lv_obj_set_style_bg_opa(cell, LV_OPA_TRANSP, 0);
            lv_obj_set_style_radius(cell, 8, 0);
            lv_obj_set_style_border_width(cell, 0, 0);
            lv_obj_set_style_pad_all(cell, 0, 0);
            lv_obj_remove_flag(cell, LV_OBJ_FLAG_SCROLLABLE);
            auto *img = lv_image_create(cell);
            lv_image_set_scale(img, 88);
            lv_obj_center(img);
            cells_[i] = cell; imgs_[i] = img;
        }
        footer_ = label(10, 151, 300, 18, &lv_font_montserrat_12);
        screen_ = lv_screen_active();
        event_ = lv_obj_add_event_cb(screen_, callback, static_cast<lv_event_code_t>(LV_EVENT_KEYBOARD), this);
        render();
    }
    ~LauncherFolderEditor() { close(); }
private:
    lv_obj_t *label(int x, int y, int width, int height, const lv_font_t *font)
    {
        auto *obj = lv_label_create(root_);
        lv_obj_set_pos(obj, x, y); lv_obj_set_size(obj, width, height);
        lv_label_set_long_mode(obj, LV_LABEL_LONG_DOT);
        lv_obj_set_style_text_font(obj, font, 0);
        lv_obj_set_style_text_color(obj, lv_color_hex(0xe9eef5), 0);
        return obj;
    }
    void close()
    {
        if (!root_) return;
        if (screen_ && event_) lv_obj_remove_event_dsc(screen_, event_);
        event_ = nullptr;
        lv_obj_delete(root_); root_ = nullptr;
        cp0_keyboard_set_input_context(previous_context_);
        cp0_keyboard_set_lvgl_keypad_intercept(previous_intercept_);
        ui_global_hint::set_shortcut_capture_active(false);
    }
    void render()
    {
        const std::string heading = mode_ == 1 ? "Rename: " + title_ : title_;
        lv_label_set_text(heading_, heading.c_str());
        lv_obj_add_flag(input_, LV_OBJ_FLAG_HIDDEN);
        lv_obj_add_flag(preview_, LV_OBJ_FLAG_HIDDEN);
        const char *menu[] = {LV_SYMBOL_IMAGE "   Change icon", LV_SYMBOL_EDIT "   Rename"};
        for (unsigned i = 0; i < cards_.size(); ++i) {
            if (mode_ != 0) { lv_obj_add_flag(cards_[i], LV_OBJ_FLAG_HIDDEN); continue; }
            lv_obj_remove_flag(cards_[i], LV_OBJ_FLAG_HIDDEN);
            const bool selected = i == selected_;
            lv_label_set_text(rows_[i], menu[i]);
            lv_obj_set_style_text_color(rows_[i], lv_color_hex(selected ? 0x6fdcf0 : 0xe9eef5), 0);
            lv_obj_set_style_border_color(cards_[i], lv_color_hex(selected ? 0x6fdcf0 : 0x1b2230), 0);
            lv_obj_set_style_bg_color(cards_[i], lv_color_hex(selected ? 0x23324a : 0x1b2230), 0);
        }
        if (mode_ == 0) {
            const std::string &current = icons_.empty() ? std::string() : icons_[icon_].second;
            lv_image_set_src(preview_, current.empty() ? "A:/share/images/folder_100.png" : current.c_str());
            lv_obj_remove_flag(preview_, LV_OBJ_FLAG_HIDDEN);
        }
        if (mode_ == 1) lv_obj_remove_flag(input_, LV_OBJ_FLAG_HIDDEN);
        const unsigned first = (icon_ / kCols / kRows) * kCols * kRows;
        for (unsigned i = 0; i < cells_.size(); ++i) {
            const unsigned index = first + i;
            if (mode_ != 2 || index >= icons_.size()) { lv_obj_add_flag(cells_[i], LV_OBJ_FLAG_HIDDEN); continue; }
            lv_obj_remove_flag(cells_[i], LV_OBJ_FLAG_HIDDEN);
            const auto &path = icons_[index].second;
            lv_image_set_src(imgs_[i], path.empty() ? "A:/share/images/folder_100.png" : path.c_str());
            lv_obj_center(imgs_[i]);
            const bool selected = index == icon_;
            lv_obj_set_style_border_width(cells_[i], selected ? 2 : 0, 0);
            lv_obj_set_style_border_color(cells_[i], lv_color_hex(0x6fdcf0), 0);
            lv_obj_set_style_bg_opa(cells_[i], selected ? LV_OPA_20 : LV_OPA_TRANSP, 0);
            lv_obj_set_style_bg_color(cells_[i], lv_color_hex(0x6fdcf0), 0);
        }
        lv_label_set_text(footer_, message_.c_str());
    }
    void handle(const key_item &key)
    {
        if (closing_) { if (key.key_state == KBD_KEY_RELEASED) close(); return; }
        if (key.key_state != KBD_KEY_PRESSED && key.key_state != KBD_KEY_REPEATED) return;
        auto code = key.semantic_key ? key.semantic_key : key.key_code;
        if (mode_ != 1) {
            switch (code) {
            case KEY_F: case KEY_SEMICOLON: code = KEY_UP; break;
            case KEY_X: case KEY_DOT: code = KEY_DOWN; break;
            case KEY_Z: case KEY_COMMA: code = KEY_LEFT; break;
            case KEY_C: case KEY_SLASH: code = KEY_RIGHT; break;
            default: break;
            }
        }
        message_.clear();
        if (code == KEY_ESC) {
            if (mode_ && !icon_only_) mode_ = 0;
            else closing_ = true;
        } else if (code == KEY_ENTER && key.key_state == KBD_KEY_PRESSED) {
            if (mode_ == 1) {
                const std::string name = lv_textarea_get_text(input_);
                message_ = update_(0, name);
                if (message_.empty()) { title_ = name; mode_ = 0; message_ = "Name saved"; }
            } else if (mode_ == 2) {
                message_ = update_(1, icons_[icon_].second);
                if (message_.empty()) {
                    if (icon_only_) closing_ = true;
                    else { mode_ = 0; message_ = "Icon saved"; }
                }
            } else if (selected_ == 0) mode_ = 2;
            else {
                mode_ = 1; lv_textarea_set_text(input_, ""); lv_textarea_set_placeholder_text(input_, title_.c_str());
            }
        } else if (mode_ == 1) {
            if (key.key_code == KEY_BACKSPACE) lv_textarea_delete_char(input_);
            else if (key.utf8[0] && key.utf8[0] != '\t' && key.utf8[0] != '\n' && !(key.mods & (KBD_MOD_CTRL | KBD_MOD_ALT)))
                lv_textarea_add_text(input_, key.utf8);
        } else if (code == KEY_UP || code == KEY_DOWN || code == KEY_LEFT || code == KEY_RIGHT) {
            if (mode_ == 2) {
                const int count = static_cast<int>(icons_.size());
                if (count) {
                    int next = static_cast<int>(icon_);
                    if (code == KEY_LEFT) next = (next + count - 1) % count;
                    else if (code == KEY_RIGHT) next = (next + 1) % count;
                    else if (code == KEY_UP) next = next >= static_cast<int>(kCols) ? next - kCols : next;
                    else next = next + static_cast<int>(kCols) < count ? next + kCols : next;
                    icon_ = static_cast<unsigned>(next);
                }
            } else {
                const unsigned count = 2;
                selected_ = (code == KEY_UP || code == KEY_LEFT) ? (selected_ + count - 1) % count : (selected_ + 1) % count;
            }
        }
        render();
    }
    static void callback(lv_event_t *event)
    {
        auto *self = static_cast<LauncherFolderEditor *>(lv_event_get_user_data(event));
        const auto *key = static_cast<const key_item *>(lv_event_get_param(event));
        if (!self || !key) return;
        try { self->handle(*key); } catch (...) { self->message_ = "Folder edit failed"; self->render(); }
        lv_event_stop_processing(event);
    }
    std::string title_, message_;
    std::vector<std::pair<std::string, std::string>> icons_;
    Update update_;
    int mode_ = 0;
    unsigned selected_ = 0, icon_ = 0;
    bool closing_ = false;
    bool icon_only_ = false;
    decltype(cp0_keyboard_get_input_context()) previous_context_;
    int previous_intercept_ = 0;
    lv_obj_t *root_ = nullptr, *screen_ = nullptr, *heading_ = nullptr, *input_ = nullptr, *preview_ = nullptr, *footer_ = nullptr;
    static constexpr unsigned kCols = 7, kRows = 3, kCellW = 44, kCellH = 40;
    std::array<lv_obj_t *, 2> rows_{}, cards_{};
    std::array<lv_obj_t *, kCols * kRows> cells_{}, imgs_{};
    lv_event_dsc_t *event_ = nullptr;
};
