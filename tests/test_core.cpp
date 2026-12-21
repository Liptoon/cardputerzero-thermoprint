#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "core/bitmap.h"
#include "core/i18n.h"
#include "core/image_pipeline.h"
#include "core/settings.h"
#include "core/text_file.h"
#include "core/text_layout.h"
#include "core/theme.h"
#include "platform/log.h"
#include "platform/paths.h"

namespace {

int g_checks = 0;
int g_failed = 0;

#define CHECK(cond)                                                                  \
    do {                                                                             \
        ++g_checks;                                                                  \
        if (!(cond)) {                                                               \
            ++g_failed;                                                              \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);      \
        }                                                                            \
    } while (0)

bool update_golden = false;

int inkCount(const MonoBitmap& bitmap) {
    int count = 0;
    for (int y = 0; y < bitmap.height; ++y) {
        for (int x = 0; x < bitmap.width; ++x) {
            if (bitmap.get(x, y)) {
                ++count;
            }
        }
    }
    return count;
}

struct Bounds {
    int min_x = 1 << 30;
    int max_x = -1;
    int min_y = 1 << 30;
    int max_y = -1;
    int count = 0;
};

Bounds inkBounds(const MonoBitmap& bitmap) {
    Bounds bounds;
    for (int y = 0; y < bitmap.height; ++y) {
        for (int x = 0; x < bitmap.width; ++x) {
            if (bitmap.get(x, y)) {
                bounds.min_x = std::min(bounds.min_x, x);
                bounds.max_x = std::max(bounds.max_x, x);
                bounds.min_y = std::min(bounds.min_y, y);
                bounds.max_y = std::max(bounds.max_y, y);
                ++bounds.count;
            }
        }
    }
    return bounds;
}

bool sameBitmap(const MonoBitmap& a, const MonoBitmap& b) {
    return a.width == b.width && a.height == b.height && a.bits == b.bits;
}

std::string bitmapToPbm(const MonoBitmap& bitmap) {
    std::string out = "P4\n" + std::to_string(bitmap.width) + " " + std::to_string(bitmap.height) + "\n";
    out.append(reinterpret_cast<const char*>(bitmap.bits.data()), bitmap.bits.size());
    return out;
}

void checkGolden(const char* name, const MonoBitmap& bitmap) {
    const std::string data = bitmapToPbm(bitmap);
    const std::string path = std::string("tests/golden/") + name + ".pbm";
    if (update_golden) {
        std::error_code ec;
        std::filesystem::create_directories("tests/golden", ec);
        std::ofstream out(path, std::ios::binary);
        out.write(data.data(), static_cast<std::streamsize>(data.size()));
        out.close();
        CHECK(static_cast<bool>(out));
        std::printf("updated golden %s (%dx%d, ink %d)\n", path.c_str(), bitmap.width, bitmap.height,
                    inkCount(bitmap));
        return;
    }
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        ++g_failed;
        std::fprintf(stderr, "FAIL missing golden %s (run test_core --update-golden)\n", path.c_str());
        return;
    }
    std::ostringstream buffer;
    buffer << in.rdbuf();
    const std::string expected = buffer.str();
    if (expected != data) {
        ++g_failed;
        std::fprintf(stderr, "FAIL golden mismatch: %s (got %zu bytes, want %zu)\n", path.c_str(), data.size(),
                     expected.size());
    }
    ++g_checks;
}

void testBitmapPacking() {
    MonoBitmap bitmap;
    bitmap.resize(10, 2);
    CHECK(bitmap.width == 10 && bitmap.height == 2);
    CHECK(bitmap.stride() == 2);
    CHECK(bitmap.bits.size() == 4);
    CHECK(!bitmap.get(0, 0));
    bitmap.set(0, 0);
    CHECK(bitmap.get(0, 0));
    CHECK(bitmap.bits[0] == 0x80);
    bitmap.set(9, 0);
    CHECK(bitmap.bits[1] == 0x40);
    CHECK(!bitmap.get(5, 0));
    bitmap.set(3, 1);
    CHECK(bitmap.bits[2] == 0x10);
    CHECK(bitmap.get(3, 1));
    bitmap.set(3, 1, false);
    CHECK(!bitmap.get(3, 1));
    bitmap.set(-1, 0);
    bitmap.set(10, 0);
    bitmap.set(0, 2);
    CHECK(bitmap.bits[0] == 0x80);
    CHECK(bitmap.bits[2] == 0x00);
    CHECK(bitmap.packed_rows() == bitmap.bits);
    bitmap.resize(8, 1);
    CHECK(bitmap.bits.size() == 1 && bitmap.bits[0] == 0);
    bitmap.set(7, 0);
    CHECK(bitmap.get(7, 0) && bitmap.bits[0] == 0x01);
}

