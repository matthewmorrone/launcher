#include "launcher_remove_dialog.hpp"

#include "command_runner.hpp"
#include "input_keys.h"
#include "ui_global_hint.h"

#include <filesystem>
#include <mutex>
#include <optional>
#include <system_error>
#include <thread>
#include <utility>

namespace {
constexpr uint32_t kText = 0xe9eef5, kDim = 0x6b7585, kAccent = 0x6fdcf0, kDanger = 0xff7b72;
constexpr uint32_t kCard = 0x1b2230, kCardSelected = 0x23324a, kBackground = 0x10141b;
}

struct LauncherRemoveDialog::Shared {
    std::mutex mutex;
    std::optional<app_removal::Check> check;
    std::optional<std::string> uninstalled; // what went wrong, empty if it worked
};

LauncherRemoveDialog::LauncherRemoveDialog(std::string name, const std::string &icon, std::string file,
                                           std::string launcher, Actions actions)
    : name_(std::move(name)), actions_(std::move(actions)), shared_(std::make_shared<Shared>())
{
    previous_context_ = cp0_keyboard_get_input_context();
    previous_intercept_ = cp0_keyboard_get_lvgl_keypad_intercept();
    cp0_keyboard_set_input_context(KBD_INPUT_CONTEXT_TEXT);
    cp0_keyboard_set_lvgl_keypad_intercept(1);
    ui_global_hint::set_shortcut_capture_active(true);

    root_ = lv_obj_create(lv_layer_top());
    lv_obj_set_size(root_, 320, 170);
    lv_obj_set_pos(root_, 0, 0);
    lv_obj_set_style_bg_color(root_, lv_color_hex(kBackground), 0);
    lv_obj_set_style_bg_opa(root_, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(root_, 0, 0);
    lv_obj_set_style_pad_all(root_, 0, 0);
    lv_obj_remove_flag(root_, LV_OBJ_FLAG_SCROLLABLE);
    heading_ = add_label(10, 6, 300, 20, &lv_font_montserrat_16);
    lv_obj_t *image = lv_image_create(root_);
    lv_image_set_src(image, icon.c_str());
    lv_obj_set_size(image, 90, 90);
    lv_image_set_inner_align(image, LV_IMAGE_ALIGN_CONTAIN);
    lv_obj_set_pos(image, 10, 44);
    for (std::size_t i = 0; i < cards_.size(); ++i) {
        lv_obj_t *card = lv_obj_create(root_);
        lv_obj_set_size(card, 200, 46);
        lv_obj_set_pos(card, 110, 36 + static_cast<int32_t>(i) * 56);
        lv_obj_set_style_radius(card, 10, 0);
        lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
        lv_obj_set_style_border_width(card, 2, 0);
        lv_obj_set_style_pad_all(card, 0, 0);
        lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);
        rows_[i] = lv_label_create(card);
        lv_obj_set_style_text_font(rows_[i], &lv_font_montserrat_16, 0);
        lv_obj_align(rows_[i], LV_ALIGN_LEFT_MID, 12, 0);
        cards_[i] = card;
    }
    footer_ = add_label(10, 149, 300, 18, &lv_font_montserrat_12);
    screen_ = lv_screen_active();
    event_ = lv_obj_add_event_cb(screen_, key_cb, static_cast<lv_event_code_t>(LV_EVENT_KEYBOARD), this);
    timer_ = lv_timer_create(timer_cb, 100, this);
    start([file = std::move(file), launcher = std::move(launcher)](Shared &shared) {
        auto result = app_removal::check(file, launcher, run_command_and_wait);
        std::lock_guard<std::mutex> lock(shared.mutex);
        shared.check = std::move(result);
    });
    render();
}

LauncherRemoveDialog::~LauncherRemoveDialog() { close(); }

// The thread only touches what it shares, so it may outlive this dialog.
void LauncherRemoveDialog::start(std::function<void(Shared &)> work)
{
    try {
        std::thread([shared = shared_, work = std::move(work)] {
            try { work(*shared); } catch (...) {}
        }).detach();
    } catch (const std::system_error &) {
        step_ = Step::Failed;
        message_ = "Out of memory. Try again later";
    }
}

lv_obj_t *LauncherRemoveDialog::add_label(int x, int y, int width, int height, const lv_font_t *font)
{
    lv_obj_t *label = lv_label_create(root_);
    lv_obj_set_pos(label, x, y);
    lv_obj_set_size(label, width, height);
    lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    lv_obj_set_style_text_font(label, font, 0);
    lv_obj_set_style_text_color(label, lv_color_hex(kText), 0);
    return label;
}

void LauncherRemoveDialog::close()
{
    if (!root_) return;
    if (timer_) lv_timer_delete(timer_);
    timer_ = nullptr;
    if (screen_ && event_) lv_obj_remove_event_dsc(screen_, event_);
    event_ = nullptr;
    lv_obj_delete(root_);
    root_ = nullptr;
    cp0_keyboard_set_input_context(previous_context_);
    cp0_keyboard_set_lvgl_keypad_intercept(previous_intercept_);
    ui_global_hint::set_shortcut_capture_active(false);
}

