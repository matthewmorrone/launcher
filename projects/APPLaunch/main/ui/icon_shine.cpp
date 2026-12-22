#include "icon_shine.hpp"

#include "ui_screensaver.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr int kFrames = 16;
constexpr uint32_t kFrameMs = 45;
constexpr uint32_t kFirstWaitMs = 350;
constexpr uint32_t kRestMs = 2600;
constexpr float kBandWidth = 0.24f;    // of the icon's size
constexpr float kBandStrength = 0.85f;
constexpr float kNoSweep = -1.0f;

lv_color32_t *pixel_row(lv_draw_buf_t *buffer, int32_t y)
{
    return static_cast<lv_color32_t *>(lv_draw_buf_goto_xy(buffer, 0, y));
}

// Opacity of a four-pointed star around (0, 0) with points `radius` long.
float star_opacity(float x, float y, float radius)
{
    const float reach = std::sqrt(std::fabs(x) / radius) + std::sqrt(std::fabs(y) / radius);
    return std::clamp((1.0f - reach) * radius * 0.8f + 0.35f, 0.0f, 1.0f);
}

void draw_star(lv_draw_buf_t *buffer, float center_x, float center_y, float radius)
{
    const int32_t width = buffer->header.w, height = buffer->header.h;
    const int32_t top = std::max<int32_t>(0, static_cast<int32_t>(center_y - radius - 1));
    const int32_t bottom = std::min<int32_t>(height, static_cast<int32_t>(center_y + radius + 2));
    const int32_t left = std::max<int32_t>(0, static_cast<int32_t>(center_x - radius - 1));
    const int32_t right = std::min<int32_t>(width, static_cast<int32_t>(center_x + radius + 2));
    for (int32_t y = top; y < bottom; ++y) {
        lv_color32_t *row = pixel_row(buffer, y);
        for (int32_t x = left; x < right; ++x) {
            const float dx = x + 0.5f - center_x, dy = y + 0.5f - center_y;
            if (std::fabs(dx) > radius || std::fabs(dy) > radius) continue;
            const auto alpha = static_cast<uint8_t>(star_opacity(dx, dy, radius) * 255);
            if (alpha > row[x].alpha)
                row[x] = lv_color32_t{0x7A, 0xDC, 0xFF, alpha}; // blue, green, red
        }
    }
}

} // namespace

IconShine::~IconShine() { clear(); }

void IconShine::clear()
{
    if (timer_) lv_timer_delete(timer_);
    timer_ = nullptr;
    for (auto &mark : marks_) {
        if (!mark->overlay) continue;
        lv_obj_remove_event_cb_with_user_data(mark->overlay, on_deleted, mark.get());
        lv_obj_delete(mark->overlay);
    }
    marks_.clear();
}

void IconShine::on_deleted(lv_event_t *event) noexcept
{
    static_cast<Mark *>(lv_event_get_user_data(event))->overlay = nullptr;
}

IconShine::Buffer IconShine::star(int32_t size)
{
    Buffer buffer(lv_draw_buf_create(size, size, LV_COLOR_FORMAT_ARGB8888, LV_STRIDE_AUTO));
    if (!buffer) return buffer;
    lv_draw_buf_clear(buffer.get(), nullptr);
    draw_star(buffer.get(), size / 2.0f, size / 2.0f, size / 2.0f);
    return buffer;
}

