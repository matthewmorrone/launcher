#include "launcher_columns_view.hpp"

#include "ui.h"

#include <algorithm>
#include <cmath>

namespace {

using launcher_columns::Move;

constexpr int32_t kWidth = 320;
constexpr int32_t kHeight = 150;
constexpr int32_t kCenterX = kWidth / 2;
constexpr int32_t kCenterY = 76;
constexpr float kColumnPitch = 107.0f;

// Icon sizes at rest: the selected app, the selected app of a side column, and
// the apps above and below. Thumbnails are prepared at exactly these sizes.
constexpr int32_t kSelectedSize = 58;
constexpr int32_t kSideSize = 44;
constexpr int32_t kNeighbourSize = 24;

constexpr int32_t kSlideTimeMs = 160;
constexpr int32_t kOffsetUnit = 256;
constexpr int32_t kStarSize = 10;
constexpr uint32_t kAccent = 0xF2C94C;
constexpr uint32_t kCarry = 0x4FC3F7; // frame while an app is being moved
constexpr auto kMain = LV_PART_MAIN | LV_STATE_DEFAULT;

float mix(float from, float to, float amount) { return from + (to - from) * amount; }

lv_opa_t opacity(float value)
{
    return static_cast<lv_opa_t>(std::clamp(std::lround(value), 0L, 255L));
}

void set_hidden(lv_obj_t *object, bool hidden)
{
    if (hidden) lv_obj_add_flag(object, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_remove_flag(object, LV_OBJ_FLAG_HIDDEN);
}

lv_obj_t *create_box(lv_obj_t *parent, int32_t x, int32_t y, int32_t width, int32_t height)
{
    lv_obj_t *box = lv_obj_create(parent);
    lv_obj_remove_style_all(box);
    lv_obj_remove_flag(box, static_cast<lv_obj_flag_t>(
        LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_CLICK_FOCUSABLE));
    lv_obj_set_pos(box, x, y);
    lv_obj_set_size(box, width, height);
    return box;
}

lv_obj_t *create_label(lv_obj_t *parent, int32_t width, int font_size, lv_label_long_mode_t mode)
{
    lv_font_t *font = launcher_fonts().get("Montserrat-Bold.ttf", font_size, LV_FREETYPE_FONT_STYLE_BOLD);
    lv_obj_t *label = lv_label_create(parent);
    lv_label_set_long_mode(label, mode);
    lv_label_set_text(label, "");
    lv_obj_set_style_text_font(label, font, kMain);
    lv_obj_set_style_text_align(label, LV_TEXT_ALIGN_CENTER, kMain);
    lv_obj_set_style_text_color(label, lv_color_white(), kMain);
    lv_obj_set_size(label, width, lv_font_get_line_height(font));
    return label;
}

// How much of the pixel lies inside a rounded square: 0 outside, 1 inside.
float corner_coverage(int32_t x, int32_t y, int32_t size, float radius)
{
    const float px = std::min(x + 0.5f, size - x - 0.5f);
    const float py = std::min(y + 0.5f, size - y - 0.5f);
    if (px >= radius || py >= radius) return 1.0f;
    return std::clamp(radius - std::hypot(radius - px, radius - py) + 0.5f, 0.0f, 1.0f);
}

// Averages every source pixel under each target pixel. Icons shrink to a
// quarter of their size here, where plain bilinear sampling skips pixels.
lv_draw_buf_t *shrink_icon(const lv_image_dsc_t &source, int32_t size)
{
    if (source.header.cf != LV_COLOR_FORMAT_ARGB8888 || !source.header.w || !source.header.h)
        return nullptr;
    lv_draw_buf_t *output = lv_draw_buf_create(size, size, LV_COLOR_FORMAT_ARGB8888, LV_STRIDE_AUTO);
    if (!output) return nullptr;

    const float step_x = static_cast<float>(source.header.w) / size;
    const float step_y = static_cast<float>(source.header.h) / size;
    const float radius = size * 0.22f;
    for (int32_t y = 0; y < size; ++y) {
        auto *row = static_cast<lv_color32_t *>(lv_draw_buf_goto_xy(output, 0, y));
        const float top = y * step_y, bottom = top + step_y;
        for (int32_t x = 0; x < size; ++x) {
            const float left = x * step_x, right = left + step_x;
            float weight = 0, alpha = 0, red = 0, green = 0, blue = 0;
            for (int32_t sy = static_cast<int32_t>(top); sy < bottom && sy < source.header.h; ++sy) {
                const auto *line = reinterpret_cast<const lv_color32_t *>(
                    source.data + static_cast<std::size_t>(sy) * source.header.stride);
                const float height = std::min(bottom, sy + 1.0f) - std::max(top, static_cast<float>(sy));
                for (int32_t sx = static_cast<int32_t>(left); sx < right && sx < source.header.w; ++sx) {
                    const float area = height *
                        (std::min(right, sx + 1.0f) - std::max(left, static_cast<float>(sx)));
                    const float covered = area * line[sx].alpha;
                    weight += area;
                    alpha += covered;
                    red += covered * line[sx].red;
                    green += covered * line[sx].green;
                    blue += covered * line[sx].blue;
                }
            }
            lv_color32_t pixel{};
            if (alpha > 0 && weight > 0) {
                pixel.red = opacity(red / alpha);
                pixel.green = opacity(green / alpha);
                pixel.blue = opacity(blue / alpha);
                pixel.alpha = opacity(alpha / weight * corner_coverage(x, y, size, radius));
            }
            row[x] = pixel;
        }
    }
    return output;
}

} // namespace

LauncherColumnsView::LauncherColumnsView(lv_obj_t *parent, const launcher_columns::Model &model,
                                         HomeIconBufferPool &icons, lv_event_cb_t on_click,
                                         void *user_data)
    : model_(model), icons_(icons)
{
    container_ = create_box(parent, 0, 0, kWidth, kHeight);
    lv_obj_set_align(container_, LV_ALIGN_CENTER);
    lv_obj_add_event_cb(container_, on_deleted, LV_EVENT_DELETE, this);

    for (auto &column : cells_)
        for (lv_obj_t *&cell : column) {
            cell = lv_image_create(container_);
            lv_obj_add_flag(cell, LV_OBJ_FLAG_HIDDEN);
        }

    // A carried app passes in front of the others.
    lv_obj_move_foreground(cells_[kReach][kReach]);

    frame_ = create_box(container_, kCenterX - 32, kCenterY - 32, 64, 64);
    lv_obj_set_style_border_width(frame_, 2, kMain);
    lv_obj_set_style_border_color(frame_, lv_color_hex(kAccent), kMain);
    lv_obj_set_style_radius(frame_, 16, kMain);
    lv_obj_add_flag(frame_, LV_OBJ_FLAG_CLICKABLE);
    if (on_click) lv_obj_add_event_cb(frame_, on_click, LV_EVENT_CLICKED, user_data);

    title_ = create_label(container_, 150, 14, LV_LABEL_LONG_SCROLL_CIRCULAR);
    lv_obj_set_pos(title_, kCenterX - 75, 108);

    for (lv_obj_t *&header : headers_) {
        header = create_label(container_, 100, 12, LV_LABEL_LONG_DOT);
        lv_obj_set_y(header, 0);
    }

    star_ = IconShine::star(kStarSize);
    for (lv_obj_t *&star : header_stars_) {
        star = lv_image_create(container_);
        if (star_) lv_image_set_src(star, reinterpret_cast<const lv_image_dsc_t *>(star_.get()));
        lv_obj_add_flag(star, LV_OBJ_FLAG_HIDDEN);
    }

    track_ = create_box(container_, 201, 48, 3, 56);
    lv_obj_set_style_bg_color(track_, lv_color_hex(0x2A2A2C), kMain);
    lv_obj_set_style_bg_opa(track_, LV_OPA_COVER, kMain);
    lv_obj_set_style_radius(track_, LV_RADIUS_CIRCLE, kMain);
    thumb_ = create_box(track_, 0, 0, 3, 8);
    lv_obj_set_style_bg_color(thumb_, lv_color_hex(kAccent), kMain);
    lv_obj_set_style_bg_opa(thumb_, LV_OPA_COVER, kMain);
    lv_obj_set_style_radius(thumb_, LV_RADIUS_CIRCLE, kMain);

    render();
}

LauncherColumnsView::~LauncherColumnsView()
{
    lv_anim_delete(this, slide_cb);
    if (!container_) return;
    lv_obj_remove_event_cb_with_user_data(container_, on_deleted, this);
    lv_obj_delete(container_);
}

void LauncherColumnsView::on_deleted(lv_event_t *event) noexcept
{
    auto *self = static_cast<LauncherColumnsView *>(lv_event_get_user_data(event));
    if (!self || lv_event_get_target(event) != lv_event_get_current_target(event)) return;
    lv_anim_delete(self, slide_cb);
    self->container_ = nullptr;
}

void LauncherColumnsView::reload()
{
    shine_.clear();
    if (container_)
        for (auto &column : cells_)
            for (lv_obj_t *cell : column) lv_image_set_src(cell, nullptr);
    thumbnails_.clear();
    show_selection();
}

void LauncherColumnsView::show_selection() { slide(Move::Jump, 0, 0); }

void LauncherColumnsView::show_column_move(Move move, int direction)
{
    if (move != Move::None) slide(move, direction * kOffsetUnit, 0);
}

void LauncherColumnsView::show_row_move(Move move, int direction)
{
    if (move != Move::None) slide(move, 0, direction * kOffsetUnit);
}

// The model already holds the new selection, so the picture starts one place
// away from it and slides to rest. A key pressed mid-slide just starts again.
void LauncherColumnsView::slide(Move move, int32_t column_offset, int32_t row_offset)
{
    lv_anim_delete(this, slide_cb);
    shine_.clear();
    const bool animate = move == Move::Slide && container_;
    column_offset_ = animate ? column_offset : 0;
    row_offset_ = animate ? row_offset : 0;
    render();
    if (!animate) {
        refresh_shine();
        return;
    }

    lv_anim_t animation;
    lv_anim_init(&animation);
    lv_anim_set_var(&animation, this);
    lv_anim_set_exec_cb(&animation, slide_cb);
    lv_anim_set_values(&animation, column_offset + row_offset, 0);
    lv_anim_set_duration(&animation, kSlideTimeMs);
    lv_anim_set_path_cb(&animation, lv_anim_path_ease_out);
    if (!lv_anim_start(&animation)) show_selection();
}

void LauncherColumnsView::slide_cb(void *view, int32_t value) noexcept
{
    auto *self = static_cast<LauncherColumnsView *>(view);
    try {
        if (self->column_offset_) self->column_offset_ = value;
        else self->row_offset_ = value;
        self->render();
        if (value == 0) self->refresh_shine();
    } catch (...) {
    }
}

void LauncherColumnsView::refresh_shine()
{
    // Mid-slide the icons are scaled; the end of the slide calls this again.
    if (!container_ || column_offset_ || row_offset_) return;
    std::vector<lv_obj_t *> images;
    for (int c = -1; c <= 1; ++c) {
        const launcher_columns::Column *column = model_.column(c);
        render_header_star(c + kReach, column);
        for (int r = -1; r <= 1; ++r) {
            const launcher_columns::Entry *entry = launcher_columns::Model::entry(column, r);
            if (entry && entry->fresh) images.push_back(cells_[c + kReach][r + kReach]);
        }
    }
    shine_.show(images);
}

// The star after a folder's name says that something new is in there.
void LauncherColumnsView::render_header_star(int slot, const launcher_columns::Column *column)
{
    lv_obj_t *header = headers_[slot], *star = header_stars_[slot];
    const bool shown = star_ && column && column->has_fresh();
    set_hidden(star, !shown);
    if (!shown) return;
    lv_point_t text{};
    lv_text_get_size(&text, column->title.c_str(), lv_obj_get_style_text_font(header, LV_PART_MAIN),
                     0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    const int32_t half = std::min<int32_t>(text.x, 100) / 2;
    lv_obj_set_pos(star, lv_obj_get_style_x(header, LV_PART_MAIN) + 50 + half + 2, 2);
    lv_obj_set_style_image_opa(star, lv_obj_get_style_text_opa(header, LV_PART_MAIN), kMain);
}

void LauncherColumnsView::render()
{
    if (!container_) return;
    const float column_shift = static_cast<float>(column_offset_) / kOffsetUnit;
    const float row_shift = static_cast<float>(row_offset_) / kOffsetUnit;
    const bool carrying = model_.holding();

    for (int c = -kReach; c <= kReach; ++c) {
        const launcher_columns::Column *column = model_.column(c);
        const float x = c + column_shift;
        const float distance = std::min(std::fabs(x), 1.0f);

        lv_obj_t *header = headers_[c + kReach];
        set_hidden(header, !column);
        if (column) {
            if (column->title != lv_label_get_text(header))
                lv_label_set_text(header, column->title.c_str());
            lv_obj_set_x(header, static_cast<int32_t>(std::lround(kCenterX - 50 + x * kColumnPitch)));
            lv_obj_set_style_text_color(
                header, lv_color_mix(lv_color_white(), lv_color_hex(kAccent), opacity(distance * 255)), kMain);
            lv_obj_set_style_text_opa(header, opacity(mix(255, 130, distance)), kMain);
        }
        render_header_star(c + kReach, column);

        for (int r = -kReach; r <= kReach; ++r) {
            const launcher_columns::Entry *entry = launcher_columns::Model::entry(column, r);
            lv_obj_t *cell = cells_[c + kReach][r + kReach];
            const float row = r + (c == 0 ? row_shift : 0.0f);
            if (!carrying || c != 0) {
                render_icon(cell, entry, x, row);
            } else if (r == 0) {
                // The carried app stays put while everything else moves past.
                render_icon(cell, entry, 0, 0);
            } else if (r * row_shift < 0 && std::abs(r) == 1) {
                // The app it changes places with goes behind it to the other side.
                const float crossing = r + 2 * row_shift;
                render_icon(cell, entry, x, crossing, std::min(1.0f, std::fabs(crossing)));
            } else {
                render_icon(cell, entry, x, row);
            }
        }
    }

    set_hidden(frame_, !model_.current());
    lv_obj_set_style_border_color(frame_, lv_color_hex(carrying ? kCarry : kAccent), kMain);
    lv_obj_set_style_border_width(frame_, carrying ? 3 : 2, kMain);
    render_title(carrying ? 0.0f : std::max(std::fabs(column_shift), std::fabs(row_shift)));
    render_position();
}

void LauncherColumnsView::render_icon(lv_obj_t *image, const launcher_columns::Entry *entry,
                                      float column, float row, float visibility)
{
    const float side = std::min(std::fabs(column), 1.0f);
    const float away = std::min(std::fabs(row), 1.0f);
    // Icons beyond the visible neighbours fade out within half a step.
    const float beyond = std::max(std::fabs(row) - 1.0f, 0.0f);
    const float alpha = mix(mix(255, 160, away), mix(150, 80, away), side) *
        std::max(0.0f, 1.0f - 2.0f * beyond) * visibility;
    if (!entry || alpha < 1.0f || std::fabs(column) >= kReach) {
        set_hidden(image, true);
        return;
    }

    const float size = mix(mix(kSelectedSize, kSideSize, side), kNeighbourSize, away);
    // The app title sits below the selected icon, so that gap is wider.
    const float pitch = mix(row < 0 ? 47 : 61, 38, side);
    const int32_t source = size > kSideSize ? kSelectedSize
        : size > kNeighbourSize ? kSideSize : kNeighbourSize;
    const float center_x = kCenterX + column * kColumnPitch;
    const float center_y = kCenterY + row * pitch;

    lv_image_set_src(image, thumbnail(entry->icon, source));
    lv_image_set_pivot(image, source / 2, source / 2);
    lv_image_set_scale(image, static_cast<uint32_t>(std::lround(size / source * LV_SCALE_NONE)));
    lv_obj_set_pos(image, static_cast<int32_t>(std::lround(center_x - source / 2.0f)),
                   static_cast<int32_t>(std::lround(center_y - source / 2.0f)));
    lv_obj_set_style_image_opa(image, opacity(alpha), kMain);
    set_hidden(image, false);
}

void LauncherColumnsView::render_title(float slide)
{
    const launcher_columns::Entry *entry = model_.current();
    const std::string name = entry ? entry->name : std::string();
    if (name != shown_title_) {
        lv_label_set_text(title_, name.c_str());
        shown_title_ = name;
    }
    const float settled = 1.0f - slide;
    lv_obj_set_style_text_opa(title_, opacity(255 * settled * settled), kMain);
}

void LauncherColumnsView::render_position()
{
    const launcher_columns::Column *column = model_.column(0);
    const int32_t count = column ? static_cast<int32_t>(column->apps.size()) : 0;
    // While columns slide past, the bar would cut through the moving icons.
    const bool hidden = count < 2 || column_offset_ != 0;
    set_hidden(track_, hidden);
    if (hidden) return;
    const int32_t length = lv_obj_get_style_height(track_, LV_PART_MAIN);
    const int32_t knob = std::max<int32_t>(8, length / count);
    lv_obj_set_height(thumb_, knob);
    lv_obj_set_y(thumb_, (length - knob) * static_cast<int32_t>(column->row) / (count - 1));
}

const lv_image_dsc_t *LauncherColumnsView::thumbnail(const std::string &icon, int32_t size)
{
    const std::string key = icon + "\n" + std::to_string(size);
    auto found = thumbnails_.find(key);
    if (found == thumbnails_.end()) {
        const lv_image_dsc_t *full = icons_.find(icon);
        found = thumbnails_.emplace(key, nullptr).first;
        if (full) found->second.reset(shrink_icon(*full, size));
    }
    return reinterpret_cast<const lv_image_dsc_t *>(found->second.get());
}
