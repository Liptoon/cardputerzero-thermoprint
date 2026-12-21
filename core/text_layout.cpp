#include "core/text_layout.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <vector>

#include "stb_truetype.h"

namespace {

const char* fontFileName(FontId family, bool bold) {
    switch (family) {
        case FontId::Sans:
            return bold ? "DejaVuSans-Bold.ttf" : "DejaVuSans.ttf";
        case FontId::Narrow:
            return bold ? "DejaVuSansCondensed-Bold.ttf" : "DejaVuSansCondensed.ttf";
        case FontId::Mono:
            return bold ? "DejaVuSansMono-Bold.ttf" : "DejaVuSansMono.ttf";
        case FontId::Serif:
            return bold ? "DejaVuSerif-Bold.ttf" : "DejaVuSerif.ttf";
    }
    return "DejaVuSans.ttf";
}

struct LoadedFont {
    std::vector<unsigned char> data;
    stbtt_fontinfo info{};
    float scale = 0.0f;
    int ascent = 0;
    int descent = 0;
    int line_height = 0;
    int line_spacing = 0;
};

LoadedFont loadFont(const std::string& path, int pixel_size) {
    LoadedFont font;
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        throw std::runtime_error("cannot open font: " + path);
    }
    font.data.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    if (font.data.empty() || !stbtt_InitFont(&font.info, font.data.data(), stbtt_GetFontOffsetForIndex(font.data.data(), 0))) {
        throw std::runtime_error("invalid font: " + path);
    }
    font.scale = stbtt_ScaleForPixelHeight(&font.info, static_cast<float>(pixel_size));
    int line_gap = 0;
    stbtt_GetFontVMetrics(&font.info, &font.ascent, &font.descent, &line_gap);
    font.ascent = static_cast<int>(std::lround(font.ascent * font.scale));
    font.descent = static_cast<int>(std::lround(font.descent * font.scale));
    font.line_spacing = std::max(2, pixel_size / 8);
    font.line_height = font.ascent - font.descent + font.line_spacing;
    return font;
}

std::vector<uint32_t> decodeUtf8(const std::string& text) {
    std::vector<uint32_t> cps;
    const unsigned char* p = reinterpret_cast<const unsigned char*>(text.data());
    const unsigned char* end = p + text.size();
    while (p < end) {
        uint32_t cp = 0;
        unsigned char c = *p++;
        if (c < 0x80) {
            cp = c;
        } else {
            int extra = 0;
            if ((c & 0xE0) == 0xC0) {
                cp = c & 0x1F;
                extra = 1;
            } else if ((c & 0xF0) == 0xE0) {
                cp = c & 0x0F;
                extra = 2;
            } else if ((c & 0xF8) == 0xF0) {
                cp = c & 0x07;
                extra = 3;
            } else {
                cps.push_back('?');
                continue;
            }
            bool valid = p + extra <= end;
            for (int i = 0; i < extra && valid; ++i) {
                if ((p[i] & 0xC0) != 0x80) {
                    valid = false;
                } else {
                    cp = (cp << 6) | (p[i] & 0x3F);
                }
            }
            if (!valid) {
                cps.push_back('?');
                continue;
            }
            p += extra;
        }
        if (cp == '\r' || cp == '\t') {
            cp = ' ';
        }
        cps.push_back(cp);
    }
    return cps;
}

float glyphAdvance(const LoadedFont& font, uint32_t cp) {
    int advance = 0;
    int bearing = 0;
    stbtt_GetCodepointHMetrics(&font.info, static_cast<int>(cp), &advance, &bearing);
    return advance * font.scale;
}

float glyphKern(const LoadedFont& font, uint32_t a, uint32_t b) {
    return stbtt_GetCodepointKernAdvance(&font.info, static_cast<int>(a), static_cast<int>(b)) * font.scale;
}

float lineWidth(const LoadedFont& font, const std::vector<uint32_t>& line) {
    float width = 0.0f;
    for (size_t i = 0; i < line.size(); ++i) {
        if (i > 0) {
            width += glyphKern(font, line[i - 1], line[i]);
        }
        width += glyphAdvance(font, line[i]);
    }
    return width;
}

