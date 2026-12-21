#include "core/image_pipeline.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "stb_image.h"
#include "stb_image_resize2.h"

namespace {

struct GrayBuffer {
    int width = 0;
    int height = 0;
    std::vector<float> px;

    float& at(int x, int y) { return px[static_cast<size_t>(y) * width + x]; }

    void add(int x, int y, float delta) {
        if (x < 0 || y < 0 || x >= width || y >= height) {
            return;
        }
        float& value = at(x, y);
        value = std::max(0.0f, std::min(255.0f, value + delta));
    }
};

void adjustTone(std::vector<uint8_t>& image, int brightness, int contrast, bool invert) {
    const float gain = 1.0f + static_cast<float>(contrast) / 100.0f;
    const float shift = static_cast<float>(brightness) * 1.28f;
    for (uint8_t& pixel : image) {
        float value = static_cast<float>(pixel);
        value = (value - 128.0f) * gain + 128.0f + shift;
        value = std::max(0.0f, std::min(255.0f, value));
        if (invert) {
            value = 255.0f - value;
        }
        pixel = static_cast<uint8_t>(std::lround(value));
    }
}

std::vector<uint8_t> rotateGray(const std::vector<uint8_t>& src, int width, int height, int degrees) {
    const int turns = ((degrees / 90) % 4 + 4) % 4;
    if (turns == 0) {
        return src;
    }
    std::vector<uint8_t> out(src.size());
    const bool swap = (turns % 2) == 1;
    const int out_w = swap ? height : width;
    const int out_h = swap ? width : height;
    for (int ny = 0; ny < out_h; ++ny) {
        for (int nx = 0; nx < out_w; ++nx) {
            int sx = 0;
            int sy = 0;
            if (turns == 1) {
                sx = ny;
                sy = height - 1 - nx;
            } else if (turns == 2) {
                sx = width - 1 - nx;
                sy = height - 1 - ny;
            } else {
                sx = width - 1 - ny;
                sy = nx;
            }
            out[static_cast<size_t>(ny) * out_w + nx] = src[static_cast<size_t>(sy) * width + sx];
        }
    }
    return out;
}

std::vector<uint8_t> resizeGray(const std::vector<uint8_t>& src, int sw, int sh, int dw, int dh) {
    if (dw == sw && dh == sh) {
        return src;
    }
    std::vector<uint8_t> out(static_cast<size_t>(dw) * dh);
    unsigned char* result = stbir_resize_uint8_linear(src.data(), sw, sh, 0, out.data(), dw, dh, 0, STBIR_1CHANNEL);
    if (result == nullptr) {
        return {};
    }
    return out;
}

void floydSteinberg(GrayBuffer& buf, float threshold) {
    static const int dx[] = {1, -1, 0, 1, 0};
    static const int dy[] = {0, 1, 1, 1, 2};
    static const float weight[] = {7.0f / 16.0f, 3.0f / 16.0f, 5.0f / 16.0f, 1.0f / 16.0f, 5.0f / 16.0f};
    for (int y = 0; y < buf.height; ++y) {
        for (int x = 0; x < buf.width; ++x) {
            const float old_value = buf.at(x, y);
            const float new_value = old_value > threshold ? 255.0f : 0.0f;
            const float error = old_value - new_value;
            buf.at(x, y) = new_value;
            for (int i = 0; i < 5; ++i) {
                buf.add(x + dx[i], y + dy[i], error * weight[i]);
            }
        }
    }
}

void atkinson(GrayBuffer& buf, float threshold) {
    static const int dx[] = {1, 2, -1, 0, 1, 0};
    static const int dy[] = {0, 0, 1, 1, 1, 2};
    for (int y = 0; y < buf.height; ++y) {
        for (int x = 0; x < buf.width; ++x) {
            const float old_value = buf.at(x, y);
            const float new_value = old_value > threshold ? 255.0f : 0.0f;
            const float error = (old_value - new_value) / 8.0f;
            buf.at(x, y) = new_value;
            for (int i = 0; i < 6; ++i) {
                buf.add(x + dx[i], y + dy[i], error);
            }
        }
    }
}

void halftone(GrayBuffer& buf, float threshold) {
    static const int matrix[4][4] = {
        {0, 128, 32, 160},
        {192, 64, 224, 96},
        {48, 176, 16, 144},
        {240, 112, 208, 80},
    };
    const float scale = threshold / 127.5f;
    for (int y = 0; y < buf.height; ++y) {
        for (int x = 0; x < buf.width; ++x) {
            const float limit = static_cast<float>(matrix[y % 4][x % 4]) * scale;
            buf.at(x, y) = buf.at(x, y) > limit ? 255.0f : 0.0f;
        }
    }
}

void thresholdOnly(GrayBuffer& buf, float threshold) {
    for (float& value : buf.px) {
        value = value > threshold ? 255.0f : 0.0f;
    }
}

}  // namespace

