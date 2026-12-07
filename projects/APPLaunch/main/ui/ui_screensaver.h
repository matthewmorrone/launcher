/*
 * SPDX-FileCopyrightText: 2026 M5Stack Technology CO LTD
 *
 * SPDX-License-Identifier: MIT
 */

#pragma once

#ifdef __cplusplus
extern "C" {
#endif

struct key_item;

/* Legacy API names retained for keyboard backends; this module only handles
 * the lock screen, not the removed bouncing-image screensaver. */
void ui_screensaver_init(void);
void ui_screensaver_deinit(void);

/* Lock now, as holding TAB does. */
void ui_screensaver_lock(void);
/* Unlock without the TAB, ENTER sequence (CYD unlock gesture). */
void ui_screensaver_unlock(void);
int ui_screensaver_filter_key(const struct key_item *item);
/* Includes the exit animation, until the working screen is fully visible. */
int ui_screensaver_is_active(void);
void ui_screensaver_set_foreground(int foreground);
/* Holding ESC for 3 s turns the screen off (sleep, no lock) while this is on.
 * The launcher enables it on its home screen and disables it inside pages,
 * where holding ESC returns home instead. */
void ui_screensaver_set_esc_sleep_enabled(int enabled);

#ifdef __cplusplus
}
#endif
