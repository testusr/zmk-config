/*
 * Extra indicators on the nice!view status screens.
 *
 *   left (central) half:
 *     - active lock keys (CAPS / NUM / SCRL), inside the WPM box
 *     (the stock screen already shows a bolt in the battery while charging)
 *   right (peripheral) half:
 *     - charging bolt next to the battery while USB power is connected
 *     - Bluetooth profile of the left half (or USB), under the battery
 *     - underglow state (RGB OFF, color name, LOW BATT), at the bottom
 *
 * Each indicator is drawn upright on a small canvas and rotated like ZMK's own
 * nice!view widgets, so it reads correctly on the portrait-mounted display.
 * An indicator is hidden while it has nothing to show.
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
#else
#include "bt_info.h"
#if IS_ENABLED(CONFIG_ZMK_RGB_UNDERGLOW)
#include <zmk/rgb_underglow.h>
#endif
#if defined(CONFIG_SOC_SERIES_NRF52X)
#include <nrfx.h>
#endif
#endif

#define DISPLAY_LONG_SIDE 160 // nice!view: 160x68, long side runs top-to-bottom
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

#define TEXT_LEN 24

struct indicator {
    /* position and size as you look at the keyboard (68 wide, 160 tall) */
    int16_t x, y, w, h;
    bool pill; // white text on a black rounded box (else plain black text)
    void (*get_text)(char *out, size_t len);
    uint8_t *draw_buf;  // upright, w x h
    uint8_t *shown_buf; // rotated, h x w
    lv_obj_t *draw_canvas;
    lv_obj_t *shown_canvas;
    char current[TEXT_LEN];
};

#define INDICATOR(name, x_, y_, w_, h_, pill_, fn)                                                 \
    static uint8_t name##_draw[CANVAS_BYTES(w_, h_)];                                              \
    static uint8_t name##_shown[CANVAS_BYTES(h_, w_)];                                             \
    static struct indicator name = {.x = x_,                                                       \
                                    .y = y_,                                                       \
                                    .w = w_,                                                       \
                                    .h = h_,                                                       \
                                    .pill = pill_,                                                 \
                                    .get_text = fn,                                                \
                                    .draw_buf = name##_draw,                                       \
                                    .shown_buf = name##_shown,                                     \
                                    .current = "\x01"}

/* ---- what to show ---- */

#if IS_CENTRAL

// HID LED report bits
#define LED_NUM_LOCK BIT(0)
#define LED_CAPS_LOCK BIT(1)
#define LED_SCROLL_LOCK BIT(2)

static void locks_text(char *out, size_t len) {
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
    size_t n = strlen(out); // trim trailing separator
    while (n > 0 && (out[n - 1] == '\n' || out[n - 1] == ' ')) {
        out[--n] = '\0';
    }
}

INDICATOR(locks, 0, 23, 68, 38, true, locks_text);
static struct indicator *const indicators[] = {&locks};

#else /* right half */

static void charging_text(char *out, size_t len) {
    bool vbus = false;
#if defined(CONFIG_SOC_SERIES_NRF52X) && defined(POWER_USBREGSTATUS_VBUSDETECT_Msk)
    // The right half has no USB stack, so ask the chip whether USB power is present.
    vbus = (NRF_POWER->USBREGSTATUS & POWER_USBREGSTATUS_VBUSDETECT_Msk) != 0;
#endif
    snprintf(out, len, "%s", vbus ? LV_SYMBOL_CHARGE : "");
}

static void bluetooth_text(char *out, size_t len) {
    uint8_t profile, flags;
    if (!bt_info_get(&profile, &flags)) {
        out[0] = '\0';
        return;
    }
    if (flags & BT_INFO_USB) {
        snprintf(out, len, LV_SYMBOL_USB " USB");
    } else if (flags & BT_INFO_CONNECTED) {
        snprintf(out, len, LV_SYMBOL_BLUETOOTH " %d", profile + 1);
    } else {
        snprintf(out, len, LV_SYMBOL_BLUETOOTH " %d " LV_SYMBOL_CLOSE, profile + 1);
    }
}

#if IS_ENABLED(CONFIG_ZMK_RGB_UNDERGLOW)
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