void IconShine::show(const std::vector<lv_obj_t *> &images)
{
    clear();
    for (lv_obj_t *image : images) {
        if (!image) continue;
        const void *source = lv_image_get_src(image);
        if (!source || lv_image_src_get_type(source) != LV_IMAGE_SRC_VARIABLE) continue;
        const auto *icon = static_cast<const lv_image_dsc_t *>(source);
        if (icon->header.cf != LV_COLOR_FORMAT_ARGB8888 || !icon->header.w || !icon->header.h) continue;

        const int32_t width = icon->header.w, height = icon->header.h;
        auto mark = std::make_unique<Mark>();
        mark->picture.reset(lv_draw_buf_create(width, height, LV_COLOR_FORMAT_ARGB8888, LV_STRIDE_AUTO));
        if (!mark->picture) continue;
        mark->shape.reserve(static_cast<std::size_t>(width) * height);
        for (int32_t y = 0; y < height; ++y) {
            const auto *row = reinterpret_cast<const lv_color32_t *>(
                icon->data + static_cast<std::size_t>(y) * icon->header.stride);
            for (int32_t x = 0; x < width; ++x) mark->shape.push_back(row[x].alpha);
        }
        mark->overlay = lv_image_create(image);
        if (!mark->overlay) continue;
        lv_obj_add_event_cb(mark->overlay, on_deleted, LV_EVENT_DELETE, mark.get());
        lv_obj_set_align(mark->overlay, LV_ALIGN_CENTER);
        // Faded side icons keep a faded shine, though a bit easier to spot.
        const int32_t opacity = lv_obj_get_style_image_opa(image, LV_PART_MAIN);
        lv_obj_set_style_image_opa(mark->overlay,
            static_cast<lv_opa_t>(std::min<int32_t>(255, opacity * 3 / 2)), LV_PART_MAIN);
        marks_.push_back(std::move(mark));
    }
    if (marks_.empty()) return;
    draw(kNoSweep);
    for (auto &mark : marks_)
        lv_image_set_src(mark->overlay, reinterpret_cast<const lv_image_dsc_t *>(mark->picture.get()));
    frame_ = 0;
    timer_ = lv_timer_create(timer_cb, kFirstWaitMs, this);
}

// `sweep` runs from 0 to 1 while the band crosses the icon.
void IconShine::draw(float sweep)
{
    for (auto &mark : marks_) {
        if (!mark->overlay) continue;
        lv_draw_buf_t *picture = mark->picture.get();
        const int32_t width = picture->header.w, height = picture->header.h;
        const float size = static_cast<float>(width);
        const float band = kBandWidth * size;
        // The band leans, so its position is measured along x + y / 2.
        const float center = -band + sweep * (size + height / 2.0f + 2 * band);
        for (int32_t y = 0; y < height; ++y) {
            lv_color32_t *row = pixel_row(picture, y);
            const uint8_t *shape = &mark->shape[static_cast<std::size_t>(y) * width];
            for (int32_t x = 0; x < width; ++x) {
                const float light = sweep < 0 ? 0.0f
                    : std::max(0.0f, 1.0f - std::fabs(x + y * 0.5f - center) / band);
                row[x] = lv_color32_t{255, 255, 255,
                    static_cast<uint8_t>(shape[x] * light * kBandStrength)};
            }
        }
        // The star swells a little as the light goes by.
        const float swell = sweep < 0 ? 0.0f : std::sin(sweep * 3.14159f);
        const float radius = std::max(3.0f, size * 0.13f);
        draw_star(picture, size - radius * 1.35f, radius * 1.35f, radius * (1.0f + 0.3f * swell));
        lv_obj_invalidate(mark->overlay);
    }
}

void IconShine::timer_cb(lv_timer_t *timer) noexcept
{
    auto *self = static_cast<IconShine *>(lv_timer_get_user_data(timer));
    const bool visible = std::any_of(self->marks_.begin(), self->marks_.end(), [](const auto &mark) {
        return mark->overlay && lv_obj_is_visible(mark->overlay);
    });
    if (self->frame_ == 0 && (!visible || ui_screensaver_is_active())) {
        lv_timer_set_period(timer, kRestMs);
        return;
    }
    ++self->frame_;
    const bool done = self->frame_ > kFrames;
    self->draw(done ? kNoSweep : static_cast<float>(self->frame_) / kFrames);
    if (done) self->frame_ = 0;
    lv_timer_set_period(timer, done ? kRestMs : kFrameMs);
}
