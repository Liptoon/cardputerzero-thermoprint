#include "core/settings.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

namespace {

int clampInt(int value, int lo, int hi) { return std::max(lo, std::min(hi, value)); }

std::string readFile(const std::string& path) {
    std::ifstream in(path);
    if (!in) {
        return {};
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    return buffer.str();
}

std::string jsonString(const std::string& json, const std::string& key) {
    const std::string needle = "\"" + key + "\"";
    size_t pos = json.find(needle);
    if (pos == std::string::npos) {
        return {};
    }
    pos = json.find(':', pos + needle.size());
    if (pos == std::string::npos) {
        return {};
    }
    pos = json.find('"', pos + 1);
    if (pos == std::string::npos) {
        return {};
    }
    std::string value;
    for (size_t i = pos + 1; i < json.size(); ++i) {
        const char c = json[i];
        if (c == '"') {
            return value;
        }
        if (c == '\\' && i + 1 < json.size()) {
            ++i;
            value.push_back(json[i]);
        } else {
            value.push_back(c);
        }
    }
    return {};
}

int jsonInt(const std::string& json, const std::string& key, int fallback) {
    const std::string needle = "\"" + key + "\"";
    size_t pos = json.find(needle);
    if (pos == std::string::npos) {
        return fallback;
    }
    pos = json.find(':', pos + needle.size());
    if (pos == std::string::npos) {
        return fallback;
    }
    ++pos;
    while (pos < json.size() && std::isspace(static_cast<unsigned char>(json[pos]))) {
        ++pos;
    }
    char* end = nullptr;
    const long value = std::strtol(json.c_str() + pos, &end, 10);
    if (end == json.c_str() + pos) {
        return fallback;
    }
    return static_cast<int>(value);
}

bool jsonBool(const std::string& json, const std::string& key, bool fallback) {
    const std::string needle = "\"" + key + "\"";
    size_t pos = json.find(needle);
    if (pos == std::string::npos) {
        return fallback;
    }
    pos = json.find(':', pos + needle.size());
    if (pos == std::string::npos) {
        return fallback;
    }
    ++pos;
    while (pos < json.size() && std::isspace(static_cast<unsigned char>(json[pos]))) {
        ++pos;
    }
    if (json.compare(pos, 4, "true") == 0) {
        return true;
    }
    if (json.compare(pos, 5, "false") == 0) {
        return false;
    }
    return fallback;
}

std::string escape(const std::string& value) {
    std::string out;
    for (char c : value) {
        if (c == '"' || c == '\\') {
            out.push_back('\\');
        }
        out.push_back(c);
    }
    return out;
}

}  // namespace

std::string defaultConfigPath() {
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    if (xdg != nullptr && xdg[0] != '\0') {
        return std::string(xdg) + "/thermoprint/config.json";
    }
    const char* home = std::getenv("HOME");
    if (home != nullptr && home[0] != '\0') {
        return std::string(home) + "/.config/thermoprint/config.json";
    }
    return "thermoprint-config.json";
}

Language detectSystemLanguage() {
    for (const char* name : {"LC_ALL", "LC_MESSAGES", "LANG"}) {
        const char* value = std::getenv(name);
        if (value == nullptr || value[0] == '\0') {
            continue;
        }
        std::string tag(value);
        std::transform(tag.begin(), tag.end(), tag.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return tag.rfind("pl", 0) == 0 ? Language::Pl : Language::En;
    }
    return Language::En;
}

Config loadConfig(const std::string& path) {
    Config config;
    config.language = detectSystemLanguage();
    const std::string json = readFile(path);
    if (json.empty()) {
        return config;
    }

    const int theme = jsonInt(json, "theme", static_cast<int>(config.theme));
    config.theme = static_cast<ThemeId>(clampInt(theme, 0, 2));
    const std::string language = jsonString(json, "language");
    if (language == "pl") {
        config.language = Language::Pl;
    } else if (language == "en") {
        config.language = Language::En;
    }
    config.last_printer = jsonString(json, "last_printer");
    config.browser_dir = jsonString(json, "browser_dir");
    config.autoconnect = jsonBool(json, "autoconnect", config.autoconnect);
    config.autoscan = jsonBool(json, "autoscan", config.autoscan);
    config.show_demo = jsonBool(json, "show_demo", config.show_demo);

    config.text_font = clampInt(jsonInt(json, "text_font", config.text_font), 0, 3);
    config.text_bold = jsonBool(json, "text_bold", config.text_bold);
    config.text_size = clampInt(jsonInt(json, "text_size", config.text_size), 0, 2);
    config.text_align = clampInt(jsonInt(json, "text_align", config.text_align), 0, 2);
    config.copies = clampInt(jsonInt(json, "copies", config.copies), 1, 9);
    config.label_preset = clampInt(jsonInt(json, "label_preset", config.label_preset), 0, 2);
    config.label_custom_mm = clampInt(jsonInt(json, "label_custom_mm", config.label_custom_mm), 20, 120);
    config.label_portrait = jsonBool(json, "label_portrait", config.label_portrait);
    config.paper_type = clampInt(jsonInt(json, "paper_type", config.paper_type), 0, 2);
    config.density = clampInt(jsonInt(json, "density", config.density), 0, 2);

    config.image_fit = clampInt(jsonInt(json, "image_fit", config.image_fit), 0, 1);
    config.image_rotate = clampInt(jsonInt(json, "image_rotate", config.image_rotate), 0, 3) * 90;
    config.image_brightness = clampInt(jsonInt(json, "image_brightness", config.image_brightness), -100, 100);
    config.image_contrast = clampInt(jsonInt(json, "image_contrast", config.image_contrast), -100, 100);
    config.image_threshold = clampInt(jsonInt(json, "image_threshold", config.image_threshold), 10, 90);
    config.image_invert = jsonBool(json, "image_invert", config.image_invert);
    config.image_dither = clampInt(jsonInt(json, "image_dither", config.image_dither), 0, 4);
    return config;
}

bool saveConfig(const std::string& path, const Config& config) {
    std::error_code ec;
    const std::filesystem::path target(path);
    if (target.has_parent_path()) {
        std::filesystem::create_directories(target.parent_path(), ec);
    }
    std::ofstream out(path);
    if (!out) {
        return false;
    }
    out << "{\n";
    out << "  \"theme\": " << static_cast<int>(config.theme) << ",\n";
    out << "  \"language\": \"" << (config.language == Language::Pl ? "pl" : "en") << "\",\n";
    out << "  \"last_printer\": \"" << escape(config.last_printer) << "\",\n";
    out << "  \"browser_dir\": \"" << escape(config.browser_dir) << "\",\n";
    out << "  \"autoconnect\": " << (config.autoconnect ? "true" : "false") << ",\n";
    out << "  \"autoscan\": " << (config.autoscan ? "true" : "false") << ",\n";
    out << "  \"show_demo\": " << (config.show_demo ? "true" : "false") << ",\n";
    out << "  \"text_font\": " << config.text_font << ",\n";
    out << "  \"text_bold\": " << (config.text_bold ? "true" : "false") << ",\n";
    out << "  \"text_size\": " << config.text_size << ",\n";
    out << "  \"text_align\": " << config.text_align << ",\n";
    out << "  \"copies\": " << config.copies << ",\n";
    out << "  \"label_preset\": " << config.label_preset << ",\n";
    out << "  \"label_custom_mm\": " << config.label_custom_mm << ",\n";
    out << "  \"label_portrait\": " << (config.label_portrait ? "true" : "false") << ",\n";
    out << "  \"paper_type\": " << config.paper_type << ",\n";
    out << "  \"density\": " << config.density << ",\n";
    out << "  \"image_fit\": " << config.image_fit << ",\n";
    out << "  \"image_rotate\": " << config.image_rotate / 90 << ",\n";
    out << "  \"image_brightness\": " << config.image_brightness << ",\n";
    out << "  \"image_contrast\": " << config.image_contrast << ",\n";
    out << "  \"image_threshold\": " << config.image_threshold << ",\n";
    out << "  \"image_invert\": " << (config.image_invert ? "true" : "false") << ",\n";
    out << "  \"image_dither\": " << config.image_dither << "\n";
    out << "}\n";
    return static_cast<bool>(out);
}