void testThemes() {
    const Theme& graphite = getTheme(static_cast<int>(ThemeId::Graphite));
    CHECK(graphite.bg == 0x141413);
    CHECK(graphite.surface == 0x1F1E1B);
    CHECK(graphite.surface_active == 0x2A2824);
    CHECK(graphite.text == 0xF4EFE4);
    CHECK(graphite.accent == 0xE56B3F);
    CHECK(graphite.radius == 12);
    CHECK(!graphite.mono);

    const Theme& paper = getTheme(static_cast<int>(ThemeId::LightPaper));
    CHECK(paper.bg == 0xEEE8DC);
    CHECK(paper.surface == 0xFAF7F0);
    CHECK(paper.accent == 0xD4572B);
    CHECK(paper.border == 0xDED5C5);

    const Theme& mono = getTheme(static_cast<int>(ThemeId::Mono));
    CHECK(mono.bg == 0x0B0B0B);
    CHECK(mono.surface == 0x111111);
    CHECK(mono.accent == 0xE5352B);
    CHECK(mono.paper == 0xFFFFFF);
    CHECK(mono.ink == 0x000000);
    CHECK(mono.radius == 4);
    CHECK(mono.border_width == 1);
    CHECK(mono.mono);

    CHECK(getTheme(-1).bg == graphite.bg);
    CHECK(getTheme(9).bg == graphite.bg);
}

void testI18n() {
    const int count = static_cast<int>(Str::OpenShortLabel) + 1;
    for (int language = 0; language < 2; ++language) {
        setLanguage(language == 0 ? Language::Pl : Language::En);
        CHECK(currentLanguage() == (language == 0 ? Language::Pl : Language::En));
        for (int i = 0; i < count; ++i) {
            const char* value = tr(static_cast<Str>(i));
            CHECK(value != nullptr);
            if (value != nullptr) {
                CHECK(value[0] != '\0');
            }
        }
    }
    setLanguage(Language::Pl);
    for (int i = 0; i < count; ++i) {
        setLanguage(Language::Pl);
        const std::string pl = tr(static_cast<Str>(i));
        setLanguage(Language::En);
        const std::string en = tr(static_cast<Str>(i));
        CHECK(std::count(pl.begin(), pl.end(), '%') == std::count(en.begin(), en.end(), '%'));
    }
    setLanguage(Language::Pl);
    CHECK(std::string(tr(Str::PrintTitle)) == "Wysyłanie…");
    setLanguage(Language::En);
    CHECK(std::string(tr(Str::PrintTitle)) == "Sending…");
    setLanguage(Language::Pl);
}