ImageRenderResult renderImageFile(const std::string& path, bool fichero, int label_length_px, const ImageOptions& options) {
    ImageRenderResult result;
    int width = 0;
    int height = 0;
    int channels = 0;
    unsigned char* raw = stbi_load(path.c_str(), &width, &height, &channels, 1);
    if (raw == nullptr) {
        result.error = stbi_failure_reason() != nullptr ? stbi_failure_reason() : "cannot load image";
        return result;
    }
    if (width <= 0 || height <= 0 || static_cast<int64_t>(width) * height > 24000000LL) {
        stbi_image_free(raw);
        result.error = "image dimensions out of range";
        return result;
    }
    result.source_width = width;
    result.source_height = height;

    std::vector<uint8_t> source(raw, raw + static_cast<size_t>(width) * height);
    stbi_image_free(raw);

    const int turns = ((options.rotate / 90) % 4 + 4) % 4;
    const bool swap = (turns % 2) == 1;
    const int rot_w = swap ? height : width;
    const int rot_h = swap ? width : height;
    std::vector<uint8_t> rotated = rotateGray(source, width, height, options.rotate);

    const int page_w = fichero ? 96 : 384;
    std::vector<float> canvas;
    bool rotate_output = false;

    if (fichero) {
        rotate_output = options.fichero_landscape;
        const int logical_w = rotate_output ? std::max(8, label_length_px) : page_w;
        const int logical_h = rotate_output ? page_w : std::max(8, label_length_px);
        const int margin = 4;
        const int content_w = logical_w - 2 * margin;
        const int content_h = logical_h - 2 * margin;
        int target_w = 0;
        int target_h = 0;
        int crop_x = 0;
        int crop_y = 0;
        if (options.fit == FitMode::Cover) {
            const float scale = std::max(static_cast<float>(content_w) / rot_w, static_cast<float>(content_h) / rot_h);
            target_w = std::max(content_w, static_cast<int>(std::lround(rot_w * scale)));
            target_h = std::max(content_h, static_cast<int>(std::lround(rot_h * scale)));
            crop_x = (target_w - content_w) / 2;
            crop_y = (target_h - content_h) / 2;
        } else {
            const float scale = std::min(static_cast<float>(content_w) / rot_w, static_cast<float>(content_h) / rot_h);
            target_w = std::max(1, std::min(content_w, static_cast<int>(std::lround(rot_w * scale))));
            target_h = std::max(1, std::min(content_h, static_cast<int>(std::lround(rot_h * scale))));
        }
        std::vector<uint8_t> resized = resizeGray(rotated, rot_w, rot_h, target_w, target_h);
        if (resized.empty()) {
            result.error = "resize failed";
            return result;
        }
        adjustTone(resized, options.brightness, options.contrast, options.invert);
        canvas.assign(static_cast<size_t>(logical_w) * logical_h, 255.0f);
        const int dest_x = options.fit == FitMode::Cover ? margin : (logical_w - target_w) / 2;
        const int dest_y = options.fit == FitMode::Cover ? margin : (logical_h - target_h) / 2;
        for (int y = 0; y < content_h; ++y) {
            for (int x = 0; x < content_w; ++x) {
                const int sx = crop_x + x;
                const int sy = crop_y + y;
                if (sx < target_w && sy < target_h) {
                    canvas[static_cast<size_t>(dest_y + y) * logical_w + dest_x + x] =
                        static_cast<float>(resized[static_cast<size_t>(sy) * target_w + sx]);
                }
            }
        }
        result.page.resize(rotate_output ? logical_h : logical_w, rotate_output ? logical_w : logical_h);
    } else {
        const int target_h = std::max(1, std::min(6000, static_cast<int>(std::lround(static_cast<double>(rot_h) * page_w / rot_w))));
        std::vector<uint8_t> resized = resizeGray(rotated, rot_w, rot_h, page_w, target_h);
        if (resized.empty()) {
            result.error = "resize failed";
            return result;
        }
        adjustTone(resized, options.brightness, options.contrast, options.invert);
        canvas.assign(resized.begin(), resized.end());
        result.page.resize(page_w, target_h);
    }

    GrayBuffer buf;
    buf.width = rotate_output ? result.page.height : result.page.width;
    buf.height = rotate_output ? result.page.width : result.page.height;
    buf.px = std::move(canvas);

    const float threshold = static_cast<float>(options.threshold) * 2.55f;
    switch (options.dither) {
        case DitherAlgorithm::FloydSteinberg:
            floydSteinberg(buf, threshold);
            break;
        case DitherAlgorithm::Atkinson:
            atkinson(buf, threshold);
            break;
        case DitherAlgorithm::Halftone:
            halftone(buf, threshold);
            break;
        case DitherAlgorithm::Threshold:
            thresholdOnly(buf, threshold);
            break;
        case DitherAlgorithm::None:
            thresholdOnly(buf, 127.5f);
            break;
    }

    for (int y = 0; y < buf.height; ++y) {
        for (int x = 0; x < buf.width; ++x) {
            if (buf.at(x, y) >= 128.0f) {
                continue;
            }
            if (rotate_output) {
                result.page.set(result.page.width - 1 - y, x, true);
            } else {
                result.page.set(x, y, true);
            }
        }
    }
    result.ok = true;
    return result;
}
