#pragma once

#include <cstdint>
#include <vector>

#include "core/bitmap.h"
#include "core/theme.h"
#include "lvgl.h"

namespace ui {

// Owns an XRGB8888 buffer that can be handed to an lv_image widget.
struct PreviewBuffer {
    std::vector<uint32_t> pixels;
    lv_image_dsc_t dsc{};
    int width = 0;
    int height = 0;

    void clear();
    bool build(const MonoBitmap& bitmap, int max_w, int max_h, bool rotate_90, const Theme& theme);
};

// Builds a small preview of the printer sheet: white/paper background with ink dots.
void blitBitmapScaled(std::vector<uint32_t>& dst, int dst_w, int dst_h, const MonoBitmap& src, bool rotate_ccw,
                      int max_w, int max_h, int offset_x, int offset_y, uint32_t paper, uint32_t ink);

}  // namespace ui
