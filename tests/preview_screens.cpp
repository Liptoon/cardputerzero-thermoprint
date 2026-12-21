/* Headless preview renderer: draws the UI into an offscreen buffer and writes
 * PPM snapshots. Used to review the 320x170 layout without a device. */

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <string>
#include <thread>

#include "core/i18n.h"
#include "core/settings.h"
#include "core/text_file.h"
#include "core/text_layout.h"
#include "lvgl.h"
#include "platform/log.h"
#include "platform/paths.h"
#include "ui/ui.h"

namespace {

constexpr int kWidth = 320;
constexpr int kHeight = 170;

uint32_t* g_pixels = nullptr;
std::string g_shot_dir;

void flush_cb(lv_display_t* display, const lv_area_t* area, uint8_t* px_map) {
    const int width = area->x2 - area->x1 + 1;
    const int height = area->y2 - area->y1 + 1;
    const uint32_t stride = lv_draw_buf_width_to_stride(width, LV_COLOR_FORMAT_XRGB8888);
    for (int y = 0; y < height; ++y) {
        std::memcpy(g_pixels + static_cast<size_t>(area->y1 + y) * kWidth + area->x1,
                    px_map + static_cast<size_t>(y) * stride,
                    static_cast<size_t>(width) * sizeof(uint32_t));
    }
    lv_display_flush_ready(display);
}

void save_pnm(const std::string& path) {
    FILE* file = std::fopen(path.c_str(), "wb");
    if (file == nullptr) {
        std::perror(path.c_str());
        return;
    }
    std::fprintf(file, "P6\n%d %d\n255\n", kWidth, kHeight);
    for (int i = 0; i < kWidth * kHeight; ++i) {
        const uint8_t* pixel = reinterpret_cast<const uint8_t*>(&g_pixels[i]);
        std::fwrite(pixel + 2, 1, 1, file);
        std::fwrite(pixel + 1, 1, 1, file);
        std::fwrite(pixel + 0, 1, 1, file);
    }
    std::fclose(file);
    std::printf("wrote %s\n", path.c_str());
}

void render(const char* name) {
    lv_refr_now(lv_display_get_default());
    save_pnm(g_shot_dir + "/" + name + ".ppm");
}

void pump(int ms) {
    for (int elapsed = 0; elapsed < ms; elapsed += 10) {
        lv_tick_inc(10);
        lv_timer_handler();
        ui::poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}

void press(keypad::Key key) {
    ui::onKey(keypad::Event{key, 0});
}

void setConfig(const Config& cfg) {
    ui::stop();
    saveConfig(defaultConfigPath(), cfg);
    ui::start();
}

void connectDemo(int delay_ms) {
    std::string delay = std::to_string(delay_ms);
    setenv("THERMOPRINT_FAKE_DELAY_MS", delay.c_str(), 1);
    press(keypad::Key::Down);
    press(keypad::Key::Enter);
    pump(60);
    press(keypad::Key::Down);
    press(keypad::Key::Enter);
    pump(600);
    ui::poll();
    lv_tick_inc(10);
    lv_timer_handler();
    ui::poll();
}

bool findLabelText(lv_obj_t* obj, const std::string& needle) {
    if (obj == nullptr) {
        return false;
    }
    if (lv_obj_check_type(obj, &lv_label_class)) {
        const char* text = lv_label_get_text(obj);
        if (text != nullptr && std::string(text).find(needle) != std::string::npos) {
            return true;
        }
    }
    const uint32_t count = lv_obj_get_child_count(obj);
    for (uint32_t i = 0; i < count; ++i) {
        if (findLabelText(lv_obj_get_child(obj, static_cast<int32_t>(i)), needle)) {
            return true;
        }
    }
    return false;
}

bool waitForLabel(const std::string& needle, int max_ms) {
    for (int elapsed = 0; elapsed < max_ms; elapsed += 20) {
        lv_tick_inc(20);
        lv_timer_handler();
        ui::poll();
        if (findLabelText(lv_screen_active(), needle)) {
            return true;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return false;
}

std::string samplesDir() { return platform::joinPath(platform::assetsRoot(), "samples"); }

std::string helloText() {
    std::string content;
    std::string error;
    if (loadTextFile(platform::joinPath(samplesDir(), "hello.txt"), content, error)) {
        return content;
    }
    return "ThermoPrint\nTo jest test polskich znakow: aeiou.\n";
}

Config defaultConfig() {
    Config cfg;
    cfg.browser_dir = samplesDir();
    cfg.autoconnect = false;
    return cfg;
}

}  // namespace

int main(int argc, char** argv) {
    g_shot_dir = argc > 1 ? argv[1] : ".";

    const std::string root = std::filesystem::absolute("build/preview/state").string();
    std::error_code ec;
    std::filesystem::remove_all(root, ec);
    std::filesystem::create_directories(root + "/config", ec);
    std::filesystem::create_directories(root + "/state", ec);
    std::filesystem::create_directories(root + "/home", ec);
    setenv("XDG_CONFIG_HOME", (root + "/config").c_str(), 1);
    setenv("XDG_STATE_HOME", (root + "/state").c_str(), 1);
    setenv("HOME", (root + "/home").c_str(), 1);
    if (platform::env("THERMOPRINT_ASSETS").empty()) {
        setenv("THERMOPRINT_ASSETS", "assets", 1);
    }
    logging::init(platform::logPath());

    lv_init();

    lv_display_t* display = lv_display_create(kWidth, kHeight);
    lv_display_set_color_format(display, LV_COLOR_FORMAT_XRGB8888);

    g_pixels = static_cast<uint32_t*>(std::calloc(kWidth * kHeight, sizeof(uint32_t)));
    lv_display_set_buffers(display, g_pixels, nullptr, kWidth * kHeight * sizeof(uint32_t),
                           LV_DISPLAY_RENDER_MODE_FULL);
    lv_display_set_flush_cb(display, flush_cb);
    lv_display_set_default(display);

    // 01-03: graphite, Polish, default sample.
    Config cfg = defaultConfig();
    setConfig(cfg);
    pump(30);
    render("01-start-graphite-pl");

    press(keypad::Key::Enter);
    ui::setDocumentText(helloText());
    pump(20);
    render("02-text-edit-pl");

    press(keypad::Key::Tab);
    pump(20);
    render("03-text-preview-pl");

    // 04: image screen with sample poster.
    setConfig(cfg);
    press(keypad::Key::Right);
    press(keypad::Key::Enter);
    pump(30);
    render("04-image-graphite-pl");

    // 05-06: settings screen and live theme preview.
    setConfig(cfg);
    press(keypad::Key::Right);
    press(keypad::Key::Down);
    press(keypad::Key::Enter);
    pump(20);
    render("05-settings-graphite-pl");

    press(keypad::Key::Left);
    pump(20);
    render("06-settings-live-mono-pl");

    // 07: file browser.
    setConfig(cfg);
    press(keypad::Key::Enter);
    press(keypad::Key::Open);
    pump(20);
    render("07-browser-graphite-pl");

    // 08: character palette.
    setConfig(cfg);
    press(keypad::Key::Enter);
    ui::setDocumentText("Zażółć gęślą jaźń");
    press(keypad::Key::Palette);
    pump(20);
    render("08-palette-graphite-pl");
    press(keypad::Key::Enter);
    const std::string withPolish = ui::documentText();
    const std::string polishA = "\xC4\x85";
    if (withPolish.size() < polishA.size() ||
        withPolish.compare(withPolish.size() - polishA.size(), polishA.size(), polishA) != 0) {
        std::fprintf(stderr, "palette failed to insert Polish character\n");
        return 1;
    }

    // 09-11: printer list, connected device, diagnostics; then start screen with pill.
    cfg = defaultConfig();
    cfg.copies = 2;
    cfg.label_preset = 0;
    setConfig(cfg);
    setenv("THERMOPRINT_FAKE_DELAY_MS", "40", 1);
    press(keypad::Key::Down);
    press(keypad::Key::Enter);
    pump(80);
    render("09-printer-graphite-pl");

    press(keypad::Key::Down);
    press(keypad::Key::Enter);
    pump(600);
    ui::poll();
    pump(20);
    render("10-printer-connected-pl");

    press(keypad::Key::Enter);
    pump(20);
    render("11-diagnostics-pl");

    press(keypad::Key::Esc);
    press(keypad::Key::Esc);
    pump(20);
    render("12-start-connected-pl");

    // 13-15: printing progress, exit confirmation, success.
    press(keypad::Key::Enter);
    ui::setDocumentText(helloText());
    press(keypad::Key::Print);
    pump(350);
    render("13-print-progress-pl");

    press(keypad::Key::Quit);
    pump(20);
    render("14-print-confirm-exit-pl");

    press(keypad::Key::Enter);
    const bool success = waitForLabel(tr(Str::PrintDone), 8000);
    render("15-print-success-pl");
    if (!success) {
        std::fprintf(stderr, "warning: print success screen not reached\n");
    }
    pump(1500);

    // 16: print error with a faulty fake transport.
    unsetenv("THERMOPRINT_FAKE_DELAY_MS");
    setenv("THERMOPRINT_FAKE_FAULT", "error", 1);
    setenv("THERMOPRINT_FAKE_DELAY_MS", "20", 1);
    cfg = defaultConfig();
    cfg.copies = 1;
    setConfig(cfg);
    connectDemo(20);
    press(keypad::Key::Esc);
    press(keypad::Key::Enter);
    ui::setDocumentText("ThermoPrint\nTest bledu druku.\n");
    press(keypad::Key::Print);
    const bool error_screen = waitForLabel(tr(Str::PrintErrorTitle), 4000);
    pump(20);
    render("16-print-error-pl");
    if (!error_screen) {
        std::fprintf(stderr, "warning: print error screen not reached\n");
    }
    unsetenv("THERMOPRINT_FAKE_FAULT");
    unsetenv("THERMOPRINT_FAKE_DELAY_MS");

    // 17-19: light paper theme, English.
    cfg = defaultConfig();
    cfg.theme = ThemeId::LightPaper;
    cfg.language = Language::En;
    cfg.last_printer = "demo-d11s";
    cfg.label_preset = 1;
    setConfig(cfg);
    pump(30);
    render("17-start-light-en");

    press(keypad::Key::Enter);
    ui::setDocumentText(helloText());
    press(keypad::Key::Tab);
    pump(20);
    render("18-text-preview-light-en");

    press(keypad::Key::Esc);
    press(keypad::Key::Esc);
    press(keypad::Key::Right);
    press(keypad::Key::Down);
    press(keypad::Key::Enter);
    pump(20);
    render("19-settings-light-en");

    // 20-21: monochrome theme, image with dithering options.
    cfg = defaultConfig();
    cfg.theme = ThemeId::Mono;
    cfg.image_dither = 2;
    setConfig(cfg);
    press(keypad::Key::Right);
    press(keypad::Key::Enter);
    ui::setImagePath(platform::joinPath(samplesDir(), "thermoprint.png"));
    pump(30);
    render("20-image-mono-pl");

    press(keypad::Key::Print);
    pump(30);
    render("21-print-error-mono-pl");

    // 22: hide demo devices from the printer list via Settings.
    cfg = defaultConfig();
    cfg.show_demo = true;
    setConfig(cfg);
    press(keypad::Key::Right);
    press(keypad::Key::Down);
    press(keypad::Key::Enter);
    pump(20);
    for (int i = 0; i < 8; ++i) {
        press(keypad::Key::Down);
    }
    press(keypad::Key::Left);
    pump(20);
    if (strcmp(tr(Str::ShowDemo), "Pokaż demo") != 0 && strcmp(tr(Str::ShowDemo), "Show demo") != 0) {
        std::fprintf(stderr, "unexpected ShowDemo label: %s\\n", tr(Str::ShowDemo));
        return 1;
    }
    press(keypad::Key::Esc);
    pump(20);
    press(keypad::Key::Down);
    press(keypad::Key::Enter);
    pump(60);
    if (findLabelText(lv_screen_active(), tr(Str::Demo))) {
        std::fprintf(stderr, "demo devices still visible after hiding them\\n");
        return 1;
    }

    ui::stop();
    lv_deinit();
    std::free(g_pixels);
    return 0;
}
