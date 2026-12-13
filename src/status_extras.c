/*
 * Extra indicators on the nice!view status screens:
 *   left (central) half:  active lock keys (CAPS / NUM / SCRL)
 *   right (peripheral):   underglow state (RGB OFF, color name, LOW BATT)
 *
 * Each is a small inverted label (white text on black) drawn on a canvas,
 * rotated like ZMK's own nice!view widgets so it reads upright on the
 * portrait-mounted display, and laid over the status screen:
 *   left:  inside the WPM box, below the battery
 *   right: at the bottom, over the picture
 * The label is hidden when there is nothing to show.
 */

#include <zephyr/kernel.h>
#include <zephyr/init.h>
#include <stdio.h>
#include <string.h>
#include <lvgl.h>

#include <zmk/display.h>

#define IS_CENTRAL (!IS_ENABLED(CONFIG_ZMK_SPLIT) || IS_ENABLED(CONFIG_ZMK_SPLIT_ROLE_CENTRAL))

#if IS_CENTRAL
#include <zmk/hid_indicators.h>
#elif IS_ENABLED(CONFIG_ZMK_RGB_UNDERGLOW)
#include <zmk/rgb_underglow.h>
#endif

#define DISPLAY_LONG_SIDE 160 // nice!view: 160x68, long side runs top-to-bottom
#define STRIP_W 68            // width as you look at the keyboard
#define STRIP_H 38            // height as you look at the keyboard (2 text lines)
#if IS_CENTRAL
#define STRIP_TOP 23 // distance from the top of the screen, as you look at it
#else
#define STRIP_TOP (DISPLAY_LONG_SIDE - STRIP_H)
#endif

#define POLL_MS 300
#define WAIT_POLL_MS 50
#define WAIT_GIVE_UP_MS 10000

#define CF LV_COLOR_FORMAT_L8 // smallest format lv_draw_sw_rotate supports
#define CANVAS_BYTES(w, h)                                                                         \
    LV_CANVAS_BUF_SIZE(w, h, LV_COLOR_FORMAT_GET_BPP(CF), LV_DRAW_BUF_STRIDE_ALIGN)

#define INK                                                                                        \
    (IS_ENABLED(CONFIG_NICE_VIEW_WIDGET_INVERTED) ? lv_color_white() : lv_color_black())
#define PAPER                                                                                      \
    (IS_ENABLED(CONFIG_NICE_VIEW_WIDGET_INVERTED) ? lv_color_black() : lv_color_white())

static uint8_t draw_buf[CANVAS_BYTES(STRIP_W, STRIP_H)];  // upright
static uint8_t shown_buf[CANVAS_BYTES(STRIP_H, STRIP_W)]; // rotated
static lv_obj_t *draw_canvas;
static lv_obj_t *shown_canvas;
static char current_text[24] = "\x01"; // forces the first update

/* ---- what to show ---- */

#if IS_CENTRAL
// HID LED report bits
#define LED_NUM_LOCK BIT(0)
#define LED_CAPS_LOCK BIT(1)
#define LED_SCROLL_LOCK BIT(2)

static void get_text(char *out, size_t len) {
    zmk_hid_indicators_t leds = zmk_hid_indicators_get_current_profile();
    out[0] = '\0';
    if (leds & LED_CAPS_LOCK) {
        strncat(out, "CAPS\n", len - strlen(out) - 1);
    }
    if (leds & LED_NUM_LOCK) {
        strncat(out, "NUM ", len - strlen(out) - 1);
    }
    if (leds & LED_SCROLL_LOCK) {
        strncat(out, "SCRL", len - strlen(out) - 1);
    }
    // trim trailing separator
    size_t n = strlen(out);
    while (n > 0 && (out[n - 1] == '\n' || out[n - 1] == ' ')) {
        out[--n] = '\0';
    }
}

#elif IS_ENABLED(CONFIG_ZMK_RGB_UNDERGLOW)

static const char *color_name(uint16_t hue) {
    switch (hue) {
    case 0:
        return "RED";
    case 60:
        return "YELLOW";
    case 120:
        return "GREEN";
    case 240:
        return "BLUE";
    default:
        return "ON";
    }
}

