/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#include "global_hint_policy.hpp"

#include "input_keys.h"
#include "keyboard_input.h"

#include <cstring>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <cstdio>

#ifndef KEY_RIGHTSHIFT
#define KEY_RIGHTSHIFT 54
#endif

#ifndef KEY_COMPOSE
#define KEY_COMPOSE 127
#endif

#ifndef KEY_FN
#define KEY_FN 0x1d0
#endif

#ifndef KEY_MUTE
#define KEY_MUTE 113
#endif
#ifndef KEY_VOLUMEDOWN
#define KEY_VOLUMEDOWN 114
#endif
#ifndef KEY_VOLUMEUP
#define KEY_VOLUMEUP 115
#endif
#ifndef KEY_BRIGHTNESSDOWN
#define KEY_BRIGHTNESSDOWN 224
#endif
#ifndef KEY_BRIGHTNESSUP
#define KEY_BRIGHTNESSUP 225
#endif
#ifndef KEY_SYSRQ
#define KEY_SYSRQ 99
#endif
#ifndef KEY_PRINT
#define KEY_PRINT 210
#endif

namespace {

std::mutex binding_mutex;
std::map<int, GlobalHintBinding> custom_bindings;
bool bindings_loaded = false;

std::string binding_path()
{
    const char *home = std::getenv("HOME");
    return std::string(home ? home : "/home/pi") + "/.config/cardputerzero/shortcuts.conf";
}

void load_bindings_locked()
{
    if (bindings_loaded) return;
    bindings_loaded = true;
    std::ifstream input(binding_path());
    int action = 0;
    GlobalHintBinding binding;
    while (input >> action >> binding.key_code >> binding.modifiers >> binding.symbol_name) {
        binding.configured = true;
        custom_bindings[action] = binding;
    }
}

bool save_bindings_locked()
{
    const std::string path = binding_path();
    std::error_code error;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), error);
    if (error) return false;
    const std::string temporary = path + ".tmp";
    {
        std::ofstream output(temporary, std::ios::trunc);
        if (!output) return false;
        for (const auto &entry : custom_bindings)
            output << entry.first << ' ' << entry.second.key_code << ' '
                   << entry.second.modifiers << ' '
                   << (entry.second.symbol_name.empty() ? "Key" : entry.second.symbol_name) << '\n';
        output.flush();
        if (!output) return false;
    }
    std::filesystem::rename(temporary, path, error);
    return !error;
}

bool valid_custom_action(GlobalHintAction action)
{
    return action >= GlobalHintAction::BRIGHTNESS_UP &&
           action <= GlobalHintAction::SHOW_LOCK_HINT;
}

bool is_symbol_key_name(const char *name)
{
    if (!name || !name[0])
        return false;
    return std::strcmp(name, "Multi_key") == 0 || std::strcmp(name, "Menu") == 0 ||
           std::strcmp(name, "Sym") == 0 || std::strcmp(name, "SYM") == 0;
}

} // namespace

GlobalHintBinding global_hint_binding(GlobalHintAction action)
{
    if (!valid_custom_action(action)) return {};
    std::lock_guard<std::mutex> lock(binding_mutex);
    load_bindings_locked();
    const auto found = custom_bindings.find(static_cast<int>(action));
    return found == custom_bindings.end() ? GlobalHintBinding{} : found->second;
}

bool global_hint_set_binding(GlobalHintAction action, uint32_t key_code,
                             uint32_t modifiers, const std::string &symbol_name)
{
    if (!valid_custom_action(action) || key_code == 0 || symbol_name.empty() ||
        symbol_name.find_first_of(" \t\r\n") != std::string::npos) return false;
    std::lock_guard<std::mutex> lock(binding_mutex);
    load_bindings_locked();
    GlobalHintBinding binding;
    binding.configured = true;
    binding.key_code = key_code;
    binding.modifiers = modifiers & (KBD_MOD_SHIFT | KBD_MOD_CTRL | KBD_MOD_ALT | KBD_MOD_LOGO | KBD_MOD_FN);
    binding.symbol_name = symbol_name;
    custom_bindings[static_cast<int>(action)] = binding;
    return save_bindings_locked();
}

bool global_hint_clear_binding(GlobalHintAction action)
{
    if (!valid_custom_action(action)) return false;
    std::lock_guard<std::mutex> lock(binding_mutex);
    load_bindings_locked();
    custom_bindings.erase(static_cast<int>(action));
    return save_bindings_locked();
}

GlobalHintAction GlobalHintPolicy::action_for(const GlobalHintKeyInput &input) const
{
    if (input.pressed || input.repeated) {
        std::lock_guard<std::mutex> lock(binding_mutex);
        load_bindings_locked();
        for (const auto &entry : custom_bindings) {
            const auto &binding = entry.second;
            if (binding.key_code == input.key_code && binding.modifiers ==
                ((input.control ? KBD_MOD_CTRL : 0) | (input.alt ? KBD_MOD_ALT : 0) |
                 (input.shift ? KBD_MOD_SHIFT : 0) | (input.logo ? KBD_MOD_LOGO : 0) |
                 (input.fn ? KBD_MOD_FN : 0))) {
                const auto action = static_cast<GlobalHintAction>(entry.first);
                if (action == GlobalHintAction::TOGGLE_MUTE && input.repeated)
                    return GlobalHintAction::NONE;
                return action;
            }
        }
    }
    if (input.pressed || input.repeated) {
        switch (input.key_code) {
            case KEY_BRIGHTNESSUP:
                return GlobalHintAction::BRIGHTNESS_UP;
            case KEY_BRIGHTNESSDOWN:
                return GlobalHintAction::BRIGHTNESS_DOWN;
            case KEY_VOLUMEUP:
                return GlobalHintAction::VOLUME_UP;
            case KEY_VOLUMEDOWN:
                return GlobalHintAction::VOLUME_DOWN;
            case KEY_MUTE:
                return input.pressed ? GlobalHintAction::TOGGLE_MUTE : GlobalHintAction::NONE;
            default:
                break;
        }
    }

    if (!input.pressed)
        return GlobalHintAction::NONE;

    if (input.key_code == KEY_F10 && input.shift && !input.control && !input.alt)
        return GlobalHintAction::RESET_LCD;

    if (input.key_code == KEY_SYSRQ || input.key_code == KEY_PRINT ||
        (input.key_code == KEY_S && input.control && input.alt))
        return GlobalHintAction::TAKE_SCREENSHOT;

    if (input.key_code == KEY_FN)
        return GlobalHintAction::NONE;

    if (input.key_code == KEY_COMPOSE || is_symbol_key_name(input.symbol_name)) {
        return GlobalHintAction::SHOW_LOCK_HINT;
    }

    return GlobalHintAction::NONE;
}

std::string GlobalHintScreenshotPolicy::saved_file_message(
    const std::string &path, const std::string &home_directory)
{
    std::string display_path = path;
    const bool is_in_home = !home_directory.empty() &&
        display_path.compare(0, home_directory.size(), home_directory) == 0 &&
        (display_path.size() == home_directory.size() ||
         display_path[home_directory.size()] == '/');
    if (is_in_home)
        display_path.replace(0, home_directory.size(), "~");

    const std::size_t separator = display_path.find_last_of('/');
    if (separator == std::string::npos)
        return "Screenshot saved\n" + display_path;
    return "Saved: " + display_path.substr(separator + 1) + "\n" +
           display_path.substr(0, separator);
}
