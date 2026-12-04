/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#include "cp0_enum_cast.h"

#include <cstdint>

struct ScreensaverHoldDecision
{
    /* The hold matured past the hint delay: announce what the gesture will do. */
    bool show_hint = false;
    /* A visible hint was cleared (release, another key, or a state change), so
     * the caller must take the announcement down again. */
    bool hide_hint = false;
    /* The hold matured past the lock delay: enter the lock screen. */
    bool fire = false;
};

class ScreensaverModel
{
public:
    enum class ScreenOffMetric : uint32_t {
        HoldMs = 3000,
    };
    enum class HoldHintMetric : uint32_t {
        HintMs = 500,
    };

    static constexpr uint32_t screen_off_hold_ms()
    {
        return CP0_ENUM_CAST_UINT32(ScreenOffMetric::HoldMs);
    }

    static constexpr uint32_t hold_hint_ms()
    {
        return CP0_ENUM_CAST_UINT32(HoldHintMetric::HintMs);
    }

    void reset(uint32_t now);
    void set_foreground(bool foreground, uint32_t now);
    bool should_activate(uint32_t now, uint32_t timeout_ms, bool runtime_ready) const;
    void activate();
    void deactivate();

    /* Keys belong to the lock-screen state machine once the screensaver is up.
     * While it is idle the screensaver only needs to know that something
     * happened, so the next automatic activation is measured from here. */
    void note_activity(uint32_t now);

    /* Observation-only tracking of the long-press that requests the lock.
     * It never reports a consume decision: the press and release must keep
     * reaching the page underneath, which owns the short-tap meaning of the
     * same key.  poll_hold() reports the hint maturing and the gesture firing. */
    ScreensaverHoldDecision observe_hold_key(uint32_t key_code, bool released, uint32_t now);
    ScreensaverHoldDecision poll_hold(uint32_t now);

    /* Holding ESC asks for sleep (screen off, no lock) only on the launcher
     * home screen; inside a page the same gesture belongs to "return home". */
    void set_esc_hold_enabled(bool enabled);
    bool esc_hold_enabled() const { return esc_hold_enabled_; }
    /* The key that started the pending hold (KEY_TAB or KEY_ESC), 0 if none. */
    uint32_t hold_key() const { return hold_pending_ ? hold_key_ : 0; }

    bool active() const { return active_; }
    uint32_t hold_elapsed_ms(uint32_t now) const {
        if (!hold_pending_) return 0;
        const uint32_t elapsed = now - hold_down_tick_;
        return elapsed < screen_off_hold_ms() ? elapsed : screen_off_hold_ms();
    }

    bool hold_pending() const { return hold_pending_; }
    bool hold_hint_visible() const { return hold_hint_shown_; }
    bool foreground() const { return foreground_; }
    uint32_t last_activity_tick() const { return last_activity_tick_; }

private:
    void clear_hold();

    uint32_t last_activity_tick_ = 0;
    uint32_t hold_down_tick_ = 0;
    uint32_t hold_key_ = 0;
    bool active_ = false;
    bool foreground_ = true;
    bool hold_pending_ = false;
    bool hold_fired_ = false;
    bool hold_hint_shown_ = false;
    bool esc_hold_enabled_ = true;
};
