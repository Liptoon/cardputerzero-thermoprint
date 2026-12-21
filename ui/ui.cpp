#include "ui/ui.h"

#include <algorithm>
#include <cctype>
#include <climits>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "core/i18n.h"
#include "core/image_pipeline.h"
#include "core/settings.h"
#include "core/text_file.h"
#include "core/text_layout.h"
#include "core/theme.h"
#include "lvgl.h"
#include "platform/keypad.h"
#include "platform/log.h"
#include "platform/paths.h"
#include "printers/print_job.h"
#include "printers/protocols.h"
#include "transport/manager.h"
#include "ui/bitmap_image.h"
#include "ui/icons_gen.h"
#include "ui/style.h"

namespace ui {

namespace {

constexpr int kW = 320;
constexpr int kH = 170;

const lv_font_t* F11() { return &lv_font_inter_11; }
const lv_font_t* F12() { return &lv_font_inter_12; }
const lv_font_t* F14() { return &lv_font_inter_14; }
const lv_font_t* F18() { return &lv_font_inter_18; }

lv_color_t col(uint32_t hex) { return lv_color_hex(hex); }

int clampInt(int value, int lo, int hi) { return std::max(lo, std::min(hi, value)); }

std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return value;
}

std::string formatStr(const char* format, ...) {
    char buffer[256];
    va_list args;
    va_start(args, format);
    std::vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);
    return buffer;
}

bool isDirectory(const std::string& path) {
    std::error_code ec;
    return !path.empty() && std::filesystem::is_directory(path, ec);
}

bool fileExists(const std::string& path) {
    std::error_code ec;
    return !path.empty() && std::filesystem::is_regular_file(path, ec);
}

std::string samplesDir() { return platform::joinPath(platform::assetsRoot(), "samples"); }

void textareaAddCodepoint(lv_obj_t* textarea, uint32_t codepoint) {
    if (textarea == nullptr || codepoint == 0 || codepoint > 0x10FFFF) {
        return;
    }
    char utf8[5] = {0};
    int len = 0;
    if (codepoint < 0x80) {
        utf8[len++] = static_cast<char>(codepoint);
    } else if (codepoint < 0x800) {
        utf8[len++] = static_cast<char>(0xC0 | (codepoint >> 6));
        utf8[len++] = static_cast<char>(0x80 | (codepoint & 0x3F));
    } else if (codepoint < 0x10000) {
        utf8[len++] = static_cast<char>(0xE0 | (codepoint >> 12));
        utf8[len++] = static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F));
        utf8[len++] = static_cast<char>(0x80 | (codepoint & 0x3F));
    } else {
        utf8[len++] = static_cast<char>(0xF0 | (codepoint >> 18));
        utf8[len++] = static_cast<char>(0x80 | ((codepoint >> 12) & 0x3F));
        utf8[len++] = static_cast<char>(0x80 | ((codepoint >> 6) & 0x3F));
        utf8[len++] = static_cast<char>(0x80 | (codepoint & 0x3F));
    }
    lv_textarea_add_text(textarea, utf8);
}

enum class Screen { Start = 0, Printer = 1, Text = 2, Image = 3, Settings = 4, Diagnostics = 5, Browser = 6, Print = 7 };
enum class TextMode { Edit, Preview };
enum class PrintPhase { Idle, Printing, Success, Error };
enum class PrintSource { Text, Image };
enum class BrowserFor { Text, Image };

enum BrowserKind { BK_SD, BK_HOME, BK_SAMPLES, BK_RECENT, BK_PARENT, BK_DIR, BK_FILE };

struct FocusItem {
    lv_obj_t* obj = nullptr;
    std::string id;
};

struct OptionCell {
    lv_obj_t* box = nullptr;
    lv_obj_t* bubble = nullptr;
    lv_obj_t* label = nullptr;
    lv_obj_t* icon = nullptr;
};

struct BrowserEntry {
    std::string label;
    std::string path;
    int kind = BK_FILE;
    bool directory = false;
};

class App {
public:
    App() = default;

    ~App() {
        worker_.cancel();
        worker_.join();
    }

    void start();
    void stop();
    void handleKey(const keypad::Event& event);
    void poll();
    bool shouldQuit() const { return quit_; }
    int currentScreenId() const { return static_cast<int>(screen_); }
    bool isTextEditing() const { return started_ && screen_ == Screen::Text && text_mode_ == TextMode::Edit; }
    std::string documentText() const;
    void setDocumentText(const std::string& text);
    std::string currentImagePath() const { return image_path_; }
    void setImagePath(const std::string& path);

private:
    // ---- setup / style helpers ----
    const Theme& theme() const { return getTheme(currentThemeId()); }
    void applyTheme();
    void applyLanguage();
    void rebuild();
    void resetWidgetPointers();
    void goTo(Screen screen);
    void goBackFromPrint();

    lv_obj_t* buildHeader(const std::string& title, const std::string& right = "", int right_width = 0);
    lv_obj_t* buildHint(const std::string& text);
    void updateHint();
    void addStatusPill();
    lv_obj_t* makeBubble(lv_obj_t* parent, lv_obj_t** label_out);
    OptionCell makeCell(lv_obj_t* parent, int x, int y, int w, int h, const char* icon, const std::string& id);
    void setLabel(lv_obj_t* label, const std::string& text);

    // ---- focus ----
    void addItem(lv_obj_t* obj, const std::string& id);
    std::string focusItemId() const;
    int findItemById(const std::string& id) const;
    void setFocus(int index);
    void applyFocusAfterBuild();
    int findFocusInDir(int dx, int dy);
    bool moveFocusDir(int dx, int dy);

    // ---- toast / overlays ----
    void showToast(const std::string& text);
    void createToastIfActive();
    void openPalette();
    void closePalette();
    void buildPaletteOverlay();
    void updatePaletteSelection();
    void handlePaletteKey(const keypad::Event& event);
    void buildConfirmOverlay();
    void updateConfirmSelection();
    void closeConfirmOverlay();
    void handleConfirmKey(const keypad::Event& event);
    void requestQuit();

    // ---- screens ----
    void buildStart();
    void handleStartKey(const keypad::Event& event);

    void buildPrinter();
    void handlePrinterKey(const keypad::Event& event);
    void connectDevice(const PrinterDevice& device);
    void pollManagerState();
    void maybeAutoconnect();
    void pollAutoScan();
    std::string baseStateSignature() const;
    protocols::PrinterKind kindForDeviceId(const std::string& id) const;
    protocols::PrinterKind connectedKindForPrint() const;
    protocols::PrinterKind effectiveKind() const;
    bool effectiveFichero() const { return effectiveKind() == protocols::PrinterKind::FicheroD11s; }

    void buildText();
    void buildTextEdit();
    void buildTextPreview();
    void handleTextKey(const keypad::Event& event);
    void syncDocFromTextarea();
    void refreshTextPreview();
    void showTextPage();
    void updatePageLabel();
    void updateTextBubbles();
    void changeTextOption(int dir);
    void adjustCustomMm(int steps);
    void changeTextPage(int delta);
    LabelProfile currentLabelProfile() const;

    void buildImage();
    void handleImageKey(const keypad::Event& event);
    void refreshImagePreview();
    void refreshImageWidget();
    void updateImageBubbles();
    void changeImageOption(int dir);
    ImageOptions currentImageOptions() const;
    static bool isImageSliderId(const std::string& id);

    void buildSettings();
    void handleSettingsKey(const keypad::Event& event);
    void moveSettingsFocus(int dy);
    void changeSetting(int dir);
    std::string settingValue(const std::string& id) const;

    void buildDiagnostics();
    void handleDiagnosticsKey(const keypad::Event& event);
    void saveLogToSd();

    void openBrowser(BrowserFor target, Screen returnScreen);
    void buildBrowser();
    void prepareBrowserEntries();
    void handleBrowserKey(const keypad::Event& event);
    void activateBrowserEntry(size_t index);
    void changeBrowserDir(const std::string& path);
    void selectBrowserFile(const std::string& path);
    void saveDocument();

    void startPrint(PrintSource source);
    void buildPrint();
    void handlePrintKey(const keypad::Event& event);
    void pollPrint();
    void updatePrintProgress(bool force);
    static Str mapPrintError(const std::string& error);

    // ---- state ----
    bool started_ = false;
    bool quit_ = false;
    Screen screen_ = Screen::Start;
    std::string config_path_;
    Config config_;
    int committed_theme_ = 0;

    PrinterManager manager_;
    PrintWorker worker_;

    lv_obj_t* root_ = nullptr;
    lv_obj_t* screen_obj_ = nullptr;
    lv_obj_t* hint_label_ = nullptr;
    lv_obj_t* overlay_ = nullptr;

    std::vector<FocusItem> items_;
    int focus_ = -1;
    std::string focus_id_;
    bool slider_mode_ = false;

    // toast
    std::string toast_text_;
    uint32_t toast_until_ = 0;
    lv_obj_t* toast_box_ = nullptr;
    lv_obj_t* toast_label_ = nullptr;

    // text
    std::string doc_;
    TextMode text_mode_ = TextMode::Edit;
    std::vector<MonoBitmap> text_pages_;
    int text_page_ = 0;
    bool has_text_preview_ = false;
    bool text_missing_glyph_ = false;
    lv_obj_t* textarea_ = nullptr;

    // preview image buffer shared by text and image screens
    PreviewBuffer preview_;
    lv_obj_t* preview_img_ = nullptr;

    // text preview widgets
    lv_obj_t* page_label_ = nullptr;
    lv_obj_t* glyph_warn_ = nullptr;
    std::vector<lv_obj_t*> text_bubbles_;
    std::vector<lv_obj_t*> text_icons_;

    // image
    std::string image_path_;
    MonoBitmap image_page_;
    bool image_has_preview_ = false;
    std::string image_error_;
    lv_obj_t* image_name_label_ = nullptr;
    std::vector<lv_obj_t*> image_bubbles_;
    std::vector<lv_obj_t*> image_icons_;

    // printer / connection
    bool scan_started_once_ = false;
    unsigned auto_connect_generation_ = 0;
    unsigned auto_scan_generation_ = 0;
    uint32_t next_auto_scan_ = 0;
    bool auto_connect_suppressed_ = false;
    bool auto_connect_attempt_ = false;
    std::string state_sig_;
    bool last_connected_ = false;
    bool last_connecting_ = false;
    std::string last_connecting_id_;
    std::string last_connected_id_;
    bool scan_pulse_ = false;
    lv_obj_t* scan_chip_ = nullptr;

    // settings
    std::vector<lv_obj_t*> settings_values_;

    // browser
    BrowserFor browser_for_ = BrowserFor::Text;
    Screen browser_return_ = Screen::Text;
    std::string cur_dir_;
    std::vector<BrowserEntry> entries_;

    // palette
    bool palette_open_ = false;
    int palette_index_ = 0;
    std::vector<lv_obj_t*> palette_cells_;
    std::vector<lv_obj_t*> palette_labels_;

    // exit confirmation
    bool confirm_exit_ = false;
    int confirm_choice_ = 0;
    std::vector<lv_obj_t*> confirm_btns_;
    std::vector<lv_obj_t*> confirm_labels_;

    // print
    PrintPhase print_phase_ = PrintPhase::Idle;
    PrintSource print_source_ = PrintSource::Text;
    Screen print_return_ = Screen::Text;
    std::string print_error_;
    uint32_t print_success_until_ = 0;
    lv_obj_t* print_arc_ = nullptr;
    lv_obj_t* print_percent_ = nullptr;
    lv_obj_t* print_counter_ = nullptr;
    int last_print_percent_ = -1;
    int last_print_page_ = -1;
    int last_print_pages_ = -1;
    int print_error_choice_ = 0;
};

// ---------------------------------------------------------------------------
// setup / rebuild
// ---------------------------------------------------------------------------

void App::applyTheme() { ui::setTheme(static_cast<int>(config_.theme)); }
void App::applyLanguage() { setLanguage(config_.language); }

void App::resetWidgetPointers() {
    hint_label_ = nullptr;
    overlay_ = nullptr;
    textarea_ = nullptr;
    preview_img_ = nullptr;
    page_label_ = nullptr;
    glyph_warn_ = nullptr;
    text_bubbles_.clear();
    text_icons_.clear();
    image_name_label_ = nullptr;
    image_bubbles_.clear();
    image_icons_.clear();
    scan_chip_ = nullptr;
    settings_values_.clear();
    palette_cells_.clear();
    palette_labels_.clear();
    confirm_btns_.clear();
    confirm_labels_.clear();
    toast_box_ = nullptr;
    toast_label_ = nullptr;
    print_arc_ = nullptr;
    print_percent_ = nullptr;
    print_counter_ = nullptr;
    items_.clear();
    focus_ = -1;
}

void App::start() {
    if (started_) {
        stop();
    }
    config_path_ = defaultConfigPath();
    config_ = loadConfig(config_path_);
    initStyles();
    applyLanguage();
    applyTheme();
    committed_theme_ = static_cast<int>(config_.theme);
    doc_.clear();
    text_mode_ = TextMode::Edit;
    text_page_ = 0;
    has_text_preview_ = false;
    text_missing_glyph_ = false;
    slider_mode_ = false;
    palette_open_ = false;
    palette_index_ = 0;
    confirm_exit_ = false;
    confirm_choice_ = 0;
    quit_ = false;
    focus_id_.clear();
    toast_text_.clear();
    toast_until_ = 0;
    state_sig_.clear();
    last_connected_ = false;
    last_connecting_ = false;
    last_connecting_id_.clear();
    last_connected_id_.clear();
    scan_started_once_ = false;
    auto_connect_generation_ = 0;
    auto_scan_generation_ = 0;
    next_auto_scan_ = 0;
    auto_connect_suppressed_ = false;
    auto_connect_attempt_ = false;
    scan_pulse_ = false;
    print_phase_ = PrintPhase::Idle;
    print_error_.clear();
    browser_for_ = BrowserFor::Text;
    browser_return_ = Screen::Text;

    const std::string sample = platform::joinPath(samplesDir(), "thermoprint.png");
    image_path_ = fileExists(sample) ? sample : "";

    root_ = makeBox(lv_screen_active());
    lv_obj_add_style(root_, &styles().screen, 0);
    lv_obj_set_pos(root_, 0, 0);
    lv_obj_set_size(root_, kW, kH);
    started_ = true;
    screen_ = Screen::Start;
    rebuild();
    if (config_.autoscan) {
        scan_started_once_ = true;
        manager_.startScan(true);
    }
}

