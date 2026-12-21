#include "ui/style.h"

#include <cstring>

#include "core/theme.h"
#include "ui/icons_gen.h"

extern "C" {
LV_FONT_DECLARE(lv_font_inter_12)
}

namespace ui {

namespace {

Styles g_styles;
bool g_inited = false;
int g_theme_id = 0;

const lv_font_t* inter12() { return &lv_font_inter_12; }

void resetStyle(lv_style_t* style) {
    lv_style_init(style);
}

}  // namespace

Styles& styles() { return g_styles; }

int currentThemeId() { return g_theme_id; }
int shadowlessRadius() { return getTheme(g_theme_id).radius; }

void initStyles() {
    if (g_inited) {
        return;
    }
    g_inited = true;
    Styles& s = g_styles;

    resetStyle(&s.screen);
    lv_style_set_bg_opa(&s.screen, LV_OPA_COVER);
    lv_style_set_bg_color(&s.screen, lv_color_hex(0x141413));
    lv_style_set_text_color(&s.screen, lv_color_hex(0xF4EFE4));
    lv_style_set_text_font(&s.screen, inter12());
    lv_style_set_border_width(&s.screen, 0);
    lv_style_set_radius(&s.screen, 0);
    lv_style_set_pad_all(&s.screen, 0);
    lv_style_set_pad_row(&s.screen, 0);
    lv_style_set_pad_column(&s.screen, 0);

    resetStyle(&s.card);
    lv_style_set_bg_opa(&s.card, LV_OPA_COVER);
    lv_style_set_border_opa(&s.card, LV_OPA_COVER);
    lv_style_set_pad_all(&s.card, 0);

    resetStyle(&s.card_active);
    lv_style_set_bg_opa(&s.card_active, LV_OPA_COVER);

    resetStyle(&s.text);
    lv_style_set_text_color(&s.text, lv_color_hex(0xE0E0E0));

    resetStyle(&s.muted);
    lv_style_set_text_color(&s.muted, lv_color_hex(0x808080));

    resetStyle(&s.text_on_accent);
    lv_style_set_text_color(&s.text_on_accent, lv_color_hex(0x141413));

    resetStyle(&s.text_on_active);
    lv_style_set_text_color(&s.text_on_active, lv_color_hex(0x141413));

    resetStyle(&s.text_ink);
    lv_style_set_text_color(&s.text_ink, lv_color_hex(0x1A1917));

    resetStyle(&s.text_success);
    lv_style_set_text_color(&s.text_success, lv_color_hex(0x7DA36B));

    resetStyle(&s.text_error);
    lv_style_set_text_color(&s.text_error, lv_color_hex(0xD9564A));

    auto initIconStyle = [](lv_style_t* style) {
        lv_style_set_image_recolor_opa(style, LV_OPA_COVER);
        lv_style_set_image_recolor(style, lv_color_hex(0xFFFFFF));
    };
    initIconStyle(&s.icon_text);
    initIconStyle(&s.icon_accent);
    initIconStyle(&s.icon_muted);
    initIconStyle(&s.icon_on_accent);
    initIconStyle(&s.icon_on_active);
    initIconStyle(&s.icon_ink);
    initIconStyle(&s.icon_success);
    initIconStyle(&s.icon_error);

    resetStyle(&s.focus);
    lv_style_set_outline_width(&s.focus, 2);
    lv_style_set_outline_opa(&s.focus, LV_OPA_COVER);
    lv_style_set_outline_pad(&s.focus, 0);

    resetStyle(&s.paper);
    lv_style_set_bg_opa(&s.paper, LV_OPA_COVER);
    lv_style_set_border_width(&s.paper, 0);
    lv_style_set_radius(&s.paper, 6);
    lv_style_set_pad_all(&s.paper, 0);

    resetStyle(&s.pill);
    lv_style_set_bg_opa(&s.pill, LV_OPA_COVER);
    lv_style_set_border_opa(&s.pill, LV_OPA_COVER);
    lv_style_set_radius(&s.pill, LV_RADIUS_CIRCLE);
    lv_style_set_pad_hor(&s.pill, 8);
    lv_style_set_pad_ver(&s.pill, 3);

    resetStyle(&s.pill_accent);
    lv_style_set_bg_opa(&s.pill_accent, LV_OPA_COVER);
    lv_style_set_radius(&s.pill_accent, LV_RADIUS_CIRCLE);
    lv_style_set_pad_hor(&s.pill_accent, 8);
    lv_style_set_pad_ver(&s.pill_accent, 3);

    resetStyle(&s.chip);
    lv_style_set_bg_opa(&s.chip, LV_OPA_COVER);
    lv_style_set_border_width(&s.chip, 0);
    lv_style_set_radius(&s.chip, 8);
    lv_style_set_pad_hor(&s.chip, 7);
    lv_style_set_pad_ver(&s.chip, 4);

    resetStyle(&s.chip_active);
    lv_style_set_bg_opa(&s.chip_active, LV_OPA_COVER);
    lv_style_set_border_width(&s.chip_active, 0);
    lv_style_set_radius(&s.chip_active, 8);
    lv_style_set_pad_hor(&s.chip_active, 7);
    lv_style_set_pad_ver(&s.chip_active, 4);

    resetStyle(&s.bubble);
    lv_style_set_bg_opa(&s.bubble, LV_OPA_COVER);
    lv_style_set_border_opa(&s.bubble, LV_OPA_COVER);
    lv_style_set_radius(&s.bubble, 7);
    lv_style_set_pad_hor(&s.bubble, 5);
    lv_style_set_pad_ver(&s.bubble, 2);

    resetStyle(&s.toast);
    lv_style_set_bg_opa(&s.toast, LV_OPA_90);
    lv_style_set_border_opa(&s.toast, LV_OPA_COVER);
    lv_style_set_radius(&s.toast, 8);
    lv_style_set_pad_hor(&s.toast, 8);
    lv_style_set_pad_ver(&s.toast, 4);

    resetStyle(&s.overlay);
    lv_style_set_bg_opa(&s.overlay, LV_OPA_70);
    lv_style_set_border_width(&s.overlay, 0);
    lv_style_set_pad_all(&s.overlay, 0);

    resetStyle(&s.cursor);
    lv_style_set_bg_opa(&s.cursor, LV_OPA_COVER);
    lv_style_set_radius(&s.cursor, 1);
    lv_style_set_width(&s.cursor, 2);
    lv_style_set_border_width(&s.cursor, 0);

    resetStyle(&s.divider);
    lv_style_set_bg_opa(&s.divider, LV_OPA_COVER);
    lv_style_set_border_width(&s.divider, 0);

    resetStyle(&s.bar_track);
    lv_style_set_bg_opa(&s.bar_track, LV_OPA_COVER);
    lv_style_set_radius(&s.bar_track, 4);
    lv_style_set_border_width(&s.bar_track, 0);

    resetStyle(&s.bar_indicator);
    lv_style_set_bg_opa(&s.bar_indicator, LV_OPA_COVER);
    lv_style_set_radius(&s.bar_indicator, 4);

    resetStyle(&s.arc_track);
    lv_style_set_arc_opa(&s.arc_track, LV_OPA_COVER);
    lv_style_set_arc_width(&s.arc_track, 9);
    lv_style_set_arc_rounded(&s.arc_track, true);
    lv_style_set_border_width(&s.arc_track, 0);
    lv_style_set_pad_all(&s.arc_track, 0);

    resetStyle(&s.arc_indicator);
    lv_style_set_arc_opa(&s.arc_indicator, LV_OPA_COVER);
    lv_style_set_arc_width(&s.arc_indicator, 9);
    lv_style_set_arc_rounded(&s.arc_indicator, true);

    resetStyle(&s.thumb);
    lv_style_set_bg_opa(&s.thumb, LV_OPA_COVER);
    lv_style_set_border_opa(&s.thumb, LV_OPA_COVER);
    lv_style_set_border_width(&s.thumb, 1);
    lv_style_set_radius(&s.thumb, 1);
    lv_style_set_line_width(&s.thumb, 2);

    resetStyle(&s.thumb_accent);
    lv_style_set_bg_opa(&s.thumb_accent, LV_OPA_COVER);
    lv_style_set_border_width(&s.thumb_accent, 0);
    lv_style_set_radius(&s.thumb_accent, 1);
    lv_style_set_line_width(&s.thumb_accent, 2);

    setTheme(0);
}

void setTheme(int theme_id) {
    if (theme_id < 0 || theme_id > 2) {
        theme_id = 0;
    }
    g_theme_id = theme_id;
    const Theme& t = getTheme(theme_id);
    Styles& s = g_styles;

    lv_style_set_bg_color(&s.screen, lv_color_hex(t.bg));
    lv_style_set_text_color(&s.screen, lv_color_hex(t.text));

    lv_style_set_bg_color(&s.card, lv_color_hex(t.surface));
    lv_style_set_radius(&s.card, t.radius);
    lv_style_set_border_width(&s.card, t.border_width);
    lv_style_set_border_color(&s.card, lv_color_hex(t.border));
    lv_style_set_border_opa(&s.card, t.border_width > 0 ? LV_OPA_COVER : LV_OPA_TRANSP);

    lv_style_set_bg_color(&s.card_active, lv_color_hex(t.surface_active));
    lv_style_set_text_color(&s.card_active, lv_color_hex(t.mono ? 0x000000 : t.text));
    lv_style_set_radius(&s.card_active, t.radius);
    lv_style_set_border_width(&s.card_active, t.border_width);
    lv_style_set_border_color(&s.card_active, lv_color_hex(t.mono ? t.border : t.accent));
    lv_style_set_border_opa(&s.card_active, t.mono ? LV_OPA_COVER : LV_OPA_TRANSP);

    lv_style_set_text_color(&s.text, lv_color_hex(t.text));
    lv_style_set_text_color(&s.muted, lv_color_hex(t.muted));
    lv_style_set_text_color(&s.text_on_accent, lv_color_hex(t.on_accent));
    lv_style_set_text_color(&s.text_on_active, lv_color_hex(t.mono ? 0x000000 : t.on_accent));
    lv_style_set_text_color(&s.text_ink, lv_color_hex(t.ink));
    lv_style_set_text_color(&s.text_success, lv_color_hex(t.success));
    lv_style_set_text_color(&s.text_error, lv_color_hex(t.error));

    lv_style_set_image_recolor(&s.icon_text, lv_color_hex(t.text));
    lv_style_set_image_recolor(&s.icon_accent, lv_color_hex(t.accent));
    lv_style_set_image_recolor(&s.icon_muted, lv_color_hex(t.muted));
    lv_style_set_image_recolor(&s.icon_on_accent, lv_color_hex(t.on_accent));
    lv_style_set_image_recolor(&s.icon_on_active, lv_color_hex(t.mono ? 0x000000 : t.on_accent));
    lv_style_set_image_recolor(&s.icon_ink, lv_color_hex(t.ink));
    lv_style_set_image_recolor(&s.icon_success, lv_color_hex(t.success));
    lv_style_set_image_recolor(&s.icon_error, lv_color_hex(t.error));

    lv_style_set_outline_color(&s.focus, lv_color_hex(t.accent));
    lv_style_set_outline_width(&s.focus, 2);
    lv_style_set_outline_pad(&s.focus, 0);

    lv_style_set_bg_color(&s.paper, lv_color_hex(t.paper));
    lv_style_set_radius(&s.paper, t.mono ? 2 : 6);
    lv_style_set_border_width(&s.paper, t.border_width > 0 ? 1 : 0);
    lv_style_set_border_color(&s.paper, lv_color_hex(t.border));

    lv_style_set_bg_color(&s.pill, lv_color_hex(t.surface));
    lv_style_set_border_width(&s.pill, t.border_width);
    lv_style_set_border_color(&s.pill, lv_color_hex(t.border));

    lv_style_set_bg_color(&s.pill_accent, lv_color_hex(t.accent));
    lv_style_set_radius(&s.pill_accent, t.mono ? 4 : LV_RADIUS_CIRCLE);

    lv_style_set_bg_color(&s.chip, lv_color_hex(t.surface));
    lv_style_set_radius(&s.chip, t.mono ? 3 : 8);
    lv_style_set_border_width(&s.chip, t.border_width);
    lv_style_set_border_color(&s.chip, lv_color_hex(t.border));

    lv_style_set_bg_color(&s.chip_active, lv_color_hex(t.mono ? 0xFFFFFF : t.accent));
    lv_style_set_radius(&s.chip_active, t.mono ? 3 : 8);

    lv_style_set_bg_color(&s.bubble, lv_color_hex(t.surface_active));
    lv_style_set_border_color(&s.bubble, lv_color_hex(theme_id == 1 ? t.border : t.surface_active));
    lv_style_set_radius(&s.bubble, t.mono ? 3 : 7);

    lv_style_set_bg_color(&s.toast, lv_color_hex(t.surface_active));
    lv_style_set_border_color(&s.toast, lv_color_hex(t.accent));
    lv_style_set_border_width(&s.toast, 1);
    lv_style_set_radius(&s.toast, t.mono ? 3 : 8);

    lv_style_set_bg_color(&s.overlay, lv_color_hex(t.bg));
    lv_style_set_bg_opa(&s.overlay, LV_OPA_80);

    lv_style_set_bg_color(&s.cursor, lv_color_hex(t.accent));

    lv_style_set_bg_color(&s.divider, lv_color_hex(t.border_width > 0 ? t.border : t.surface_active));

    lv_style_set_bg_color(&s.bar_track, lv_color_hex(t.mono ? 0x2A2A2A : t.surface2));
    lv_style_set_bg_color(&s.bar_indicator, lv_color_hex(t.accent));

    lv_style_set_arc_color(&s.arc_track, lv_color_hex(t.mono ? 0x2A2A2A : t.surface2));
    lv_style_set_arc_color(&s.arc_indicator, lv_color_hex(t.accent));

    lv_style_set_bg_color(&s.thumb, lv_color_hex(t.mono ? 0xFFFFFF : t.surface_active));
    lv_style_set_border_color(&s.thumb, lv_color_hex(t.accent));
    lv_style_set_text_color(&s.thumb, lv_color_hex(t.mono ? 0x000000 : t.text));
    lv_style_set_bg_color(&s.thumb_accent, lv_color_hex(t.mono ? 0xFFFFFF : t.accent));
    lv_style_set_text_color(&s.thumb_accent, lv_color_hex(t.on_accent));

    lv_obj_report_style_change(nullptr);
}

lv_obj_t* makeBox(lv_obj_t* parent) {
    lv_obj_t* obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    return obj;
}

lv_obj_t* makeCard(lv_obj_t* parent) {
    lv_obj_t* obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_remove_flag(obj, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_style(obj, &g_styles.card, 0);
    lv_obj_add_style(obj, &g_styles.focus, LV_STATE_FOCUSED);
    return obj;
}

lv_obj_t* makeLabel(lv_obj_t* parent, const char* text, const lv_font_t* font, lv_style_t* color_style) {
    lv_obj_t* label = lv_label_create(parent);
    lv_label_set_text(label, text != nullptr ? text : "");
    lv_obj_set_style_text_font(label, font, 0);
    if (color_style != nullptr) {
        lv_obj_add_style(label, color_style, 0);
    }
    return label;
}

lv_obj_t* makeIcon(lv_obj_t* parent, const char* name, int size, lv_style_t* recolor_style) {
    lv_obj_t* image = lv_image_create(parent);
    lv_image_set_src(image, icon_lookup(name, size));
    if (recolor_style != nullptr) {
        lv_obj_add_style(image, recolor_style, 0);
    }
    return image;
}

void setFocused(lv_obj_t* obj, bool focused) {
    if (obj == nullptr) {
        return;
    }
    if (focused) {
        lv_obj_add_state(obj, LV_STATE_FOCUSED);
    } else {
        lv_obj_remove_state(obj, LV_STATE_FOCUSED);
    }
}

}  // namespace ui