void testConfig() {
    const char* old_home = std::getenv("HOME");
    const std::string saved_home = old_home != nullptr ? old_home : "";
    const bool had_home = old_home != nullptr;
    const char* old_xdg = std::getenv("XDG_CONFIG_HOME");
    const std::string saved_xdg = old_xdg != nullptr ? old_xdg : "";
    const bool had_xdg = old_xdg != nullptr;

    setenv("XDG_CONFIG_HOME", "/tmp/xdg-cfg", 1);
    CHECK(defaultConfigPath() == "/tmp/xdg-cfg/thermoprint/config.json");
    unsetenv("XDG_CONFIG_HOME");
    setenv("HOME", "/tmp/fake-home", 1);
    CHECK(defaultConfigPath() == "/tmp/fake-home/.config/thermoprint/config.json");
    unsetenv("HOME");
    CHECK(defaultConfigPath() == "thermoprint-config.json");
    if (had_home) {
        setenv("HOME", saved_home.c_str(), 1);
    }
    if (had_xdg) {
        setenv("XDG_CONFIG_HOME", saved_xdg.c_str(), 1);
    }

    for (const char* name : {"LC_ALL", "LC_MESSAGES", "LANG"}) {
        unsetenv(name);
    }
    setenv("LANG", "pl_PL.UTF-8", 1);
    CHECK(detectSystemLanguage() == Language::Pl);
    setenv("LANG", "en_US.UTF-8", 1);
    CHECK(detectSystemLanguage() == Language::En);
    setenv("LANG", "pl_PL.UTF-8", 1);
    setenv("LC_ALL", "C", 1);
    CHECK(detectSystemLanguage() == Language::En);
    unsetenv("LC_ALL");
    unsetenv("LANG");
    CHECK(detectSystemLanguage() == Language::En);

    Config config;
    config.theme = ThemeId::Mono;
    config.language = Language::En;
    config.last_printer = "demo-cat";
    config.browser_dir = "/home/user/Pictures";
    config.autoconnect = false;
    config.show_demo = false;
    config.autoscan = false;
    config.text_font = 3;
    config.text_bold = false;
    config.text_size = 2;
    config.text_align = 1;
    config.copies = 4;
    config.label_preset = 2;
    config.label_custom_mm = 85;
    config.label_portrait = true;
    config.paper_type = 2;
    config.density = 0;
    config.image_fit = 1;
    config.image_rotate = 270;
    config.image_brightness = -30;
    config.image_contrast = 45;
    config.image_threshold = 65;
    config.image_invert = true;
    config.image_dither = 2;

    const std::string path = "build/host/tests/config.json";
    std::error_code ec;
    std::filesystem::create_directories("build/host/tests", ec);
    std::filesystem::remove(path, ec);
    CHECK(saveConfig(path, config));
    const Config loaded = loadConfig(path);
    CHECK(loaded.theme == ThemeId::Mono);
    CHECK(loaded.language == Language::En);
    CHECK(loaded.last_printer == "demo-cat");
    CHECK(loaded.browser_dir == "/home/user/Pictures");
    CHECK(!loaded.autoconnect);
    CHECK(!loaded.show_demo);
    CHECK(!loaded.autoscan);
    CHECK(loaded.text_font == 3);
    CHECK(!loaded.text_bold);
    CHECK(loaded.text_size == 2);
    CHECK(loaded.text_align == 1);
    CHECK(loaded.copies == 4);
    CHECK(loaded.label_preset == 2);
    CHECK(loaded.label_custom_mm == 85);
    CHECK(loaded.label_portrait);
    CHECK(loaded.paper_type == 2);
    CHECK(loaded.density == 0);
    CHECK(loaded.image_fit == 1);
    CHECK(loaded.image_rotate == 270);
    CHECK(loaded.image_brightness == -30);
    CHECK(loaded.image_contrast == 45);
    CHECK(loaded.image_threshold == 65);
    CHECK(loaded.image_invert);
    CHECK(loaded.image_dither == 2);

    const std::string raw_path = "build/host/tests/raw-config.json";
    {
        std::ofstream out(raw_path);
        out << "{\"theme\": 9, \"language\": \"xx\", \"copies\": 99, \"label_custom_mm\": 5, \"density\": 7,"
               " \"image_rotate\": 7, \"image_threshold\": 1, \"image_brightness\": -900, \"text_font\": 11,"
               " \"image_dither\": 99, \"text_bold\": false}\n";
    }
    Config raw = loadConfig(raw_path);
    CHECK(raw.theme == ThemeId::Mono);
    CHECK(raw.language == Language::En || raw.language == Language::Pl);
    CHECK(raw.copies == 9);
    CHECK(raw.label_custom_mm == 20);
    CHECK(raw.density == 2);
    CHECK(raw.image_rotate == 270);
    CHECK(raw.image_threshold == 10);
    CHECK(raw.image_brightness == -100);
    CHECK(raw.text_font == 3);
    CHECK(raw.image_dither == 4);
    CHECK(!raw.text_bold);

    Config escaped = config;
    escaped.last_printer = "name with \"quote\" and \\ slash";
    escaped.browser_dir = "C:\\Users\\test";
    CHECK(saveConfig(path, escaped));
    const Config escaped_loaded = loadConfig(path);
    CHECK(escaped_loaded.last_printer == escaped.last_printer);
    CHECK(escaped_loaded.browser_dir == escaped.browser_dir);
    CHECK(saveConfig(path, config));

    CHECK(!saveConfig("", config));
    const Config missing = loadConfig("build/host/tests/does-not-exist.json");
    CHECK(missing.theme == ThemeId::Graphite);
    CHECK(missing.copies == 1);
    CHECK(missing.label_preset == 0);
    CHECK(missing.autoconnect);
    CHECK(missing.show_demo);
    CHECK(missing.autoscan);
}

