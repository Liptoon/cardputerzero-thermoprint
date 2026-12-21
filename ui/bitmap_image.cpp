#include "ui/bitmap_image.h"

#include <algorithm>

#include "src/misc/cache/instance/lv_image_cache.h"

namespace ui {

namespace {

}  // namespace

void PreviewBuffer::clear() {
    if (!pixels.empty()) {
        lv_image_cache_drop(&dsc);
    }
    pixels.clear();
    width = 0;
    height = 0;
    dsc = lv_image_dsc_t{};
}

bool PreviewBuffer::build(const MonoBitmap& bitmap, int max_w, int max_h, bool rotate_90, const Theme& theme) {
    clear();
    if (bitmap.width <= 0 || bitmap.height <= 0) {
        return false;
    }
    const int src_w = rotate_90 ? bitmap.height : bitmap.width;
    const int src_h = rotate_90 ? bitmap.width : bitmap.height;
    if (src_w <= 0 || src_h <= 0 || max_w <= 0 || max_h <= 0) {
        return false;
    }
    const float scale = std::min(static_cast<float>(max_w) / src_w, static_cast<float>(max_h) / src_h);
    const int out_w = std::max(1, std::min(max_w, static_cast<int>(src_w * scale)));
    const int out_h = std::max(1, std::min(max_h, static_cast<int>(src_h * scale)));
    pixels.resize(static_cast<size_t>(out_w) * out_h);
    const uint32_t paper = theme.paper;
    const uint32_t ink = theme.ink;
    for (int y = 0; y < out_h; ++y) {
        const int sy = std::min(src_h - 1, static_cast<int>((y + 0.5f) * src_h / out_h));
        for (int x = 0; x < out_w; ++x) {
            const int sx = std::min(src_w - 1, static_cast<int>((x + 0.5f) * src_w / out_w));
            bool on = false;
            if (rotate_90) {
                // dst(x,y) corresponds to source(x = src_w-1-y, y = x) after CCW rotation.
                on = bitmap.get(src_h - 1 - y, sx);
            } else {
                on = bitmap.get(sx, sy);
            }
            pixels[static_cast<size_t>(y) * out_w + x] = on ? ink : paper;
        }
    }
    width = out_w;
    height = out_h;
    dsc.header.magic = LV_IMAGE_HEADER_MAGIC;
    dsc.header.cf = LV_COLOR_FORMAT_XRGB8888;
    dsc.header.flags = 0;
    dsc.header.w = static_cast<uint32_t>(out_w);
    dsc.header.h = static_cast<uint32_t>(out_h);
    dsc.header.stride = static_cast<uint32_t>(out_w * 4);
    dsc.data_size = static_cast<uint32_t>(pixels.size() * 4);
    dsc.data = reinterpret_cast<const uint8_t*>(pixels.data());
    dsc.reserved = nullptr;
    dsc.reserved_2 = nullptr;
    return true;
}

void blitBitmapScaled(std::vector<uint32_t>& dst, int dst_w, int dst_h, const MonoBitmap& src, bool rotate_ccw,
                      int max_w, int max_h, int offset_x, int offset_y, uint32_t paper, uint32_t ink) {
    if (src.width <= 0 || src.height <= 0) {
        return;
    }
    const int src_w = rotate_ccw ? src.height : src.width;
    const int src_h = rotate_ccw ? src.width : src.height;
    const float scale = std::min(static_cast<float>(max_w) / src_w, static_cast<float>(max_h) / src_h);
    const int out_w = std::max(1, std::min(max_w, static_cast<int>(src_w * scale)));
    const int out_h = std::max(1, std::min(max_h, static_cast<int>(src_h * scale)));
    const int start_x = offset_x + (max_w - out_w) / 2;
    const int start_y = offset_y + (max_h - out_h) / 2;
    for (int y = 0; y < out_h; ++y) {
        const int sy = std::min(src_h - 1, static_cast<int>((y + 0.5f) * src_h / out_h));
        for (int x = 0; x < out_w; ++x) {
            const int sx = std::min(src_w - 1, static_cast<int>((x + 0.5f) * src_w / out_w));
            bool on = false;
            if (rotate_ccw) {
                on = src.get(src.width - 1 - sy, sx);
            } else {
                on = src.get(sx, sy);
            }
            const int dx = start_x + x;
            const int dy = start_y + y;
            if (dx >= 0 && dy >= 0 && dx < dst_w && dy < dst_h) {
                dst[static_cast<size_t>(dy) * dst_w + dx] = on ? ink : paper;
            }
        }
    }
}

}  // namespace ui
