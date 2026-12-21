#include "core/theme.h"

namespace {

const Theme kThemes[] = {
    {
        0x141413,
        0x1F1E1B,
        0x181715,
        0x2A2824,
        0xF4EFE4,
        0x9B958A,
        0xE56B3F,
        0x141413,
        0xF3EEE3,
        0x1A1917,
        0x2E2B27,
        0x7DA36B,
        0xD9564A,
        12,
        0,
        false,
    },
    {
        0xEEE8DC,
        0xFAF7F0,
        0xF1EBE0,
        0xFFFFFF,
        0x1E1C19,
        0x746E63,
        0xD4572B,
        0xFFF8F2,
        0xFFFDF8,
        0x1A1917,
        0xDED5C5,
        0x5F8A52,
        0xC4473B,
        12,
        1,
        false,
    },
    {
        0x0B0B0B,
        0x111111,
        0x181818,
        0xFFFFFF,
        0xF5F5F0,
        0xA8A8A2,
        0xE5352B,
        0xFFFFFF,
        0xFFFFFF,
        0x000000,
        0xF5F5F0,
        0xF5F5F0,
        0xE5352B,
        4,
        1,
        true,
    },
};

}  // namespace

const Theme& getTheme(int theme_id) {
    if (theme_id < 0 || theme_id > 2) {
        return kThemes[0];
    }
    return kThemes[theme_id];
}
