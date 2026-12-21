#pragma once

#include <string>

#include "core/bitmap.h"
#include "core/settings.h"

struct ImageOptions {
    FitMode fit = FitMode::Contain;
    int rotate = 0;
    int brightness = 0;
    int contrast = 0;
    int threshold = 50;
    bool invert = false;
    DitherAlgorithm dither = DitherAlgorithm::FloydSteinberg;
    bool fichero_landscape = true;
};

struct ImageRenderResult {
    bool ok = false;
    MonoBitmap page;
    std::string error;
    int source_width = 0;
    int source_height = 0;
};

ImageRenderResult renderImageFile(const std::string& path, bool fichero, int label_length_px, const ImageOptions& options);