std::vector<std::vector<uint32_t>> wrapParagraph(const LoadedFont& font, const std::vector<uint32_t>& paragraph,
                                                 int max_width) {
    std::vector<std::vector<uint32_t>> result;
    std::vector<std::vector<uint32_t>> words;
    std::vector<uint32_t> word;
    for (uint32_t cp : paragraph) {
        if (cp == ' ') {
            if (!word.empty()) {
                words.push_back(word);
                word.clear();
            }
        } else {
            word.push_back(cp);
        }
    }
    if (!word.empty()) {
        words.push_back(word);
    }
    if (words.empty()) {
        result.push_back({});
        return result;
    }

    std::vector<uint32_t> current;
    auto flush = [&]() {
        if (!current.empty()) {
            result.push_back(current);
            current.clear();
        }
    };
    for (size_t wi = 0; wi < words.size(); ++wi) {
        std::vector<uint32_t> candidate = current;
        if (!candidate.empty()) {
            candidate.push_back(' ');
        }
        candidate.insert(candidate.end(), words[wi].begin(), words[wi].end());
        if (lineWidth(font, candidate) <= max_width) {
            current = std::move(candidate);
            continue;
        }
        flush();
        std::vector<uint32_t> remaining = words[wi];
        while (!remaining.empty()) {
            size_t take = 0;
            std::vector<uint32_t> chunk;
            while (take < remaining.size()) {
                chunk.push_back(remaining[take]);
                if (lineWidth(font, chunk) > max_width && chunk.size() > 1) {
                    chunk.pop_back();
                    break;
                }
                ++take;
            }
            if (take == 0) {
                take = 1;
                chunk.assign(remaining.begin(), remaining.begin() + 1);
            }
            if (take == remaining.size()) {
                current = std::move(chunk);
                break;
            }
            result.push_back(chunk);
            remaining.erase(remaining.begin(), remaining.begin() + static_cast<long>(take));
        }
    }
    flush();
    return result;
}

uint32_t mapCodepoint(const LoadedFont& font, uint32_t cp, bool& missing) {
    if (cp == ' ') {
        return cp;
    }
    if (stbtt_FindGlyphIndex(&font.info, static_cast<int>(cp)) == 0) {
        missing = true;
        return '?';
    }
    return cp;
}

void drawLine(MonoBitmap& page, const LoadedFont& font, const std::vector<uint32_t>& line, int x0, int baseline,
              bool& missing) {
    float cursor = static_cast<float>(x0);
    uint32_t previous = 0;
    for (size_t i = 0; i < line.size(); ++i) {
        const uint32_t cp = mapCodepoint(font, line[i], missing);
        if (i > 0 && previous != 0) {
            cursor += glyphKern(font, previous, cp);
        }
        int w = 0;
        int h = 0;
        int xoff = 0;
        int yoff = 0;
        unsigned char* bitmap = stbtt_GetCodepointBitmap(&font.info, 0, font.scale, static_cast<int>(cp), &w, &h, &xoff, &yoff);
        if (bitmap != nullptr) {
            const int gx = static_cast<int>(std::lround(cursor)) + xoff;
            const int gy = baseline + yoff;
            for (int row = 0; row < h; ++row) {
                for (int col = 0; col < w; ++col) {
                    if (bitmap[static_cast<size_t>(row) * w + col] >= 112) {
                        page.set(gx + col, gy + row, true);
                    }
                }
            }
            stbtt_FreeBitmap(bitmap, nullptr);
        }
        cursor += glyphAdvance(font, cp);
        previous = cp;
    }
}


MonoBitmap rotateCw(const MonoBitmap& src) {
    MonoBitmap dst;
    dst.resize(src.height, src.width);
    for (int y = 0; y < dst.height; ++y) {
        for (int x = 0; x < dst.width; ++x) {
            dst.set(x, y, src.get(y, src.height - 1 - x));
        }
    }
    return dst;
}

}  // namespace

std::string printFontPath(const std::string& assets_root, FontId family, bool bold) {
    return assets_root + "/fonts/" + fontFileName(family, bold);
}

int printFontPixelSize(bool fichero, int size_index) {
    static const int fichero_sizes[] = {16, 24, 32};
    static const int cat_sizes[] = {24, 32, 48};
    const int index = std::max(0, std::min(2, size_index));
    return fichero ? fichero_sizes[index] : cat_sizes[index];
}

