#pragma once

#include "lvgl.h"

namespace ui {

struct Styles {
    lv_style_t screen;
    lv_style_t card;
    lv_style_t card_active;
    lv_style_t text;
    lv_style_t muted;
    lv_style_t text_on_accent;
    lv_style_t text_on_active;
    lv_style_t text_ink;
    lv_style_t text_success;
    lv_style_t text_error;
    lv_style_t icon_text;
    lv_style_t icon_accent;
    lv_style_t icon_muted;
    lv_style_t icon_on_accent;
    lv_style_t icon_on_active;
    lv_style_t icon_ink;
    lv_style_t icon_success;
    lv_style_t icon_error;
    lv_style_t focus;
    lv_style_t paper;
    lv_style_t pill;
    lv_style_t pill_accent;
    lv_style_t chip;
    lv_style_t chip_active;
    lv_style_t bubble;
    lv_style_t toast;
    lv_style_t overlay;
    lv_style_t cursor;
    lv_style_t divider;
    lv_style_t bar_track;
    lv_style_t bar_indicator;
    lv_style_t arc_track;
    lv_style_t arc_indicator;
    lv_style_t thumb;
    lv_style_t thumb_accent;
};

Styles& styles();

void initStyles();
void setTheme(int theme_id);
int currentThemeId();
int shadowlessRadius();

lv_obj_t* makeBox(lv_obj_t* parent);
lv_obj_t* makeCard(lv_obj_t* parent);
lv_obj_t* makeLabel(lv_obj_t* parent, const char* text, const lv_font_t* font, lv_style_t* color_style);
lv_obj_t* makeIcon(lv_obj_t* parent, const char* name, int size, lv_style_t* recolor_style);
void setFocused(lv_obj_t* obj, bool focused);

}  // namespace ui