void testPathsAndLog() {
    unsetenv("THERMOPRINT_TEST_FLAG");
    CHECK(!platform::envFlag("THERMOPRINT_TEST_FLAG"));
    setenv("THERMOPRINT_TEST_FLAG", "yes", 1);
    CHECK(platform::envFlag("THERMOPRINT_TEST_FLAG"));
    setenv("THERMOPRINT_TEST_FLAG", "0", 1);
    CHECK(!platform::envFlag("THERMOPRINT_TEST_FLAG"));
    setenv("THERMOPRINT_TEST_FLAG", "ON", 1);
    CHECK(platform::envFlag("THERMOPRINT_TEST_FLAG"));
    unsetenv("THERMOPRINT_TEST_FLAG");

    CHECK(platform::joinPath("/a/b", "c.txt") == "/a/b/c.txt");
    CHECK(platform::joinPath("/a/b/", "c.txt") == "/a/b/c.txt");
    CHECK(platform::baseName("/a/b/c.txt") == "c.txt");
    CHECK(platform::baseName("c.txt") == "c.txt");
    CHECK(platform::parentPath("/a/b/c.txt") == "/a/b");
    CHECK(platform::parentPath("/a") == "/");

    const std::vector<std::string> samples =
        platform::listDir("assets/samples", false, {"txt", "png"});
    CHECK(std::find(samples.begin(), samples.end(), "hello.txt") != samples.end());
    CHECK(std::find(samples.begin(), samples.end(), "gradient.png") != samples.end());
    const std::vector<std::string> only_text = platform::listDir("assets/samples", false, {"txt"});
    CHECK(only_text.size() == 1 && only_text[0] == "hello.txt");
    const std::vector<std::string> no_ext = platform::listDir("assets/samples", false, {"xyz"});
    CHECK(no_ext.empty());

    std::string bytes;
    CHECK(platform::readFileBytes("assets/samples/hello.txt", bytes));
    CHECK(bytes.find("Z\xC4\x85" "bki") != std::string::npos);
    CHECK(!platform::readFileBytes("assets/samples/missing.bin", bytes));

    const char* old_state = std::getenv("XDG_STATE_HOME");
    const std::string saved_state = old_state != nullptr ? old_state : "";
    const bool had_state = old_state != nullptr;
    setenv("XDG_STATE_HOME", "/tmp/tp-state", 1);
    CHECK(platform::logPath() == "/tmp/tp-state/thermoprint/app.log");
    unsetenv("XDG_STATE_HOME");
    const char* home = std::getenv("HOME");
    const std::string saved_home2 = home != nullptr ? home : "";
    const bool had_home2 = home != nullptr;
    setenv("HOME", "/tmp/tp-home", 1);
    CHECK(platform::logPath() == "/tmp/tp-home/.local/state/thermoprint/app.log");
    if (had_state) {
        setenv("XDG_STATE_HOME", saved_state.c_str(), 1);
    }
    if (had_home2) {
        setenv("HOME", saved_home2.c_str(), 1);
    }

    const std::string log_file = "build/host/tests/app.log";
    std::error_code ec;
    std::filesystem::remove(log_file, ec);
    std::filesystem::remove(log_file + ".1", ec);
    logging::init(log_file);
    CHECK(logging::path() == log_file);
    logging::info("first message");
    logging::warn("second message");
    logging::error("third message");
    const std::vector<std::string> tail = logging::tailLines(10);
    CHECK(tail.size() == 3);
    if (tail.size() == 3) {
        CHECK(tail[0].find("[INFO]") != std::string::npos);
        CHECK(tail[0].find("first message") != std::string::npos);
        CHECK(tail[1].find("[WARN]") != std::string::npos);
        CHECK(tail[2].find("[ERROR]") != std::string::npos);
        CHECK(tail[2].find("third message") != std::string::npos);
    }
    const std::vector<std::string> last_two = logging::tailLines(2);
    CHECK(last_two.size() == 2);
    if (last_two.size() == 2) {
        CHECK(last_two[0].find("second message") != std::string::npos);
        CHECK(last_two[1].find("third message") != std::string::npos);
    }
    logging::setPath("");
    logging::info("no file");
    logging::setPath(log_file);
}

void testTextFiles() {
    bool cp1250 = false;
    CHECK(normalizeTextBytes("za\xC5\xBC\xC3\xB3\xC5\x82\xC4\x87", &cp1250) ==
          "za\xC5\xBC\xC3\xB3\xC5\x82\xC4\x87");
    CHECK(!cp1250);

    const std::string cp_raw = "\xBF\xF3\xB3\xE6";
    CHECK(normalizeTextBytes(cp_raw, &cp1250) == "\xC5\xBC\xC3\xB3\xC5\x82\xC4\x87");
    CHECK(cp1250);
    CHECK(normalizeTextBytes(cp_raw, nullptr) == "\xC5\xBC\xC3\xB3\xC5\x82\xC4\x87");

    CHECK(normalizeTextBytes("\xEF\xBB\xBF" "abc", &cp1250) == "abc");
    CHECK(!cp1250);
    CHECK(normalizeTextBytes("a\rb\r\nc\nd", &cp1250) == "a\nb\n\nc\nd");

    const std::string path = "build/host/tests/input-pl.txt";
    {
        std::ofstream out(path, std::ios::binary);
        out << "\xEF\xBB\xBF" << "Linia 1\r\nLinia 2 \xBF\xF3\xB3\xE6\r\n";
    }
    std::string text;
    std::string error;
    CHECK(loadTextFile(path, text, error));
    CHECK(text == "Linia 1\nLinia 2 \xC5\xBC\xC3\xB3\xC5\x82\xC4\x87\n");
    CHECK(error.empty());

    const std::string out_path = "build/host/tests/output-pl.txt";
    CHECK(saveTextFile(out_path, text, error));
    std::string reloaded;
    CHECK(loadTextFile(out_path, reloaded, error));
    CHECK(reloaded == text);
    CHECK(!loadTextFile("build/host/tests/missing-input.txt", reloaded, error));
    CHECK(!error.empty());
}

