#pragma once

#include "lvgl/lvgl.h"

#include <cstdint>
#include <memory>
#include <vector>

// Marks icons of newly installed apps: a band of light sweeps across the shape
// of the icon every few seconds, and a small star stays in its corner.
class IconShine
{
public:
    IconShine() = default;
    ~IconShine();
    IconShine(const IconShine &) = delete;
    IconShine &operator=(const IconShine &) = delete;

    // Puts the shine on these images, which must be at rest and unscaled, and
    // takes it off all others.
    void show(const std::vector<lv_obj_t *> &images);
    void clear();

    struct BufferDeleter {
        void operator()(lv_draw_buf_t *buffer) const noexcept { if (buffer) lv_draw_buf_destroy(buffer); }
    };
    using Buffer = std::unique_ptr<lv_draw_buf_t, BufferDeleter>;
    // A see-through picture holding just the star.
    static Buffer star(int32_t size);

private:
    struct Mark {
        lv_obj_t *overlay = nullptr; // child of the icon's image
        Buffer picture;
        std::vector<uint8_t> shape;  // the icon's opacity, pixel by pixel
    };

    void draw(float sweep);
    static void timer_cb(lv_timer_t *timer) noexcept;
    static void on_deleted(lv_event_t *event) noexcept;

    std::vector<std::unique_ptr<Mark>> marks_;
    lv_timer_t *timer_ = nullptr;
    int frame_ = 0;
};
