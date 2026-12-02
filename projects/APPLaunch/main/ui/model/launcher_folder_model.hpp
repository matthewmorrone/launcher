#pragma once

#include <algorithm>
#include <array>
#include <cctype>
#include <initializer_list>
#include <string>
#include <string_view>

namespace launcher_folders {
enum class Folder { Root, AI, Games, Media, Radio, Tools, Development, System };
struct Definition { Folder id; const char *title; };
inline constexpr std::array<Definition, 7> definitions = {{
    {Folder::AI, "AI & Voice"}, {Folder::Games, "Games"},
    {Folder::Media, "Media"}, {Folder::Radio, "Radio"},
    {Folder::Tools, "Tools"}, {Folder::Development, "Development"},
    {Folder::System, "System"},
}};
inline const char *title(Folder id) {
    for (const auto &folder : definitions) if (folder.id == id) return folder.title;
    return "Apps";
}
inline Folder classify(std::string name) {
    std::transform(name.begin(), name.end(), name.begin(),
        [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    auto is = [&](std::initializer_list<std::string_view> names) {
        return std::any_of(names.begin(), names.end(), [&](std::string_view item) { return name == item; });
    };
    auto has = [&](std::string_view part) { return name.find(part) != std::string::npos; };
    if (is({"settings", "store"})) return Folder::Root;
    if (is({"codex", "claude", "zclaw", "voice chat", "voice tools"})) return Folder::AI;
    if (has("retro") || has("refract") || is({"snake", "tank", "tank battle", "game"})) return Folder::Games;
    if (is({"camera", "auracam", "music", "piano", "rec", "recorder"})) return Folder::Media;
    if (has("lora") || has("sdr") || has("nfc") || has("subg") || has("spectrum") ||
        has("marauder") || has("bruce") || name.rfind("ir ", 0) == 0) return Folder::Radio;
    if (is({"cli", "python", "ssh", "esp flasher", "my apps"})) return Folder::Development;
    if (is({"keyboard guide", "factorytest", "factory test", "mountable", "wifi usb"})) return Folder::System;
    return Folder::Tools;
}
}