void testTextLayoutBasics() {
    CHECK(printFontPixelSize(true, 0) == 16);
    CHECK(printFontPixelSize(true, 1) == 24);
    CHECK(printFontPixelSize(true, 2) == 32);
    CHECK(printFontPixelSize(false, 0) == 24);
    CHECK(printFontPixelSize(false, 1) == 32);
    CHECK(printFontPixelSize(false, 2) == 48);
    CHECK(labelLengthPixels(true, 0, 60) == 240);
    CHECK(labelLengthPixels(true, 1, 60) == 400);
    CHECK(labelLengthPixels(true, 2, 60) == 480);
    CHECK(labelLengthPixels(true, 2, 5) == 160);
    CHECK(labelLengthPixels(true, 2, 500) == 959);
    CHECK(labelLengthPixels(false, 2, 30) == 240);

    const LabelProfile label30 = makeLabelProfile(true, 0, 60, false);
    CHECK(label30.fichero && label30.width == 96 && label30.length == 240 && label30.label_mm == 30);
    const LabelProfile label50 = makeLabelProfile(true, 1, 60, false);
    CHECK(label50.width == 96 && label50.length == 400 && label50.label_mm == 50);
    const LabelProfile custom = makeLabelProfile(true, 2, 65, true);
    CHECK(custom.width == 96 && custom.label_mm == 65 && custom.portrait);
    CHECK(custom.length == static_cast<int>(std::lround(65 * 203.0 / 25.4)));
    const LabelProfile cat = makeLabelProfile(false, 0, 60, false);
    CHECK(!cat.fichero && cat.width == 384);

    for (FontId family : {FontId::Sans, FontId::Narrow, FontId::Mono, FontId::Serif}) {
        for (bool bold : {false, true}) {
            const std::string path = printFontPath("assets", family, bold);
            CHECK(std::filesystem::exists(path));
        }
    }
}

void testTextRendering() {
    TextStyle style;
    style.family = FontId::Narrow;
    style.bold = true;
    style.size_index = 1;
    style.align = Align::Left;

    const LabelProfile fichero = makeLabelProfile(true, 0, 60, false);
    const LabelProfile cat = makeLabelProfile(false, 0, 60, false);

    TextRenderResult empty = renderText("   \n\t  ", style, fichero, "assets");
    CHECK(empty.pages.empty());

    const std::string polish = "Zażółć gęślą jaźń";
    TextRenderResult pl = renderText(polish, style, fichero, "assets");
    CHECK(pl.pages.size() == 1);
    CHECK(!pl.missing_glyph);
    if (!pl.pages.empty()) {
        CHECK(pl.pages[0].width == 96 && pl.pages[0].height == 240);
        CHECK(inkCount(pl.pages[0]) > 500);
    }

    TextRenderResult pl_cat = renderText(polish, style, cat, "assets");
    CHECK(pl_cat.pages.size() == 1);
    CHECK(!pl_cat.missing_glyph);
    if (!pl_cat.pages.empty()) {
        CHECK(pl_cat.pages[0].width == 384);
        CHECK(pl_cat.pages[0].height > 24);
        CHECK(inkCount(pl_cat.pages[0]) > 500);
    }

    for (FontId family : {FontId::Sans, FontId::Narrow, FontId::Mono, FontId::Serif}) {
        for (bool bold : {false, true}) {
            TextStyle variant = style;
            variant.family = family;
            variant.bold = bold;
            const TextRenderResult result = renderText(polish, variant, cat, "assets");
            CHECK(result.pages.size() == 1);
            CHECK(!result.missing_glyph);
            CHECK(!result.pages.empty() && inkCount(result.pages[0]) > 200);
        }
    }

    TextStyle invalid = style;
    invalid.size_index = 2;
    TextRenderResult missing = renderText("A\xE4\xB8\xAD" "B", invalid, cat, "assets");
    CHECK(missing.missing_glyph);
    CHECK(!missing.pages.empty() && inkCount(missing.pages[0]) > 0);

    bool threw = false;
    try {
        renderText("test", style, fichero, "does-not-exist");
    } catch (const std::exception&) {
        threw = true;
    }
    CHECK(threw);

    TextStyle long_style = style;
    long_style.align = Align::Center;
    TextRenderResult wrapped = renderText(
        "To jest bardzo dlugi tekst bez konca, ktory musi zawinac sie na kilka linii na waskiej etykiecie.", long_style,
        fichero, "assets");
    CHECK(wrapped.line_count >= 3);
    CHECK(wrapped.pages.size() >= 1);
    for (const MonoBitmap& page : wrapped.pages) {
        CHECK(page.width == 96 && page.height == 240);
        CHECK(inkCount(page) > 0);
    }

    std::string book;
    for (int i = 1; i <= 60; ++i) {
        book += "Linia " + std::to_string(i) + ": zażółć gęślą jaźń\n";
    }
    TextRenderResult paged = renderText(book, style, fichero, "assets");
    CHECK(paged.line_count >= 60);
    CHECK(paged.pages.size() >= 4);
    for (const MonoBitmap& page : paged.pages) {
        CHECK(page.width == 96 && page.height == 240);
        CHECK(inkCount(page) > 100);
    }

    TextRenderResult portrait = renderText(polish, style, makeLabelProfile(true, 0, 60, true), "assets");
    CHECK(portrait.pages.size() == 1);
    if (!portrait.pages.empty()) {
        CHECK(portrait.pages[0].width == 96 && portrait.pages[0].height == 240);
        CHECK(!sameBitmap(portrait.pages[0], pl.pages[0]));
        CHECK(inkCount(portrait.pages[0]) > 500);
    }

    TextRenderResult custom60 = renderText("cena", style, makeLabelProfile(true, 2, 60, false), "assets");
    CHECK(custom60.pages.size() == 1);
    if (!custom60.pages.empty()) {
        CHECK(custom60.pages[0].width == 96 && custom60.pages[0].height == 480);
    }
    TextRenderResult custom20 = renderText("cena", style, makeLabelProfile(true, 2, 20, false), "assets");
    CHECK(custom20.pages.size() == 1);
    if (!custom20.pages.empty()) {
        CHECK(custom20.pages[0].width == 96 && custom20.pages[0].height == 160);
    }

    TextStyle align_style = style;
    align_style.family = FontId::Sans;
    TextRenderResult left = renderText("AB", align_style, cat, "assets");
    align_style.align = Align::Center;
    TextRenderResult center = renderText("AB", align_style, cat, "assets");
    align_style.align = Align::Right;
    TextRenderResult right = renderText("AB", align_style, cat, "assets");
    CHECK(!left.pages.empty() && !center.pages.empty() && !right.pages.empty());
    if (!left.pages.empty() && !center.pages.empty() && !right.pages.empty()) {
        const Bounds bl = inkBounds(left.pages[0]);
        const Bounds bc = inkBounds(center.pages[0]);
        const Bounds br = inkBounds(right.pages[0]);
        CHECK(bl.min_x <= 10);
        CHECK(bc.min_x > bl.min_x);
        CHECK(br.min_x > bc.min_x);
        CHECK(!sameBitmap(left.pages[0], center.pages[0]));
        CHECK(!sameBitmap(center.pages[0], right.pages[0]));
        CHECK(bl.count == bc.count && bc.count == br.count);
    }
}