void App::stop() {
    worker_.cancel();
    worker_.join();
    manager_.disconnect();
    preview_.clear();
    if (screen_obj_ != nullptr) {
        lv_obj_delete(screen_obj_);
        screen_obj_ = nullptr;
    }
    if (root_ != nullptr) {
        lv_obj_delete(root_);
        root_ = nullptr;
    }
    resetWidgetPointers();
    palette_open_ = false;
    confirm_exit_ = false;
    started_ = false;
}

void App::goTo(Screen screen) {
    focus_id_.clear();
    focus_ = -1;
    slider_mode_ = false;
    screen_ = screen;
    rebuild();
}

void App::rebuild() {
    if (root_ == nullptr) {
        return;
    }
    if (screen_obj_ != nullptr) {
        lv_obj_delete(screen_obj_);
        screen_obj_ = nullptr;
    }
    preview_.clear();
    resetWidgetPointers();

    screen_obj_ = makeBox(root_);
    lv_obj_add_style(screen_obj_, &styles().screen, 0);
    lv_obj_set_pos(screen_obj_, 0, 0);
    lv_obj_set_size(screen_obj_, kW, kH);

    switch (screen_) {
        case Screen::Start:
            buildStart();
            break;
        case Screen::Printer:
            buildPrinter();
            break;
        case Screen::Text:
            buildText();
            break;
        case Screen::Image:
            buildImage();
            break;
        case Screen::Settings:
            buildSettings();
            break;
        case Screen::Diagnostics:
            buildDiagnostics();
            break;
        case Screen::Browser:
            buildBrowser();
            break;
        case Screen::Print:
            buildPrint();
            break;
    }

    applyFocusAfterBuild();
    if (palette_open_) {
        buildPaletteOverlay();
    }
    if (confirm_exit_) {
        buildConfirmOverlay();
    }
    createToastIfActive();
}

// ---------------------------------------------------------------------------
// generic widget helpers
// ---------------------------------------------------------------------------

void App::setLabel(lv_obj_t* label, const std::string& text) {
    if (label != nullptr) {
        lv_label_set_text(label, text.c_str());
    }
}

