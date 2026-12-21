#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "core/bitmap.h"
#include "core/settings.h"

struct TextStyle {
    FontId family = FontId::Narrow;
    bool bold = true;
    int size_index = 1;
    Align align = Align::Left;
    int copies = 1;
};

struct LabelProfile {
    bool fichero = true;
    int width = 96;
    int length = 240;
    int label_mm = 30;
    bool portrait = false;
};

struct TextRenderResult {
    std::vector<MonoBitmap> pages;
    bool missing_glyph = false;
    int line_count = 0;
};

std::string printFontPath(const std::string& assets_root, FontId family, bool bold);
int printFontPixelSize(bool fichero, int size_index);
int labelLengthPixels(bool fichero, int preset, int custom_mm);
LabelProfile makeLabelProfile(bool fichero, int preset, int custom_mm, bool portrait = false);
TextRenderResult renderText(const std::string& utf8, const TextStyle& style, const LabelProfile& profile,
                            const std::string& assets_root);