void testGoldenBitmaps() {
    TextStyle style;
    style.family = FontId::Narrow;
    style.bold = true;
    style.size_index = 1;
    style.align = Align::Center;

    const LabelProfile fichero = makeLabelProfile(true, 0, 60, false);
    const LabelProfile cat = makeLabelProfile(false, 0, 60, false);

    const std::string pl_text = "Zażółć gęślą jaźń";
    const std::string price_text = "Kawa 250 g\n12,99 zł";

    const TextRenderResult pl_f = renderText(pl_text, style, fichero, "assets");
    CHECK(pl_f.pages.size() == 1);
    if (!pl_f.pages.empty()) {
        CHECK(pl_f.pages[0].width == 96 && pl_f.pages[0].height == 240);
        CHECK(inkCount(pl_f.pages[0]) > 1000);
        CHECK(inkCount(pl_f.pages[0]) < 96 * 240 / 2);
        checkGolden("pl_fichero_96", pl_f.pages[0]);
    }

    const TextRenderResult pl_c = renderText(pl_text, style, cat, "assets");
    CHECK(pl_c.pages.size() == 1);
    if (!pl_c.pages.empty()) {
        CHECK(pl_c.pages[0].width == 384);
        CHECK(inkCount(pl_c.pages[0]) > 1000);
        checkGolden("pl_cat_384", pl_c.pages[0]);
    }

    const TextRenderResult price_f = renderText(price_text, style, fichero, "assets");
    CHECK(price_f.pages.size() == 1);
    if (!price_f.pages.empty()) {
        CHECK(price_f.pages[0].width == 96 && price_f.pages[0].height == 240);
        CHECK(price_f.line_count == 2);
        CHECK(inkCount(price_f.pages[0]) > 1000);
        checkGolden("price_fichero_96", price_f.pages[0]);
    }

    const TextRenderResult price_c = renderText(price_text, style, cat, "assets");
    CHECK(price_c.pages.size() == 1);
    if (!price_c.pages.empty()) {
        CHECK(price_c.pages[0].width == 384);
        CHECK(price_c.line_count == 2);
        CHECK(inkCount(price_c.pages[0]) > 1000);
        checkGolden("price_cat_384", price_c.pages[0]);
    }
}

