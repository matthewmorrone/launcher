#pragma once

#include "home_icon_buffer_pool.hpp"
#include "icon_shine.hpp"
#include "lvgl/lvgl.h"
#include "model/launcher_columns_model.hpp"

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>

// Home layout with one column per folder. Three columns are visible; the
// selected app sits in the middle, larger, with its neighbours above and below.
class LauncherColumnsView
{
public:
    LauncherColumnsView(lv_obj_t *parent, const launcher_columns::Model &model,
                        HomeIconBufferPool &icons, lv_event_cb_t on_click, void *user_data);
    ~LauncherColumnsView();
    LauncherColumnsView(const LauncherColumnsView &) = delete;
    LauncherColumnsView &operator=(const LauncherColumnsView &) = delete;

    // Drops the prepared icons and redraws. Call after the icon pool changes.
    void reload();
    // Redraws after the selection moved, sliding in from the given direction.
    void show_column_move(launcher_columns::Move move, int direction);
    void show_row_move(launcher_columns::Move move, int direction);
    void show_selection();
    // Updates the shine after an app stopped being new.
    void refresh_shine();

private:
    // Two spare columns and rows are only seen while sliding.
    static constexpr int kReach = 2;
    static constexpr int kSpan = 2 * kReach + 1;

    struct DrawBufferDeleter {
        void operator()(lv_draw_buf_t *buffer) const noexcept { if (buffer) lv_draw_buf_destroy(buffer); }
    };

    void slide(launcher_columns::Move move, int32_t column_offset, int32_t row_offset);
    void render();
    void render_icon(lv_obj_t *image, const launcher_columns::Entry *entry,
                     float column, float row, float visibility = 1.0f);
    void render_title(float slide);
    void render_position();
    void render_header_star(int slot, const launcher_columns::Column *column);
    const lv_image_dsc_t *thumbnail(const std::string &icon, int32_t size);
    static void slide_cb(void *view, int32_t value) noexcept;
    static void on_deleted(lv_event_t *event) noexcept;

    const launcher_columns::Model &model_;
    HomeIconBufferPool &icons_;
    lv_obj_t *container_ = nullptr;
    lv_obj_t *frame_ = nullptr;
    lv_obj_t *title_ = nullptr;
    lv_obj_t *track_ = nullptr;
    lv_obj_t *thumb_ = nullptr;
    std::array<lv_obj_t *, kSpan> headers_ = {};
    std::array<lv_obj_t *, kSpan> header_stars_ = {};
    IconShine::Buffer star_;
    std::array<std::array<lv_obj_t *, kSpan>, kSpan> cells_ = {};
    std::unordered_map<std::string, std::unique_ptr<lv_draw_buf_t, DrawBufferDeleter>> thumbnails_;
    std::string shown_title_;
    // Where the picture still is relative to the selection, in 1/256 steps.
    int32_t column_offset_ = 0;
    int32_t row_offset_ = 0;
    IconShine shine_;
};