static void rgb_text(char *out, size_t len) {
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
static void rgb_text(char *out, size_t len) { out[0] = '\0'; }
#endif

// Stock right screen: battery at x 0-33, connection symbol at the right, top row.
INDICATOR(charging, 34, 0, 16, 16, false, charging_text);
INDICATOR(bluetooth, 0, 18, 68, 22, true, bluetooth_text);
INDICATOR(rgb, 0, DISPLAY_LONG_SIDE - 38, 68, 38, true, rgb_text);
static struct indicator *const indicators[] = {&charging, &bluetooth, &rgb};

#endif

/* ---- drawing ---- */

static void redraw(struct indicator *ind, const char *text) {
    lv_canvas_fill_bg(ind->draw_canvas, PAPER, LV_OPA_COVER);

    lv_layer_t layer;
    lv_canvas_init_layer(ind->draw_canvas, &layer);

    if (ind->pill) {
        lv_draw_rect_dsc_t box;
        lv_draw_rect_dsc_init(&box);
        box.bg_color = INK;
        box.radius = 6;
        lv_area_t box_area = {2, 1, ind->w - 3, ind->h - 2};
        lv_draw_rect(&layer, &box, &box_area);
    }

    lv_draw_label_dsc_t label;
    lv_draw_label_dsc_init(&label);
    label.color = ind->pill ? PAPER : INK;
    label.font = &lv_font_montserrat_16;
    label.align = LV_TEXT_ALIGN_CENTER;
    label.text = text;
    int lines = strchr(text, '\n') != NULL ? 2 : 1;
    int text_h = lines * lv_font_get_line_height(&lv_font_montserrat_16);
    int top = (ind->h - text_h) / 2;
    lv_area_t text_area = {0, top < 0 ? 0 : top, ind->w - 1, ind->h - 1};
    lv_draw_label(&layer, &label, &text_area);

    lv_canvas_finish_layer(ind->draw_canvas, &layer);

    // Same rotation as ZMK's nice!view widgets, so it reads upright.
    lv_draw_sw_rotate(lv_canvas_get_draw_buf(ind->draw_canvas)->data,
                      lv_canvas_get_draw_buf(ind->shown_canvas)->data, ind->w, ind->h,
                      lv_draw_buf_width_to_stride(ind->w, CF),
                      lv_draw_buf_width_to_stride(ind->h, CF), LV_DISPLAY_ROTATION_270, CF);
    lv_obj_invalidate(ind->shown_canvas);
}

static void update(struct indicator *ind) {
    char text[TEXT_LEN];
    ind->get_text(text, sizeof(text));
    if (strcmp(text, ind->current) == 0) {
        return;
    }
    strcpy(ind->current, text);

    if (text[0] == '\0') {
        lv_obj_add_flag(ind->shown_canvas, LV_OBJ_FLAG_HIDDEN);
        return;
    }
    redraw(ind, text);
    lv_obj_remove_flag(ind->shown_canvas, LV_OBJ_FLAG_HIDDEN);
}

static void poll_cb(lv_timer_t *timer) {
    for (size_t i = 0; i < ARRAY_SIZE(indicators); i++) {
        update(indicators[i]);
    }
}

// Runs on the display work queue, after ZMK has loaded the status screen.
static void create_extras(struct k_work *work) {
    lv_obj_t *screen = lv_screen_active();

    for (size_t i = 0; i < ARRAY_SIZE(indicators); i++) {
        struct indicator *ind = indicators[i];

        ind->draw_canvas = lv_canvas_create(screen);
        lv_canvas_set_buffer(ind->draw_canvas, ind->draw_buf, ind->w, ind->h, CF);
        lv_obj_add_flag(ind->draw_canvas, LV_OBJ_FLAG_HIDDEN); // scratch only

        ind->shown_canvas = lv_canvas_create(screen);
        lv_canvas_set_buffer(ind->shown_canvas, ind->shown_buf, ind->h, ind->w, CF);
        // As you look at the keyboard, the display's right edge is the top
        // and its top edge is the left side.
        lv_obj_set_pos(ind->shown_canvas, DISPLAY_LONG_SIDE - ind->y - ind->h, ind->x);
        lv_obj_add_flag(ind->shown_canvas, LV_OBJ_FLAG_HIDDEN);
    }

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