void testImagePipeline() {
    ImageOptions options;
    options.dither = DitherAlgorithm::Threshold;
    options.threshold = 30;

    const ImageRenderResult missing = renderImageFile("tests/fixtures/nope.png", true, 240, options);
    CHECK(!missing.ok);
    CHECK(!missing.error.empty());

    const std::string bad_path = "build/host/tests/bad-image.png";
    {
        std::ofstream out(bad_path, std::ios::binary);
        out << "this is not an image";
    }
    const ImageRenderResult bad = renderImageFile(bad_path, true, 240, options);
    CHECK(!bad.ok);
    CHECK(!bad.error.empty());

    const ImageRenderResult png = renderImageFile("tests/fixtures/tiny.png", true, 240, options);
    CHECK(png.ok);
    CHECK(png.source_width == 16 && png.source_height == 12);
    CHECK(png.page.width == 96 && png.page.height == 240);
    const int png_ink = inkCount(png.page);
    CHECK(png_ink > 500);

    const ImageRenderResult bmp = renderImageFile("tests/fixtures/tiny.bmp", true, 240, options);
    CHECK(bmp.ok);
    CHECK(bmp.source_width == 16 && bmp.source_height == 12);
    CHECK(bmp.page.width == 96 && bmp.page.height == 240);
    CHECK(sameBitmap(bmp.page, png.page));

    const ImageRenderResult jpg = renderImageFile("tests/fixtures/tiny.jpg", true, 240, options);
    CHECK(jpg.ok);
    CHECK(jpg.source_width == 16 && jpg.source_height == 12);
    CHECK(jpg.page.width == 96 && jpg.page.height == 240);
    const int jpg_ink = inkCount(jpg.page);
    CHECK(jpg_ink > png_ink * 85 / 100 && jpg_ink < png_ink * 115 / 100);

    ImageOptions cover_opt = options;
    cover_opt.fit = FitMode::Cover;
    const ImageRenderResult cover = renderImageFile("tests/fixtures/tiny.png", true, 240, cover_opt);
    CHECK(cover.ok && cover.page.width == 96 && cover.page.height == 240);
    CHECK(!sameBitmap(cover.page, png.page));
    CHECK(inkCount(cover.page) > png_ink);

    options.threshold = 50;
    options.brightness = 100;
    const ImageRenderResult bright = renderImageFile("tests/fixtures/tiny.png", true, 240, options);
    CHECK(bright.ok && inkCount(bright.page) == 0);
    options.brightness = -100;
    const ImageRenderResult dark = renderImageFile("tests/fixtures/tiny.png", true, 240, options);
    CHECK(dark.ok && inkCount(dark.page) > inkCount(png.page));
    options.brightness = 0;

    options.dither = DitherAlgorithm::FloydSteinberg;
    options.threshold = 50;
    const ImageRenderResult normal = renderImageFile("tests/fixtures/tiny.png", true, 240, options);
    options.invert = true;
    const ImageRenderResult inverted = renderImageFile("tests/fixtures/tiny.png", true, 240, options);
    options.invert = false;
    CHECK(normal.ok && inverted.ok);
    CHECK(!sameBitmap(normal.page, inverted.page));
    CHECK(inkCount(inverted.page) > inkCount(normal.page));

    const ImageRenderResult rot0 = renderImageFile("tests/fixtures/tiny.png", true, 240, options);
    options.rotate = 90;
    const ImageRenderResult rot90 = renderImageFile("tests/fixtures/tiny.png", true, 240, options);
    options.rotate = 180;
    const ImageRenderResult rot180 = renderImageFile("tests/fixtures/tiny.png", true, 240, options);
    options.rotate = 270;
    const ImageRenderResult rot270 = renderImageFile("tests/fixtures/tiny.png", true, 240, options);
    options.rotate = 0;
    CHECK(rot90.ok && rot180.ok && rot270.ok);
    CHECK(rot0.page.width == 96 && rot0.page.height == 240);
    CHECK(rot90.page.width == 96 && rot90.page.height == 240);
    CHECK(rot180.page.width == 96 && rot180.page.height == 240);
    CHECK(rot270.page.width == 96 && rot270.page.height == 240);
    CHECK(!sameBitmap(rot0.page, rot90.page));
    CHECK(!sameBitmap(rot0.page, rot180.page));
    CHECK(!sameBitmap(rot90.page, rot270.page));
    CHECK(!sameBitmap(rot180.page, rot270.page));

    ImageOptions portrait_opt = options;
    portrait_opt.fichero_landscape = false;
    const ImageRenderResult portrait = renderImageFile("tests/fixtures/tiny.png", true, 240, portrait_opt);
    CHECK(portrait.ok && portrait.page.width == 96 && portrait.page.height == 240);
    CHECK(!sameBitmap(portrait.page, rot0.page));

    ImageOptions cat_opt;
    cat_opt.dither = DitherAlgorithm::FloydSteinberg;
    const ImageRenderResult grad = renderImageFile("assets/samples/gradient.png", false, 240, cat_opt);
    CHECK(grad.ok);
    CHECK(grad.source_width == 640 && grad.source_height == 400);
    CHECK(grad.page.width == 384 && grad.page.height == 240);
    CHECK(inkCount(grad.page) > 5000);

    ImageOptions rot_cat = cat_opt;
    rot_cat.rotate = 90;
    const ImageRenderResult cat90 = renderImageFile("assets/samples/gradient.png", false, 240, rot_cat);
    CHECK(cat90.ok && cat90.page.width == 384 && cat90.page.height == 614);
    rot_cat.rotate = 0;

    ImageOptions tone = cat_opt;
    tone.dither = DitherAlgorithm::Threshold;
    tone.threshold = 30;
    const ImageRenderResult low_thr = renderImageFile("assets/samples/gradient.png", false, 240, tone);
    tone.threshold = 70;
    const ImageRenderResult high_thr = renderImageFile("assets/samples/gradient.png", false, 240, tone);
    CHECK(low_thr.ok && high_thr.ok);
    CHECK(inkCount(low_thr.page) < inkCount(high_thr.page));
    CHECK(!sameBitmap(low_thr.page, high_thr.page));

    ImageOptions no_dither = tone;
    no_dither.dither = DitherAlgorithm::None;
    no_dither.threshold = 30;
    const ImageRenderResult none_low = renderImageFile("assets/samples/gradient.png", false, 240, no_dither);
    no_dither.threshold = 70;
    const ImageRenderResult none_high = renderImageFile("assets/samples/gradient.png", false, 240, no_dither);
    no_dither.threshold = 50;
    const ImageRenderResult none_mid = renderImageFile("assets/samples/gradient.png", false, 240, no_dither);
    CHECK(none_low.ok && none_high.ok && none_mid.ok);
    CHECK(sameBitmap(none_low.page, none_high.page));
    CHECK(sameBitmap(none_low.page, none_mid.page));
    CHECK(!sameBitmap(none_mid.page, low_thr.page));
    CHECK(inkCount(none_mid.page) > inkCount(low_thr.page));

    ImageOptions contrast = cat_opt;
    contrast.dither = DitherAlgorithm::None;
    contrast.threshold = 50;
    contrast.contrast = -80;
    const ImageRenderResult soft = renderImageFile("assets/samples/gradient.png", false, 240, contrast);
    contrast.contrast = 80;
    const ImageRenderResult hard = renderImageFile("assets/samples/gradient.png", false, 240, contrast);
    CHECK(soft.ok && hard.ok);
    CHECK(!sameBitmap(soft.page, hard.page));
    CHECK(inkCount(soft.page) != inkCount(hard.page));

    ImageOptions fs = cat_opt;
    fs.dither = DitherAlgorithm::FloydSteinberg;
    fs.threshold = 50;
    const ImageRenderResult fs_a = renderImageFile("assets/samples/gradient.png", false, 240, fs);
    const ImageRenderResult fs_b = renderImageFile("assets/samples/gradient.png", false, 240, fs);
    CHECK(fs_a.ok && fs_b.ok && sameBitmap(fs_a.page, fs_b.page));

    ImageOptions atk = fs;
    atk.dither = DitherAlgorithm::Atkinson;
    const ImageRenderResult atk_r = renderImageFile("assets/samples/gradient.png", false, 240, atk);
    ImageOptions half = fs;
    half.dither = DitherAlgorithm::Halftone;
    const ImageRenderResult half_r = renderImageFile("assets/samples/gradient.png", false, 240, half);
    ImageOptions none = fs;
    none.dither = DitherAlgorithm::Threshold;
    none.threshold = 50;
    const ImageRenderResult none_r = renderImageFile("assets/samples/gradient.png", false, 240, none);
    ImageOptions raw_none = none;
    raw_none.dither = DitherAlgorithm::None;
    const ImageRenderResult raw_none_r = renderImageFile("assets/samples/gradient.png", false, 240, raw_none);
    CHECK(atk_r.ok && half_r.ok && none_r.ok && raw_none_r.ok);
    CHECK(inkCount(fs_a.page) > 0 && inkCount(atk_r.page) > 0 && inkCount(half_r.page) > 0);
    CHECK(!sameBitmap(fs_a.page, atk_r.page));
    CHECK(!sameBitmap(fs_a.page, half_r.page));
    CHECK(!sameBitmap(fs_a.page, none_r.page));
    CHECK(!sameBitmap(atk_r.page, half_r.page));
    CHECK(!sameBitmap(atk_r.page, none_r.page));
    CHECK(!sameBitmap(half_r.page, none_r.page));

    ImageOptions cat_contain = cat_opt;
    cat_contain.fit = FitMode::Contain;
    const ImageRenderResult cat_contain_r = renderImageFile("tests/fixtures/tiny.png", false, 240, cat_contain);
    CHECK(cat_contain_r.ok && cat_contain_r.page.width == 384);
    CHECK(cat_contain_r.page.height == static_cast<int>(std::lround(12.0 * 384 / 16)));
}

}  // namespace

int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--update-golden") == 0) {
            update_golden = true;
        }
    }

    testBitmapPacking();
    testThemes();
    testI18n();
    testConfig();
    testPathsAndLog();
    testTextFiles();
    testTextLayoutBasics();
    testTextRendering();
    testGoldenBitmaps();
    testImagePipeline();

    std::printf("test_core: %d checks, %d failed\n", g_checks, g_failed);
    return g_failed == 0 ? 0 : 1;
}
