#include "platform/display.h"

#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>

#include "platform/paths.h"

namespace platform {

std::string findFramebuffer() {
    const std::string from_lvgl = env("LV_LINUX_FBDEV_DEVICE");
    if (!from_lvgl.empty()) {
        return from_lvgl;
    }
    const std::string from_env = env("THERMOPRINT_FB_DEVICE");
    if (!from_env.empty()) {
        return from_env;
    }

    std::ifstream proc_fb("/proc/fb");
    std::string line;
    while (std::getline(proc_fb, line)) {
        if (line.find("fb_st7789v") == std::string::npos) {
            continue;
        }
        const int index = std::atoi(line.c_str());
        char path[32];
        std::snprintf(path, sizeof(path), "/dev/fb%d", index);
        if (access(path, R_OK | W_OK) == 0) {
            return path;
        }
    }

    proc_fb.clear();
    proc_fb.seekg(0);
    while (std::getline(proc_fb, line)) {
        const int index = std::atoi(line.c_str());
        char path[32];
        std::snprintf(path, sizeof(path), "/dev/fb%d", index);
        if (access(path, R_OK | W_OK) == 0) {
            return path;
        }
    }
    return "/dev/fb0";
}

}  // namespace platform
