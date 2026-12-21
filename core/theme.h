#pragma once

#include <cstdint>

struct Theme {
    uint32_t bg;
    uint32_t surface;
    uint32_t surface2;
    uint32_t surface_active;
    uint32_t text;
    uint32_t muted;
    uint32_t accent;
    uint32_t on_accent;
    uint32_t paper;
    uint32_t ink;
    uint32_t border;
    uint32_t success;
    uint32_t error;
    int radius;
    int border_width;
    bool mono;
};

const Theme& getTheme(int theme_id);
