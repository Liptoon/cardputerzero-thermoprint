#pragma once

#include <string>

enum class ThemeId { Graphite, LightPaper, Mono };
enum class Language { Pl, En };
enum class FontId { Sans, Narrow, Mono, Serif };
enum class Align { Left, Center, Right };
enum class DitherAlgorithm { FloydSteinberg, Atkinson, Halftone, Threshold, None };
enum class FitMode { Contain, Cover };

struct Config {
    ThemeId theme = ThemeId::Graphite;
    Language language = Language::Pl;
    std::string last_printer;
    std::string browser_dir;
    bool autoconnect = true;
    bool autoscan = true;
    bool show_demo = true;

    int text_font = static_cast<int>(FontId::Narrow);
    bool text_bold = true;
    int text_size = 1;
    int text_align = static_cast<int>(Align::Left);
    int copies = 1;

    int label_preset = 0;
    int label_custom_mm = 60;
    bool label_portrait = false;

    int paper_type = 0;
    int density = 1;

    int image_fit = static_cast<int>(FitMode::Contain);
    int image_rotate = 0;
    int image_brightness = 0;
    int image_contrast = 0;
    int image_threshold = 50;
    bool image_invert = false;
    int image_dither = static_cast<int>(DitherAlgorithm::FloydSteinberg);
};

std::string defaultConfigPath();
Language detectSystemLanguage();
Config loadConfig(const std::string& path);
bool saveConfig(const std::string& path, const Config& config);
