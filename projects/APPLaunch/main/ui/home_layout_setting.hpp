#pragma once

#include "hal_lvgl_bsp.h"

#include <string>

// Which home screen to show: the carousel with folders you open (default), or
// one column per folder. Stored in the launcher's config.json.
inline bool home_columns_enabled()
{
    bool enabled = false;
    cp0_signal_config_api({"GetInt", "home_columns", "0"},
        [&](int code, std::string value) { enabled = code == 0 && value == "1"; });
    return enabled;
}

inline bool set_home_columns_enabled(bool enabled)
{
    bool saved = false;
    cp0_signal_config_api({"SetManyAndSave", "home_columns", enabled ? "1" : "0"},
        [&](int code, std::string) { saved = code == 0; });
    return saved;
}