int labelLengthPixels(bool fichero, int preset, int custom_mm) {
    if (preset == 0) {
        return 240;
    }
    if (preset == 1) {
        return 400;
    }
    const int mm = std::max(20, std::min(120, custom_mm));
    const int dots = static_cast<int>(std::lround(mm * 203.0 / 25.4));
    return fichero ? dots : dots;
}

LabelProfile makeLabelProfile(bool fichero, int preset, int custom_mm, bool portrait) {
    LabelProfile profile;
    profile.fichero = fichero;
    profile.width = fichero ? 96 : 384;
    profile.label_mm = preset == 0 ? 30 : (preset == 1 ? 50 : std::max(20, std::min(120, custom_mm)));
    profile.length = labelLengthPixels(fichero, preset, custom_mm);
    profile.portrait = portrait;
    return profile;
}

TextRenderResult renderText(const std::string& utf8, const TextStyle& style, const LabelProfile& profile,
                            const std::string& assets_root) {
    TextRenderResult result;
    const int pixel_size = printFontPixelSize(profile.fichero, style.size_index);
    const LoadedFont font = loadFont(printFontPath(assets_root, style.family, style.bold), pixel_size);

    const int margin_x = profile.fichero ? 4 : 8;
    const int margin_y = profile.fichero ? 4 : 8;
    const bool rotate_output = profile.fichero && !profile.portrait;
    const int logical_w = profile.fichero ? (profile.portrait ? profile.width : profile.length) : profile.width;
    const int logical_h = profile.fichero ? (profile.portrait ? profile.length : profile.width) : 0;
    const int content_w = std::max(8, logical_w - 2 * margin_x);

    const std::vector<uint32_t> all = decodeUtf8(utf8);
    bool has_content = false;
    for (uint32_t cp : all) {
        if (cp != ' ' && cp != '\n') {
            has_content = true;
            break;
        }
    }
    if (!has_content) {
        return result;
    }

    struct Line {
        std::vector<uint32_t> cps;
        float width = 0.0f;
    };
    std::vector<Line> lines;
    std::vector<uint32_t> paragraph;
    auto handleParagraph = [&]() {
        for (auto& wrapped : wrapParagraph(font, paragraph, content_w)) {
            Line line;
            line.cps = std::move(wrapped);
            line.width = lineWidth(font, line.cps);
            lines.push_back(std::move(line));
        }
        paragraph.clear();
    };
    for (uint32_t cp : all) {
        if (cp == '\n') {
            handleParagraph();
        } else {
            paragraph.push_back(cp);
        }
    }
    handleParagraph();
    while (!lines.empty() && lines.back().cps.empty()) {
        lines.pop_back();
    }
    result.line_count = static_cast<int>(lines.size());

    auto alignedX = [&](const Line& line) -> int {
        float x = static_cast<float>(margin_x);
        if (style.align == Align::Center) {
            x += (static_cast<float>(content_w) - line.width) * 0.5f;
        } else if (style.align == Align::Right) {
            x += static_cast<float>(content_w) - line.width;
        }
        return static_cast<int>(std::lround(x));
    };

    if (profile.fichero) {
        const int content_h = std::max(8, logical_h - 2 * margin_y);
        std::vector<MonoBitmap> pages;
        size_t index = 0;
        while (index < lines.size()) {
            MonoBitmap page;
            page.resize(logical_w, logical_h);
            int used = 0;
            int baseline_top = margin_y + font.ascent;
            while (index < lines.size() && used + font.line_height <= content_h) {
                drawLine(page, font, lines[index].cps, alignedX(lines[index]), baseline_top + used, result.missing_glyph);
                used += font.line_height;
                ++index;
            }
            if (used == 0 && index < lines.size()) {
                drawLine(page, font, lines[index].cps, alignedX(lines[index]), baseline_top, result.missing_glyph);
                ++index;
            }
            pages.push_back(rotate_output ? rotateCw(page) : std::move(page));
        }
        result.pages = std::move(pages);
        return result;
    }

    const int page_height = margin_y + static_cast<int>(lines.size()) * font.line_height + margin_y;
    MonoBitmap page;
    page.resize(profile.width, page_height);
    int baseline = margin_y + font.ascent;
    for (const Line& line : lines) {
        drawLine(page, font, line.cps, alignedX(line), baseline, result.missing_glyph);
        baseline += font.line_height;
    }
    result.pages.push_back(std::move(page));
    return result;
}
