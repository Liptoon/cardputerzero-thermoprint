/**
 * LVGL 9.5 configuration for ThermoPrint (Cardputer Zero, 320x170).
 */

#ifndef LV_CONF_H
#define LV_CONF_H

#define LV_COLOR_DEPTH 32

#define LV_MEM_SIZE (512 * 1024)

#define LV_DEF_REFR_PERIOD 16

#define LV_USE_FONT_COMPRESSED 1

#define LV_USE_LOG 1
#define LV_LOG_LEVEL LV_LOG_LEVEL_WARN
#define LV_LOG_PRINTF 1

#define LV_USE_LINUX_FBDEV 1
#define LV_USE_EVDEV 1

#define LV_FONT_CUSTOM_DECLARE LV_FONT_DECLARE(lv_font_inter_11) \
    LV_FONT_DECLARE(lv_font_inter_12) \
    LV_FONT_DECLARE(lv_font_inter_14) \
    LV_FONT_DECLARE(lv_font_inter_18) \
    LV_FONT_DECLARE(lv_font_inter_24)

#define LV_FONT_DEFAULT &lv_font_inter_12

#define LV_USE_FLEX 1
#define LV_USE_GRID 1

#define LV_USE_SPINNER 1
#define LV_USE_BAR 1
#define LV_USE_TEXTAREA 1
#define LV_USE_KEYBOARD 0
#define LV_USE_IMAGE 1
#define LV_USE_IMAGEBUTTON 1
#define LV_USE_LABEL 1
#define LV_USE_BUTTON 1
#define LV_USE_SWITCH 1
#define LV_USE_SLIDER 1
#define LV_USE_ARC 1
#define LV_USE_LINE 1
#define LV_USE_TABLE 0
#define LV_USE_CANVAS 0
#define LV_USE_OBJ_ID 0
#define LV_USE_ANIM 1
#define LV_USE_OBSERVER 0

#define LV_DRAW_SW_COMPLEX 1
#define LV_DRAW_SW_SUPPORT_A8 1
#define LV_DRAW_SW_SUPPORT_ARGB8888 1
#define LV_DRAW_SW_SUPPORT_XRGB8888 1
#define LV_DRAW_SW_SUPPORT_RGB888 1
#define LV_DRAW_SW_SUPPORT_RGB565 1
#define LV_DRAW_SW_SUPPORT_RGB565A8 1
#define LV_DRAW_SW_SUPPORT_L8 1
#define LV_DRAW_SW_SUPPORT_AL88 1
#define LV_DRAW_SW_SUPPORT_I1 1

#define LV_IMAGE_CACHE_DEF_SIZE (64 * 1024)

#if defined(__aarch64__)
#define LV_USE_DRAW_SW_ASM LV_DRAW_SW_ASM_NEON
#endif

#endif /* LV_CONF_H */
