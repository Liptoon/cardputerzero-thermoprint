#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>

#include "lvgl.h"
#include "platform/display.h"
#include "platform/keypad.h"
#include "platform/log.h"
#include "platform/paths.h"
#include "ui/ui.h"

namespace {

volatile std::sig_atomic_t g_stop_requested = 0;

void requestStop(int) {
    g_stop_requested = 1;
}

void printUsage(const char* argv0) {
    std::printf(
        "Usage: %s [--help] [--version]\n"
        "\n"
        "ThermoPrint: print text and images on Fichero D11S and Cat thermal printers.\n"
        "\n"
        "Environment:\n"
        "  THERMOPRINT_FB_DEVICE   Framebuffer device (default: fb_st7789v from /proc/fb).\n"
        "  LV_LINUX_FBDEV_DEVICE   Same as THERMOPRINT_FB_DEVICE, checked first.\n"
        "  THERMOPRINT_KEY_DEVICE  evdev keypad (default: Cardputer Zero keypad).\n"
        "  THERMOPRINT_ASSETS      Assets directory (default: next to the binary).\n",
        argv0);
}

}  // namespace

int main(int argc, char** argv) {
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--help") == 0 || std::strcmp(argv[i], "-h") == 0) {
            printUsage(argv[0]);
            return 0;
        }
        if (std::strcmp(argv[i], "--version") == 0) {
            std::printf("thermoprint %s\n", APP_VERSION);
            return 0;
        }
        std::fprintf(stderr, "%s: unknown option '%s'\n", argv[0], argv[i]);
        printUsage(argv[0]);
        return 2;
    }

    logging::init(platform::logPath());
    logging::info("ThermoPrint starting");

    std::signal(SIGINT, requestStop);
    std::signal(SIGTERM, requestStop);

    lv_init();

    const std::string framebuffer = platform::findFramebuffer();
    lv_display_t* display = lv_linux_fbdev_create();
    if (display == nullptr) {
        logging::error("Cannot create fbdev display");
        return 1;
    }
    if (framebuffer.empty() || lv_linux_fbdev_set_file(display, framebuffer.c_str()) != LV_RESULT_OK) {
        logging::error("Cannot open framebuffer " + framebuffer);
        return 1;
    }
    logging::info("Framebuffer: " + framebuffer);

    ui::start();

    const std::string keyboard = keypad::findDevice();
    if (!keypad::start(keyboard, ui::onKey)) {
        logging::warn("No keypad device found; UI is read-only");
    } else {
        logging::info("Keypad: " + keyboard);
    }

    while (!ui::shouldQuit() && !g_stop_requested) {
        ui::poll();
        uint32_t wait_ms = lv_timer_handler();
        if (wait_ms == 0) {
            wait_ms = 1;
        }
        if (wait_ms > 20) {
            wait_ms = 20;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(wait_ms));
    }

    keypad::stop();
    ui::stop();
    lv_deinit();
    logging::info("ThermoPrint stopped");
    return 0;
}