void LauncherRemoveDialog::render()
{
    if (!root_) return;
    const bool confirm = step_ == Step::Confirm;
    const bool can_uninstall = !check_.package.empty();
    const std::string heading = confirm ? "Uninstall " + name_ + "?" : name_;
    lv_label_set_text(heading_, heading.c_str());

    std::string text = message_;
    if (step_ == Step::Checking) text = "Checking if it can be uninstalled...";
    else if (step_ == Step::Working) text = "Uninstalling... Esc leaves it running";
    else if (step_ == Step::Menu && text.empty())
        text = can_uninstall ? "Hidden apps stay installed" : check_.reason;
    else if (confirm) {
        text = "This removes the app from your Zero";
        if (!check_.also.empty()) {
            text = "Also removes: ";
            for (std::size_t i = 0; i < check_.also.size(); ++i)
                text += (i ? ", " : "") + std::filesystem::path(check_.also[i]).stem().string();
        }
    }
    lv_label_set_text(footer_, text.c_str());

    const char *menu[] = {LV_SYMBOL_EYE_CLOSE "  Hide", LV_SYMBOL_TRASH "  Uninstall"};
    const char *question[] = {LV_SYMBOL_LEFT "  Cancel", LV_SYMBOL_TRASH "  Yes, uninstall"};
    const bool idle = step_ != Step::Working && step_ != Step::Failed;
    for (int i = 0; i < 2; ++i) {
        const bool enabled = idle && (i == 0 || can_uninstall);
        const bool selected = idle && i == selected_;
        const uint32_t accent = confirm && i == 1 ? kDanger : kAccent;
        lv_label_set_text(rows_[i], confirm ? question[i] : menu[i]);
        lv_obj_set_style_text_color(rows_[i], lv_color_hex(!enabled ? kDim : selected ? accent : kText), 0);
        lv_obj_set_style_border_color(cards_[i], lv_color_hex(!selected ? kCard : enabled ? accent : kDim), 0);
        lv_obj_set_style_bg_color(cards_[i], lv_color_hex(selected ? kCardSelected : kCard), 0);
    }
}

void LauncherRemoveDialog::choose()
{
    if (step_ == Step::Failed) {
        closing_ = true;
    } else if (step_ == Step::Confirm) {
        if (selected_ == 0) {
            step_ = Step::Menu;
            selected_ = 1;
            return;
        }
        step_ = Step::Working;
        start([package = check_.package](Shared &shared) {
            auto result = app_removal::uninstall(package, run_command_and_wait);
            std::lock_guard<std::mutex> lock(shared.mutex);
            shared.uninstalled = std::move(result);
        });
    } else if (step_ != Step::Working) {
        if (selected_ == 0) {
            message_ = actions_.hide();
            if (message_.empty()) closing_ = true;
        } else if (!check_.package.empty()) {
            step_ = Step::Confirm;
            selected_ = 0; // Enter twice must not uninstall
        }
    }
}

void LauncherRemoveDialog::handle(const key_item &key)
{
    key_down_ = key.key_state != KBD_KEY_RELEASED;
    // Closing waits for the key to go up, or the home screen would act on it.
    if (closing_) {
        if (!key_down_) close();
        return;
    }
    if (key.key_state != KBD_KEY_PRESSED) return;
    switch (key.semantic_key ? key.semantic_key : key.key_code) {
    case KEY_ESC:
        if (step_ == Step::Confirm) {
            step_ = Step::Menu;
            selected_ = 1;
        } else {
            closing_ = true;
        }
        break;
    case KEY_ENTER:
        choose();
        break;
    case KEY_UP: case KEY_F: case KEY_SEMICOLON:
    case KEY_DOWN: case KEY_X: case KEY_DOT:
        if (step_ == Step::Working || step_ == Step::Failed) break;
        message_.clear();
        selected_ = 1 - selected_;
        break;
    default:
        break;
    }
    render();
}

void LauncherRemoveDialog::poll()
{
    std::optional<app_removal::Check> check;
    std::optional<std::string> uninstalled;
    {
        std::lock_guard<std::mutex> lock(shared_->mutex);
        std::swap(check, shared_->check);
        if (!key_down_) std::swap(uninstalled, shared_->uninstalled);
    }
    if (check) {
        check_ = std::move(*check);
        if (step_ == Step::Checking) step_ = Step::Menu;
        render();
    }
    if (!uninstalled) return;
    if (uninstalled->empty()) {
        close();
        actions_.uninstalled();
        return;
    }
    step_ = Step::Failed;
    message_ = *uninstalled;
    render();
}

void LauncherRemoveDialog::key_cb(lv_event_t *event) noexcept
{
    auto *self = static_cast<LauncherRemoveDialog *>(lv_event_get_user_data(event));
    const auto *key = static_cast<const key_item *>(lv_event_get_param(event));
    if (!self || !key) return;
    try { self->handle(*key); } catch (...) {}
    lv_event_stop_processing(event);
}

void LauncherRemoveDialog::timer_cb(lv_timer_t *timer) noexcept
{
    try { static_cast<LauncherRemoveDialog *>(lv_timer_get_user_data(timer))->poll(); } catch (...) {}
}