static void get_text(char *out, size_t len) {
    bool on = false;
    zmk_rgb_underglow_get_state(&on);
    if (!on) {
        snprintf(out, len, "RGB\nOFF");
        return;
    }
    struct zmk_led_hsb color = zmk_rgb_underglow_calc_hue(0); // current color
    int effect = zmk_rgb_underglow_calc_effect(0);            // current effect
    if (effect == 1 && color.h == 0) {
        snprintf(out, len, "LOW\nBATT"); // breathing red: battery warning
    } else {
        snprintf(out, len, "RGB\n%s", color_name(color.h));
    }
}

#else

static void get_text(char *out, size_t len) { out[0] = '\0'; }

#endif

/* ---- drawing ---- */

static void redraw(const char *text) {
    lv_canvas_fill_bg(draw_canvas, PAPER, LV_OPA_COVER);

    lv_layer_t layer;
    lv_canvas_init_layer(draw_canvas, &layer);

    lv_draw_rect_dsc_t box;
    lv_draw_rect_dsc_init(&box);
    box.bg_color = INK;
    box.radius = 6;
    lv_area_t box_area = {2, 1, STRIP_W - 3, STRIP_H - 2};
    lv_draw_rect(&layer, &box, &box_area);

    lv_draw_label_dsc_t label;
    lv_draw_label_dsc_init(&label);
    label.color = PAPER;
    label.font = &lv_font_montserrat_16;
    label.align = LV_TEXT_ALIGN_CENTER;
    label.text = text;
    bool two_lines = strchr(text, '\n') != NULL;
    lv_area_t text_area = {2, two_lines ? 2 : 10, STRIP_W - 3, STRIP_H - 1};
    lv_draw_label(&layer, &label, &text_area);

    lv_canvas_finish_layer(draw_canvas, &layer);

    // Same rotation as ZMK's nice!view widgets, so it reads upright.
    lv_draw_sw_rotate(lv_canvas_get_draw_buf(draw_canvas)->data,
                      lv_canvas_get_draw_buf(shown_canvas)->data, STRIP_W, STRIP_H,
                      lv_draw_buf_width_to_stride(STRIP_W, CF),
                      lv_draw_buf_width_to_stride(STRIP_H, CF), LV_DISPLAY_ROTATION_270, CF);
    lv_obj_invalidate(shown_canvas);
}

static void poll_cb(lv_timer_t *timer) {
    char text[sizeof(current_text)];
    get_text(text, sizeof(text));
    if (strcmp(text, current_text) == 0) {
        return;
    }
    strcpy(current_text, text);

    if (text[0] == '\0') {
        lv_obj_add_flag(shown_canvas, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    redraw(text);
    lv_obj_remove_flag(shown_canvas, LV_OBJ_FLAG_HIDDEN);
}

// Runs on the display work queue, after ZMK has loaded the status screen.
static void create_extras(struct k_work *work) {
    lv_obj_t *screen = lv_screen_active();

    draw_canvas = lv_canvas_create(screen);
    lv_canvas_set_buffer(draw_canvas, draw_buf, STRIP_W, STRIP_H, CF);
    lv_obj_add_flag(draw_canvas, LV_OBJ_FLAG_HIDDEN); // scratch only

    shown_canvas = lv_canvas_create(screen);
    lv_canvas_set_buffer(shown_canvas, shown_buf, STRIP_H, STRIP_W, CF);
    // As you look at the keyboard, the display's right edge is the top.
    lv_obj_set_pos(shown_canvas, DISPLAY_LONG_SIDE - STRIP_TOP - STRIP_H, 0);
    lv_obj_add_flag(shown_canvas, LV_OBJ_FLAG_HIDDEN);

    poll_cb(NULL);
    lv_timer_create(poll_cb, POLL_MS, NULL);
}

K_WORK_DEFINE(create_extras_work, create_extras);

/* ZMK starts the display from main(), after SYS_INIT hooks, so wait for it. */
static void wait_for_display(struct k_work *work);
K_WORK_DELAYABLE_DEFINE(wait_work, wait_for_display);
static uint32_t waited_ms;

static void wait_for_display(struct k_work *work) {
    if (zmk_display_is_initialized()) {
        k_work_submit_to_queue(zmk_display_work_q(), &create_extras_work);
        return;
    }
    waited_ms += WAIT_POLL_MS;
    if (waited_ms < WAIT_GIVE_UP_MS) {
        k_work_schedule(&wait_work, K_MSEC(WAIT_POLL_MS));
    }
}

static int status_extras_init(void) {
    k_work_schedule(&wait_work, K_MSEC(WAIT_POLL_MS));
    return 0;
}

SYS_INIT(status_extras_init, APPLICATION, 99);
