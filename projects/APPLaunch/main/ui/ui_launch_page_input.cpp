/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include "ui_launch_page.h"
#include "launch.h"

#include "hal_lvgl_bsp.h"
#include "input_keys.h"
#include "keyboard_input.h"
#include "sample_log.h"

#undef SLOGI
#define SLOGI(...) do { } while (0)

namespace {

// ============================================================
// audio
// ============================================================

static void audio_play_switch(void)
{
    cp0_signal_audio_api({"SystemSoundPlay", "1"}, nullptr);
}

static void audio_play_enter(void)
{
    cp0_signal_audio_api({"SystemSoundPlay", "2"}, nullptr);
}

static uint32_t fzxc_to_arrow(uint32_t key)
{
    switch (key)
    {
    case KEY_F:
        return KEY_UP;

    case KEY_X:
        return KEY_DOWN;

    case KEY_Z:
        return KEY_LEFT;

    case KEY_C:
        return KEY_RIGHT;

    default:
        return key;
    }
}

static UILaunchPage *page_from_event(lv_event_t *event)
{
    return event ? static_cast<UILaunchPage *>(lv_event_get_user_data(event)) : nullptr;
}

} // namespace

void UILaunchPage::handle_home_key(lv_event_t *event)
{
    if (!event)
        return;

    struct key_item *elm = static_cast<struct key_item *>(lv_event_get_param(event));
    if (!elm)
        return;

    /* Text editors own printable keys, including F/X/Z/C.  This callback is
     * installed on the active screen, so it must not let those events leak
     * into launcher navigation while an editor has selected text context. */
    if (elm->input_context == KBD_INPUT_CONTEXT_TEXT ||
        cp0_keyboard_get_input_context() == KBD_INPUT_CONTEXT_TEXT) {
        return;
    }

    constexpr uint32_t modifiers = KBD_MOD_SHIFT | KBD_MOD_CTRL | KBD_MOD_ALT |
                                   KBD_MOD_LOGO | KBD_MOD_FN;
    const uint32_t mods = elm->mods & modifiers;
    const uint32_t key = elm->key_code;
    const bool carrying = launch_ && launch_->carrying();
    if (elm->key_state == KBD_KEY_PRESSED && launch_ && key == KEY_G && mods == 0 &&
        launch_->columns_mode()) {
        /* G = grab: pick up the selected app and put it down again. */
        audio_play_switch();
        if (carrying) launch_->put_down_app();
        else launch_->pick_up_app();
        return;
    }
    /* Other shortcuts wait until the app is put down. */
    if (elm->key_state == KBD_KEY_PRESSED && launch_ && !carrying &&
        navigation_.keyboard_navigation_enabled()) {
        if (key == KEY_M && mods == 0) {
            /* M = monitor: open the System screen (the top-bar RAM readout). */
            audio_play_enter();
            launch_->launch_named_app("System");
            return;
        }
        if (key == KEY_E && mods == 0) {
            launch_->edit_selected_folder();
            return;
        }
        if (key == KEY_E && mods == KBD_MOD_SHIFT) {
            /* In the column layout E edits the app, so Shift+E edits its folder. */
            launch_->edit_current_column();
            return;
        }
        if ((key == KEY_D || key == KEY_DELETE) && mods == 0) {
            /* D = delete: hide or uninstall the selected app. */
            launch_->remove_selected_app();
            return;
        }
        if (key == KEY_V && mods == 0) {
            /* V = view: switch between the carousel and one column per folder. */
            audio_play_switch();
            launch_->toggle_columns_mode();
            return;
        }
        if (key >= KEY_F1 && key <= KEY_F10 && (mods == 0 || mods == KBD_MOD_FN)) {
            launch_->launch_shortcut(key - KEY_F1);
            return;
        }
        if (key >= KEY_1 && key <= KEY_0 && mods == KBD_MOD_FN) {
            launch_->launch_shortcut(key - KEY_1);
            return;
        }
    }

    uint32_t code = elm->semantic_key ? elm->semantic_key : fzxc_to_arrow(elm->key_code);

    SLOGI("[LAUNCHER] main_key_switch raw=%u->code=%u state=%s sym=%s",
           elm->key_code,
           code,
           kbd_state_name(elm->key_state),
           elm->sym_name);

    if (elm->key_state)
    {
        if (launch_ && launch_->columns_mode())
        {
            const bool column = code == KEY_LEFT || code == KEY_RIGHT;
            if (column || code == KEY_UP || code == KEY_DOWN)
            {
                const int direction = code == KEY_RIGHT || code == KEY_DOWN ? 1 : -1;
                audio_play_switch();
                if (carrying) launch_->carry_app(column, direction);
                else if (column) launch_->move_column(direction);
                else launch_->move_row(direction);
            }
            return;
        }
        switch (code)
        {
        case KEY_UP:
        {
            if (navigation_.keyboard_navigation_enabled())
            {
                audio_play_switch();
                switch_right();
            }
        }
        break;

        case KEY_DOWN:
        {
            if (navigation_.keyboard_navigation_enabled())
            {
                audio_play_switch();
                switch_left();
            }
        }
        break;

        case KEY_LEFT:
        {
            if (navigation_.keyboard_navigation_enabled())
            {
                audio_play_switch();
                switch_right();
            }
        }
        break;

        case KEY_RIGHT:
        {
            if (navigation_.keyboard_navigation_enabled())
            {
                audio_play_switch();
                switch_left();
            }
        }
        break;

        default:
            break;
        }
    }
    else if ((code == KEY_ESC || code == KEY_BACKSPACE) && launch_ &&
             navigation_.keyboard_navigation_enabled())
    {
        if (!launch_->cancel_carry()) launch_->leave_folder();
    }
    else if (code == KEY_ENTER)
    {
        audio_play_enter();
        launch_selected_app();
    }
}

void UILaunchPage::on_left_arrow_clicked(lv_event_t *event) noexcept
{
    try {
        if (UILaunchPage *self = page_from_event(event)) self->switch_right();
    } catch (...) {
    }
}

void UILaunchPage::on_right_arrow_clicked(lv_event_t *event) noexcept
{
    try {
        if (UILaunchPage *self = page_from_event(event)) self->switch_left();
    } catch (...) {
    }
}

void UILaunchPage::on_app_clicked(lv_event_t *event) noexcept
{
    try {
        if (UILaunchPage *self = page_from_event(event)) self->launch_selected_app();
    } catch (...) {
    }
}

void UILaunchPage::on_home_key(lv_event_t *event) noexcept
{
    try {
        if (UILaunchPage *self = page_from_event(event)) self->handle_home_key(event);
    } catch (...) {
    }
}