lv_obj_t* App::buildHeader(const std::string& title, const std::string& right, int right_width) {
    lv_obj_t* t = makeLabel(screen_obj_, title.c_str(), F14(), &styles().text);
    lv_obj_set_pos(t, 10, 3);
    if (right.empty()) {
        return nullptr;
    }
    lv_obj_t* r = makeLabel(screen_obj_, right.c_str(), F11(), &styles().muted);
    if (right_width > 0) {
        lv_obj_set_size(r, right_width, lv_font_get_line_height(F11()));
        lv_label_set_long_mode(r, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_style_text_align(r, LV_TEXT_ALIGN_RIGHT, 0);
        lv_obj_set_pos(r, kW - 10 - right_width, 5);
    } else {
        lv_obj_align(r, LV_ALIGN_TOP_RIGHT, -10, 5);
    }
    return r;
}

lv_obj_t* App::buildHint(const std::string& text) {
    hint_label_ = makeLabel(screen_obj_, text.c_str(), F11(), &styles().muted);
    lv_obj_set_pos(hint_label_, 8, kH - 15);
    lv_obj_set_size(hint_label_, kW - 16, lv_font_get_line_height(F11()));
    lv_label_set_long_mode(hint_label_, LV_LABEL_LONG_MODE_CLIP);
    lv_obj_set_style_text_align(hint_label_, LV_TEXT_ALIGN_CENTER, 0);
    return hint_label_;
}

void App::updateHint() {
    if (hint_label_ == nullptr) {
        return;
    }
    std::string text;
    if (screen_ == Screen::Text) {
        if (text_mode_ == TextMode::Edit) {
            text = tr(Str::HintEditor);
        } else if (slider_mode_) {
            text = tr(Str::HintSlider);
        } else {
            text = tr(Str::HintTextPreview);
            if (text_pages_.size() > 1) {
                text += "   [ ]";
            }
        }
    } else if (screen_ == Screen::Image) {
        text = slider_mode_ ? tr(Str::SliderEdit) : tr(Str::HintImage);
    } else {
        return;
    }
    lv_label_set_text(hint_label_, text.c_str());
}

void App::addStatusPill() {
    lv_obj_t* pill = makeBox(screen_obj_);
    lv_obj_add_style(pill, &styles().pill, 0);
    lv_obj_set_flex_flow(pill, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(pill, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(pill, 4, 0);
    lv_obj_set_size(pill, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_t* dot = makeBox(pill);
    lv_obj_set_size(dot, 6, 6);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(dot, col(manager_.isConnected() ? theme().accent : theme().muted), 0);
    lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
    std::string text = tr(Str::NoPrinter);
    if (manager_.isConnected()) {
        text = manager_.connectedName();
    } else if (manager_.isConnecting()) {
        text = tr(Str::Connecting);
    } else if (manager_.isScanning()) {
        text = tr(Str::Scanning);
    }
    makeLabel(pill, text.c_str(), F11(), &styles().text);
    lv_obj_align(pill, LV_ALIGN_TOP_RIGHT, -8, 4);
}

lv_obj_t* App::makeBubble(lv_obj_t* parent, lv_obj_t** label_out) {
    lv_obj_t* b = makeBox(parent);
    lv_obj_add_style(b, &styles().pill, 0);
    lv_obj_set_style_pad_hor(b, 4, 0);
    lv_obj_set_style_pad_ver(b, 0, 0);
    lv_obj_set_flex_flow(b, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(b, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_size(b, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_t* l = makeLabel(b, "", F11(), &styles().text);
    if (label_out != nullptr) {
        *label_out = l;
    }
    return b;
}

OptionCell App::makeCell(lv_obj_t* parent, int x, int y, int w, int h, const char* icon, const std::string& id) {
    OptionCell c;
    c.box = makeBox(parent);
    lv_obj_set_pos(c.box, x, y);
    lv_obj_set_size(c.box, w, h);
    lv_obj_add_style(c.box, &styles().focus, LV_STATE_FOCUSED);
    addItem(c.box, id);
    c.bubble = makeBubble(c.box, &c.label);
    lv_obj_align(c.bubble, LV_ALIGN_TOP_MID, 0, 0);
    c.icon = makeIcon(c.box, icon, 24, &styles().icon_accent);
    lv_obj_align(c.icon, LV_ALIGN_BOTTOM_MID, 0, -1);
    return c;
}

// ---------------------------------------------------------------------------
// focus
// ---------------------------------------------------------------------------

void App::addItem(lv_obj_t* obj, const std::string& id) { items_.push_back(FocusItem{obj, id}); }

std::string App::focusItemId() const {
    if (focus_ >= 0 && focus_ < static_cast<int>(items_.size())) {
        return items_[focus_].id;
    }
    return {};
}

int App::findItemById(const std::string& id) const {
    for (size_t i = 0; i < items_.size(); ++i) {
        if (items_[i].id == id) {
            return static_cast<int>(i);
        }
    }
    return -1;
}

void App::setFocus(int index) {
    if (items_.empty()) {
        focus_ = -1;
        return;
    }
    index = clampInt(index, 0, static_cast<int>(items_.size()) - 1);
    if (focus_ >= 0 && focus_ < static_cast<int>(items_.size()) && items_[focus_].obj != nullptr) {
        setFocused(items_[focus_].obj, false);
    }
    focus_ = index;
    if (items_[focus_].obj != nullptr) {
        setFocused(items_[focus_].obj, true);
    }
    focus_id_ = items_[focus_].id;
    if ((screen_ == Screen::Browser || screen_ == Screen::Printer || screen_ == Screen::Settings) &&
        items_[focus_].obj != nullptr) {
        lv_obj_update_layout(screen_obj_);
        lv_obj_scroll_to_view_recursive(items_[focus_].obj, LV_ANIM_OFF);
    }
}

void App::applyFocusAfterBuild() {
    focus_ = -1;
    if (items_.empty()) {
        return;
    }
    int target = 0;
    if (!focus_id_.empty()) {
        const int idx = findItemById(focus_id_);
        if (idx >= 0) {
            target = idx;
        }
    }
    setFocus(target);
}

int App::findFocusInDir(int dx, int dy) {
    if (items_.empty() || focus_ < 0 || focus_ >= static_cast<int>(items_.size())) {
        return -1;
    }
    lv_obj_update_layout(screen_obj_);
    lv_area_t cur;
    lv_obj_get_coords(items_[focus_].obj, &cur);
    const int cx = (cur.x1 + cur.x2) / 2;
    const int cy = (cur.y1 + cur.y2) / 2;
    int best = -1;
    long best_score = LONG_MAX;
    for (size_t i = 0; i < items_.size(); ++i) {
        if (static_cast<int>(i) == focus_ || items_[i].obj == nullptr) {
            continue;
        }
        lv_area_t area;
        lv_obj_get_coords(items_[i].obj, &area);
        const int ax = (area.x1 + area.x2) / 2;
        const int ay = (area.y1 + area.y2) / 2;
        const int px = ax - cx;
        const int py = ay - cy;
        long primary = 0;
        long cross = 0;
        if (dx != 0) {
            if (dx > 0 ? px <= 4 : px >= -4) {
                continue;
            }
            primary = std::labs(px);
            cross = std::labs(py);
        } else {
            if (dy > 0 ? py <= 4 : py >= -4) {
                continue;
            }
            primary = std::labs(py);
            cross = std::labs(px);
        }
        const long score = primary + 4 * cross;
        if (score < best_score) {
            best_score = score;
            best = static_cast<int>(i);
        }
    }
    return best;
}

bool App::moveFocusDir(int dx, int dy) {
    const int target = findFocusInDir(dx, dy);
    if (target >= 0 && target != focus_) {
        setFocus(target);
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// toast / overlays
// ---------------------------------------------------------------------------

void App::showToast(const std::string& text) {
    toast_text_ = text;
    toast_until_ = lv_tick_get() + 1700;
    if (toast_box_ != nullptr) {
        lv_obj_delete(toast_box_);
        toast_box_ = nullptr;
        toast_label_ = nullptr;
    }
    createToastIfActive();
}

void App::createToastIfActive() {
    if (screen_obj_ == nullptr || toast_text_.empty()) {
        return;
    }
    if (static_cast<int32_t>(lv_tick_get() - toast_until_) >= 0) {
        toast_text_.clear();
        return;
    }
    lv_obj_t* box = makeBox(screen_obj_);
    lv_obj_add_style(box, &styles().toast, 0);
    lv_obj_set_flex_flow(box, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(box, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_size(box, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_t* lbl = makeLabel(box, toast_text_.c_str(), F11(), &styles().text);
    lv_obj_align(box, LV_ALIGN_BOTTOM_MID, 0, -24);
    toast_box_ = box;
    toast_label_ = lbl;
}

void App::openPalette() {
    if (screen_ != Screen::Text || text_mode_ != TextMode::Edit || textarea_ == nullptr) {
        return;
    }
    palette_open_ = true;
    palette_index_ = 0;
    buildPaletteOverlay();
}

void App::closePalette() {
    palette_open_ = false;
    palette_cells_.clear();
    palette_labels_.clear();
    if (overlay_ != nullptr) {
        lv_obj_delete(overlay_);
        overlay_ = nullptr;
    }
}

void App::buildPaletteOverlay() {
    static const uint32_t kChars[] = {
        // Polish letters
        0x0105, 0x0107, 0x0119, 0x0142, 0x0144, 0x00F3, 0x015B, 0x017A, 0x017C, 0x0104,
        0x0106, 0x0118, 0x0141, 0x0143, 0x00D3, 0x015A, 0x0179, 0x017B,
        // currency, punctuation and signs available in the Inter subset
        0x20AC, 0x00A3, 0x00A7, 0x00B0, 0x00A9, 0x00AE, 0x00AB, 0x00BB, 0x00A1, 0x00BF,
        0x00B1, 0x00D7, 0x00F7, 0x2026, 0x2013, 0x2014, 0x201E, 0x201D, 0x2022, 0x00B3,
        // ASCII symbols
        '#', '@', '%', '&', '*', '+', '=', '/', '<', '>', '[', ']', '{', '}', '_', '~',
        '^', '|', '\\', '$', '?', '!',
    };
    const int count = static_cast<int>(sizeof(kChars) / sizeof(kChars[0]));
    if (palette_cells_.empty()) {
        palette_cells_.assign(static_cast<size_t>(count), nullptr);
        palette_labels_.assign(static_cast<size_t>(count), nullptr);
    }
    overlay_ = makeBox(screen_obj_);
    lv_obj_add_style(overlay_, &styles().overlay, 0);
    lv_obj_set_pos(overlay_, 0, 0);
    lv_obj_set_size(overlay_, kW, kH);
    lv_obj_t* card = makeCard(overlay_);
    lv_obj_set_pos(card, 36, 6);
    lv_obj_set_size(card, 248, 158);
    lv_obj_t* title = makeLabel(card, tr(Str::PaletteTitle), F14(), &styles().text);
    lv_obj_set_pos(title, 12, 4);
    lv_obj_t* sub = makeLabel(card, tr(Str::HintPalette), F11(), &styles().muted);
    lv_obj_set_pos(sub, 10, 140);
    lv_obj_set_size(sub, 228, lv_font_get_line_height(F11()));
    lv_obj_set_style_text_align(sub, LV_TEXT_ALIGN_CENTER, 0);

    for (int i = 0; i < count; ++i) {
        const int row = i / 10;
        const int col_i = i % 10;
        lv_obj_t* cell = makeBox(card);
        lv_obj_set_pos(cell, 14 + col_i * 22 + 1, 24 + row * 18 + 1);
        lv_obj_set_size(cell, 20, 16);
        lv_obj_t* label = makeLabel(cell, "", F12(), &styles().text);
        char utf8[8] = {0};
        uint32_t cp = kChars[i];
        int len = 0;
        if (cp < 0x80) {
            utf8[len++] = static_cast<char>(cp);
        } else if (cp < 0x800) {
            utf8[len++] = static_cast<char>(0xC0 | (cp >> 6));
            utf8[len++] = static_cast<char>(0x80 | (cp & 0x3F));
        } else {
            utf8[len++] = static_cast<char>(0xE0 | (cp >> 12));
            utf8[len++] = static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
            utf8[len++] = static_cast<char>(0x80 | (cp & 0x3F));
        }
        lv_label_set_text(label, utf8);
        lv_obj_center(label);
        palette_cells_[static_cast<size_t>(i)] = cell;
        palette_labels_[static_cast<size_t>(i)] = label;
    }
    // Keep the selected character accessible in handlePaletteKey via the same table.
    updatePaletteSelection();
}

void App::updatePaletteSelection() {
    static const uint32_t kChars[] = {
        0x0105, 0x0107, 0x0119, 0x0142, 0x0144, 0x00F3, 0x015B, 0x017A, 0x017C, 0x0104,
        0x0106, 0x0118, 0x0141, 0x0143, 0x00D3, 0x015A, 0x0179, 0x017B,
        0x20AC, 0x00A3, 0x00A7, 0x00B0, 0x00A9, 0x00AE, 0x00AB, 0x00BB, 0x00A1, 0x00BF,
        0x00B1, 0x00D7, 0x00F7, 0x2026, 0x2013, 0x2014, 0x201E, 0x201D, 0x2022, 0x00B3,
        '#', '@', '%', '&', '*', '+', '=', '/', '<', '>', '[', ']', '{', '}', '_', '~',
        '^', '|', '\\', '$', '?', '!',
    };
    const int count = static_cast<int>(sizeof(kChars) / sizeof(kChars[0]));
    palette_index_ = clampInt(palette_index_, 0, count - 1);
    for (int i = 0; i < count && i < static_cast<int>(palette_cells_.size()); ++i) {
        lv_obj_t* cell = palette_cells_[static_cast<size_t>(i)];
        lv_obj_t* label = palette_labels_[static_cast<size_t>(i)];
        if (cell == nullptr || label == nullptr) {
            continue;
        }
        if (i == palette_index_) {
            lv_obj_add_style(cell, &styles().chip_active, 0);
            lv_obj_add_style(label, &styles().text_on_active, 0);
        } else {
            lv_obj_remove_style(cell, &styles().chip_active, 0);
            lv_obj_remove_style(label, &styles().text_on_active, 0);
        }
    }
}

void App::handlePaletteKey(const keypad::Event& event) {
    static const uint32_t kChars[] = {
        0x0105, 0x0107, 0x0119, 0x0142, 0x0144, 0x00F3, 0x015B, 0x017A, 0x017C, 0x0104,
        0x0106, 0x0118, 0x0141, 0x0143, 0x00D3, 0x015A, 0x0179, 0x017B,
        0x20AC, 0x00A3, 0x00A7, 0x00B0, 0x00A9, 0x00AE, 0x00AB, 0x00BB, 0x00A1, 0x00BF,
        0x00B1, 0x00D7, 0x00F7, 0x2026, 0x2013, 0x2014, 0x201E, 0x201D, 0x2022, 0x00B3,
        '#', '@', '%', '&', '*', '+', '=', '/', '<', '>', '[', ']', '{', '}', '_', '~',
        '^', '|', '\\', '$', '?', '!',
    };
    const int count = static_cast<int>(sizeof(kChars) / sizeof(kChars[0]));
    switch (event.key) {
        case keypad::Key::Left:
            palette_index_ = clampInt(palette_index_ - 1, 0, count - 1);
            updatePaletteSelection();
            return;
        case keypad::Key::Right:
            palette_index_ = clampInt(palette_index_ + 1, 0, count - 1);
            updatePaletteSelection();
            return;
        case keypad::Key::Up:
            palette_index_ = clampInt(palette_index_ - 10, 0, count - 1);
            updatePaletteSelection();
            return;
        case keypad::Key::Down:
            palette_index_ = clampInt(palette_index_ + 10, 0, count - 1);
            updatePaletteSelection();
            return;
        case keypad::Key::Enter:
            if (textarea_ != nullptr && palette_index_ >= 0 && palette_index_ < count) {
                textareaAddCodepoint(textarea_, kChars[palette_index_]);
            }
            closePalette();
            return;
        case keypad::Key::Esc:
        case keypad::Key::Backspace:
            closePalette();
            return;
        default:
            return;
    }
}

void App::buildConfirmOverlay() {
    overlay_ = makeBox(screen_obj_);
    lv_obj_add_style(overlay_, &styles().overlay, 0);
    lv_obj_set_pos(overlay_, 0, 0);
    lv_obj_set_size(overlay_, kW, kH);
    lv_obj_t* card = makeCard(overlay_);
    lv_obj_set_pos(card, 40, 42);
    lv_obj_set_size(card, 240, 86);
    lv_obj_t* msg = makeLabel(card, tr(Str::ExitConfirm), F12(), &styles().text);
    lv_obj_set_pos(msg, 12, 16);
    lv_obj_set_size(msg, 216, lv_font_get_line_height(F12()));
    lv_obj_set_style_text_align(msg, LV_TEXT_ALIGN_CENTER, 0);

    confirm_btns_.clear();
    confirm_labels_.clear();
    const char* texts[2] = {tr(Str::ExitNo), tr(Str::ExitYes)};
    for (int i = 0; i < 2; ++i) {
        lv_obj_t* btn = makeBox(card);
        lv_obj_add_style(btn, &styles().chip, 0);
        lv_obj_set_pos(btn, 14 + i * 110, 48);
        lv_obj_set_size(btn, 102, 26);
        lv_obj_t* label = makeLabel(btn, texts[i], F12(), &styles().text);
        lv_obj_center(label);
        confirm_btns_.push_back(btn);
        confirm_labels_.push_back(label);
    }
    updateConfirmSelection();
}

void App::updateConfirmSelection() {
    for (int i = 0; i < 2 && i < static_cast<int>(confirm_btns_.size()); ++i) {
        lv_obj_t* btn = confirm_btns_[static_cast<size_t>(i)];
        lv_obj_t* label = confirm_labels_[static_cast<size_t>(i)];
        if (i == confirm_choice_) {
            lv_obj_add_style(btn, &styles().chip_active, 0);
            lv_obj_add_style(label, &styles().text_on_active, 0);
        } else {
            lv_obj_remove_style(btn, &styles().chip_active, 0);
            lv_obj_remove_style(label, &styles().text_on_active, 0);
        }
    }
}

void App::closeConfirmOverlay() {
    confirm_exit_ = false;
    confirm_btns_.clear();
    confirm_labels_.clear();
    if (overlay_ != nullptr) {
        lv_obj_delete(overlay_);
        overlay_ = nullptr;
    }
}

void App::requestQuit() {
    if (worker_.isRunning()) {
        confirm_exit_ = true;
        confirm_choice_ = 0;
        buildConfirmOverlay();
        return;
    }
    quit_ = true;
}

void App::handleConfirmKey(const keypad::Event& event) {
    switch (event.key) {
        case keypad::Key::Left:
        case keypad::Key::Right:
            confirm_choice_ = 1 - clampInt(confirm_choice_, 0, 1);
            updateConfirmSelection();
            return;
        case keypad::Key::Enter:
            if (confirm_choice_ == 1) {
                closeConfirmOverlay();
                worker_.cancel();
                quit_ = true;
            } else {
                closeConfirmOverlay();
            }
            return;
        case keypad::Key::Esc:
        case keypad::Key::Backspace:
            closeConfirmOverlay();
            return;
        default:
            return;
    }
}

// ---------------------------------------------------------------------------
// main key dispatch / poll
// ---------------------------------------------------------------------------

void App::handleKey(const keypad::Event& event) {
    if (!started_ || quit_) {
        return;
    }
    if (confirm_exit_) {
        handleConfirmKey(event);
        return;
    }
    if (event.key == keypad::Key::Quit) {
        requestQuit();
        return;
    }
    if (palette_open_) {
        handlePaletteKey(event);
        return;
    }
    keypad::Event e = event;
    const bool editor = (screen_ == Screen::Text && text_mode_ == TextMode::Edit);
    if (!editor && e.key == keypad::Key::Backspace) {
        e.key = keypad::Key::Esc;
    }
    if (!editor && e.key == keypad::Key::Char) {
        switch (e.codepoint) {
            case 'w':
            case 'W':
                e.key = keypad::Key::Up;
                break;
            case 's':
            case 'S':
                e.key = keypad::Key::Down;
                break;
            case 'a':
            case 'A':
                e.key = keypad::Key::Left;
                break;
            case 'd':
            case 'D':
                e.key = keypad::Key::Right;
                break;
            default:
                break;
        }
    }
    switch (screen_) {
        case Screen::Start:
            handleStartKey(e);
            break;
        case Screen::Printer:
            handlePrinterKey(e);
            break;
        case Screen::Text:
            handleTextKey(e);
            break;
        case Screen::Image:
            handleImageKey(e);
            break;
        case Screen::Settings:
            handleSettingsKey(e);
            break;
        case Screen::Diagnostics:
            handleDiagnosticsKey(e);
            break;
        case Screen::Browser:
            handleBrowserKey(e);
            break;
        case Screen::Print:
            handlePrintKey(e);
            break;
    }
}

void App::poll() {
    if (!started_) {
        return;
    }
    pollAutoScan();
    maybeAutoconnect();
    pollManagerState();
    const uint32_t now = lv_tick_get();
    if (toast_label_ != nullptr && !toast_text_.empty() && static_cast<int32_t>(now - toast_until_) >= 0) {
        toast_text_.clear();
        if (toast_box_ != nullptr) {
            lv_obj_delete(toast_box_);
            toast_box_ = nullptr;
            toast_label_ = nullptr;
        }
    }
    if (screen_ == Screen::Print) {
        pollPrint();
    }
}

std::string App::documentText() const {
    if (started_ && screen_ == Screen::Text && text_mode_ == TextMode::Edit && textarea_ != nullptr) {
        const char* text = lv_textarea_get_text(textarea_);
        return text != nullptr ? text : "";
    }
    return doc_;
}

void App::setDocumentText(const std::string& text) {
    doc_ = text;
    if (textarea_ != nullptr) {
        lv_textarea_set_text(textarea_, doc_.c_str());
        lv_textarea_set_cursor_pos(textarea_, LV_TEXTAREA_CURSOR_LAST);
    }
    has_text_preview_ = false;
}

void App::setImagePath(const std::string& path) {
    image_path_ = path;
    if (screen_ == Screen::Image) {
        rebuild();
    }
}

// ---------------------------------------------------------------------------
// Start screen
// ---------------------------------------------------------------------------

void App::buildStart() {
    buildHeader("ThermoPrint");
    addStatusPill();

    struct Tile {
        const char* id;
        const char* icon;
        Str title;
        int x;
        int y;
    };
    const Tile tiles[4] = {
        {"text", "text", Str::Text, 8, 28},
        {"image", "image", Str::Image, 163, 28},
        {"printer", "printer", Str::Printer, 8, 93},
        {"settings", "settings", Str::Settings, 163, 93},
    };
    for (const Tile& tile : tiles) {
        lv_obj_t* card = makeCard(screen_obj_);
        lv_obj_set_pos(card, tile.x, tile.y);
        lv_obj_set_size(card, 149, 58);
        addItem(card, tile.id);
        lv_obj_t* icon = makeIcon(card, tile.icon, 32, &styles().icon_accent);
        lv_obj_set_pos(icon, 14, 13);
        lv_obj_t* label = makeLabel(card, tr(tile.title), F14(), &styles().text);
        lv_obj_set_pos(label, 58, 20);
    }
    buildHint(tr(Str::HintHome));
}

void App::handleStartKey(const keypad::Event& event) {
    switch (event.key) {
        case keypad::Key::Up:
            moveFocusDir(0, -1);
            return;
        case keypad::Key::Down:
            moveFocusDir(0, 1);
            return;
        case keypad::Key::Left:
            moveFocusDir(-1, 0);
            return;
        case keypad::Key::Right:
            moveFocusDir(1, 0);
            return;
        case keypad::Key::Enter: {
            const std::string id = focusItemId();
            if (id == "text") {
                text_mode_ = TextMode::Edit;
                goTo(Screen::Text);
            } else if (id == "image") {
                goTo(Screen::Image);
            } else if (id == "printer") {
                if (!scan_started_once_) {
                    scan_started_once_ = true;
                    manager_.startScan(config_.autoscan);
                }
                goTo(Screen::Printer);
                pollManagerState();
            } else if (id == "settings") {
                committed_theme_ = static_cast<int>(config_.theme);
                goTo(Screen::Settings);
            }
            return;
        }
        default:
            return;
    }
}

// ---------------------------------------------------------------------------
// Printer screen
// ---------------------------------------------------------------------------

protocols::PrinterKind App::kindForDeviceId(const std::string& id) const {
    if (id.empty()) {
        return protocols::PrinterKind::None;
    }
    for (const PrinterDevice& device : manager_.devices()) {
        if (device.record.id == id) {
            return device.record.kind;
        }
    }
    return protocols::printerKindFromId(id);
}

protocols::PrinterKind App::connectedKindForPrint() const {
    if (!manager_.isConnected()) {
        return protocols::PrinterKind::None;
    }
    return kindForDeviceId(manager_.connectedId());
}

protocols::PrinterKind App::effectiveKind() const {
    if (manager_.isConnected()) {
        const protocols::PrinterKind kind = kindForDeviceId(manager_.connectedId());
        if (kind != protocols::PrinterKind::None) {
            return kind;
        }
    }
    const protocols::PrinterKind kind = kindForDeviceId(config_.last_printer);
    if (kind != protocols::PrinterKind::None) {
        return kind;
    }
    return protocols::PrinterKind::FicheroD11s;
}

std::string App::baseStateSignature() const {
    std::string sig;
    sig += std::to_string(manager_.scanGeneration());
    sig += manager_.isScanning() ? "|s1" : "|s0";
    sig += manager_.isConnecting() ? "|c1" : "|c0";
    sig += manager_.isConnected() ? "|n1" : "|n0";
    sig += "|" + manager_.connectedId();
    sig += "|" + manager_.connectingId();
    sig += "|" + std::to_string(manager_.connectedBattery());
    return sig;
}

void App::pollAutoScan() {
    static constexpr uint32_t kAutoScanIntervalMs = 1000;
    if (!config_.autoscan || manager_.isConnected() || manager_.isConnecting() || worker_.isRunning()) {
        return;
    }
    if (manager_.isScanning()) {
        return;
    }
    const uint32_t now = lv_tick_get();
    const unsigned generation = manager_.scanGeneration();
    if (generation != auto_scan_generation_) {
        auto_scan_generation_ = generation;
        next_auto_scan_ = now + kAutoScanIntervalMs;
        return;
    }
    if (static_cast<int32_t>(now - next_auto_scan_) >= 0) {
        manager_.startScan(true);
    }
}

void App::maybeAutoconnect() {
    if (!config_.autoconnect || auto_connect_suppressed_ || manager_.isConnected() || manager_.isConnecting() ||
        worker_.isRunning()) {
        return;
    }
    const unsigned generation = manager_.scanGeneration();
    if (generation == 0 || generation == auto_connect_generation_) {
        return;
    }
    auto_connect_generation_ = generation;
    for (const PrinterDevice& device : manager_.devices()) {
        if (device.record.demo || device.record.kind == protocols::PrinterKind::None) {
            continue;
        }
        logging::info("Auto-connect: " + device.record.name + " (" + device.record.id + ")");
        auto_connect_attempt_ = manager_.connectAsync(device.record.id);
        if (!auto_connect_attempt_) {
            auto_connect_attempt_ = false;
        }
        return;
    }
}

void App::pollManagerState() {
    const std::string sig = baseStateSignature();
    const bool pulse_now = manager_.isScanning() && screen_ == Screen::Printer && ((lv_tick_get() / 400) % 2 == 1);
    bool changed = false;
    bool pulse_changed = false;
    if (sig != state_sig_) {
        const bool prev_connected = last_connected_;
        const bool prev_connecting = last_connecting_;
        state_sig_ = sig;
        last_connected_ = manager_.isConnected();
        last_connecting_ = manager_.isConnecting();
        last_connecting_id_ = manager_.connectingId();
        const std::string cid = manager_.connectedId();
        if (last_connected_ && (!prev_connected || cid != last_connected_id_)) {
            last_connected_id_ = cid;
            auto_connect_attempt_ = false;
            if (!cid.empty()) {
                config_.last_printer = cid;
                saveConfig(config_path_, config_);
            }
            logging::info("Connected: " + manager_.connectedName() + " via " + manager_.connectedTransport());
        }
        if (!last_connected_) {
            last_connected_id_.clear();
        }
        if (prev_connecting && !last_connecting_ && !last_connected_) {
            const std::string err = manager_.lastError();
            logging::error("Connection failed: " + err);
            const std::string l = lower(err);
            const bool bt = l.find("bluetooth") != std::string::npos || l.find("bluez") != std::string::npos ||
                            l.find("dbus") != std::string::npos || l.find("system bus") != std::string::npos ||
                            l.find("not available") != std::string::npos || l.find("unavailable") != std::string::npos;
            showToast(tr(bt ? Str::BtUnavailable : Str::ConnectFailed));
        }
        changed = true;
    }
    if (pulse_now != scan_pulse_) {
        scan_pulse_ = pulse_now;
        pulse_changed = true;
    }
    if (changed && (screen_ == Screen::Start || screen_ == Screen::Printer || screen_ == Screen::Image)) {
        rebuild();
    } else if (pulse_changed && screen_ == Screen::Printer) {
        rebuild();
    }
}

void App::buildPrinter() {
    buildHeader(tr(Str::TitlePrinter));
    addStatusPill();

    const bool scanning = manager_.isScanning();
    lv_obj_t* scan = makeCard(screen_obj_);
    scan_chip_ = scan;
    lv_obj_set_pos(scan, 8, 23);
    lv_obj_set_size(scan, 118, 24);
    if (scanning && scan_pulse_) {
        lv_obj_add_style(scan, &styles().focus, 0);
    }
    addItem(scan, "scan");
    lv_obj_t* scan_icon = makeIcon(scan, "scan", 24, &styles().icon_accent);
    lv_obj_set_pos(scan_icon, 2, 0);
    lv_obj_t* scan_label = makeLabel(scan, scanning ? tr(Str::Scanning) : tr(Str::Scan), F12(), &styles().text);
    lv_obj_set_pos(scan_label, 30, 4);

    if (manager_.isConnected()) {
        lv_obj_t* disc = makeCard(screen_obj_);
        lv_obj_set_pos(disc, 132, 23);
        lv_obj_set_size(disc, 96, 24);
        addItem(disc, "disconnect");
        lv_obj_t* disc_icon = makeIcon(disc, "bluetooth", 24, &styles().icon_text);
        lv_obj_set_pos(disc_icon, 2, 0);
        lv_obj_t* disc_label = makeLabel(disc, tr(Str::Disconnect), F12(), &styles().text);
        lv_obj_set_pos(disc_label, 30, 4);
    }

    lv_obj_t* list = makeBox(screen_obj_);
    lv_obj_set_pos(list, 8, 51);
    lv_obj_set_size(list, 304, 102);
    lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(list, LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);

    const std::vector<PrinterDevice> devices = manager_.devices();
    const std::string connected_id = manager_.connectedId();
    const std::string connecting_id = manager_.connectingId();
    int row = 0;
    auto addDeviceCard = [&](const PrinterDevice& device) {
        lv_obj_t* card = makeCard(list);
        lv_obj_set_pos(card, 0, row * 38);
        lv_obj_set_size(card, 304, 34);
        const bool is_connected = manager_.isConnected() && device.record.id == connected_id;
        const bool is_connecting = manager_.isConnecting() && device.record.id == connecting_id;
        if (is_connecting) {
            lv_obj_add_style(card, &styles().focus, 0);
        }
        addItem(card, "dev:" + device.record.id);

        lv_obj_t* icon = makeIcon(card, "printer", 24, is_connected ? &styles().icon_accent : &styles().icon_text);
        lv_obj_set_pos(icon, 8, 5);
        lv_obj_t* name = makeLabel(card, device.record.name.c_str(), F12(), &styles().text);
        lv_obj_set_pos(name, 40, 3);
        lv_obj_set_size(name, 220, lv_font_get_line_height(F12()));
        lv_label_set_long_mode(name, LV_LABEL_LONG_MODE_DOTS);

        std::string desc = device.record.kind == protocols::PrinterKind::FicheroD11s ? tr(Str::PrinterD11sDesc)
                                                                                   : tr(Str::PrinterCatDesc);
        desc += "  ";
        desc += std::to_string(device.record.rssi);
        desc += " dBm";
        const int battery = device.battery >= 0 ? device.battery : device.record.battery;
        if (battery >= 0) {
            desc += "  ";
            desc += std::to_string(battery);
            desc += "%";
        }
        if (device.record.demo) {
            desc += "  ";
            desc += tr(Str::Demo);
        }
        lv_obj_t* desc_label = makeLabel(card, desc.c_str(), F11(), &styles().muted);
        lv_obj_set_pos(desc_label, 40, 18);
        lv_obj_set_size(desc_label, 224, lv_font_get_line_height(F11()));
        lv_label_set_long_mode(desc_label, LV_LABEL_LONG_MODE_DOTS);

        if (is_connected) {
            lv_obj_t* mark = makeIcon(card, "check", 24, &styles().icon_success);
            lv_obj_set_pos(mark, 272, 5);
        } else if (is_connecting) {
            lv_obj_t* mark = makeIcon(card, "refresh", 24, &styles().icon_accent);
            lv_obj_set_pos(mark, 272, 5);
        } else {
            lv_obj_t* mark = makeIcon(card, "signal", 24, &styles().icon_muted);
            lv_obj_set_pos(mark, 272, 5);
        }
        ++row;
    };

    for (const PrinterDevice& device : devices) {
        if (!device.record.demo) {
            addDeviceCard(device);
        }
    }

    lv_obj_t* diag = makeCard(list);
    lv_obj_set_pos(diag, 0, row * 38);
    lv_obj_set_size(diag, 304, 34);
    addItem(diag, "diag");
    lv_obj_t* diag_icon = makeIcon(diag, "diagnostics", 24, &styles().icon_accent);
    lv_obj_set_pos(diag_icon, 8, 5);
    lv_obj_t* diag_label = makeLabel(diag, tr(Str::Diagnostics), F12(), &styles().text);
    lv_obj_set_pos(diag_label, 40, 9);
    lv_obj_t* diag_next = makeIcon(diag, "next", 24, &styles().icon_muted);
    lv_obj_set_pos(diag_next, 272, 5);
    ++row;

    if (config_.show_demo) {
        for (const PrinterDevice& device : devices) {
            if (device.record.demo) {
                addDeviceCard(device);
            }
        }
    }

    buildHint(tr(Str::HintPrinter));
}

void App::handlePrinterKey(const keypad::Event& event) {
    switch (event.key) {
        case keypad::Key::Up:
            moveFocusDir(0, -1);
            return;
        case keypad::Key::Down:
            moveFocusDir(0, 1);
            return;
        case keypad::Key::Left:
            moveFocusDir(-1, 0);
            return;
        case keypad::Key::Right:
            moveFocusDir(1, 0);
            return;
        case keypad::Key::Esc:
            goTo(Screen::Start);
            return;
        case keypad::Key::Enter: {
            const std::string id = focusItemId();
            if (id == "scan") {
                if (!manager_.isScanning()) {
                    manager_.startScan(config_.autoscan);
                    pollManagerState();
                }
            } else if (id == "disconnect") {
                if (!worker_.isRunning() && manager_.isConnected()) {
                    auto_connect_suppressed_ = true;
                    auto_connect_attempt_ = false;
                    manager_.disconnect();
                    pollManagerState();
                }
            } else if (id == "diag") {
                goTo(Screen::Diagnostics);
            } else if (id.rfind("dev:", 0) == 0) {
                const std::string device_id = id.substr(4);
                for (const PrinterDevice& device : manager_.devices()) {
                    if (device.record.id == device_id) {
                        connectDevice(device);
                        return;
                    }
                }
            }
            return;
        }
        default:
            return;
    }
}

void App::connectDevice(const PrinterDevice& device) {
    if (manager_.isConnecting()) {
        return;
    }
    auto_connect_suppressed_ = false;
    auto_connect_attempt_ = false;
    if (manager_.isConnected()) {
        if (manager_.connectedId() == device.record.id) {
            goTo(Screen::Diagnostics);
            return;
        }
        if (worker_.isRunning()) {
            return;
        }
        manager_.disconnect();
    }
    manager_.connectAsync(device.record.id);
    pollManagerState();
}

// ---------------------------------------------------------------------------
// Text screen
// ---------------------------------------------------------------------------

LabelProfile App::currentLabelProfile() const {
    return makeLabelProfile(effectiveFichero(), config_.label_preset, config_.label_custom_mm, config_.label_portrait);
}

void App::buildText() {
    if (text_mode_ == TextMode::Edit) {
        buildTextEdit();
    } else {
        buildTextPreview();
    }
}

void App::buildTextEdit() {
    buildHeader(tr(Str::TitleText));

    lv_obj_t* paper = makeBox(screen_obj_);
    lv_obj_add_style(paper, &styles().paper, 0);
    lv_obj_set_pos(paper, 10, 22);
    lv_obj_set_size(paper, 300, 92);

    const Theme& t = theme();
    lv_obj_t* ta = lv_textarea_create(paper);
    lv_obj_remove_style_all(ta);
    lv_obj_set_pos(ta, 8, 6);
    lv_obj_set_size(ta, 284, 80);
    lv_obj_set_style_bg_opa(ta, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(ta, 0, 0);
    lv_obj_set_style_pad_all(ta, 0, 0);
    lv_obj_set_style_text_font(ta, F14(), 0);
    lv_obj_set_style_text_color(ta, col(t.ink), 0);
    lv_obj_set_style_text_color(ta, col(t.muted), LV_PART_TEXTAREA_PLACEHOLDER);
    lv_obj_set_style_bg_color(ta, col(t.accent), LV_PART_CURSOR);
    lv_obj_set_style_bg_opa(ta, LV_OPA_COVER, LV_PART_CURSOR);
    lv_obj_set_style_border_width(ta, 0, LV_PART_CURSOR);
    lv_obj_set_style_pad_all(ta, 0, LV_PART_CURSOR);
    lv_obj_set_style_radius(ta, 0, LV_PART_CURSOR);
    lv_obj_set_style_text_color(ta, col(t.ink), LV_PART_CURSOR);
    lv_obj_set_style_anim_duration(ta, 0, LV_PART_CURSOR);
    lv_textarea_set_placeholder_text(ta, tr(Str::TextPlaceholder));
    lv_textarea_set_text(ta, doc_.c_str());
    lv_textarea_set_cursor_pos(ta, LV_TEXTAREA_CURSOR_LAST);
    textarea_ = ta;

    lv_obj_t* bar = makeCard(screen_obj_);
    lv_obj_set_pos(bar, 10, 121);
    lv_obj_set_size(bar, 300, 26);

    lv_obj_t* edit_chip = makeBox(bar);
    lv_obj_add_style(edit_chip, &styles().chip_active, 0);
    lv_obj_set_pos(edit_chip, 3, 3);
    lv_obj_set_size(edit_chip, 78, 20);
    lv_obj_t* edit_label = makeLabel(edit_chip, tr(Str::Edit), F12(), &styles().text_on_active);
    lv_obj_center(edit_label);

    lv_obj_t* prev_chip = makeBox(bar);
    lv_obj_set_pos(prev_chip, 84, 3);
    lv_obj_set_size(prev_chip, 90, 20);
    lv_obj_t* prev_label = makeLabel(prev_chip, tr(Str::Preview), F12(), &styles().muted);
    lv_obj_center(prev_label);

    lv_obj_t* print_icon = makeIcon(bar, "printer", 24, &styles().icon_accent);
    lv_obj_set_pos(print_icon, 190, 1);
    lv_obj_t* print_key = makeLabel(bar, "Ctrl+P", F11(), &styles().muted);
    lv_obj_set_pos(print_key, 218, 6);

    buildHint(tr(Str::HintEditor));
}

void App::syncDocFromTextarea() {
    if (textarea_ != nullptr) {
        const char* text = lv_textarea_get_text(textarea_);
        doc_ = text != nullptr ? text : "";
    }
}

void App::refreshTextPreview() {
    const LabelProfile profile = currentLabelProfile();
    const TextStyle style{static_cast<FontId>(config_.text_font), config_.text_bold, config_.text_size,
                          static_cast<Align>(config_.text_align), config_.copies};
    TextRenderResult result = renderText(doc_, style, profile, platform::assetsRoot());
    text_pages_ = std::move(result.pages);
    text_missing_glyph_ = result.missing_glyph;
    has_text_preview_ = !text_pages_.empty();
    if (text_pages_.empty()) {
        text_page_ = 0;
    } else {
        text_page_ = clampInt(text_page_, 0, static_cast<int>(text_pages_.size()) - 1);
    }
}

void App::buildTextPreview() {
    refreshTextPreview();
    buildHeader(tr(Str::TitleText));
    page_label_ = makeLabel(screen_obj_, "", F11(), &styles().muted);
    lv_obj_set_size(page_label_, 80, lv_font_get_line_height(F11()));
    lv_obj_set_style_text_align(page_label_, LV_TEXT_ALIGN_RIGHT, 0);
    lv_obj_set_pos(page_label_, kW - 10 - 80, 5);
    glyph_warn_ = makeLabel(screen_obj_, "", F11(), &styles().text_error);
    lv_obj_align(glyph_warn_, LV_ALIGN_TOP_MID, 0, 5);

    if (has_text_preview_) {
        const bool rotate = effectiveFichero() && !config_.label_portrait;
        preview_.build(text_pages_[static_cast<size_t>(text_page_)], 296, 86, rotate, theme());
        preview_img_ = lv_image_create(screen_obj_);
        lv_image_set_src(preview_img_, &preview_.dsc);
        lv_obj_set_pos(preview_img_, 10 + (300 - preview_.width) / 2, 22 + (88 - preview_.height) / 2);
    } else {
        lv_obj_t* paper = makeBox(screen_obj_);
        lv_obj_add_style(paper, &styles().paper, 0);
        lv_obj_set_pos(paper, 10, 22);
        lv_obj_set_size(paper, 300, 88);
        lv_obj_t* empty = makeLabel(paper, tr(Str::PreviewEmpty), F12(), &styles().muted);
        lv_obj_center(empty);
    }

    struct OptDef {
        const char* id;
        const char* icon;
    };
    const OptDef defs[6] = {
        {"align", "align-left"}, {"font", "font"}, {"bold", "bold"},
        {"size", "size"},        {"copies", "copies"}, {"label", "label"},
    };
    text_bubbles_.assign(6, nullptr);
    text_icons_.assign(6, nullptr);
    for (int i = 0; i < 6; ++i) {
        const OptionCell cell = makeCell(screen_obj_, 8 + i * 51, 112, 48, 42, defs[i].icon, defs[i].id);
        text_bubbles_[static_cast<size_t>(i)] = cell.label;
        text_icons_[static_cast<size_t>(i)] = cell.icon;
    }
    buildHint("");
    updateTextBubbles();
    updatePageLabel();
    updateHint();
}

void App::updatePageLabel() {
    if (page_label_ == nullptr) {
        return;
    }
    if (text_pages_.empty()) {
        lv_label_set_text(page_label_, "");
        return;
    }
    const std::string text = formatStr("%s %d/%d", tr(Str::PrintUnitPage), text_page_ + 1,
                                       static_cast<int>(text_pages_.size()));
    lv_label_set_text(page_label_, text.c_str());
}

void App::showTextPage() {
    if (has_text_preview_ && preview_img_ != nullptr) {
        const bool rotate = effectiveFichero() && !config_.label_portrait;
        preview_.build(text_pages_[static_cast<size_t>(text_page_)], 296, 86, rotate, theme());
        lv_image_set_src(preview_img_, &preview_.dsc);
        lv_obj_set_pos(preview_img_, 10 + (300 - preview_.width) / 2, 22 + (88 - preview_.height) / 2);
    }
    updatePageLabel();
}

void App::updateTextBubbles() {
    if (text_bubbles_.size() < 6) {
        return;
    }
    static const Str kAlign[] = {Str::AlignLeft, Str::AlignCenter, Str::AlignRight};
    static const Str kFont[] = {Str::FontShortSans, Str::FontShortNarrow, Str::FontShortMono, Str::FontShortSerif};
    static const char* kSize[] = {"S", "M", "L"};
    setLabel(text_bubbles_[0], tr(kAlign[clampInt(config_.text_align, 0, 2)]));
    setLabel(text_bubbles_[1], tr(kFont[clampInt(config_.text_font, 0, 3)]));
    setLabel(text_bubbles_[2], config_.text_bold ? tr(Str::BoldShortOn) : tr(Str::BoldShortOff));
    setLabel(text_bubbles_[3], kSize[clampInt(config_.text_size, 0, 2)]);
    setLabel(text_bubbles_[4], formatStr("x%d", clampInt(config_.copies, 1, 9)));
    const int mm = config_.label_preset == 0 ? 30 : (config_.label_preset == 1 ? 50 : clampInt(config_.label_custom_mm, 20, 120));
    setLabel(text_bubbles_[5], formatStr("%d mm", mm));

    if (text_icons_.size() >= 6) {
        static const char* kAlignIcons[] = {"align-left", "align-center", "align-right"};
        lv_image_set_src(text_icons_[0], icon_lookup(kAlignIcons[clampInt(config_.text_align, 0, 2)], 24));
        lv_image_set_src(text_icons_[2], icon_lookup("bold", 24));
    }
    if (glyph_warn_ != nullptr) {
        lv_label_set_text(glyph_warn_, text_missing_glyph_ ? tr(Str::GlyphMissingShort) : "");
    }
}

void App::changeTextOption(int dir) {
    const std::string id = focusItemId();
    if (id == "align") {
        config_.text_align = ((config_.text_align + dir) % 3 + 3) % 3;
    } else if (id == "font") {
        config_.text_font = ((config_.text_font + dir) % 4 + 4) % 4;
    } else if (id == "bold") {
        config_.text_bold = !config_.text_bold;
    } else if (id == "size") {
        config_.text_size = clampInt(config_.text_size + dir, 0, 2);
    } else if (id == "copies") {
        config_.copies = clampInt(config_.copies + dir, 1, 9);
    } else if (id == "label") {
        config_.label_preset = ((config_.label_preset + (dir >= 0 ? 1 : -1)) % 3 + 3) % 3;
    } else {
        return;
    }
    saveConfig(config_path_, config_);
    refreshTextPreview();
    showTextPage();
    updateTextBubbles();
}

void App::adjustCustomMm(int steps) {
    config_.label_custom_mm = clampInt(config_.label_custom_mm + steps * 5, 20, 120);
    saveConfig(config_path_, config_);
    refreshTextPreview();
    showTextPage();
    updateTextBubbles();
}

void App::changeTextPage(int delta) {
    if (text_pages_.empty()) {
        return;
    }
    const int count = static_cast<int>(text_pages_.size());
    text_page_ = ((text_page_ + delta) % count + count) % count;
    showTextPage();
}

void App::handleTextKey(const keypad::Event& event) {
    if (text_mode_ == TextMode::Edit) {
        switch (event.key) {
            case keypad::Key::Char:
                if (textarea_ != nullptr && event.codepoint >= 32 && event.codepoint != 127) {
                    textareaAddCodepoint(textarea_, event.codepoint);
                }
                return;
            case keypad::Key::Enter:
                if (textarea_ != nullptr) {
                    lv_textarea_add_char(textarea_, '\n');
                }
                return;
            case keypad::Key::Backspace:
                if (textarea_ != nullptr) {
                    lv_textarea_delete_char(textarea_);
                }
                return;
            case keypad::Key::Left:
                if (textarea_ != nullptr) {
                    lv_textarea_cursor_left(textarea_);
                }
                return;
            case keypad::Key::Right:
                if (textarea_ != nullptr) {
                    lv_textarea_cursor_right(textarea_);
                }
                return;
            case keypad::Key::Up:
                if (textarea_ != nullptr) {
                    lv_textarea_cursor_up(textarea_);
                }
                return;
            case keypad::Key::Down:
                if (textarea_ != nullptr) {
                    lv_textarea_cursor_down(textarea_);
                }
                return;
            case keypad::Key::Tab:
                syncDocFromTextarea();
                slider_mode_ = false;
                text_mode_ = TextMode::Preview;
                focus_id_.clear();
                focus_ = -1;
                rebuild();
                return;
            case keypad::Key::Esc:
                syncDocFromTextarea();
                goTo(Screen::Start);
                return;
            case keypad::Key::Open:
                syncDocFromTextarea();
                openBrowser(BrowserFor::Text, Screen::Text);
                return;
            case keypad::Key::Save:
                syncDocFromTextarea();
                saveDocument();
                return;
            case keypad::Key::Print:
                syncDocFromTextarea();
                startPrint(PrintSource::Text);
                return;
            case keypad::Key::Palette:
                openPalette();
                return;
            default:
                return;
        }
    }

    switch (event.key) {
        case keypad::Key::Up:
            if (slider_mode_ && focusItemId() == "label") {
                adjustCustomMm(1);
            } else {
                changeTextOption(1);
            }
            return;
        case keypad::Key::Down:
            if (slider_mode_ && focusItemId() == "label") {
                adjustCustomMm(-1);
            } else {
                changeTextOption(-1);
            }
            return;
        case keypad::Key::Left:
            if (slider_mode_ && focusItemId() == "label") {
                adjustCustomMm(-1);
            } else if (slider_mode_) {
                slider_mode_ = false;
                updateHint();
            } else {
                moveFocusDir(-1, 0);
            }
            return;
        case keypad::Key::Right:
            if (slider_mode_ && focusItemId() == "label") {
                adjustCustomMm(1);
            } else if (slider_mode_) {
                slider_mode_ = false;
                updateHint();
            } else {
                moveFocusDir(1, 0);
            }
            return;
        case keypad::Key::Enter:
            if (slider_mode_) {
                slider_mode_ = false;
                updateHint();
            } else if (focusItemId() == "label" && config_.label_preset == 2) {
                slider_mode_ = true;
                updateHint();
            } else {
                changeTextOption(1);
            }
            return;
        case keypad::Key::Esc:
            if (slider_mode_) {
                slider_mode_ = false;
                updateHint();
            } else {
                text_mode_ = TextMode::Edit;
                focus_id_.clear();
                focus_ = -1;
                rebuild();
            }
            return;
        case keypad::Key::Tab:
            slider_mode_ = false;
            text_mode_ = TextMode::Edit;
            focus_id_.clear();
            focus_ = -1;
            rebuild();
            return;
        case keypad::Key::Print:
            startPrint(PrintSource::Text);
            return;
        case keypad::Key::Open:
            openBrowser(BrowserFor::Text, Screen::Text);
            return;
        case keypad::Key::Save:
            saveDocument();
            return;
        case keypad::Key::Char:
            if (event.codepoint == '[') {
                changeTextPage(-1);
            } else if (event.codepoint == ']') {
                changeTextPage(1);
            }
            return;
        default:
            return;
    }
}

// ---------------------------------------------------------------------------
// Image screen
// ---------------------------------------------------------------------------

ImageOptions App::currentImageOptions() const {
    ImageOptions opts;
    opts.fit = static_cast<FitMode>(clampInt(config_.image_fit, 0, 1));
    opts.rotate = config_.image_rotate;
    opts.brightness = clampInt(config_.image_brightness, -100, 100);
    opts.contrast = clampInt(config_.image_contrast, -100, 100);
    opts.threshold = clampInt(config_.image_threshold, 10, 90);
    opts.invert = config_.image_invert;
    opts.dither = static_cast<DitherAlgorithm>(clampInt(config_.image_dither, 0, 4));
    opts.fichero_landscape = !config_.label_portrait;
    return opts;
}

bool App::isImageSliderId(const std::string& id) {
    return id == "brightness" || id == "contrast" || id == "threshold";
}

void App::refreshImagePreview() {
    if (image_path_.empty() || !fileExists(image_path_)) {
        image_has_preview_ = false;
        image_error_.clear();
        return;
    }
    const bool fichero = effectiveFichero();
    const int length_px = labelLengthPixels(fichero, config_.label_preset, config_.label_custom_mm);
    ImageRenderResult result = renderImageFile(image_path_, fichero, length_px, currentImageOptions());
    if (result.ok) {
        image_page_ = std::move(result.page);
        image_has_preview_ = true;
        image_error_.clear();
    } else {
        image_has_preview_ = false;
        image_error_ = result.error;
    }
}

void App::buildImage() {
    refreshImagePreview();
    const std::string name = image_path_.empty() ? std::string(tr(Str::ImageMissing)) : platform::baseName(image_path_);
    image_name_label_ = buildHeader(tr(Str::TitleImage), name, 170);

    if (image_has_preview_) {
        const bool rotate = effectiveFichero() && !config_.label_portrait;
        preview_.build(image_page_, 296, 86, rotate, theme());
        preview_img_ = lv_image_create(screen_obj_);
        lv_image_set_src(preview_img_, &preview_.dsc);
        lv_obj_set_pos(preview_img_, 10 + (300 - preview_.width) / 2, 20 + (90 - preview_.height) / 2);
    } else {
        lv_obj_t* paper = makeBox(screen_obj_);
        lv_obj_add_style(paper, &styles().paper, 0);
        lv_obj_set_pos(paper, 10, 20);
        lv_obj_set_size(paper, 300, 90);
        const char* text = image_path_.empty() || image_error_.empty() ? tr(Str::ImageMissing) : tr(Str::ImageLoadFailed);
        lv_obj_t* msg = makeLabel(paper, text, F12(), &styles().text_ink);
        lv_obj_center(msg);
    }

    struct OptDef {
        const char* id;
        const char* icon;
    };
    const OptDef defs[8] = {
        {"open", "folder"},       {"fit", "fit"},         {"rotate", "rotate"},   {"brightness", "brightness"},
        {"contrast", "contrast"}, {"invert", "invert"},   {"threshold", "threshold"}, {"dither", "dither"},
    };
    image_bubbles_.assign(8, nullptr);
    image_icons_.assign(8, nullptr);
    for (int i = 0; i < 8; ++i) {
        const OptionCell cell = makeCell(screen_obj_, 5 + i * 39, 112, 37, 42, defs[i].icon, defs[i].id);
        image_bubbles_[static_cast<size_t>(i)] = cell.label;
        image_icons_[static_cast<size_t>(i)] = cell.icon;
    }
    buildHint("");
    updateImageBubbles();
    updateHint();
}

void App::updateImageBubbles() {
    if (image_bubbles_.size() < 8) {
        return;
    }
    setLabel(image_bubbles_[0], tr(Str::OpenShortLabel));
    setLabel(image_bubbles_[1], config_.image_fit == 0 ? tr(Str::FitShortContain) : tr(Str::FitShortCover));
    setLabel(image_bubbles_[2], formatStr("%d°", config_.image_rotate));
    const int bright = clampInt(config_.image_brightness, -100, 100);
    const int contrast = clampInt(config_.image_contrast, -100, 100);
    setLabel(image_bubbles_[3], bright == 0 ? "0" : formatStr("%+d", bright));
    setLabel(image_bubbles_[4], contrast == 0 ? "0" : formatStr("%+d", contrast));
    setLabel(image_bubbles_[5], config_.image_invert ? tr(Str::On) : tr(Str::Off));
    setLabel(image_bubbles_[6], formatStr("%d", clampInt(config_.image_threshold, 10, 90)));
    static const char* kDither[] = {"FS", "Atk", "Half"};
    const int dither = clampInt(config_.image_dither, 0, 4);
    if (dither == 3) {
        setLabel(image_bubbles_[7], tr(Str::DitherThreshShort));
    } else if (dither == 4) {
        setLabel(image_bubbles_[7], tr(Str::DitherNone));
    } else {
        setLabel(image_bubbles_[7], kDither[dither]);
    }
    if (image_icons_.size() >= 8) {
        lv_image_set_src(image_icons_[1], icon_lookup(config_.image_fit == 0 ? "fit" : "cover", 24));
    }
}

void App::refreshImageWidget() {
    if (!image_has_preview_ || preview_img_ == nullptr) {
        rebuild();
        return;
    }
    const bool rotate = effectiveFichero() && !config_.label_portrait;
    preview_.build(image_page_, 296, 86, rotate, theme());
    lv_image_set_src(preview_img_, &preview_.dsc);
    lv_obj_set_pos(preview_img_, 10 + (300 - preview_.width) / 2, 20 + (90 - preview_.height) / 2);
    updateImageBubbles();
    updateHint();
}

void App::changeImageOption(int dir) {
    const std::string id = focusItemId();
    bool handled = true;
    if (id == "fit") {
        config_.image_fit = config_.image_fit == 0 ? 1 : 0;
    } else if (id == "rotate") {
        const int turns = config_.image_rotate / 90;
        config_.image_rotate = (((turns + (dir >= 0 ? 1 : 3)) % 4 + 4) % 4) * 90;
    } else if (id == "brightness") {
        config_.image_brightness = clampInt(config_.image_brightness + dir * 10, -100, 100);
    } else if (id == "contrast") {
        config_.image_contrast = clampInt(config_.image_contrast + dir * 10, -100, 100);
    } else if (id == "invert") {
        config_.image_invert = !config_.image_invert;
    } else if (id == "threshold") {
        config_.image_threshold = clampInt(config_.image_threshold + dir * 5, 10, 90);
    } else if (id == "dither") {
        config_.image_dither = ((config_.image_dither + dir) % 5 + 5) % 5;
    } else {
        handled = false;
    }
    if (!handled) {
        return;
    }
    saveConfig(config_path_, config_);
    refreshImagePreview();
    refreshImageWidget();
}

void App::handleImageKey(const keypad::Event& event) {
    switch (event.key) {
        case keypad::Key::Left:
            if (slider_mode_) {
                changeImageOption(-1);
            } else {
                moveFocusDir(-1, 0);
            }
            return;
        case keypad::Key::Right:
            if (slider_mode_) {
                changeImageOption(1);
            } else {
                moveFocusDir(1, 0);
            }
            return;
        case keypad::Key::Up:
            changeImageOption(1);
            return;
        case keypad::Key::Down:
            changeImageOption(-1);
            return;
        case keypad::Key::Enter:
            if (slider_mode_) {
                slider_mode_ = false;
                updateHint();
            } else if (focusItemId() == "open") {
                openBrowser(BrowserFor::Image, Screen::Image);
            } else if (isImageSliderId(focusItemId())) {
                slider_mode_ = true;
                updateHint();
            } else {
                changeImageOption(1);
            }
            return;
        case keypad::Key::Esc:
            if (slider_mode_) {
                slider_mode_ = false;
                updateHint();
            } else {
                goTo(Screen::Start);
            }
            return;
        case keypad::Key::Print:
            startPrint(PrintSource::Image);
            return;
        case keypad::Key::Open:
            openBrowser(BrowserFor::Image, Screen::Image);
            return;
        default:
            return;
    }
}

// ---------------------------------------------------------------------------
// Settings screen
// ---------------------------------------------------------------------------

std::string App::settingValue(const std::string& id) const {
    if (id == "language") {
        return tr(config_.language == Language::Pl ? Str::LangPolish : Str::LangEnglish);
    }
    if (id == "printer") {
        if (config_.last_printer.empty()) {
            return tr(Str::NoneValue);
        }
        for (const PrinterDevice& device : manager_.devices()) {
            if (device.record.id == config_.last_printer) {
                return device.record.name;
            }
        }
        return config_.last_printer;
    }
    if (id == "paper") {
        static const Str kPaper[] = {Str::PaperGap, Str::PaperMark, Str::PaperContinuous};
        return tr(kPaper[clampInt(config_.paper_type, 0, 2)]);
    }
    if (id == "orientation") {
        return config_.label_portrait ? tr(Str::OrientShort) : tr(Str::OrientLong);
    }
    if (id == "density") {
        static const Str kDensity[] = {Str::DensityLight, Str::DensityNormal, Str::DensityDark};
        return tr(kDensity[clampInt(config_.density, 0, 2)]);
    }
    if (id == "autoscan") {
        return tr(config_.autoscan ? Str::On : Str::Off);
    }
    if (id == "autoconnect") {
        return tr(config_.autoconnect ? Str::On : Str::Off);
    }
    if (id == "show_demo") {
        return tr(config_.show_demo ? Str::On : Str::Off);
    }
    return {};
}

void App::buildSettings() {
    buildHeader(tr(Str::TitleSettings), APP_VERSION);
    struct RowDef {
        const char* id;
        const char* icon;
        Str label;
    };
    const RowDef defs[9] = {
        {"theme", "theme", Str::Theme},
        {"language", "language", Str::Language},
        {"printer", "printer", Str::DefaultPrinter},
        {"paper", "roll", Str::DefaultPaper},
        {"orientation", "rotate", Str::Orientation},
        {"density", "contrast", Str::Density},
        {"autoscan", "scan", Str::Autoscan},
        {"autoconnect", "bluetooth", Str::Autoconnect},
        {"show_demo", "eye", Str::ShowDemo},
    };
    constexpr int kRowCount = 9;
    constexpr int kRowStep = 17;
    constexpr int kRowHeight = 16;
    lv_obj_t* list = makeBox(screen_obj_);
    lv_obj_set_pos(list, 8, 18);
    lv_obj_set_size(list, 304, 136);
    lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(list, LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);
    settings_values_.assign(kRowCount, nullptr);
    for (int i = 0; i < kRowCount; ++i) {
        lv_obj_t* row = makeCard(list);
        lv_obj_set_pos(row, 0, i * kRowStep);
        lv_obj_set_size(row, 304, kRowHeight);
        addItem(row, defs[i].id);
        lv_obj_t* icon = makeIcon(row, defs[i].icon, 24, &styles().icon_accent);
        lv_image_set_scale(icon, 170);
        lv_obj_set_pos(icon, 4, -4);
        lv_obj_t* label = makeLabel(row, tr(defs[i].label), F12(), &styles().text);
        lv_obj_set_pos(label, 34, 0);
        lv_obj_set_size(label, 116, lv_font_get_line_height(F12()));
        lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);

        if (std::strcmp(defs[i].id, "theme") == 0) {
            for (int t = 0; t < 3; ++t) {
                const Theme& tt = getTheme(t);
                const bool selected = static_cast<int>(config_.theme) == t;
                lv_obj_t* mini = makeBox(row);
                lv_obj_set_pos(mini, 166 + t * 45, 0);
                lv_obj_set_size(mini, 42, 17);
                lv_obj_set_style_bg_opa(mini, LV_OPA_COVER, 0);
                lv_obj_set_style_bg_color(mini, col(tt.bg), 0);
                lv_obj_set_style_radius(mini, 4, 0);
                lv_obj_set_style_border_width(mini, selected ? 2 : 1, 0);
                lv_obj_set_style_border_color(mini, col(selected ? theme().accent : (tt.border_width > 0 ? tt.border : tt.surface_active)), 0);
                lv_obj_set_style_border_opa(mini, LV_OPA_COVER, 0);
                lv_obj_t* s = makeBox(mini);
                lv_obj_set_pos(s, 3, 2);
                lv_obj_set_size(s, 15, 12);
                lv_obj_set_style_bg_opa(s, LV_OPA_COVER, 0);
                lv_obj_set_style_bg_color(s, col(tt.surface), 0);
                lv_obj_set_style_radius(s, 2, 0);
                lv_obj_t* a = makeBox(mini);
                lv_obj_set_pos(a, 21, 3);
                lv_obj_set_size(a, 12, 4);
                lv_obj_set_style_bg_opa(a, LV_OPA_COVER, 0);
                lv_obj_set_style_bg_color(a, col(tt.accent), 0);
                lv_obj_set_style_radius(a, 1, 0);
                lv_obj_t* l = makeBox(mini);
                lv_obj_set_pos(l, 21, 9);
                lv_obj_set_size(l, 16, 3);
                lv_obj_set_style_bg_opa(l, LV_OPA_COVER, 0);
                lv_obj_set_style_bg_color(l, col(tt.muted), 0);
                lv_obj_set_style_radius(l, 1, 0);
            }
        } else {
            lv_obj_t* value = makeLabel(row, settingValue(defs[i].id).c_str(), F12(), &styles().muted);
            lv_obj_set_size(value, 148, lv_font_get_line_height(F12()));
            lv_label_set_long_mode(value, LV_LABEL_LONG_MODE_DOTS);
            lv_obj_set_style_text_align(value, LV_TEXT_ALIGN_RIGHT, 0);
            lv_obj_set_pos(value, 150, 1);
            settings_values_[static_cast<size_t>(i)] = value;
        }
    }
    buildHint(tr(Str::HintSettings));
}

void App::moveSettingsFocus(int dy) {
    const int target = findFocusInDir(0, dy);
    if (target < 0 || target == focus_) {
        return;
    }
    if (focusItemId() == "theme" && static_cast<int>(config_.theme) != committed_theme_) {
        config_.theme = static_cast<ThemeId>(committed_theme_);
        applyTheme();
        focus_id_ = items_[static_cast<size_t>(target)].id;
        rebuild();
        return;
    }
    setFocus(target);
}

void App::changeSetting(int dir) {
    const std::string id = focusItemId();
    if (id == "theme") {
        config_.theme = static_cast<ThemeId>(((static_cast<int>(config_.theme) + dir) % 3 + 3) % 3);
        applyTheme();
        rebuild();
        return;
    }
    if (id == "language") {
        config_.language = config_.language == Language::Pl ? Language::En : Language::Pl;
        applyLanguage();
        saveConfig(config_path_, config_);
        rebuild();
        return;
    }
    if (id == "printer") {
        std::vector<std::string> ids;
        ids.push_back("");
        for (const PrinterDevice& device : manager_.devices()) {
            if (!device.record.demo || config_.show_demo) {
                ids.push_back(device.record.id);
            }
        }
        int cur = 0;
        for (size_t i = 0; i < ids.size(); ++i) {
            if (ids[i] == config_.last_printer) {
                cur = static_cast<int>(i);
                break;
            }
        }
        const int count = static_cast<int>(ids.size());
        const int next = ((cur + dir) % count + count) % count;
        config_.last_printer = ids[static_cast<size_t>(next)];
        saveConfig(config_path_, config_);
        rebuild();
        return;
    }
    if (id == "paper") {
        config_.paper_type = ((config_.paper_type + dir) % 3 + 3) % 3;
        saveConfig(config_path_, config_);
        rebuild();
        return;
    }
    if (id == "orientation") {
        config_.label_portrait = !config_.label_portrait;
        saveConfig(config_path_, config_);
        rebuild();
        return;
    }
    if (id == "density") {
        config_.density = ((config_.density + dir) % 3 + 3) % 3;
        saveConfig(config_path_, config_);
        rebuild();
        return;
    }
    if (id == "show_demo") {
        config_.show_demo = !config_.show_demo;
        saveConfig(config_path_, config_);
        rebuild();
        return;
    }
    if (id == "autoscan") {
        config_.autoscan = !config_.autoscan;
        saveConfig(config_path_, config_);
        if (config_.autoscan) {
            auto_scan_generation_ = manager_.scanGeneration();
            next_auto_scan_ = lv_tick_get();
        } else if (!manager_.isScanning()) {
            manager_.stopDiscovery();
        }
        rebuild();
        return;
    }
    if (id == "autoconnect") {
        config_.autoconnect = !config_.autoconnect;
        saveConfig(config_path_, config_);
        if (config_.autoconnect) {
            auto_connect_suppressed_ = false;
            auto_connect_attempt_ = false;
            auto_connect_generation_ = 0;
            if (!manager_.isConnected() && !manager_.isConnecting()) {
                maybeAutoconnect();
                if (!manager_.isConnected() && !manager_.isConnecting() && !manager_.isScanning()) {
                    scan_started_once_ = true;
                    manager_.startScan(config_.autoscan);
                }
            }
        }
        rebuild();
        return;
    }
}

void App::handleSettingsKey(const keypad::Event& event) {
    switch (event.key) {
        case keypad::Key::Up:
            moveSettingsFocus(-1);
            return;
        case keypad::Key::Down:
            moveSettingsFocus(1);
            return;
        case keypad::Key::Left:
            changeSetting(-1);
            return;
        case keypad::Key::Right:
            changeSetting(1);
            return;
        case keypad::Key::Enter:
            if (focusItemId() == "theme") {
                committed_theme_ = static_cast<int>(config_.theme);
                saveConfig(config_path_, config_);
                showToast(tr(Str::Saved));
            } else {
                changeSetting(1);
            }
            return;
        case keypad::Key::Esc:
            if (focusItemId() == "theme" && static_cast<int>(config_.theme) != committed_theme_) {
                config_.theme = static_cast<ThemeId>(committed_theme_);
                applyTheme();
                rebuild();
                return;
            }
            goTo(Screen::Start);
            return;
        default:
            return;
    }
}

// ---------------------------------------------------------------------------
// Diagnostics screen
// ---------------------------------------------------------------------------

void App::buildDiagnostics() {
    buildHeader(tr(Str::Diagnostics), manager_.isConnected() ? manager_.connectedName() : "", 150);
    lv_obj_t* info = makeCard(screen_obj_);
    lv_obj_set_pos(info, 8, 22);
    lv_obj_set_size(info, 304, 68);

    std::string state = tr(Str::NotConnected);
    if (manager_.isConnected()) {
        state = tr(Str::Connected);
    } else if (manager_.isConnecting()) {
        state = tr(Str::Connecting);
    }
    std::string transport = "\xE2\x80\x94";
    std::string protocol = "\xE2\x80\x94";
    std::string battery = "\xE2\x80\x94";
    if (manager_.isConnected()) {
        transport = manager_.connectedTransport();
        const protocols::PrinterKind kind = kindForDeviceId(manager_.connectedId());
        if (kind == protocols::PrinterKind::FicheroD11s) {
            protocol = "Fichero D11S";
        } else if (kind == protocols::PrinterKind::Cat) {
            protocol = "Cat";
        }
        const int level = manager_.connectedBattery();
        if (level >= 0) {
            battery = std::to_string(level) + "%";
        }
    }
    std::string bluetooth = "\xE2\x80\x94";
    if (manager_.scanGeneration() > 0) {
        const std::string scan_error = manager_.lastScanError();
        bluetooth = scan_error.empty() ? "OK" : scan_error;
    }
    const std::string labels[5] = {tr(Str::Connection), tr(Str::Transport), tr(Str::Protocol), tr(Str::Battery),
                                   tr(Str::Bluetooth)};
    const std::string values[5] = {state, transport, protocol, battery, bluetooth};
    for (int i = 0; i < 5; ++i) {
        lv_obj_t* label = makeLabel(info, labels[i].c_str(), F11(), &styles().muted);
        lv_obj_set_pos(label, 10, 2 + i * 13);
        lv_obj_t* value = makeLabel(info, values[i].c_str(), F12(), &styles().text);
        lv_obj_set_pos(value, 96, 1 + i * 13);
        lv_obj_set_size(value, 198, lv_font_get_line_height(F12()));
        lv_label_set_long_mode(value, LV_LABEL_LONG_MODE_DOTS);
    }

    lv_obj_t* log_card = makeCard(screen_obj_);
    lv_obj_set_pos(log_card, 8, 94);
    lv_obj_set_size(log_card, 304, 58);
    addItem(log_card, "log");
    lv_obj_t* log_title = makeLabel(log_card, tr(Str::Log), F11(), &styles().muted);
    lv_obj_set_pos(log_title, 10, 3);
    const std::vector<std::string> lines = logging::tailLines(3);
    if (lines.empty()) {
        lv_obj_t* empty = makeLabel(log_card, tr(Str::NoEntries), F11(), &styles().muted);
        lv_obj_set_pos(empty, 10, 18);
    } else {
        for (size_t i = 0; i < lines.size() && i < 3; ++i) {
            lv_obj_t* line = makeLabel(log_card, lines[i].c_str(), F11(), &styles().text);
            lv_obj_set_pos(line, 10, 16 + static_cast<int>(i) * 13);
            lv_obj_set_size(line, 284, lv_font_get_line_height(F11()));
            lv_label_set_long_mode(line, LV_LABEL_LONG_MODE_DOTS);
        }
    }
    buildHint(tr(Str::HintDiagnostics));
}

void App::saveLogToSd() {
    const std::vector<std::string> mounts = platform::sdMounts();
    if (mounts.empty()) {
        showToast(tr(Str::NoSd));
        return;
    }
    const std::string source = logging::path();
    std::string data;
    if (source.empty() || !platform::readFileBytes(source, data)) {
        showToast(tr(Str::SaveFailed));
        return;
    }
    const std::string dest = platform::joinPath(mounts.front(), "thermoprint.log");
    std::ofstream out(dest, std::ios::binary);
    if (out) {
        out.write(data.data(), static_cast<std::streamsize>(data.size()));
        out.close();
    }
    if (!out) {
        logging::error("Cannot write log copy to " + dest);
        showToast(tr(Str::SaveFailed));
        return;
    }
    logging::info("Log copied to " + dest);
    showToast(tr(Str::LogSaved));
    rebuild();
}

void App::handleDiagnosticsKey(const keypad::Event& event) {
    switch (event.key) {
        case keypad::Key::Enter:
            saveLogToSd();
            return;
        case keypad::Key::Esc:
            goTo(Screen::Printer);
            return;
        default:
            return;
    }
}

// ---------------------------------------------------------------------------
// File browser
// ---------------------------------------------------------------------------

void App::openBrowser(BrowserFor target, Screen returnScreen) {
    browser_for_ = target;
    browser_return_ = returnScreen;
    std::string start = config_.browser_dir;
    if (!isDirectory(start)) {
        start = platform::defaultDataDir();
    }
    cur_dir_ = start;
    focus_id_.clear();
    focus_ = -1;
    screen_ = Screen::Browser;
    rebuild();
}

void App::prepareBrowserEntries() {
    entries_.clear();
    entries_.push_back(BrowserEntry{tr(Str::SdCard), "", BK_SD, true});
    entries_.push_back(BrowserEntry{tr(Str::HomeDir), platform::homeDir(), BK_HOME, true});
    entries_.push_back(BrowserEntry{tr(Str::Samples), samplesDir(), BK_SAMPLES, true});
    if (!config_.browser_dir.empty() && config_.browser_dir != cur_dir_ && isDirectory(config_.browser_dir)) {
        entries_.push_back(BrowserEntry{tr(Str::RecentDir), config_.browser_dir, BK_RECENT, true});
    }
    if (!cur_dir_.empty() && cur_dir_ != "/") {
        entries_.push_back(BrowserEntry{tr(Str::ParentDir), platform::parentPath(cur_dir_), BK_PARENT, true});
    }
    const std::vector<std::string> dirs = platform::listDir(cur_dir_, true, {});
    for (const std::string& name : dirs) {
        entries_.push_back(BrowserEntry{name, platform::joinPath(cur_dir_, name), BK_DIR, true});
    }
    const std::vector<std::string> exts = browser_for_ == BrowserFor::Text
                                              ? std::vector<std::string>{"txt", "text", "md", "csv", "log", "ini"}
                                              : std::vector<std::string>{"png", "jpg", "jpeg", "bmp"};
    const std::vector<std::string> files = platform::listDir(cur_dir_, false, exts);
    for (const std::string& name : files) {
        entries_.push_back(BrowserEntry{name, platform::joinPath(cur_dir_, name), BK_FILE, false});
    }
}

void App::buildBrowser() {
    prepareBrowserEntries();
    const std::string title = tr(browser_for_ == BrowserFor::Text ? Str::PickTextFile : Str::PickImageFile);
    const std::string dir_name = cur_dir_.empty() || cur_dir_ == "/" ? std::string("/") : platform::baseName(cur_dir_);
    buildHeader(title, dir_name, 130);

    lv_obj_t* list = makeBox(screen_obj_);
    lv_obj_set_pos(list, 8, 21);
    lv_obj_set_size(list, 304, 131);
    lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(list, LV_OBJ_FLAG_SCROLL_ELASTIC);
    lv_obj_set_scroll_dir(list, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);

    for (size_t i = 0; i < entries_.size(); ++i) {
        const BrowserEntry& entry = entries_[i];
        lv_obj_t* row = makeCard(list);
        lv_obj_set_pos(row, 0, static_cast<int>(i) * 26);
        lv_obj_set_size(row, 304, 24);
        addItem(row, "row");
        const char* icon_name = entry.directory ? "folder" : "file";
        lv_obj_t* icon = makeIcon(row, icon_name, 24, entry.directory ? &styles().icon_accent : &styles().icon_text);
        lv_obj_set_pos(icon, 8, 0);
        lv_obj_t* label = makeLabel(row, entry.label.c_str(), F12(), &styles().text);
        lv_obj_set_pos(label, 40, 4);
        lv_obj_set_size(label, 252, lv_font_get_line_height(F12()));
        lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
    }
    const bool only_specials = entries_.size() <= 5;
    if (only_specials) {
        lv_obj_t* empty = makeLabel(list, tr(Str::EmptyFolder), F11(), &styles().muted);
        lv_obj_set_pos(empty, 0, static_cast<int>(entries_.size()) * 26 + 6);
        lv_obj_set_size(empty, 304, lv_font_get_line_height(F11()));
        lv_obj_set_style_text_align(empty, LV_TEXT_ALIGN_CENTER, 0);
    }
    buildHint(tr(Str::HintBrowse));
}

void App::changeBrowserDir(const std::string& path) {
    if (!isDirectory(path)) {
        return;
    }
    cur_dir_ = path;
    config_.browser_dir = cur_dir_;
    saveConfig(config_path_, config_);
    focus_id_.clear();
    focus_ = -1;
    rebuild();
}

void App::selectBrowserFile(const std::string& path) {
    if (browser_for_ == BrowserFor::Text) {
        std::string content;
        std::string error;
        if (!loadTextFile(path, content, error)) {
            logging::error("Cannot load text file " + path + ": " + error);
            showToast(tr(Str::TextLoadFailed));
            return;
        }
        doc_ = content;
        text_mode_ = TextMode::Edit;
        has_text_preview_ = false;
        config_.browser_dir = cur_dir_;
        saveConfig(config_path_, config_);
        logging::info("Opened text file " + path);
        goTo(Screen::Text);
    } else {
        image_path_ = path;
        config_.browser_dir = cur_dir_;
        saveConfig(config_path_, config_);
        logging::info("Opened image " + path);
        goTo(Screen::Image);
    }
}

void App::activateBrowserEntry(size_t index) {
    if (index >= entries_.size()) {
        return;
    }
    const BrowserEntry entry = entries_[index];
    switch (entry.kind) {
        case BK_SD: {
            const std::vector<std::string> mounts = platform::sdMounts();
            if (mounts.empty()) {
                showToast(tr(Str::NoSd));
            } else {
                changeBrowserDir(mounts.front());
            }
            return;
        }
        case BK_HOME:
            changeBrowserDir(platform::homeDir());
            return;
        case BK_SAMPLES:
            changeBrowserDir(samplesDir());
            return;
        case BK_RECENT:
        case BK_PARENT:
        case BK_DIR:
            changeBrowserDir(entry.path);
            return;
        case BK_FILE:
            selectBrowserFile(entry.path);
            return;
        default:
            return;
    }
}

void App::handleBrowserKey(const keypad::Event& event) {
    switch (event.key) {
        case keypad::Key::Up:
            moveFocusDir(0, -1);
            return;
        case keypad::Key::Down:
            moveFocusDir(0, 1);
            return;
        case keypad::Key::Enter:
            if (focus_ >= 0 && focus_ < static_cast<int>(entries_.size())) {
                activateBrowserEntry(static_cast<size_t>(focus_));
            }
            return;
        case keypad::Key::Esc:
            focus_id_.clear();
            focus_ = -1;
            screen_ = browser_return_;
            if (screen_ == Screen::Text) {
                text_mode_ = TextMode::Edit;
            }
            rebuild();
            return;
        default:
            return;
    }
}

void App::saveDocument() {
    syncDocFromTextarea();
    const std::string dir = platform::pickWritableDir("");
    const std::string path = platform::joinPath(dir, "thermoprint.txt");
    std::string error;
    if (saveTextFile(path, doc_, error)) {
        logging::info("Saved text to " + path);
        showToast(tr(Str::Saved));
    } else {
        logging::error("Cannot save text to " + path + ": " + error);
        showToast(tr(Str::SaveFailed));
    }
}

// ---------------------------------------------------------------------------
// Print screen
// ---------------------------------------------------------------------------

Str App::mapPrintError(const std::string& error) {
    const std::string l = lower(error);
    if (l.find("printer not connected") != std::string::npos) {
        return Str::PrintErrNoPrinter;
    }
    if (l.find("disconnect") != std::string::npos) {
        return Str::PrintErrDisconnected;
    }
    if (l.find("timeout") != std::string::npos || l.find("no response") != std::string::npos) {
        return Str::PrintErrTimeout;
    }
    if (l.find("render") != std::string::npos || l.find("empty document") != std::string::npos) {
        return Str::PrintErrRender;
    }
    if (l.find("write") != std::string::npos) {
        return Str::PrintErrWrite;
    }
    return Str::PrintErrGeneric;
}

void App::startPrint(PrintSource source) {
    if (worker_.isRunning()) {
        return;
    }
    if (source == PrintSource::Text) {
        syncDocFromTextarea();
        text_mode_ = TextMode::Preview;
    }
    print_source_ = source;
    print_error_choice_ = 0;
    print_return_ = source == PrintSource::Text ? Screen::Text : Screen::Image;
    const protocols::PrinterKind kind = connectedKindForPrint();
    ITransport* transport = manager_.transport();
    if (kind == protocols::PrinterKind::None || transport == nullptr || !manager_.isConnected()) {
        print_error_ = "printer not connected";
        logging::warn("Print requested without a connected printer");
        print_phase_ = PrintPhase::Error;
        goTo(Screen::Print);
        return;
    }

    RenderCallback render;
    int copies = 1;
    const int density = config_.density;
    const int paper_type = config_.paper_type;
    if (source == PrintSource::Text) {
        copies = std::max(1, config_.copies);
        const std::string text = doc_;
        const TextStyle style{static_cast<FontId>(config_.text_font), config_.text_bold, config_.text_size,
                              static_cast<Align>(config_.text_align), config_.copies};
        const LabelProfile profile =
            makeLabelProfile(kind == protocols::PrinterKind::FicheroD11s, config_.label_preset, config_.label_custom_mm,
                             config_.label_portrait);
        const std::string assets = platform::assetsRoot();
        render = [text, style, profile, assets](std::vector<MonoBitmap>& pages, std::string& error) {
            TextRenderResult result = renderText(text, style, profile, assets);
            if (result.pages.empty()) {
                error = "empty document";
                return false;
            }
            pages = std::move(result.pages);
            return true;
        };
    } else {
        copies = 1;
        const std::string path = image_path_;
        const bool fichero = kind == protocols::PrinterKind::FicheroD11s;
        const int length_px = labelLengthPixels(fichero, config_.label_preset, config_.label_custom_mm);
        const ImageOptions opts = currentImageOptions();
        render = [path, fichero, length_px, opts](std::vector<MonoBitmap>& pages, std::string& error) {
            ImageRenderResult result = renderImageFile(path, fichero, length_px, opts);
            if (!result.ok) {
                error = result.error.empty() ? "image render failed" : result.error;
                return false;
            }
            pages.push_back(std::move(result.page));
            return true;
        };
    }

    std::string error;
    if (!worker_.startRendered(transport, kind, render, copies, density, paper_type, error)) {
        print_error_ = error;
        logging::error("Cannot start print: " + error);
        print_phase_ = PrintPhase::Error;
        goTo(Screen::Print);
        return;
    }
    logging::info(std::string("Print started: ") + (source == PrintSource::Text ? "text" : "image"));
    print_phase_ = PrintPhase::Printing;
    last_print_percent_ = -1;
    last_print_page_ = -1;
    last_print_pages_ = -1;
    goTo(Screen::Print);
}

void App::buildPrint() {
    if (print_phase_ == PrintPhase::Printing || print_phase_ == PrintPhase::Success) {
        lv_obj_t* title = makeLabel(screen_obj_, tr(Str::PrintTitle), F14(), &styles().text);
        lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 5);

        lv_obj_t* arc = lv_arc_create(screen_obj_);
        lv_obj_remove_style_all(arc);
        lv_obj_add_style(arc, &styles().arc_track, LV_PART_MAIN);
        lv_obj_add_style(arc, &styles().arc_indicator, LV_PART_INDICATOR);
        lv_obj_set_pos(arc, 117, 24);
        lv_obj_set_size(arc, 86, 86);
        lv_arc_set_bg_angles(arc, 135, 45);
        lv_arc_set_range(arc, 0, 100);
        lv_arc_set_value(arc, print_phase_ == PrintPhase::Success ? 100 : 0);
        lv_obj_remove_flag(arc, LV_OBJ_FLAG_CLICKABLE);
        print_arc_ = arc;

        if (print_phase_ == PrintPhase::Success) {
            lv_obj_t* check = makeIcon(screen_obj_, "check", 32, &styles().icon_success);
            lv_obj_align(check, LV_ALIGN_TOP_MID, 0, 45);
            lv_obj_t* done = makeLabel(screen_obj_, tr(Str::PrintDone), F18(), &styles().text_success);
            lv_obj_align(done, LV_ALIGN_TOP_MID, 0, 116);
        } else {
            lv_obj_t* icon = makeIcon(screen_obj_, "printer", 24, &styles().icon_text);
            lv_obj_align(icon, LV_ALIGN_TOP_MID, 0, 41);
            print_percent_ = makeLabel(screen_obj_, "0%", F18(), &styles().text);
            lv_obj_align(print_percent_, LV_ALIGN_TOP_MID, 0, 65);
            print_counter_ = makeLabel(screen_obj_, "", F12(), &styles().text);
            lv_obj_align(print_counter_, LV_ALIGN_TOP_MID, 0, 116);
            lv_obj_t* name = makeLabel(screen_obj_, manager_.connectedName().c_str(), F11(), &styles().muted);
            lv_obj_align(name, LV_ALIGN_TOP_MID, 0, 134);
            buildHint(tr(Str::HintPrinting));
            updatePrintProgress(true);
        }
        return;
    }

    lv_obj_t* card = makeCard(screen_obj_);
    lv_obj_set_pos(card, 16, 22);
    lv_obj_set_size(card, 288, 116);
    lv_obj_t* alert = makeIcon(card, "alert", 32, &styles().icon_error);
    lv_obj_set_pos(alert, 12, 10);
    lv_obj_t* title = makeLabel(card, tr(Str::PrintErrorTitle), F14(), &styles().text);
    lv_obj_set_pos(title, 52, 10);
    const bool no_printer = mapPrintError(print_error_) == Str::PrintErrNoPrinter;
    std::string message = tr(mapPrintError(print_error_));
    if (no_printer) {
        message += std::string(" \xE2\x80\x94 ") + tr(Str::NoPrinterHint);
    }
    lv_obj_t* msg = makeLabel(card, message.c_str(), F12(), &styles().muted);
    lv_obj_set_pos(msg, 52, 31);
    lv_obj_set_size(msg, 222, 42);
    lv_label_set_long_mode(msg, LV_LABEL_LONG_MODE_WRAP);

    const char* texts[2] = {tr(Str::Retry), tr(Str::Back)};
    for (int i = 0; i < 2; ++i) {
        lv_obj_t* btn = makeBox(card);
        lv_obj_set_pos(btn, 42 + i * 102, 80);
        lv_obj_set_size(btn, 102, 26);
        if (i == print_error_choice_) {
            lv_obj_add_style(btn, &styles().chip_active, 0);
        } else {
            lv_obj_add_style(btn, &styles().chip, 0);
        }
        lv_obj_t* label = makeLabel(btn, texts[i], F12(), i == print_error_choice_ ? &styles().text_on_active : &styles().text);
        lv_obj_center(label);
    }
    buildHint(tr(Str::HintPrintError));
}

void App::updatePrintProgress(bool force) {
    if (print_arc_ == nullptr || print_phase_ != PrintPhase::Printing) {
        return;
    }
    const int percent = clampInt(worker_.percent(), 0, 100);
    if (force || percent != last_print_percent_) {
        last_print_percent_ = percent;
        lv_arc_set_value(print_arc_, percent);
        if (print_percent_ != nullptr) {
            const std::string text = formatStr("%d%%", percent);
            lv_label_set_text(print_percent_, text.c_str());
        }
    }
    const int page = worker_.page();
    const int pages = worker_.pages();
    if (force || page != last_print_page_ || pages != last_print_pages_) {
        last_print_page_ = page;
        last_print_pages_ = pages;
        if (print_counter_ != nullptr) {
            const bool fichero = connectedKindForPrint() == protocols::PrinterKind::FicheroD11s;
            const char* unit = tr(fichero ? Str::PrintUnitLabel : Str::PrintUnitPage);
            if (pages > 0) {
                const std::string text = formatStr("%s %d/%d", unit, clampInt(page, 1, pages), pages);
                lv_label_set_text(print_counter_, text.c_str());
            } else {
                const std::string text = std::string(unit) + " \xE2\x80\xA6";
                lv_label_set_text(print_counter_, text.c_str());
            }
        }
    }
}

void App::pollPrint() {
    if (print_phase_ == PrintPhase::Printing) {
        if (worker_.isRunning()) {
            updatePrintProgress(false);
            return;
        }
        const JobState state = worker_.state();
        worker_.join();
        if (state == JobState::Done) {
            logging::info("Print finished");
            print_phase_ = PrintPhase::Success;
            print_success_until_ = lv_tick_get() + 1200;
            rebuild();
        } else if (state == JobState::Cancelled) {
            logging::info("Print cancelled");
            print_phase_ = PrintPhase::Idle;
            showToast(tr(Str::PrintCancelled));
            goBackFromPrint();
        } else {
            print_error_ = worker_.error();
            print_error_choice_ = 0;
            logging::error("Print failed: " + print_error_);
            print_phase_ = PrintPhase::Error;
            rebuild();
        }
    } else if (print_phase_ == PrintPhase::Success) {
        if (static_cast<int32_t>(lv_tick_get() - print_success_until_) >= 0) {
            print_phase_ = PrintPhase::Idle;
            goBackFromPrint();
        }
    }
}

void App::goBackFromPrint() {
    print_phase_ = PrintPhase::Idle;
    print_error_choice_ = 0;
    focus_id_.clear();
    focus_ = -1;
    screen_ = print_return_;
    if (screen_ == Screen::Text) {
        text_mode_ = TextMode::Preview;
    }
    rebuild();
}

void App::handlePrintKey(const keypad::Event& event) {
    if (print_phase_ == PrintPhase::Printing) {
        if (event.key == keypad::Key::Esc) {
            worker_.cancel();
        }
        return;
    }
    if (print_phase_ == PrintPhase::Success) {
        return;
    }
    switch (event.key) {
        case keypad::Key::Left:
        case keypad::Key::Right:
            print_error_choice_ = 1 - clampInt(print_error_choice_, 0, 1);
            rebuild();
            return;
        case keypad::Key::Enter:
            if (print_error_choice_ == 0) {
                startPrint(print_source_);
            } else {
                goBackFromPrint();
            }
            return;
        case keypad::Key::Esc:
            goBackFromPrint();
            return;
        default:
            return;
    }
}

App& app() {
    static App instance;
    return instance;
}

}  // namespace

void start() { app().start(); }
void stop() { app().stop(); }
void onKey(const keypad::Event& event) { app().handleKey(event); }
void poll() { app().poll(); }
bool shouldQuit() { return app().shouldQuit(); }
int currentScreenId() { return app().currentScreenId(); }
bool isTextEditing() { return app().isTextEditing(); }
std::string documentText() { return app().documentText(); }
void setDocumentText(const std::string& text) { app().setDocumentText(text); }
std::string currentImagePath() { return app().currentImagePath(); }
void setImagePath(const std::string& path) { app().setImagePath(path); }

}  // namespace ui
